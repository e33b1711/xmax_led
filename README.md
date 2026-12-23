# LED-Sanduhr

Weihnachtsgeschenk: eine Sanduhr aus zwei 16×16-LED-Matrizen (WS2812B) mit ESP32, Lagesensor und
Touch-Tasten. Jedes Sandkorn ist eine LED, der Sand folgt der Schwerkraft. Neue Funktionen kommen
später per Update übers Internet, nachts automatisch.

4 Geschenke + 1 Prototyp. Ausgeliefert wird Version 1.x mit der Sanduhr.

## Ordner

| | |
|---|---|
| `firmware/` | PlatformIO-Projekt für den ESP32 |
| `tools/` | Release bauen und signieren, für alle freigeben, Notbremse |
| `ota/` | Update-Manifeste, die die Sanduhren abfragen (`manifest-test.json`, `manifest-stabil.json`) |
| `simulation/` | Browser-Simulationen: Sanduhr/Uhr/Ball, Wasserglas, Flächenbrand, Claude u. a. |
| `emulator/` | Flipper-Emulator im Browser: führt die echte Firmware aus, in 3D |
| `hardware/` | Schaltplan (`schaltplan.html`, im Browser öffnen) |
| `gehaeuse/` | Druckbares Gehäuse (OpenSCAD, Bohrschablone, 3D-Ansicht), siehe [README](gehaeuse/README.md) |
| `verpackung/` | Verpackung „Weihnachtsflipper“: 3D-Ansicht und druckbare Faltschachtel, siehe [README](verpackung/README.md) |

## Bedienung

| | |
|---|---|
| Einschalten | 10 s grüne Bootkonsole mit MAC und Firmware-Version, dann 10 s Begrüßung „Hallo, \<Nickname\>.“ als Laufschrift mit Schnee (hochkant auch mit Herz), beides immer aufrecht; jede Taste überspringt beides |
| Schmale Seite | Sanduhr; Umdrehen lässt den Sand in die andere Hälfte laufen. Ist der Sand durch und bleibt die Sanduhr 1 min so stehen, kommt der Engel; Umdrehen bringt wieder die Sanduhr |
| Lange Seite | Claude, der Krebs aus dem Terminal, immer mit Weihnachtsmütze: schaut, winkt, hüpft, denkt nach (Stern), purzelt beim Drehen auf die neue Unterseite, schläft flach gelegt, Schütteln macht ihn schwindlig. Quer (nur 16×32) spielt er: Geschenk, Weihnachtsbaum, Laptop, Schneemann, Ball |
| Flach liegend | das aktuelle Bild bleibt |
| Taste A kurz | Helligkeit (5 Stufen) |
| Taste B kurz | Sanduhr-Laufzeit 1 (Standard) / 3 / 5 / 10 / 15 / 30 min, wird kurz als Zahl gezeigt |
| Taste B 5 s | jetzt nach Updates suchen; ist alles aktuell, läuft die eigene Versionsnummer grün durch (rot: Suche fehlgeschlagen). Beim Laden läuft die neue Versionsnummer über dem Fortschritt, nach dem Neustart steht sie in der Bootkonsole |
| A + B 5 s | WLAN einrichten: WLAN-Symbol blinkt, Handy mit „Sanduhr-XXXX“ verbinden, Netz wählen |

Zwischen Sanduhr und Claude wird erst gewechselt, wenn die neue Lage 3 s stabil ist. Ohne Lagesensor zeigt er immer Claude.
Taste A 5 s hat keine Funktion. A und B lassen sich im Service-Menü vertauschen.

Ohne WLAN läuft die Sanduhr ganz normal, sie bekommt dann nur keine Updates.

**Mesh / Repeater:** Die Sanduhr verbindet sich mit dem stärksten Knoten und prüft danach regelmäßig
(bei schwachem Pegel alle 10 min, sonst stündlich), ob ein um mindestens 8 dB stärkerer Knoten
desselben Netzes da ist, und wechselt dann. `s` zeigt Pegel, Kanal und Knoten.

## Erstinstallation (per USB, einmal je Gerät)

```
cd firmware
pio run -e sanduhr -t upload -t monitor        # 16×32
pio run -e prototyp16 -t upload -t monitor     # Prototyp mit einer 16×16
```

