#!/usr/bin/env python3
"""Anymaker .mesh/.anim -> .glb and .txtr -> .png (stdlib only, Python 3.8+).

  python anymesh2glb.py <rom_dir> <out_dir> [--character] [--held]

--character: player body, hands, hair, every wearable (rom/character_anim_project), outfit pattern textures,
             and wearables.csv (item name -> files) from data/inventory_definitions.json.
--held:      held items and weapons (rom/meshes/inventory, rom/meshes/weapons).
Also:  python anymesh2glb.py --one <file.anim|.mesh|.txtr> <out_file> [rom_dir]

Game space is left-handed (Y up, model faces +Z, its right at +X); the .glb flips X so the model is not mirrored.
Skinned files keep their skeleton (glTF skin) and every key pose as a one-frame animation.
"""
import json, math, os, struct, sys, zlib, csv


# ----------------------------------------------------------------------------- readers
class R:
    def __init__(s, b): s.b, s.o = b, 0
    def u32(s): v = struct.unpack_from('<I', s.b, s.o)[0]; s.o += 4; return v
    def s32(s): v = struct.unpack_from('<i', s.b, s.o)[0]; s.o += 4; return v
    def f64(s, n): v = struct.unpack_from('<%dd' % n, s.b, s.o); s.o += 8 * n; return list(v)
    def str(s):
        n = s.u32(); v = s.b[s.o:s.o + n].decode('utf-8', 'replace'); s.o += n; return v
    def raw(s, n): v = s.b[s.o:s.o + n]; s.o += n; return v

SIZE = {0: 0, 1: 4, 2: 8, 3: 12, 4: 16, 5: 4, 6: 4}


def parse_mesh(b):
    r = R(b)
    if b[:4] != b'mesh': raise ValueError('not a mesh')
    r.o = 4; ver = r.u32(); nn = r.u32()
    if ver != 5: raise ValueError('mesh version %d' % ver)
    nodes = []
    for _ in range(nn):
        name = r.str(); fmt = [(r.u32(), r.u32()) for _ in range(8)]; mat = r.u32()
        tex = [r.str() for _ in range(5)]; r.f64(6)
        vb = r.raw(r.u32()); ib = r.raw(r.u32())
        nodes.append(dict(name=name, fmt=fmt, mat=mat, tex=tex, vb=vb, ib=ib))
    bones, poses = [], []
    if r.o + 4 <= len(b):
        for _ in range(r.u32()):
            name = r.str(); m = r.f64(12); par = r.s32(); kids = r.u32(); r.raw(4 * kids); r.raw(281)
            bones.append(dict(name=name, m=m, parent=par))
        if r.o + 4 <= len(b):
            for _ in range(r.u32()):
                name = r.str(); n = r.u32(); poses.append(dict(name=name, m=[r.f64(12) for _ in range(n)]))
    return nodes, bones, poses


