#!/usr/bin/env python3
# AnyApocalypse look sheets for parts and items (Nate's rule: every new model gets 2 options rendered before it
# ships; A ships until he picks). One row per id: option A and option B, each from the front three-quarter and the
# side, scaled to fill the panel (the size is printed). Reads <dir>/<id>_a.mesh and _b.mesh as the preview tools write
# them (tools/anyapocalypse_drill_preview.cpp), renders with the boss sheet's software renderer.
#   g++ -std=c++20 -I native native/tools/anyapocalypse_drill_preview.cpp -o /tmp/apoc_drills && /tmp/apoc_drills /tmp/dm
#   python3 native/tools/anyapocalypse_looks_sheet.py /tmp/dm out.png "Title" id[:Label[:note]] ...
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from anyapocalypse_boss_sheet import load, render, finish, font  # noqa: E402


def centred(mesh):
    pos, col, nrm, idx = mesh
    if len(pos) == 0: return mesh, (0, 0, 0)
    lo, hi = pos.min(axis=0), pos.max(axis=0)
    p = pos.copy()
    p[:, 0] -= (lo[0] + hi[0]) / 2
    p[:, 2] -= (lo[2] + hi[2]) / 2
    p[:, 1] -= lo[1]
    return (p, col, nrm, idx), tuple(hi - lo)


def main():
    src, out, title = sys.argv[1], sys.argv[2], sys.argv[3]
    rows = [a.split(':') for a in sys.argv[4:]]
    PW, PH, LW, TH = 300, 300, 300, 60
    views = [('front 3/4', math.radians(-35)), ('side', math.radians(-90))]
    sheet = Image.new('RGB', (LW + PW * 4, TH + len(rows) * (PH + 30) + 40), (18, 19, 21))
    d = ImageDraw.Draw(sheet)
    d.text((20, 14), title, fill=(235, 230, 220), font=font(24, True))
    for r, row in enumerate(rows):
        pid = row[0]
        label = row[1] if len(row) > 1 else pid
        note = row[2] if len(row) > 2 else ''
        y0 = TH + r * (PH + 30)
        for opt in range(2):
            mesh, size = centred(load(os.path.join(src, '%s_%s.mesh' % (pid, 'ab'[opt]))))
            extent = max(size[0], size[2], size[1]) + 1e-6
            ppm = PH * 0.62 / extent
            for vi, (vname, yaw) in enumerate(views):
                cb, gb, ss = render([(*mesh, 'lit', (0, 0, 0))], yaw, PW, PH, ppm)
                img = finish(cb, gb, ss, PW, PH, max(20, ppm * max(size[0], size[2]) * 0.55))
                x = LW + (opt * 2 + vi) * PW
                sheet.paste(img, (x, y0 + 24))
                d.text((x + 8, y0 + 24 + PH - 20), vname, fill=(170, 170, 170), font=font(12))
            d.text((LW + opt * 2 * PW + 8, y0 + 2), 'Option %s%s   %.2f x %.2f x %.2f m' % ('AB'[opt], ' (ships now)' if opt == 0 else '', size[0], size[1], size[2]),
                   fill=(240, 200, 120), font=font(15, True))
        d.text((18, y0 + 30), label, fill=(245, 240, 230), font=font(20, True))
        ty = y0 + 60
        words, line = note.split(' '), ''
        for w in words:   # wrap the note into the label column
            if len(line) + len(w) > 34: d.text((18, ty), line, fill=(205, 205, 205), font=font(13)); ty += 18; line = ''
            line += ('' if not line else ' ') + w
        if line: d.text((18, ty), line, fill=(205, 205, 205), font=font(13))
    d.text((18, sheet.height - 28), 'Pick A or B for each (A ships until you choose). Rendered from the mod\'s own mesh code; in game the stock shading applies.',
           fill=(150, 150, 150), font=font(13))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    sheet.save(out)
    print(out, sheet.size)


if __name__ == '__main__':
    main()
