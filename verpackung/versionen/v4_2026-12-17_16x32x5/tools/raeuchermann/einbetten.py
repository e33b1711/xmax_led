#!/usr/bin/env python3
"""Bettet figur.png als WebP in ../../index.html ein (ersetzt die Zeile 'const RAEUCHERMANN=...')."""
import base64, io, re, pathlib
from PIL import Image
d = pathlib.Path(__file__).resolve().parent
b = io.BytesIO(); Image.open(d/'figur.png').save(b, 'WEBP', quality=93, method=6)
p = d.parent.parent/'index.html'; s = p.read_text(encoding='utf-8')
z = "const RAEUCHERMANN='data:image/webp;base64," + base64.b64encode(b.getvalue()).decode() + "';"
s, n = re.subn(r"^const RAEUCHERMANN=.*$", lambda m: z, s, flags=re.M)
assert n == 1
p.write_text(s, encoding='utf-8'); print('eingebettet,', len(b.getvalue())//1024, 'KB')
