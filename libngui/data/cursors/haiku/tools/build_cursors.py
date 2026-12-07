# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Assemble the cursor deliverable: hotspots from Haiku's CursorManager.cpp,
22 px cursor crops and a gallery page."""
import html, json, os, re, sys, urllib.parse

D = sys.argv[1]
CM = sys.argv[2]  # path to src/servers/app/CursorManager.cpp
cm = open(CM).read()
consts = {k: (float(x), float(y)) for k, x, y in re.findall(r'const BPoint (k\w+)\((\d+), (\d+)\);', cm)}
table = {}
for idname, name, hs in re.findall(r'C\((\w+),\s*(\w+),\s*([^)]*\)?)\)', cm):
    hs = hs.strip()
    if hs in consts:
        x, y = consts[hs]
    else:
        m = re.match(r'BPoint\((\d+), (\d+)', hs)
        if not m:
            continue  # the #define line itself
        x, y = map(float, m.groups())
    table[name] = (f'B_CURSOR_ID_{idname}', x, y)

# artwork file names differ for two cursors; verified via byte-identical HVIF data
const_for_file = {'Pointer': 'SystemDefault', 'Cross': 'CrossHair'}
names = sorted(os.path.splitext(f)[0] for f in os.listdir(f'{D}/svg'))
hot = {}
for n in names:
    const = const_for_file.get(n, n)
    if const in table:
        cid, x, y = table[const]
        hot[n] = {'haiku_cursor_id': cid, 'hotspot_px_at_22': [int(x), int(y)],
                  'hotspot_svg_units': [2 * x, 2 * y]}
    else:
        hot[n] = {'haiku_cursor_id': None, 'hotspot_px_at_22': None, 'hotspot_svg_units': None}
json.dump(hot, open(f'{D}/hotspots.json', 'w'), indent=2)

# Haiku renders the 64-unit artwork at 32 px and keeps the top-left 22x22 px
# (CursorManager::_RenderVectorCursor), i.e. user units 0..44.
os.makedirs(f'{D}/cursor-22px', exist_ok=True)
for n in names:
    s = open(f'{D}/svg/{n}.svg').read()
    s = s.replace('width="64" height="64" viewBox="0 0 64 64"', 'width="22" height="22" viewBox="0 0 44 44"', 1)
    h = hot[n]['hotspot_px_at_22']
    desc = (f'<desc>Haiku cursor {hot[n]["haiku_cursor_id"]}, hotspot x={h[0]} y={h[1]} (pixels at 22x22)</desc>'
            if h else "<desc>Not one of Haiku's app_server cursors; no hotspot defined</desc>")
    s = s.replace('</title>', '</title>\n' + desc, 1)
    open(f'{D}/cursor-22px/{n}.svg', 'w').write(s)

rows = []
for n in names:
    u = urllib.parse.quote(n)
    h = hot[n]['hotspot_px_at_22']
    marker = f'<span class="hs" style="left:{h[0] * 3 + 1.5}px;top:{h[1] * 3 + 1.5}px"></span>' if h else ''
    cur = f'cursor:url(cursor-22px/{u}.svg) {h[0]} {h[1]},auto' if h else ''
    rows.append(f'<tr><td>{html.escape(n)}</td><td>{html.escape(hot[n]["haiku_cursor_id"] or "–")}</td>'
                f'<td>{f"{h[0]}, {h[1]}" if h else "–"}</td>'
                f'<td><img src="svg/{u}.svg" width="64" height="64" alt=""></td>'
                f'<td><div class="zoom"><img src="cursor-22px/{u}.svg" width="66" height="66" alt="">{marker}</div></td>'
                f'<td><div class="try" style="{cur}">{"hover" if h else ""}</div></td></tr>')
page = f'''<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>Haiku cursors as SVG</title>
<style>body{{font:13px system-ui,sans-serif;margin:24px;color:#222}} table{{border-collapse:collapse}}
td,th{{border-bottom:1px solid #e4e4e4;padding:6px 12px;text-align:left;vertical-align:middle}}
.zoom{{position:relative;width:66px;height:66px;background:repeating-conic-gradient(#eee 0 25%,#fff 0 50%) 0 0/6px 6px}}
.hs{{position:absolute;width:5px;height:5px;margin:-2.5px 0 0 -2.5px;border-radius:50%;background:#e00;box-shadow:0 0 0 1px #fff}}
.try{{width:90px;height:40px;background:#f3f3f3;border:1px dashed #bbb;display:flex;align-items:center;justify-content:center;color:#888}}</style></head><body>
<h1 style="font-size:18px">Haiku cursors as SVG</h1>
<p>64-unit source artwork, the 22&nbsp;px crop Haiku's app_server uses (3&times;, hotspot pixel center in red), and a field to try it as a CSS cursor.</p>
<table><tr><th>File</th><th>Haiku cursor ID</th><th>Hotspot (px @22)</th><th>svg/</th><th>cursor-22px/ (3&times;)</th><th>Try</th></tr>
{"".join(rows)}</table></body></html>'''
open(f'{D}/index.html', 'w').write(page)
print(json.dumps({k: v['hotspot_px_at_22'] for k, v in hot.items()}))
