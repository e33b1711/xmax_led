# Weihnachtsflipper – Verpackung

`index.html` im Browser öffnen: 3D-Ansicht, Faltschachtel-Zuschnitt, Einzelseiten zum Aufkleben.
Maße, Gerätenummer, Name und Papierformat links einstellen, dann „Drucken / als PDF sichern“.

Online (nur Ansicht, Drucken ist dort gesperrt): https://claude.ai/artifact/8ky4WRTDgYR4i7Hokyfcc5

## Fertige Dateien

`druck/` und `renderings/` liegen nicht im Git, auch nicht bei den alten Versionen.

`tools/export.sh [Breite Höhe Tiefe]` (cm, Standard 17 33 5.5; dazu je Maß 2 mm Luft) erzeugt alles neu:

| | |
|---|---|
| `druck/nr-N/faltschachtel-A1.pdf`, `-50x70.pdf` | ganzer Zuschnitt auf einem Blatt (Copyshop) |
| `druck/nr-N/faltschachtel-A4-gekachelt.pdf` | derselbe Zuschnitt auf 6 × A4 zum Zusammenkleben |
| `druck/nr-N/einzelseiten-A3.pdf`, `-A4.pdf` | sechs Seiten mit Schnittmarken zum Aufkleben auf einen schlichten Karton |
| `renderings/*.png` | 3D-Ansichten |

Durchgezogene Linie = schneiden, gestrichelt = falzen, 3 mm Anschnitt. In Originalgröße drucken
(5-cm-Prüfmaß auf jedem Blatt nachmessen).

Faltschachtel: Deckel hinten oben, Boden vorne unten, Klebelasche (25 mm) an der Rückseite.
Die A4-Kacheln überlappen sich 2 cm zum Zusammenkleben.

## Alte Versionen

`tools/sichern.sh [notiz]` kopiert den aktuellen Stand nach `versionen/vN_DATUM_notiz/`
(Tool, Druck-PDFs, Renderings). Vor jeder Änderung ausführen. Alte Version ansehen: dort `index.html` öffnen.

## Räuchermännchen

3D-Figur, gerendert in Chrome/WebGL: `tools/raeuchermann/render.sh tools/raeuchermann/figur.png "w=1400&h=1600&spp=2400"`,
dann `python3 tools/raeuchermann/einbetten.py` und `tools/export.sh`. Form, Farben und Licht stehen in `render.html`.