Serielle Konsole (115200 Baud): `t` Testbild, `i` Sensorwerte, `k` Touch-Werte, `s` Status, `?` Hilfe,
`m` Matrixhöhe 16/32 umschalten (wird im Gerät gespeichert), `r` Sanduhr neu füllen, `n` sichtbare WLAN-Netze mit Pegel.
Lage von Hand (ohne Sensor): `,` / `.` Azimut −/+5° (Drehung in der Ebene, 180° = auf dem Kopf),
`-` / `+` Elevation −/+5° (nach hinten kippen, 90° = flach), `0` Lage wieder vom Sensor.
Die Tasten lassen sich dort ersetzen (Prototyp ohne Touch): `a` wie Taste A, `b` wie Taste B,
`u` Update suchen, `w` WLAN einrichten.

Alle Geräte bekommen per Update dieselbe Firmware. Die Matrixhöhe merkt sich jedes Gerät selbst:
beim ersten Start wird sie festgehalten (`prototyp16` → 16, sonst 32); umstellen mit `m` auf der Konsole.

Am Prototyp einmal festlegen (in `firmware/src/config.h`):
- **Verdrahtung:** `t` zeigt oben links rot, oben rechts grün, unten links blau, unten rechts weiß und
  gelb die Panelgrenze. Passt das nicht, `PANEL_*` / `CHAIN_*` anpassen.
- **Sensorachsen:** `i` zeigt die Rohwerte. Matrix senkrecht hinstellen: gy muss ~ +1 sein, nach rechts
  kippen: gx ~ +1. Sonst die Einbaulage einmessen (siehe unten).
- **Touch:** `k` zeigt Messwert/Grundwert; beim Berühren muss der Wert deutlich (> 30 %) fallen.

### Geräte

| SN | Nickname | Kennung | MAC |
|---|---|---|---|
| 1 | prototype | 58BB | `20:50:0D:76:BB:58` |
| 2 | Tine | 8801 | `B0:3F:D3:51:01:88` |
| 3 | Dagi | 7C0C | `B0:3F:D3:5C:0C:7C` |
| 4 | Beffi | B8DA | `24:0A:C4:5F:DA:B8` |
| 5 | Sissa | CC09 | `B0:3F:D3:48:09:CC` |

Die Kennung steht im WLAN-Namen „Sanduhr-XXXX“: die letzten zwei Bytes der MAC, vertauscht (`58BB` → MAC endet auf `BB:58`).
Die Firmware erkennt das Gerät an der ganzen MAC (`firmware/src/devices.cpp`, bei Änderungen mitpflegen); unbekannte Geräte
begrüßen nur mit „Hallo.“

### Service-Menü

A + B 5 s, mit „Sanduhr-XXXX“ verbinden, unten auf der Seite „Service“, PIN eingeben.

- **Check:** Sensor (Vierteldrehung), Tasten A/B und Matrix (Farben, dann Testbild; das Ergebnis bestätigt man
  selbst). Die Tasten lösen dabei nichts aus, das Ergebnis wird nicht gespeichert.
- **Einstellungen:** alle dauerhaft gespeicherten Werte, auch „Tasten A und B vertauschen“ (der Check benennt
  die Tasten dann so, wie sie wirken) und „Anzeige um 180° drehen“ (Standard an, so sind die Geräte gebaut;
  am Prototyp aus). Die Drehung gilt für alles, was angezeigt wird; der Sensor wird mitgedreht, die
  Einbaulage bleibt gültig. Speichern löscht den Einstellungsbereich, schreibt
  alle Werte neu, liest sie zur Kontrolle zurück und startet neu.
- **Werkseinstellungen:** alles auf Standard (16×32, Kanal `stabil`, kein WLAN, Standard-Einbaulage, Anzeige gedreht).
  Vor dem Verschenken sinnvoll, denn Flashen per USB lässt alte Einstellungen stehen.

Die PIN (4–12 Ziffern) gilt für alle Geräte und steht in `~/.config/xmax_led/service-pin`, nie im Repo.
Beim Bauen kommt nur ihr Hash in die Firmware. Die ist öffentlich und eine kurze PIN daraus erratbar:
kein Passwort nehmen, das anderswo gilt. Ohne die Datei ist die Service-Seite aus, `release.sh` bricht ab.

### Einbaulage des Sensors einmessen

Nötig, wenn der Sensor anders sitzt als die Standardlage (`IMU_*` in `config.h`). Zwei Lagen genügen,
das Ergebnis bleibt im Gerät gespeichert, auch nach Updates:

1. Hochkant aufrecht hinstellen, der blaue Pfeil auf der Matrix zeigt nach oben.
2. Flach auf das Gesicht legen. Danach muss der grüne Pfeil in jeder Lage nach oben zeigen.

- **Per WLAN:** im Service-Menü (siehe oben).
- **Per Konsole:** `l` zeigt den Pfeil, `1` aufrecht, `2` auf dem Gesicht, `x` zurück auf Standard.

## Updates

```
Release bauen ──► GitHub Release (firmware.bin) + ota/manifest-<kanal>.json
                                ▲
Sanduhr fragt nach ─────────────┘  neuer? → laden → Signatur prüfen → aufspielen → Probelauf
```

- **Kanäle:** `test` (Prototyp, prüft alle 15 Minuten) und `stabil` (Geschenke, einmal pro Nacht zwischen
  2 und 5 Uhr, jedes Gerät zu einer anderen Minute). Der Kanal wird auf der WLAN-Einrichtungsseite gewählt.
- Gesucht wird nur, wenn die Sanduhr 10 Minuten nicht bewegt wurde.
- **Signatur:** Jede Firmware ist mit einem privaten Schlüssel signiert (ECDSA P-256 über
  `xmax_led|<version>|<sha256>`). Die Sanduhr installiert nur, was dazu passt, und nur höhere Versionen.
- **Probelauf und Rückfall:** Eine neue Version läuft erst auf Probe. Nach 90 s ohne Absturz und mit
  WLAN-Verbindung gilt sie als gut. Stürzt sie vorher ab, hängt sie (Watchdog) oder bekommt sie kein WLAN,
  obwohl das Netz da ist, startet der ESP wieder die vorherige Version.

### Ablauf für eine neue Version

```
tools/release.sh 1.0.1 "Was ist neu"     # baut, signiert, Release + Kanal test
# … auf dem Prototyp ausprobieren …
tools/freigeben.sh 1.0.1                 # Kanal stabil: die Geschenke holen sie nachts
tools/zurueckziehen.sh 1.0.0             # Notbremse, falls noch nicht alle geladen haben
```

### ⚠️ Signaturschlüssel sichern

`~/.config/xmax_led/signatur-privat.pem` ist der einzige Schlüssel, mit dem die ausgelieferten Sanduhren
Updates annehmen. **Geht er verloren, gibt es für die Geschenke nie wieder ein Update** (außer per USB).
Also sicher aufbewahren, z. B. im Passwortmanager. Er gehört nie ins Repo.

## Hardware

Schaltplan: `hardware/schaltplan.html` (online: https://claude.ai/artifact/3Tvs9pETAYv3P1HzrV9PCz).

- **Matrix:** 2× 16×16 WS2812B übereinander, Daten an GPIO16 über 330–470 Ω, besser mit Pegelwandler
  74AHCT125. Strom an beiden Panels einspeisen, Kabel ≥ 1,5 mm², Sicherung T5A (träge), 1000 µF am Eingang.
  10 kΩ nach GND, damit die Matrix beim Einstecken nicht voll weiß aufleuchtet: mit Pegelwandler an dessen
  Eingang (Pin 2), ohne direkt an GPIO16 (ESP-Seite des 330–470-Ω-Widerstands, nicht an DIN).
- **Matrix-Schalter** (bisher nur Prototyp): MOSFET-Modul mit D4184 im Minus der Matrix, `TRIG` an GPIO25
  (10 kΩ nach GND). Beim Booten ist die Matrix stromlos, die Firmware schaltet sie erst ein, wenn die
  Datenleitung fest auf LOW liegt. Matrix-Minus **nur** an `OUT−`; ESP, Pegelwandler und Elkos direkt ans
  Netzteil-Minus. Geräte ohne Modul laufen mit derselben Firmware.
- **Netzteil:** geschlossenes 5-V-Steckernetzteil 6–8 A mit Hohlstecker (CE). Kein offenes 230-V-Netzteil
  im Geschenk. Die Firmware begrenzt die LEDs auf 3,5 A (`LED_MAX_MA`), die Sanduhr braucht meist 1–2 A.
- **Lagesensor:** BMI160 (z. B. Hailege-Platine) oder ICM-20948, wird automatisch erkannt. I²C an GPIO21 (SDA) /
  22 (SCL), 3,3 V, Adresse 0x68 oder 0x69 wird erkannt. Fest mit dem Rahmen verbinden.
  BMI160-Platine: `3V3`→3V3 (oder `VIN`→3V3, nicht beide), `GND`→GND, `SDA`→GPIO21, `SCL`→GPIO22,
  `CS`→3V3 (sonst kann der Chip in den SPI-Modus fallen), `SAO`/`SDO`→GND (Adresse 0x68).
- **Touch:** Kupferfläche an GPIO4 (A) und GPIO13 (B); frei für mehr: GPIO14, 27 (32/33 ohne Poti).
  Nicht GPIO0 und GPIO12. Funktioniert durch wenige mm Holz/Acryl bei ~2×2 cm Fläche.
- **ADC** (falls Potis): mit WLAN nur GPIO32–36, 39; Poti an 3,3 V.

## Emulator

`emulator/start.py` öffnet http://127.0.0.1:8790/. Dort läuft die unveränderte `firmware.bin` (lokaler Build oder
ein Release aus `build/`) auf einem emulierten ESP32, die LEDs leuchten in einem 3D-Modell.