def decode_vertices(node):
    """-> dict of attribute lists (pos, col, uv, nor, w) using the node's vertex format."""
    off, layout = 0, []
    for dt, sem in node['fmt']:
        if dt == 0: continue
        layout.append((off, dt, sem)); off += SIZE[dt]
    stride = off
    n = len(node['vb']) // stride if stride else 0
    out = {}
    vb = node['vb']
    for o, dt, sem in layout:
        key = {1: 'pos', 2: 'col', 3: 'uv', 4: 'nor', 5: 'tan', 6: 'w', 7: 'data'}.get(sem, 'x%d' % sem)
        if key in out: continue
        if dt == 5: fmt = '4B'
        elif dt == 6: fmt = 'i'
        else: fmt = '%df' % (SIZE[dt] // 4)
        sz = struct.calcsize('<' + fmt)
        out[key] = [struct.unpack_from('<' + fmt, vb, i * stride + o) for i in range(n)]
    out['n'] = n
    return out


def txtr_to_png(b):
    if b[:4] != b'TXTR': raise ValueError('not a txtr')
    ver, pf, wh, mips = struct.unpack_from('<IIII', b, 4)
    w, h = wh & 0xffff, wh >> 16
    size = struct.unpack_from('<I', b, 20)[0]
    if pf != 2 or size != w * h * 4: raise ValueError('txtr format %d %dx%d size %d' % (pf, w, h, size))
    px = b[24:24 + size]
    raw = b''.join(b'\x00' + px[y * w * 4:(y + 1) * w * 4] for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + \
        chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')


# ----------------------------------------------------------------------------- maths (mat34: cols 0-2 rotation, col 3 translation; m[c*3+r])
def mul(p, l):
    w = [0.0] * 12
    for c in range(4):
        for rr in range(3):
            s = p[9 + rr] if c == 3 else 0.0
            for k in range(3): s += p[k * 3 + rr] * l[c * 3 + k]
            w[c * 3 + rr] = s
    return w


def flipx(m):  # S M S, S = diag(-1,1,1)
    m = list(m)
    for c in range(4):
        for rr in range(3):
            if (c == 0) != (rr == 0) and c != 3: m[c * 3 + rr] = -m[c * 3 + rr]
    m[9] = -m[9]
    return m


def inverse(m):
    # rotation part may hold scale: full 3x3 inverse
    a = [[m[c * 3 + r] for c in range(3)] for r in range(3)]
    det = (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
           + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))
    if abs(det) < 1e-12: det = 1e-12
    inv = [[0.0] * 3 for _ in range(3)]
    for r in range(3):
        for c in range(3):
            r1, r2 = [i for i in range(3) if i != c]; c1, c2 = [i for i in range(3) if i != r]
            cof = a[r1][c1] * a[r2][c2] - a[r1][c2] * a[r2][c1]
            inv[r][c] = cof * (1 if (r + c) % 2 == 0 else -1) / det
    t = [-(inv[r][0] * m[9] + inv[r][1] * m[10] + inv[r][2] * m[11]) for r in range(3)]
    out = [0.0] * 12
    for c in range(3):
        for r in range(3): out[c * 3 + r] = inv[r][c]
    out[9:12] = t
    return out


def to_mat4_colmajor(m):
    return [m[0], m[1], m[2], 0, m[3], m[4], m[5], 0, m[6], m[7], m[8], 0, m[9], m[10], m[11], 1]


def decompose(m):
    cols = [m[0:3], m[3:6], m[6:9]]
    sc = [math.sqrt(sum(x * x for x in c)) or 1.0 for c in cols]
    R_ = [[cols[c][r] / sc[c] for c in range(3)] for r in range(3)]
    tr = R_[0][0] + R_[1][1] + R_[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2; w = 0.25 * s
        x = (R_[2][1] - R_[1][2]) / s; y = (R_[0][2] - R_[2][0]) / s; z = (R_[1][0] - R_[0][1]) / s
    elif R_[0][0] > R_[1][1] and R_[0][0] > R_[2][2]:
        s = math.sqrt(1.0 + R_[0][0] - R_[1][1] - R_[2][2]) * 2; w = (R_[2][1] - R_[1][2]) / s
        x = 0.25 * s; y = (R_[0][1] + R_[1][0]) / s; z = (R_[0][2] + R_[2][0]) / s
    elif R_[1][1] > R_[2][2]:
        s = math.sqrt(1.0 + R_[1][1] - R_[0][0] - R_[2][2]) * 2; w = (R_[0][2] - R_[2][0]) / s
        x = (R_[0][1] + R_[1][0]) / s; y = 0.25 * s; z = (R_[1][2] + R_[2][1]) / s
    else:
        s = math.sqrt(1.0 + R_[2][2] - R_[0][0] - R_[1][1]) * 2; w = (R_[1][0] - R_[0][1]) / s
        x = (R_[0][2] + R_[2][0]) / s; y = (R_[1][2] + R_[2][1]) / s; z = 0.25 * s
    q = [x, y, z, w]; n = math.sqrt(sum(v * v for v in q)) or 1.0
    return list(m[9:12]), [v / n for v in q], sc


# ----------------------------------------------------------------------------- glb writer
class GLB:
    def __init__(s, gen):
        s.bin = bytearray(); s.j = {'asset': {'version': '2.0', 'generator': gen}, 'scene': 0, 'scenes': [{'nodes': []}],
                                    'nodes': [], 'meshes': [], 'materials': [], 'accessors': [], 'bufferViews': [], 'buffers': []}

    def view(s, data, target=None):
        while len(s.bin) % 4: s.bin.append(0)
        v = {'buffer': 0, 'byteOffset': len(s.bin), 'byteLength': len(data)}
        if target: v['target'] = target
        s.bin += data; s.j['bufferViews'].append(v); return len(s.j['bufferViews']) - 1

    def acc(s, fmt, ctype, typ, rows, target=None, minmax=False, normalized=False):
        data = b''.join(struct.pack('<' + fmt, *r) for r in rows)
        a = {'bufferView': s.view(data, target), 'componentType': ctype, 'count': len(rows), 'type': typ}
        if normalized: a['normalized'] = True
        if minmax and rows:
            k = len(rows[0]); a['min'] = [min(r[i] for r in rows) for i in range(k)]; a['max'] = [max(r[i] for r in rows) for i in range(k)]
        s.j['accessors'].append(a); return len(s.j['accessors']) - 1

    def image(s, png, name):
        s.j.setdefault('images', []).append({'bufferView': s.view(png), 'mimeType': 'image/png', 'name': name})
        s.j.setdefault('samplers', [{'magFilter': 9729, 'minFilter': 9987}])
        s.j.setdefault('textures', []).append({'source': len(s.j['images']) - 1, 'sampler': 0})
        return len(s.j['textures']) - 1

    def write(s):
        for k in [k for k, v in s.j.items() if v == []]: del s.j[k]
        while len(s.bin) % 4: s.bin.append(0)
        s.j['buffers'] = [{'byteLength': len(s.bin)}]
        js = json.dumps(s.j, separators=(',', ':')).encode()
        while len(js) % 4: js += b' '
        body = struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(s.bin), b'BIN\x00') + bytes(s.bin)
        return struct.pack('<4sII', b'glTF', 2, 12 + len(body)) + body


def mesh_to_glb(b, rom=None, flip=True, name='mesh'):
    nodes, bones, poses = parse_mesh(b)
    g = GLB('AnyAPI anymesh2glb.py')
    fx = (lambda v: (-v[0], v[1], v[2])) if flip else (lambda v: tuple(v))
    skinned = bool(bones)
    # skeleton
    if skinned:
        L = [flipx(bn['m']) if flip else bn['m'] for bn in bones]
        W = []
        for i, bn in enumerate(bones):
            W.append(L[i] if bn['parent'] < 0 or bn['parent'] >= i else mul(W[bn['parent']], L[i]))
        first = len(g.j['nodes'])
        for i, bn in enumerate(bones):
            t, q, sc = decompose(L[i])
            nd = {'name': bn['name'], 'translation': t, 'rotation': q}
            if any(abs(x - 1) > 1e-4 for x in sc): nd['scale'] = sc
            kids = [first + k for k, c in enumerate(bones) if c['parent'] == i and k > i]
            if kids: nd['children'] = kids
            g.j['nodes'].append(nd)
        roots = [first + i for i, bn in enumerate(bones) if bn['parent'] < 0 or bn['parent'] >= i]
        ibm = g.acc('16f', 5126, 'MAT4', [to_mat4_colmajor(inverse(w)) for w in W])
        g.j['skins'] = [{'joints': [first + i for i in range(len(bones))], 'inverseBindMatrices': ibm, 'skeleton': roots[0]}]
        g.j['scenes'][0]['nodes'] += roots
    texcache = {}
    for ni, nd in enumerate(nodes):
        v = decode_vertices(nd)
        if not v['n'] or 'pos' not in v: continue
        idx = list(struct.unpack('<%dI' % (len(nd['ib']) // 4), nd['ib']))
        pos = [fx(p) for p in v['pos']]
        nor = [fx(p) for p in v['nor']] if 'nor' in v else None
        # winding: make it agree with the stored normals
        if nor:
            agree = 0
            for t in range(0, min(len(idx), 3 * 2000), 3):
                a, b2, c = pos[idx[t]], pos[idx[t + 1]], pos[idx[t + 2]]
                e1 = [b2[k] - a[k] for k in range(3)]; e2 = [c[k] - a[k] for k in range(3)]
                fn = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
                vn = nor[idx[t]]; agree += 1 if sum(fn[k] * vn[k] for k in range(3)) > 0 else -1
            if agree < 0:
                for t in range(0, len(idx) - 2, 3): idx[t + 1], idx[t + 2] = idx[t + 2], idx[t + 1]
            nor = [(x / l, y / l, z / l) if (l := math.sqrt(x * x + y * y + z * z)) > 1e-9 else (0.0, 1.0, 0.0) for x, y, z in nor]
        attrs = {'POSITION': g.acc('3f', 5126, 'VEC3', pos, 34962, True)}
        if nor: attrs['NORMAL'] = g.acc('3f', 5126, 'VEC3', nor, 34962)
        if 'uv' in v: attrs['TEXCOORD_0'] = g.acc('2f', 5126, 'VEC2', [(u[0], u[1]) for u in v['uv']], 34962)
        if 'col' in v: attrs['COLOR_0'] = g.acc('4B', 5121, 'VEC4', v['col'], 34962, normalized=True)
        if skinned and 'w' in v:
            jn, wt = [], []
            nb = len(bones)
            for w in v['w']:
                a, b2, sa, sb = int(round(w[0])), int(round(w[1])), max(w[2], 0.0), max(w[3], 0.0)
                a = a if 0 <= a < nb else 0; b2 = b2 if 0 <= b2 < nb else 0
                if b2 == a: sa, sb = sa + sb, 0.0
                s = sa + sb
                if s <= 1e-9: sa, sb = 1.0, 0.0
                else: sa, sb = sa / s, sb / s
                if sb == 0.0: b2 = 0
                jn.append((a, b2, 0, 0)); wt.append((sa, sb, 0.0, 0.0))
            attrs['JOINTS_0'] = g.acc('4H', 5123, 'VEC4', jn, 34962)
            attrs['WEIGHTS_0'] = g.acc('4f', 5126, 'VEC4', wt, 34962)
        mat = {'name': nd['name'] or 'material', 'pbrMetallicRoughness': {'baseColorFactor': [1, 1, 1, 1], 'metallicFactor': 0, 'roughnessFactor': 0.9}, 'doubleSided': False}
        tp = nd['tex'][0]
        if tp and rom:
            if tp not in texcache:
                f = os.path.join(rom, tp.replace('/', os.sep))
                try: texcache[tp] = g.image(txtr_to_png(open(f, 'rb').read()), os.path.basename(tp))
                except Exception: texcache[tp] = None
            if texcache[tp] is not None:
                mat['pbrMetallicRoughness']['baseColorTexture'] = {'index': texcache[tp]}
        if any(nd['tex']): mat['extras'] = {'game_textures': nd['tex']}
        g.j['materials'].append(mat)
        ia = g.acc('%dI' % 1, 5125, 'SCALAR', [(i,) for i in idx], 34963)
        g.j['meshes'].append({'name': nd['name'] or name, 'primitives': [{'attributes': attrs, 'indices': ia, 'material': len(g.j['materials']) - 1}]})
        node = {'name': nd['name'] or name, 'mesh': len(g.j['meshes']) - 1}
        if skinned and 'w' in v: node['skin'] = 0
        g.j['nodes'].append(node); g.j['scenes'][0]['nodes'].append(len(g.j['nodes']) - 1)
    # poses: each a one-frame animation (bone local = rest_local * delta)
    if skinned and poses:
        tacc = g.acc('f', 5126, 'SCALAR', [(0.0,)])
        g.j['accessors'][tacc].update({'min': [0.0], 'max': [0.0]})
        anims = []
        for p in poses:
            if len(p['m']) != len(bones): continue
            T, Q = [], []
            for i, bn in enumerate(bones):
                m = mul(bn['m'], p['m'][i])
                if flip: m = flipx(m)
                t, q, _ = decompose(m); T.append(tuple(t)); Q.append(tuple(q))
            samplers, channels = [], []
            for i in range(len(bones)):
                samplers.append({'input': tacc, 'output': g.acc('3f', 5126, 'VEC3', [T[i]]), 'interpolation': 'STEP'})
                channels.append({'sampler': len(samplers) - 1, 'target': {'node': first + i, 'path': 'translation'}})
                samplers.append({'input': tacc, 'output': g.acc('4f', 5126, 'VEC4', [Q[i]]), 'interpolation': 'STEP'})
                channels.append({'sampler': len(samplers) - 1, 'target': {'node': first + i, 'path': 'rotation'}})
            anims.append({'name': p['name'], 'samplers': samplers, 'channels': channels})
        g.j['animations'] = anims
    return g.write(), dict(nodes=len(nodes), bones=len(bones), poses=len(poses), tex=sorted({t for n in nodes for t in n['tex'] if t}))


# ----------------------------------------------------------------------------- batch
def convert_tree(rom, src_rel, out, log):
    src = os.path.join(rom, src_rel)
    n = 0
    for dp, _, fs in os.walk(src):
        for f in sorted(fs):
            ext = os.path.splitext(f)[1].lower()
            if ext not in ('.anim', '.mesh', '.txtr'): continue
            p = os.path.join(dp, f); rel = os.path.relpath(p, rom)
            dst = os.path.join(out, os.path.splitext(rel)[0] + ('.png' if ext == '.txtr' else '.glb'))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            try:
                b = open(p, 'rb').read()
                if ext == '.txtr': open(dst, 'wb').write(txtr_to_png(b)); info = {}
                else:
                    data, info = mesh_to_glb(b, rom, name=os.path.splitext(f)[0]); open(dst, 'wb').write(data)
                log.append((rel, 'ok', json.dumps(info)))
                for t in info.get('tex', []):
                    tp = os.path.join(rom, t.replace('/', os.sep)); td = os.path.join(out, os.path.splitext(t)[0] + '.png')
                    if os.path.exists(tp) and not os.path.exists(td):
                        os.makedirs(os.path.dirname(td), exist_ok=True)
                        try: open(td, 'wb').write(txtr_to_png(open(tp, 'rb').read()))
                        except Exception as e: log.append((t, 'fail', str(e)))
            except Exception as e:
                log.append((rel, 'fail', repr(e)))
            n += 1
            if n % 50 == 0: print('  %s: %d files' % (src_rel, n), flush=True)
    return n


def wearables_csv(rom, out):
    p = os.path.join(rom, 'data', 'inventory_definitions.json')
    if not os.path.exists(p): return 0
    d = json.load(open(p, encoding='utf-8'))
    defs = d.get('definitions', d) if isinstance(d, dict) else d
    rows = []
    for x in defs:
        if 'is_wearable' not in (x.get('flags') or []): continue
        w = x.get('wearable') or {}
        for m in w.get('meshes') or []:
            rows.append([x.get('id', ''), x.get('name', ''), w.get('slot', ''), ' '.join(w.get('extra_slots') or []),
                         os.path.splitext(m.get('file_male', ''))[0] + '.glb', os.path.splitext(m.get('file_female', ''))[0] + '.glb' if m.get('file_female') else '',
                         ' '.join(m.get('require') or []), ' '.join(m.get('avoid') or []),
                         ' '.join(pt.get('id', '') for pt in (x.get('patterns') or {}).get('patterns') or [])])
    with open(os.path.join(out, 'wearables.csv'), 'w', newline='', encoding='utf-8') as f:
        c = csv.writer(f); c.writerow(['item_id', 'name', 'slot', 'extra_slots', 'male_glb', 'female_glb', 'needs_flags', 'hidden_with', 'patterns'])
        c.writerows(rows)
    return len(rows)


def main(a):
    if a and a[0] == '--one':
        b = open(a[1], 'rb').read()
        if a[1].lower().endswith('.txtr'): open(a[2], 'wb').write(txtr_to_png(b)); return
        data, info = mesh_to_glb(b, a[3] if len(a) > 3 else None); open(a[2], 'wb').write(data); print(info); return
    rom, out = a[0], a[1]
    if os.path.isdir(os.path.join(rom, 'rom')): rom = os.path.join(rom, 'rom')
    os.makedirs(out, exist_ok=True); log = []
    if '--character' in a:
        convert_tree(rom, os.path.join('character_anim_project'), out, log)
        convert_tree(rom, os.path.join('textures', 'pattern'), out, log)
        print('wearable rows:', wearables_csv(rom, out))
    if '--held' in a:
        convert_tree(rom, os.path.join('meshes', 'inventory'), out, log)
        convert_tree(rom, os.path.join('meshes', 'weapons'), out, log)
    with open(os.path.join(out, 'export-log.tsv'), 'w', encoding='utf-8') as f:
        for r in log: f.write('\t'.join(r) + '\n')
    print('done: %d ok, %d failed' % (sum(r[1] == 'ok' for r in log), sum(r[1] == 'fail' for r in log)))


if __name__ == '__main__':
    main(sys.argv[1:])
