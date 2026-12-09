#!/usr/bin/env python3
# AnyApocalypse bunker boss preview sheets: one PNG per bunker, a row per boss (mini A, mini B, final), two looks
# (A, B) from the front three-quarter and the side, at one shared scale so the sizes compare, labelled with the
# stats. Reads the meshes tools/anyapocalypse_boss_preview.cpp writes, and the stats from anyapocalypse_logic.h.
#   g++ -std=c++20 -I native native/tools/anyapocalypse_boss_preview.cpp -o /tmp/apoc_bosses && /tmp/apoc_bosses /tmp/bm
#   python3 native/tools/anyapocalypse_boss_sheet.py /tmp/bm <png dir>
# Smooth-shaded software render (numpy + PIL): a warm key light, a cool fill, a red emergency rim from behind (the
# bunker lights), glow meshes emissive with a bloom. The body is a stand-in for the stock zombie mesh.
import math, os, re, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
LOGIC = os.path.join(HERE, '..', 'anyapocalypse_logic.h')
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FONTB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'


def font(size, bold=False):
    try: return ImageFont.truetype(FONTB if bold else FONT, size)
    except Exception: return ImageFont.load_default()


def load(path):
    b = open(path, 'rb').read()
    nl = struct.unpack_from('<I', b, 12)[0]
    vb = 16 + nl + 32 + 56 + 48
    n = struct.unpack_from('<I', b, vb)[0] // 36
    if n == 0: return np.zeros((0, 3)), np.zeros((0, 3)), np.zeros((0, 3)), np.zeros((0, 3), int)
    raw = np.frombuffer(b, dtype=np.uint8, count=n * 36, offset=vb + 4).reshape(n, 36)
    pos = raw[:, 0:12].copy().view('<f4').reshape(n, 3).astype(float)
    col = raw[:, 12:15].astype(float) / 255.0
    nrm = raw[:, 24:36].copy().view('<f4').reshape(n, 3).astype(float)
    ib = vb + 4 + n * 36
    ni = struct.unpack_from('<I', b, ib)[0] // 4
    idx = np.frombuffer(b, dtype='<u4', count=ni, offset=ib + 4).reshape(-1, 3).astype(int)
    return pos, col, nrm, idx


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


def rot(yaw, pitch):
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    return rx @ ry


def render(meshes, yaw, w, h, ppm, ss=2, ground=0.0, eye_y=1.1):
    """meshes: list of (pos, col, nrm, idx, mode) with mode 'lit', 'glow' or 'ghost'. Returns an RGB float image."""
    W, H = w * ss, h * ss
    R = rot(yaw, math.radians(-8))
    zb = np.full((H, W), -1e9)
    cb = np.zeros((H, W, 3))
    gb = np.zeros((H, W, 3))       # glow only, for the bloom
    # background: dark bunker concrete, a floor, a red emergency wash from the top
    yy = np.linspace(0, 1, H)[:, None, None]
    bg = np.ones((H, W, 3)) * np.array([0.13, 0.135, 0.14])
    bg = bg * (0.75 + 0.5 * (1 - yy)) + np.array([0.10, 0.0, 0.0]) * np.clip(1 - yy * 1.6, 0, 1)
    horizon = int(H * 0.9)
    bg[horizon:] = np.array([0.09, 0.09, 0.095]) * (1.0 + 0.4 * (np.linspace(0, 1, H - horizon)[:, None, None]))
    cb[:] = bg
    key = np.array([-0.55, 0.65, 0.55]); key /= np.linalg.norm(key)
    fill = np.array([0.7, 0.2, 0.4]); fill /= np.linalg.norm(fill)
    rim = np.array([0.2, 0.35, -0.9]); rim /= np.linalg.norm(rim)
    view = np.array([0, 0, 1.0])
    cx, cy = W / 2, H * 0.93   # ground point of the model on screen
    for pos, col, nrm, idx, mode, off in meshes:
        if len(idx) == 0: continue
        P = (pos + np.array(off)) @ R.T
        N = nrm @ R.T
        Lk, Lf, Lr = R @ key, R @ fill, R @ rim
        sx = cx + P[:, 0] * ppm * ss
        sy = cy - (P[:, 1] - ground) * ppm * ss
        sz = P[:, 2]
        if mode == 'lit':
            n = N / (np.linalg.norm(N, axis=1, keepdims=True) + 1e-9)
            d_key = np.clip(n @ Lk, 0, 1)
            d_fill = np.clip(n @ Lf, 0, 1)
            d_rim = np.clip(n @ Lr, 0, 1) ** 1.5
            half = (Lk + view); half /= np.linalg.norm(half)
            spec = np.clip(n @ half, 0, 1) ** 30
            occl = np.clip(0.55 + 0.45 * ((pos[:, 1] - ground) / 1.2), 0.45, 1.0)[:, None]   # darker toward the floor
            shade = (0.3 + 1.15 * d_key[:, None] * np.array([1.0, 0.94, 0.86]) + 0.28 * d_fill[:, None] * np.array([0.6, 0.7, 0.9])) * occl
            vc = col * shade + 0.32 * d_rim[:, None] * np.array([0.9, 0.12, 0.08]) + 0.18 * spec[:, None]
        elif mode == 'ghost':
            vc = np.tile(np.array([0.23, 0.235, 0.25]), (len(pos), 1))
        else:
            vc = np.clip(col * 1.15 + 0.15, 0, 1)
        tri = idx
        A, B, C = tri[:, 0], tri[:, 1], tri[:, 2]
        for t in range(len(tri)):
            a, b, c = A[t], B[t], C[t]
            ax, ay, bx, by, cx2, cy2 = sx[a], sy[a], sx[b], sy[b], sx[c], sy[c]
            x0 = max(0, int(min(ax, bx, cx2))); x1 = min(W - 1, int(max(ax, bx, cx2)) + 1)
            y0 = max(0, int(min(ay, by, cy2))); y1 = min(H - 1, int(max(ay, by, cy2)) + 1)
            if x1 < x0 or y1 < y0: continue
            den = (by - cy2) * (ax - cx2) + (cx2 - bx) * (ay - cy2)
            if abs(den) < 1e-9: continue
            X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            w0 = ((by - cy2) * (X - cx2) + (cx2 - bx) * (Y - cy2)) / den
            w1 = ((cy2 - ay) * (X - cx2) + (ax - cx2) * (Y - cy2)) / den
            w2 = 1 - w0 - w1
            m = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            if not m.any(): continue
            z = w0 * sz[a] + w1 * sz[b] + w2 * sz[c]
            sub = zb[y0:y1 + 1, x0:x1 + 1]
            m &= z > sub
            if not m.any(): continue
            sub[m] = z[m]
            colr = w0[..., None] * vc[a] + w1[..., None] * vc[b] + w2[..., None] * vc[c]
            cbs = cb[y0:y1 + 1, x0:x1 + 1]
            cbs[m] = colr[m]
            gbs = gb[y0:y1 + 1, x0:x1 + 1]
            gbs[m] = colr[m] if mode == 'glow' else 0
    return cb, gb, ss