- **Drehen:** Flipper mit der Maus ziehen, daneben ziehen bewegt die Kamera, Umschalt + ziehen rüttelt.
  Der emulierte BMI160 misst die Lage des Modells.
- **Tasten:** A/B auf der Rückseite, als Knöpfe oder auf der Tastatur.
- **Gerät:** Die Auswahl setzt die MAC. Einstellungen bleiben je Gerät im Browser gespeichert.
- **Konsole:** anklicken und tippen.
- **Grenzen:** kein WLAN, also keine Updates und keine Einrichtung per Handy. Volles Tempo braucht einen Browser mit
  Grafikbeschleunigung.

Der erste Start baut den Emulator (`build.py`: [esp32sim](https://github.com/mikroverk/esp32sim), MIT, fester Stand,
dazu unser Board und schnellere LED-Ausgabe). Er braucht Rust mit `rustup target add wasm32-unknown-unknown`.

## Simulationen

| Datei | Inhalt | Link |
|---|---|---|
| `simulation/sanduhr.html` | 16×32: Sanduhr mit Laufzeit, Zeigeruhr (12 bleibt oben), springender Ball | https://claude.ai/artifact/NCaJZoKSqQvejgco5VA5sw |
| `simulation/pixel.html` | 16×32: Die Wanderin (9×15, schlank, langes Haar, weinroter Mantel, Laterne mit Licht; Haar/Schal/Laterne als Physik), folgt nur der Schwerkraft; mit Bildersatz | https://claude.ai/artifact/7kgqAt44FkA2DufTcBTCm1 |
| `simulation/engel.html` | 16×32: Pixel-Engel (13×15, eigener Entwurf), fliegt frei und folgt der Schwerkraft, fängt sich nach dem Umdrehen | https://claude.ai/artifact/7jYZr5uYaBg5HvRB1Ty3zB |
| `simulation/bootscreen.html` | 16×32: Bootkonsole nach dem Einschalten, 10 s (Bildröhre, Speichertest, MAC, Firmware-Version) | – |
| `simulation/schwarm.html` | 16×32: Glühwürmchen-Schwarm (Boids), blinken weich, Leuchtschweife, folgen sanft der Schwerkraft, Schütteln zerstreut | https://claude.ai/artifact/9LxbqPVBGW99exhRr1UJWM |
| `simulation/nebelkammer.html` | 16×32: Nebelkammer, nachleuchtende Teilchenspuren im Magnetfeld (Myonen von oben gegen die Schwerkraft, Elektronenspiralen, Paarbildung, V-Zerfall), Schütteln löst Schauer aus | https://claude.ai/artifact/WNPfYWg4Nmrt6BPqeWSfEX |
| `simulation/flaechenbrand.html` | 16×32: Flächenbrand (Zellautomat), Gras/Busch/Wald mit eigenen Brandeigenschaften, Felsen, Wind und Auftrieb, Aufheizen, Glut, Nachwachsen | – |
| `simulation/claude.html` | 16×32: Claude, der Krebs (16×10 aus dem Terminal-Logo), mit Mütze, Verhalten je Lage; quer Spielzeug (Geschenk, Baum, Laptop, Schneemann, Ball) | https://claude.ai/artifact/1UViLVThazKmYgo8Trk1QS |
| `simulation/glas.html` | 8×32 als oben offenes Glas: Wasser kippen, ausgießen, nachfüllen | https://claude.ai/artifact/BgBgS6anMkW49H1yR6XqMF |

Die Sand-Physik der Firmware (`firmware/src/sand.cpp`) ist aus `sanduhr.html` übertragen.
