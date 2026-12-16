#!/usr/bin/env bash
# Builds everything in ausgabe/: STLs, drilling template (PDF) and model data for index.html.
# Usage: tools/export.sh
set -euo pipefail
cd "$(dirname "$0")/.."
CHROME=${CHROME:-google-chrome}
rm -rf ausgabe; mkdir -p ausgabe
stl() { openscad -D "teil=\"$1\"" -o "ausgabe/$1.stl" gehaeuse.scad 2>&1 | grep -E "^(WARNING|ERROR)" || true; echo "ausgabe/$1.stl"; }
stl rahmen
stl diffusor
# dimensions as JSON (echoed by the model)
openscad -D 'teil="rueckwand"' -o ausgabe/rueckwand.svg gehaeuse.scad 2>&1 \
  | sed -n 's/^ECHO: "MASSE \(.*\)"$/\1/p' | sed 's/\\"/"/g' > ausgabe/masse.json
python3 tools/schablone.py ausgabe/masse.json ausgabe/schablone.html
timeout 60 "$CHROME" --headless=new --no-pdf-header-footer --print-to-pdf="$PWD/ausgabe/rueckwand-schablone-A4.pdf" \
  "file://$PWD/ausgabe/schablone.html" 2>/dev/null
echo "ausgabe/rueckwand-schablone-A4.pdf"
python3 tools/modell.py ausgabe/masse.json ausgabe/modell.js ausgabe/rahmen.stl ausgabe/diffusor.stl
echo "ausgabe/modell.js (für index.html)"