def finish(cb, gb, ss, w, h, shadow_r):
    img = np.clip(cb, 0, 1)
    # contact shadow on the floor (drawn under, so only where the background shows)
    H, W = img.shape[:2]
    Y, X = np.mgrid[0:H, 0:W]
    e = ((X - W / 2) / (shadow_r * ss)) ** 2 + ((Y - H * 0.935) / (shadow_r * 0.22 * ss)) ** 2
    sh = np.clip(1 - e, 0, 1) ** 1.2 * 0.6
    bgmask = (np.abs(img - img[:, :1]).sum(axis=2) < 0.02)
    img = img * (1 - (sh * bgmask)[..., None])
    pil = Image.fromarray((img * 255).astype('uint8'))
    glow = Image.fromarray((np.clip(gb, 0, 1) * 255).astype('uint8'))
    bloom = np.asarray(glow.filter(ImageFilter.GaussianBlur(10 * ss))).astype(float) / 255 * 0.9
    bloom2 = np.asarray(glow.filter(ImageFilter.GaussianBlur(3 * ss))).astype(float) / 255 * 0.5
    out = np.clip(np.asarray(pil).astype(float) / 255 + bloom + bloom2, 0, 1)
    vign = 1 - 0.35 * (((X - W / 2) / (W / 2)) ** 2 + ((Y - H / 2) / (H / 2)) ** 2)
    out = out * np.clip(vign, 0.55, 1)[..., None]
    return Image.fromarray((out * 255).astype('uint8')).resize((w, h), Image.LANCZOS)


ROLE = {'MiniA': 'Mini-boss A: a random floor', 'MiniB': 'Mini-boss B: another floor, deeper', 'Final': 'FINAL: the self-destruct button room'}
ABIL = {'Plating': 'Plating', 'Summon': 'Summons pack', 'Enrage': 'Enrage', 'Charge': 'Charge/knock-down', 'AcidSpit': 'Acid spit (ranged)',
        'Scream': 'Scream (calls horde)', 'Regen': 'Regenerates', 'Infect': 'Infecting hits'}
DROP = {'apoc_mutagen_gland': 'Mutagen Gland*', 'apoc_composite_plate': 'Composite Plate*', 'apoc_servo_actuator': 'Servo Actuator*',
        'apoc_reactor_core': 'Reactor Core*', 'apoc_military_alloy': 'Military Alloy', 'apoc_circuit_core': 'Circuit Core',
        'apoc_power_cell': 'Power Cell', 'apoc_blueprint': 'Blueprint'}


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


