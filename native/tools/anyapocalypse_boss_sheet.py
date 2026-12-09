#!/usr/bin/env python3
# AnyApocalypse bunker boss sheets: one PNG per bunker, a row per boss (mini A, mini B, final) with the picked look
# on the REAL stock body (the boss .anim tools/anyapocalypse_boss_preview.cpp builds the same way the mod does in
# game: stock body + our gear skinned in, scaled), posed in a menacing stock pose, from the front three-quarter, the
# side, and a close-up of the gear, labelled with where it spawns, its stats and abilities.
#   g++ -std=c++20 -O2 -I native native/tools/anyapocalypse_boss_preview.cpp -o /tmp/apoc_bosses
#   /tmp/apoc_bosses /tmp/<unpacked rom/animations> /tmp/bm && python3 native/tools/anyapocalypse_boss_sheet.py /tmp/bm <png dir>
# The .anim files hold the stock mesh (private game data): keep them under /tmp. The sheets are renders.
# Software renderer (numpy + PIL): per-pixel lighting (warm key with a shadow map, cool fill, red emergency rim from
# behind), stock vertex colours (zombies have no textures), floor shadow, a little bloom on the bright-paint parts.
import math, os, re, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
LOGIC = os.path.join(HERE, '..', 'anyapocalypse_logic.h')
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FONTB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
POSE = 'stalk_2'


def font(size, bold=False):
    try: return ImageFont.truetype(FONTB if bold else FONT, size)
    except Exception: return ImageFont.load_default()


