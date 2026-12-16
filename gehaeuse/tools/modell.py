"""Packs dimensions and STL meshes into a JS file that index.html loads (file:// cannot fetch)."""
import base64, json, struct, sys, os

masse, out, *stls = sys.argv[1:]
parts = {}
for path in stls:
    v = []
    for line in open(path):
        line = line.strip()
        if line.startswith('vertex'):
            v.extend(float(x) for x in line.split()[1:4])
    parts[os.path.basename(path)[:-4]] = base64.b64encode(struct.pack('<%df' % len(v), *v)).decode()
with open(out, 'w') as f:
    f.write('window.MASSE = %s;\nwindow.TEILE = %s;\n' % (open(masse).read().strip(), json.dumps(parts)))