def main():
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    bosses, themes = bosses_from_logic()
    only = sys.argv[3] if len(sys.argv) > 3 else None
    ref = load(os.path.join(src, 'stock_ref_body.mesh'))
    PW, PH = 330, 470   # panel size; one scale per sheet (pixels per metre), so the sizes compare
    LW = 380
    views = [('front 3/4', math.radians(-35)), ('side', math.radians(-90))]
    for bunker in range(3):
        if only is not None and int(only) != bunker: continue
        rows = [b for b in bosses if b['bunker'] == bunker]
        rows.sort(key=lambda b: ['MiniA', 'MiniB', 'Final'].index(b['role']))
        tallest = max(load(os.path.join(src, '%s_a_body.mesh' % b['id']))[0][:, 1].max() for b in rows)
        PPM = min(185.0, PH * 0.84 / (tallest + 0.12))
        TH = 64
        sheet = Image.new('RGB', (LW + PW * 4, TH + len(rows) * (PH + 34) + 84), (18, 19, 21))
        d = ImageDraw.Draw(sheet)
        d.text((20, 14), 'Bunker %d: %s  -  boss looks for approval (2 options each, A and B)' % (bunker + 1, themes[bunker]), fill=(235, 230, 220), font=font(26, True))
        for r, b in enumerate(rows):
            y0 = TH + r * (PH + 34)
            for opt in range(2):
                parts = [load(os.path.join(src, '%s_%s_%s.mesh' % (b['id'], 'ab'[opt], p))) for p in ('body', 'gear', 'glow')]
                for vi, (vname, yaw) in enumerate(views):
                    meshes = [(*parts[0], 'lit', (0, 0, 0)), (*parts[1], 'lit', (0, 0, 0)), (*parts[2], 'glow', (0, 0, 0))]
                    if vi == 1: meshes.append((*ref, 'ghost', (0, 0, -0.75)))   # the stock walker behind, for size
                    cb, gb, ss = render(meshes, yaw, PW, PH, PPM)
                    img = finish(cb, gb, ss, PW, PH, 46 * b['scale'])
                    x = LW + (opt * 2 + vi) * PW
                    sheet.paste(img, (x, y0 + 26))
                    dd = ImageDraw.Draw(sheet)
                    dd.text((x + 8, y0 + 26 + PH - 22), vname + ('  (grey: stock walker)' if vi == 1 else ''), fill=(170, 170, 170), font=font(13))
                d.text((LW + opt * 2 * PW + 8, y0 + 3), 'Option %s' % 'AB'[opt], fill=(240, 200, 120), font=font(18, True))
            # the label column
            tx, ty = 18, y0 + 30
            d.text((tx, ty), b['name'], fill=(245, 240, 230), font=font(26, True)); ty += 36
            d.text((tx, ty), ROLE[b['role']], fill=(240, 120, 90) if b['role'] == 'Final' else (200, 190, 170), font=font(15, True)); ty += 28
            stats = [
                'HP %g  (%.3gx walker, %.2gx tank)' % (b['health'], b['health'] / 6.0, b['health'] / 18.0),
                'Speed: walk %.1f / run %.1f m/s  (walker 0.8 / 1.8)' % (b['walk'], b['run']),
                'Hit %.2f  (%.1fx walker), knock-back %g' % (b['damage'], b['damage'] / 0.1, b['knockback']),
                'Body: stock %s zombie at %.2fx size' % (b['base'], b['scale']),
            ]
            for s in stats: d.text((tx, ty), s, fill=(215, 215, 215), font=font(14)); ty += 21
            ty += 6
            d.text((tx, ty), 'Abilities', fill=(240, 200, 120), font=font(15, True)); ty += 22
            for s in ability_text(b): d.text((tx + 8, ty), '- ' + s, fill=(215, 215, 215), font=font(14)); ty += 20
            ty += 6
            d.text((tx, ty), 'Drops', fill=(240, 200, 120), font=font(15, True)); ty += 22
            dl = ['%s %s' % (lo if lo == hi else '%s-%s' % (lo, hi), DROP.get(i, i)) for i, lo, hi in b['drops']]
            for k in range(0, len(dl), 2): d.text((tx + 8, ty), ',  '.join(dl[k:k + 2]), fill=(215, 215, 215), font=font(14)); ty += 20
            r_, g_, b_ = b['eye']
            d.ellipse((tx, ty + 10, tx + 14, ty + 24), fill=(r_, g_, b_)); d.text((tx + 22, ty + 8), 'eye glow', fill=(170, 170, 170), font=font(13))
        d.text((18, sheet.height - 70), 'Body = a stand-in for the stock zombie mesh (the stock meshes are not in the cloud); in game it is the stock body of that kind, scaled up.',
               fill=(150, 150, 150), font=font(14))
        d.text((18, sheet.height - 49), 'Only the gear and the glowing parts are ours: static meshes on the head, spine and limb bones. * = new boss-only material.',
               fill=(150, 150, 150), font=font(14))
        d.text((18, sheet.height - 28), 'Stats are the kBosses table (anyapocalypse_logic.h); each bunker already completed adds 20% health and damage.', fill=(150, 150, 150), font=font(14))
        names = ['quarantine', 'garrison', 'reactor']
        out = os.path.join(dst, 'bosses_%s.png' % names[bunker])
        sheet.save(out)
        print(out, sheet.size)


if __name__ == '__main__':
    main()