# ------------------------------------------------------------------ .anim
def read_anim(path):
    b = open(path, 'rb').read()
    o = 4
    ver, nn = struct.unpack_from('<II', b, o); o += 8
    def s(o):
        n = struct.unpack_from('<I', b, o)[0]; return b[o + 4:o + 4 + n].decode('latin1'), o + 4 + n
    _, o = s(o); o += 64 + 4
    for _ in range(5): _, o = s(o)
    o += 48
    vb = struct.unpack_from('<I', b, o)[0]; o += 4
    V = np.frombuffer(b, dtype=np.dtype([('p', '<f4', 3), ('c', 'u1', 4), ('uv', '<f4', 2), ('n', '<f4', 3), ('w', '<f4', 4)]), count=vb // 52, offset=o); o += vb
    ib = struct.unpack_from('<I', b, o)[0]; o += 4
    I = np.frombuffer(b, dtype='<u4', count=ib // 4, offset=o).reshape(-1, 3).astype(np.int64); o += ib
    nb = struct.unpack_from('<I', b, o)[0]; o += 4
    bones = []
    for _ in range(nb):
        name, o = s(o); m = struct.unpack_from('<12d', b, o); o += 96
        par, nc = struct.unpack_from('<iI', b, o); o += 8 + 4 * nc + 281
        bones.append((name, m, par))
    npo = struct.unpack_from('<I', b, o)[0]; o += 4
    poses = {}
    for _ in range(npo):
        name, o = s(o); n = struct.unpack_from('<I', b, o)[0]; o += 4
        ts = [struct.unpack_from('<12d', b, o + 96 * k) for k in range(n)]; o += 96 * n
        poses.setdefault(name, ts)
    return V, I, bones, poses


def m34(m):
    M = np.eye(4)
    for c in range(3): M[0:3, c] = m[c * 3:c * 3 + 3]
    M[0:3, 3] = m[9:12]
    return M


def skin(V, bones, poses, pose):
    rest, posed = [], []
    for i, (name, m, par) in enumerate(bones):
        L = m34(m); P = L @ m34(poses[pose][i])
        rest.append(rest[par] @ L if par >= 0 else L); posed.append(posed[par] @ P if par >= 0 else P)
    S = np.array([posed[i] @ np.linalg.inv(rest[i]) for i in range(len(bones))])
    a = V['w'][:, 0].astype(int); bb = V['w'][:, 1].astype(int); wa = V['w'][:, 2:3].astype(float); wb = V['w'][:, 3:4].astype(float)
    P = np.c_[V['p'].astype(float), np.ones(len(V))]
    pos = np.einsum('nij,nj->ni', S[a], P)[:, :3] * wa + np.einsum('nij,nj->ni', S[bb], P)[:, :3] * wb
    N = V['n'].astype(float)
    nrm = np.einsum('nij,nj->ni', S[a][:, :3, :3], N) * wa + np.einsum('nij,nj->ni', S[bb][:, :3, :3], N) * wb
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9
    world = {bones[i][0]: posed[i][:3, 3] for i in range(len(bones))}
    return pos, nrm, world


# ------------------------------------------------------------------ rasterizer
def raster(sx, sy, sz, tris, W, H, attrs=()):
    """z-buffer (bigger z = nearer); attrs: per-vertex arrays (n, k) interpolated per pixel."""
    zb = np.full((H, W), -1e9)
    outs = [np.zeros((H, W, a.shape[1])) for a in attrs]
    A, B, C = tris[:, 0], tris[:, 1], tris[:, 2]
    x0s = np.clip(np.floor(np.minimum(np.minimum(sx[A], sx[B]), sx[C])).astype(int), 0, W - 1)
    x1s = np.clip(np.ceil(np.maximum(np.maximum(sx[A], sx[B]), sx[C])).astype(int), 0, W - 1)
    y0s = np.clip(np.floor(np.minimum(np.minimum(sy[A], sy[B]), sy[C])).astype(int), 0, H - 1)
    y1s = np.clip(np.ceil(np.maximum(np.maximum(sy[A], sy[B]), sy[C])).astype(int), 0, H - 1)
    for t in range(len(tris)):
        x0, x1, y0, y1 = x0s[t], x1s[t], y0s[t], y1s[t]
        if x1 < x0 or y1 < y0: continue
        a, b, c = A[t], B[t], C[t]
        ax, ay, bx, by, cx, cy = sx[a], sy[a], sx[b], sy[b], sx[c], sy[c]
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-12: continue
        X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        w0 = ((by - cy) * (X - cx) + (cx - bx) * (Y - cy)) / den
        w1 = ((cy - ay) * (X - cx) + (ax - cx) * (Y - cy)) / den
        w2 = 1 - w0 - w1
        m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not m.any(): continue
        z = w0 * sz[a] + w1 * sz[b] + w2 * sz[c]
        sub = zb[y0:y1 + 1, x0:x1 + 1]
        m &= z > sub
        if not m.any(): continue
        sub[m] = z[m]
        for at, ob in zip(attrs, outs):
            v = w0[..., None] * at[a] + w1[..., None] * at[b] + w2[..., None] * at[c]
            ob[y0:y1 + 1, x0:x1 + 1][m] = v[m]
    return zb, outs


def rot(yaw, pitch):
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    return rx @ ry


KEY = np.array([-0.5, 0.75, 0.6]); KEY /= np.linalg.norm(KEY)
FILL = np.array([0.75, 0.25, 0.35]); FILL /= np.linalg.norm(FILL)
RIM = np.array([0.25, 0.3, -0.9]); RIM /= np.linalg.norm(RIM)


class Scene:
    def __init__(self, pos, nrm, col, glow, tris):
        self.pos, self.nrm, self.col, self.glow, self.tris = pos, nrm, col, glow, tris
        # shadow map from the key light (orthographic)
        f = -KEY; up = np.array([0, 1.0, 0]); r = np.cross(up, f); r /= np.linalg.norm(r); u = np.cross(f, r)
        self.LR = np.array([r, u, -f])
        lp = pos @ self.LR.T
        floor = np.array([[x, 0, z] for x in (-2, 2) for z in (-2, 2)]) @ self.LR.T
        allp = np.r_[lp, floor]
        self.lo = allp[:, :2].min(0) - 0.05; self.hi = allp[:, :2].max(0) + 0.05
        self.SM = 1400
        self.lsc = (self.SM - 1) / (self.hi - self.lo).max()
        sx = (lp[:, 0] - self.lo[0]) * self.lsc; sy = (lp[:, 1] - self.lo[1]) * self.lsc
        self.smz, _ = raster(sx, sy, lp[:, 2], tris, self.SM, self.SM)

    def lit(self, P):
        lp = P @ self.LR.T
        sx = np.clip(((lp[..., 0] - self.lo[0]) * self.lsc).astype(int), 0, self.SM - 1)
        sy = np.clip(((lp[..., 1] - self.lo[1]) * self.lsc).astype(int), 0, self.SM - 1)
        # 3x3 percentage-closer filter
        acc = np.zeros(P.shape[:-1])
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                z = self.smz[np.clip(sy + dy, 0, self.SM - 1), np.clip(sx + dx, 0, self.SM - 1)]
                acc += (lp[..., 2] >= z - 0.012)
        return acc / 9

    def render(self, yaw, w, h, ppm, centre, ss=2, pitch=-8):
        W, H = w * ss, h * ss
        R = rot(yaw, math.radians(pitch))
        P = self.pos @ R.T
        c = np.asarray(centre) @ R.T
        sx = W / 2 + (P[:, 0] - c[0]) * ppm * ss
        sy = H / 2 - (P[:, 1] - c[1]) * ppm * ss
        zb, (N, Cc, Pw, G) = raster(sx, sy, P[:, 2], self.tris, W, H, (self.nrm, self.col, self.pos, self.glow[:, None].astype(float)))
        hit = zb > -1e8
        # background: dark bunker wall and floor; the floor takes the shadow
        Y, X = np.mgrid[0:H, 0:W]
        Xc = (X + 0.5 - W / 2) / (ppm * ss) + c[0]; Yc = -(Y + 0.5 - H / 2) / (ppm * ss) + c[1]
        Rt = R.T
        # camera-space (Xc, Yc, Z) -> world; solve world y = 0 for Z
        Zf = -(Rt[1, 0] * Xc + Rt[1, 1] * Yc) / (Rt[1, 2] if abs(Rt[1, 2]) > 1e-6 else 1e-6)
        Fw = np.stack([Xc, Yc, Zf], -1) @ R
        floor = (Zf > -60) & (Zf < 60) & (np.abs(Fw[..., 0]) < 40) & (np.abs(Fw[..., 2]) < 40)
        img = np.zeros((H, W, 3))
        yy = (Y / H)[..., None]
        img[:] = np.array([0.085, 0.09, 0.1]) * (0.7 + 0.6 * (1 - yy)) + np.array([0.09, 0.0, 0.0]) * np.clip(1 - yy * 1.7, 0, 1)[..., 0:1]
        fl = np.zeros((H, W, 3)) + np.array([0.11, 0.11, 0.115])
        fsh = self.lit(Fw)
        fd = np.sqrt(Fw[..., 0] ** 2 + Fw[..., 2] ** 2)
        fl *= (0.45 + 0.55 * fsh)[..., None] * np.clip(1.25 - fd * 0.3, 0.35, 1.25)[..., None]
        img[floor] = fl[floor]
        # the lit surfaces
        n = N / (np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9)
        sh = self.lit(Pw)
        dk = np.clip(n @ KEY, 0, 1) * sh
        df = np.clip(n @ FILL, 0, 1)
        vdir = np.array([0, 0, 1.0]) @ R
        dr = np.clip(n @ RIM, 0, 1) * np.clip(1 - np.abs(n @ vdir), 0, 1) ** 1.2
        half = KEY + vdir; half /= np.linalg.norm(half)
        sp = np.clip(n @ half, 0, 1) ** 28 * sh
        amb = 0.34 + 0.12 * np.clip(n[..., 1], -1, 1)
        occ = np.clip(0.6 + 0.4 * Pw[..., 1] / 1.4, 0.55, 1.0)
        col = Cc
        shade = (amb[..., None] + 1.5 * dk[..., None] * np.array([1.0, 0.93, 0.84]) + 0.3 * df[..., None] * np.array([0.55, 0.68, 0.95])) * occ[..., None]
        lit = col * shade + 0.32 * dr[..., None] * np.array([1.0, 0.2, 0.12]) + 0.2 * sp[..., None]
        g = G[..., 0]
        lit = lit * (1 - 0.6 * g[..., None]) + col * 1.1 * (0.6 * g[..., None])
        img[hit] = lit[hit]
        glow = np.where(hit[..., None] & (g[..., None] > 0.5), col, 0)
        return img, glow, hit, ss


def finish(img, glow, ss, w, h):
    out = np.clip(img, 0, 1)
    gl = Image.fromarray((np.clip(glow, 0, 1) * 255).astype('uint8'))
    b1 = np.asarray(gl.filter(ImageFilter.GaussianBlur(9 * ss))).astype(float) / 255 * 0.55
    b2 = np.asarray(gl.filter(ImageFilter.GaussianBlur(2.5 * ss))).astype(float) / 255 * 0.35
    out = np.clip(out + b1 + b2, 0, 1)
    H, W = out.shape[:2]
    Y, X = np.mgrid[0:H, 0:W]
    vign = 1 - 0.3 * (((X - W / 2) / (W / 2)) ** 2 + ((Y - H / 2) / (H / 2)) ** 2)
    out = out * np.clip(vign, 0.6, 1)[..., None]
    out = np.clip(out * 1.2, 0, 1) ** (1 / 1.1)
    return Image.fromarray((out * 255).astype('uint8')).resize((w, h), Image.LANCZOS)


# ------------------------------------------------------------------ labels
def bosses_from_logic():
    src = open(LOGIC).read()
    body = src[src.index('inline constexpr BossDef kBosses[] = {'):]
    body = body[:body.index('};')]
    out = []
    rx = re.compile(r'\{"(apoc_boss_\w+)", "([^"]+)", (\d), BossRole::(\w+), "(\w+)", ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+), '
                    r'\{(\d+), (\d+), (\d+)\}, ([\d.]+),\s*([\w| ]+), ([\d.]+), ([\d.]+), (\d+), (nullptr|"\w+"), ([\d.]+),\s*\{(.*?)\}\},', re.S)
    for m in rx.finditer(body):
        g = m.groups()
        drops = re.findall(r'\{"(\w+)", (\d+), (\d+)\}', g[22])
        out.append(dict(id=g[0], name=g[1], bunker=int(g[2]), role=g[3], base=g[4], health=float(g[5]), walk=float(g[6]), run=float(g[7]),
                        damage=float(g[8]), knockback=float(g[9]), jump=float(g[10]), scale=float(g[11]), eye=(int(g[12]), int(g[13]), int(g[14])),
                        abilities=[a.strip()[2:] for a in g[16].split('|')], plating=float(g[17]), summon_at=float(g[18]), summon_count=int(g[19]),
                        summon_kind=g[20].strip('"'), enrage_at=float(g[21]), drops=drops))
    themes = re.search(r'kBunkerThemes\[kBunkerCount\] = \{(.*?)\};', src).group(1)
    return out, re.findall(r'"([^"]+)"', themes)


ROLE = {'MiniA': 'Mini-boss: a random floor of the bunker', 'MiniB': 'Mini-boss: another floor, deeper down', 'Final': 'FINAL: the self-destruct button room'}
ABIL = {'Plating': 'Plating', 'Summon': 'Summons a pack', 'Enrage': 'Enrage', 'Charge': 'Charge / knock-down', 'AcidSpit': 'Acid spit (ranged)',
        'Scream': 'Scream (calls the horde)', 'Regen': 'Regenerates', 'Infect': 'Infecting hits'}
DROP = {'apoc_mutagen_gland': 'Mutagen Gland*', 'apoc_composite_plate': 'Composite Plate*', 'apoc_servo_actuator': 'Servo Actuator*',
        'apoc_reactor_core': 'Reactor Core*', 'apoc_military_alloy': 'Military Alloy', 'apoc_circuit_core': 'Circuit Core',
        'apoc_power_cell': 'Power Cell', 'apoc_blueprint': 'Blueprint'}
LOOK = {
    'apoc_boss_orderly': ('A', 'Burst straitjacket with torn hem and sleeves, three buckled leather straps (loose ends, brass grommets), padded restraint cuffs with D-rings and broken chain, pleated surgical mask, patient tag and wristband.'),
    'apoc_boss_incubator': ('B', 'Hazard-striped culture canister on a back plate (riveted window, glowing crack, valve wheel, gauge), ribbed hoses over the shoulders into bolted chest ports, webbing harness, gas mask with green lenses and a ribbed filter.'),
    'apoc_boss_mother': ('A', 'Hive of glowing pods (fleshy mounds, veined membranes, torn lips) along the spine and shoulders, veins between them, cracked containment collar with hinge, bolts, status light, hazard label and broken chain, tendrils trailing.'),
    'apoc_boss_sergeant': ('B', 'Riot helmet with neck guard, vents and a cracked, chipped visor on pivots; plate carrier with webbing, pouches, radio and a high collar; riveted three-lame shoulder guards; riot shield strapped to the left forearm.'),
    'apoc_boss_breacher': ('A', 'Welded dome and face plate with one glowing slit and weld beads; dented chest, back and belly plates, gorget, leather straps; stacked pauldrons with ridges; a door ram welded to the right forearm with brackets, handles and stencil band; knee plates.'),
    'apoc_boss_colonel': ('B', 'Improvised power armour: crested helmet with visor slab, red optics, ear cans and jaw guard; double gorget; chest plate with stars and ribbon bar; power pack with cables; pauldrons with welded rebar spikes; bracers, tassets.'),
    'apoc_boss_lineman': ('A', 'Ridged hard hat with a working lamp on a bracket, battery and cable, stickers; four loops of coiled cable over the shoulder with ties and a twist-lock plug; tool belt with pouches, pliers, hammer, wrench, tape; rubber gauntlets.'),
    'apoc_boss_stoker': ('B', 'Aluminised heat hood with quilted seams and a gold visor, mantle with a torn hem; twin breathing tanks with valves and regulators, hoses to the hood; a cast-iron furnace grate bolted into the chest, fire behind, soot, embers, heat cracks.'),
    'apoc_boss_warden': ('A', 'Bolted lead plates (chest, back, belly, shoulders, forearms, thighs) with a trefoil; a reactor core in the chest under a caged glass dome with a hazard ring; a finned heat pack on the back, armoured conduits over the shoulders; dosimeter badge.'),
}
FOCUS = {'apoc_boss_orderly': ('spine_b', 0.0), 'apoc_boss_incubator': ('spine_b', 0.08), 'apoc_boss_mother': ('spine_b', 0.05), 'apoc_boss_sergeant': ('head', -0.1),
         'apoc_boss_breacher': ('head', -0.12), 'apoc_boss_colonel': ('neck', -0.05), 'apoc_boss_lineman': ('head', -0.15), 'apoc_boss_stoker': ('neck', -0.08),
         'apoc_boss_warden': ('spine_b', 0.03)}
CLOSE_YAW = {'apoc_boss_incubator': -140, 'apoc_boss_mother': -150, 'apoc_boss_warden': -25}


def ability_text(b):
    out = []
    for a in b['abilities']:
        t = ABIL.get(a, a)
        if a == 'Plating': t += ' %g (gun hits 20%% through)' % b['plating']
        if a == 'Summon': t += ' x%d %s at %d%%' % (b['summon_count'], b['summon_kind'].replace('apoc_', ''), round(b['summon_at'] * 100))
        if a == 'Scream': t += ' x%d %s' % (b['summon_count'], b['summon_kind'].replace('apoc_', ''))
        if a == 'Enrage': t += ' under %d%%' % round(b['enrage_at'] * 100)
        out.append(t)
    return out


def wrap(text, fnt, width, d):
    words, lines, cur = text.split(), [], ''
    for w in words:
        t = (cur + ' ' + w).strip()
        if d.textlength(t, font=fnt) > width and cur: lines.append(cur); cur = w
        else: cur = t
    if cur: lines.append(cur)
    return lines


def main():
    src, dst = sys.argv[1], sys.argv[2]
    only = sys.argv[3] if len(sys.argv) > 3 else None
    os.makedirs(dst, exist_ok=True)
    bosses, themes = bosses_from_logic()
    counts = {}
    if os.path.exists(os.path.join(src, 'bosses.txt')):
        for line in open(os.path.join(src, 'bosses.txt')):
            p = line.split(); counts[p[0]] = (p[2], int(p[3]))
    PW, PH, LW = 360, 520, 400
    names = ['quarantine', 'garrison', 'reactor']
    for bunker in range(3):
        if only is not None and int(only) != bunker: continue
        rows = sorted([b for b in bosses if b['bunker'] == bunker], key=lambda b: ['MiniA', 'MiniB', 'Final'].index(b['role']))
        TH, RH = 70, PH + 40
        sheet = Image.new('RGB', (LW + PW * 3, TH + len(rows) * RH + 70), (16, 17, 19))
        d = ImageDraw.Draw(sheet)
        d.text((20, 16), 'Bunker %d: %s  -  bosses (Nate\'s picks), on the real stock zombie bodies' % (bunker + 1, themes[bunker]), fill=(235, 230, 220), font=font(26, True))
        d.text((20, 48), 'Pose: stock "%s". Bodies are the stock looks named under each boss, scaled to the boss size; everything else is our gear, skinned to the stock bones.' % POSE, fill=(150, 150, 150), font=font(13))
        for r, b in enumerate(rows):
            y0 = TH + r * RH
            V, I, bones, poses = read_anim(os.path.join(src, b['id'] + '.anim'))
            glow = np.fromfile(os.path.join(src, b['id'] + '.glow'), dtype=np.uint8)[:len(V)]
            pos, nrm, world = skin(V, bones, poses, POSE)
            col = V['c'][:, :3].astype(float) / 255.0
            sc = Scene(pos, nrm, col, glow, I)
            top = pos[:, 1].max()
            ppm = PH * 0.86 / (top + 0.15)
            cen = np.array([0, top * 0.5 + 0.02, 0])
            views = [('front 3/4', -35, ppm, cen), ('side', -90, ppm, cen)]
            fb, dy = FOCUS[b['id']]
            fc = world[fb] + np.array([0, dy, 0])
            views.append(('close-up', CLOSE_YAW.get(b['id'], -28), ppm * 2.6, fc))
            for vi, (vname, yaw, p, c) in enumerate(views):
                img, gl, hit, ss = sc.render(math.radians(yaw), PW, PH, p, c, pitch=-8 if vi < 2 else -12)
                im = finish(img, gl, ss, PW, PH)
                x = LW + vi * PW
                sheet.paste(im, (x, y0 + 30))
                d.text((x + 8, y0 + 30 + PH - 22), vname, fill=(170, 170, 170), font=font(13))
            # label column
            tx, ty = 18, y0 + 30
            d.text((tx, ty), b['name'], fill=(245, 240, 230), font=font(28, True)); ty += 38
            d.text((tx, ty), ROLE[b['role']], fill=(240, 120, 90) if b['role'] == 'Final' else (210, 196, 170), font=font(15, True)); ty += 26
            body = counts.get(b['id'], ('?', 0))
            stats = ['HP %g  (%.3gx walker)   Hit %.2f  (%.1fx)' % (b['health'], b['health'] / 6.0, b['damage'], b['damage'] / 0.1),
                     'Walk %.1f / run %.1f m/s   Knock-back %g' % (b['walk'], b['run'], b['knockback']),
                     'Body: stock %s (%s kind) at %.2fx' % (os.path.basename(body[0]), b['base'], b['scale']),
                     'Gear: %s triangles (look %s)' % (format(body[1], ','), LOOK[b['id']][0])]
            for s in stats: d.text((tx, ty), s, fill=(215, 215, 215), font=font(14)); ty += 20
            ty += 6
            d.text((tx, ty), 'Abilities', fill=(240, 200, 120), font=font(15, True)); d.text((tx + 78, ty + 1), '(designed, not wired in game yet)', fill=(150, 150, 150), font=font(12)); ty += 21
            for s in ability_text(b): d.text((tx + 8, ty), '- ' + s, fill=(215, 215, 215), font=font(14)); ty += 19
            ty += 6
            d.text((tx, ty), 'Drops', fill=(240, 200, 120), font=font(15, True)); ty += 21
            dl = ['%s %s' % (lo if lo == hi else '%s-%s' % (lo, hi), DROP.get(i, i)) for i, lo, hi in b['drops']]
            for k in range(0, len(dl), 2): d.text((tx + 8, ty), ',  '.join(dl[k:k + 2]), fill=(215, 215, 215), font=font(14)); ty += 19
            ty += 6
            d.text((tx, ty), 'Gear', fill=(240, 200, 120), font=font(15, True)); ty += 21
            for line in wrap(LOOK[b['id']][1], font(13), LW - 40, d): d.text((tx + 8, ty), line, fill=(190, 190, 190), font=font(13)); ty += 17
            r_, g_, b_ = b['eye']
            ty += 6
            d.ellipse((tx, ty + 2, tx + 14, ty + 16), fill=(r_, g_, b_)); d.text((tx + 22, ty), 'eye shine (night)', fill=(170, 170, 170), font=font(13))
            print(b['id'], 'rendered', flush=True)
        d.text((18, sheet.height - 52), 'In game: the boss definition\'s anim is a copy of the player\'s own stock look with this gear skinned in, written at start-up (never shipped). '
               'Bright parts are bright paint (lit), shown with a little glow here.', fill=(150, 150, 150), font=font(13))
        d.text((18, sheet.height - 32), '* = boss-only material. Stats: kBosses (anyapocalypse_logic.h); each bunker already completed adds 20% health and damage.', fill=(150, 150, 150), font=font(13))
        out = os.path.join(dst, 'bosses_%s.png' % names[bunker])
        sheet.save(out)
        print(out, sheet.size, flush=True)


if __name__ == '__main__':
    main()
