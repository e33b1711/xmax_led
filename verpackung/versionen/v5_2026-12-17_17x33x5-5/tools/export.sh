#!/usr/bin/env bash
# Erzeugt alle Druck-PDFs (je Gerät) und 3D-Renderings aus index.html.
# Aufruf: tools/export.sh [Breite Höhe Tiefe]   (cm, Standard 17 33 5.5)
set -euo pipefail
cd "$(dirname "$0")/.."
W=${1:-17}; H=${2:-33}; D=${3:-5.5}; TOTAL=${TOTAL:-4}
CHROME=${CHROME:-google-chrome}
U="file://$PWD/index.html"
DIMS="w=$W&h=$H&d=$D&total=$TOTAL"
# PDF ohne --virtual-time-budget: hängt sonst bei eingebetteten Bildern (SVG <image>)
pdf() { timeout 60 "$CHROME" --headless=new --no-pdf-header-footer --print-to-pdf="$1" "$U?$2&$DIMS&print=1" 2>/dev/null; }
png() { timeout 60 "$CHROME" --headless=new --hide-scrollbars --force-device-scale-factor=2 --window-size=900,1100 --virtual-time-budget=12000 --screenshot="$1" "$U?view=3d&clean=1&$2&$DIMS" 2>/dev/null; }
rm -rf druck renderings; mkdir -p druck renderings
for NR in $(seq 1 "$TOTAL") P; do
  [ "$NR" = P ] && dir=druck/prototyp || dir=druck/nr-$NR
  mkdir -p "$dir"
  pdf "$dir/faltschachtel-A1.pdf"          "view=die&paper=A1&nr=$NR"
  pdf "$dir/faltschachtel-50x70.pdf"       "view=die&paper=P5070&nr=$NR"
  pdf "$dir/faltschachtel-A4-gekachelt.pdf" "view=die&paper=A4&nr=$NR"
  pdf "$dir/einzelseiten-A3.pdf"           "view=faces&paper=A3&nr=$NR"
  pdf "$dir/einzelseiten-A4.pdf"           "view=faces&paper=A4&nr=$NR"
  echo "$dir fertig"
done
png renderings/schraeg-vorne.png "rx=-12&ry=-28"
png renderings/vorne.png         "rx=-4&ry=0"
png renderings/schraeg-hinten.png "rx=-12&ry=152"
png renderings/hinten.png        "rx=-4&ry=180"
png renderings/von-oben.png      "rx=-48&ry=-38"
png renderings/seite-links.png   "rx=-8&ry=62"
echo "Renderings fertig"
