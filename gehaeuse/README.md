# Gehäuse

Druckbares Gehäuse für die 16×32-Sanduhr: grüner Rahmen, weißer Diffusor mit 10-mm-Zellen, dazu
8-mm-Sperrholz (Matrizen vorne, Elektronik hinten) und eine Rückwand aus 3-mm-Sperrholz.
Gebaut für den Anycubic Mega Pro (Bett 210 × 210 mm). Rahmen und Diffusor sind deshalb an der
Panelgrenze geteilt.

`index.html` im Browser öffnen: 3D-Ansicht mit Explosion und Schnitt.

## Dateien erzeugen

```
tools/export.sh        # braucht openscad, python3, google-chrome; dauert ~4 min
```

Alles landet in `ausgabe/` (nicht im Git):

| | |
|---|---|
| `rahmen.stl` | 2×, dunkelgrünes PLA, Front nach unten, ohne Stützen (beide Hälften gleich) |
| `diffusor.stl` | 2×, weißes PLA, Schirm nach unten |
| `rueckwand-schablone-A4.pdf` | Bohrschablone 1:1 auf 2 × A4 (Ansicht von hinten) |
| `modell.js` | Daten für `index.html` |

Alle Maße stehen oben in `gehaeuse.scad` (Rasterhöhe, Buchse, Spiel …).

## Aufbau (von vorne)

Rahmenlippe → Diffusor (Schirm 0,8 mm, Raster 8 mm) → Matrix → Sperrholz 8 mm → Leiste im Rahmen →
Elektronikraum 14 mm → Rückwand im Falz, bündig. Außenmaß 170 × 330 × 36,4 mm. Seitlich hat das Sperrholz 1 mm Luft (`CLR`).

Die Seiten tragen ein Ornament aus gekreuzten, flachen Strängen (ein X je 20 mm, 1,2 mm erhaben, `ORN`),
an den Ecken Säulen; alle Außenkanten vorne und hinten sind gerundet (`RND`). Alle Seiten sind gleich, das Gehäuse kann auf jeder stehen.

## Zusammenbauen

1. Matrizen **bündig** mit den Sperrholzkanten und ohne Spalt in der Mitte aufkleben (der Diffusor richtet
   sich nach dem Rahmen, nicht nach den LEDs).
2. Elektronik hinten aufs Sperrholz, **≥ 10 mm Abstand zu den langen Kanten**: dort gleiten die Rahmenhälften
   entlang (Leiste und Schraubdome).
3. Beide Diffusorhälften auf die Matrix legen, Rahmenhälften von oben und unten aufschieben, bis sie sich
   in der Mitte treffen. Wackelt der Stapel: Streifen Moosgummi oder Filz hinter das Sperrholz.
4. Rückwand nach Schablone bohren, Hohlbuchse (Bohrung 8 mm, DC-099) einsetzen, Kupferflächen für
   Taste A und B innen aufkleben. Hinter der Buchse (mittig, 40 mm vom oberen Ende) auf dem Sperrholz
   Platz lassen. Rückwand mit 8 Schrauben 3 × 12 einschrauben. Sie hält beide Rahmenhälften zusammen.

Öffnen: Schrauben raus, Rahmenhälften auseinanderziehen.
