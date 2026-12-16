"""Drilling template for the back plate: 1:1 on two A4 pages, seen from the outside (back).

Usage: schablone.py masse.json out.html   (then print with Chrome, see export.sh)
"""
import json, sys

m = json.load(open(sys.argv[1]))
PW, PL, SEAM = m['PW'], m['PL'], m['SEAM']
OVER = 10            # overlap of the two pages (mm)
OX, OY = 25, 55      # plate origin on the page (mm)


def bx(x):
    """front x -> x seen from the back"""
    return PW - x


def page(y0, y1, nr):
    s = []
    a = s.append
    a(f'<svg xmlns="http://www.w3.org/2000/svg" width="210mm" height="297mm" viewBox="0 0 210 297">')
    a('<g font-family="sans-serif" fill="#000">')
    a(f'<text x="15" y="15" font-size="5" font-weight="bold">Rückwand LED-Sanduhr · Bohrschablone · Blatt {nr}/2</text>')
    a('<text x="15" y="22" font-size="3.2">Ansicht von hinten (außen). In Originalgröße drucken, Prüfmaß nachmessen.</text>')
    a('<text x="15" y="27" font-size="3.2">Blätter an der Linie „Überlappung“ übereinanderlegen.</text>')
    a(f'<text x="15" y="32" font-size="3.2">Platte {PW} × {PL} mm, 3 mm Sperrholz. Schrauben Ø{m["SCREW_HOLE"]} mm '
      f'(3×12 Spax), Lüftung Ø{m["VENT_D"]} mm.</text>')
    # 50 mm check bar
    a('<g stroke="#000" stroke-width="0.3"><line x1="140" y1="40" x2="190" y2="40"/>'
      '<line x1="140" y1="38" x2="140" y2="42"/><line x1="190" y1="38" x2="190" y2="42"/></g>')
    a('<text x="165" y="37" font-size="3" text-anchor="middle">50 mm</text>')
    a(f'<g transform="translate({OX},{OY - y0})">')
    a(f'<clipPath id="c{nr}"><rect x="-20" y="{y0}" width="{PW + 40}" height="{y1 - y0}"/></clipPath>')
    a(f'<g clip-path="url(#c{nr})">')
    a(f'<rect x="0" y="0" width="{PW}" height="{PL}" fill="none" stroke="#000" stroke-width="0.4"/>')
    # seam of the frame halves
    a(f'<line x1="0" y1="{SEAM}" x2="{PW}" y2="{SEAM}" stroke="#888" stroke-width="0.2" stroke-dasharray="1 1"/>')
    a(f'<text x="{PW / 2}" y="{SEAM - 1}" font-size="2.5" fill="#888" text-anchor="middle">Mitte (Rahmenteilung)</text>')
    for x, y in m['SCREWS']:
        X = bx(x)
        a(f'<circle cx="{X}" cy="{y}" r="{m["SCREW_HOLE"] / 2}" fill="none" stroke="#000" stroke-width="0.25"/>')
        a(f'<path d="M{X - 3} {y}H{X + 3}M{X} {y - 3}V{y + 3}" stroke="#000" stroke-width="0.15"/>')
    for x, y in m['VENTS']:
        X = bx(x)
        a(f'<circle cx="{X}" cy="{y}" r="{m["VENT_D"] / 2}" fill="none" stroke="#000" stroke-width="0.25"/>')
        a(f'<path d="M{X - 1.5} {y}H{X + 1.5}M{X} {y - 1.5}V{y + 1.5}" stroke="#000" stroke-width="0.15"/>')
    t = m['TOUCH_SIZE']
    for (x, y), name in zip(m['TOUCH'], m['TOUCH_NAMES']):
        X = bx(x)
        a(f'<rect x="{X - t / 2}" y="{y - t / 2}" width="{t}" height="{t}" fill="none" stroke="#2b8a4b" '
          f'stroke-width="0.3" stroke-dasharray="1.5 1"/>')
        a(f'<text x="{X}" y="{y + 2}" font-size="6" text-anchor="middle" fill="#2b8a4b">{name}</text>')
        a(f'<text x="{X}" y="{y + t / 2 + 4}" font-size="2.4" text-anchor="middle" fill="#2b8a4b">'
          f'Taste {name}: Kupfer innen aufkleben</text>')
    jx, jy = bx(m['JACK'][0]), m['JACK'][1]
    a(f'<circle cx="{jx}" cy="{jy}" r="{m["JACK_D"] / 2}" fill="none" stroke="#c8322b" stroke-width="0.3"/>')
    a(f'<path d="M{jx - 5} {jy}H{jx + 5}M{jx} {jy - 5}V{jy + 5}" stroke="#c8322b" stroke-width="0.15"/>')
    a(f'<text x="{jx + 7}" y="{jy + 1}" font-size="2.6" fill="#c8322b">Hohlbuchse Ø{m["JACK_D"]} mm</text>')
    a(f'<text x="{PW / 2}" y="-3" font-size="3" text-anchor="middle">oben (Ende mit der Buchse)</text>'
      if y0 < 0 else '')
    a(f'<text x="{PW / 2}" y="{PL + 5}" font-size="3" text-anchor="middle">unten</text>' if y1 > PL else '')
    a('</g>')
    # overlap line
    oy = y1 - OVER if nr == 1 else y0 + OVER
    a(f'<line x1="-15" y1="{oy}" x2="{PW + 15}" y2="{oy}" stroke="#c8322b" stroke-width="0.25" stroke-dasharray="3 1.5"/>')
    a(f'<text x="{PW + 15}" y="{oy - 1}" font-size="2.6" fill="#c8322b" text-anchor="end">Überlappung</text>')
    a('</g></g></svg>')
    return '\n'.join(s)


half = SEAM + OVER / 2
html = ['<!DOCTYPE html><html lang="de"><head><meta charset="utf-8"><title>Bohrschablone Rückwand</title>',
        '<style>@page{size:A4;margin:0}body{margin:0}svg{display:block;page-break-after:always}</style></head><body>',
        page(-8, half + OVER / 2, 1), page(half - OVER / 2, PL + 8, 2), '</body></html>']
open(sys.argv[2], 'w').write('\n'.join(html))
