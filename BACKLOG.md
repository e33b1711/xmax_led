# Backlog

## Firmware

- Idee: weitere Zellautomaten-Szenen, z. B. Bakterien-/Pilzkolonien, die nach Schere-Stein-Papier
  gegeneinander kämpfen und bei leerem Nährboden absterben, oder Game of Life mit Nachleuchten.
- Claude: Schütteln wird an schnellen Rucken erkannt (3 Rucke > 0,5 g in 0,8 s), damit normales
  Drehen ihn nicht schwindlig macht. Schwelle am Gerät prüfen.
- Taste B kurz verstellt in Demo (außer bei Claude/Lavalampe) und Flächenbrand die Sanduhr-Laufzeit,
  ohne dass man davon etwas sieht.
- Matrix per Timer abschalten (z. B. nachts) über das MOSFET-Modul an GPIO25. Im Aus-Zustand die
  Datenleitung auf HIGH legen, sonst fließt über DIN etwas Strom in die Matrix.

## Gehäuse

- Weißes PLA lässt etwas Licht durch die Stege in die Nachbarzellen. Falls das stört: Stege
  hinten dunkel anmalen oder dickere Stege (`WEB`).
- Lötstellen und Kabel der Panel-Anschlüsse liegen vorne am Rand. Sitzt das Raster darauf auf,
  dort eine Kerbe ins Raster feilen (oder Aussparung im Modell vorsehen, sobald die Stelle bekannt ist).
- Hohlbuchse in der Rückwand: Bohrung 8 mm angenommen (DC-099). Andere Buchse → `JACK_D`. Ragt sie
  mit Lötfahnen tiefer als ~13 mm nach innen, dort auf dem Sperrholz eine Mulde oder Aussparung vorsehen.
- Mit 1 mm Luft seitlich kann das Sperrholz samt Matrix bis zu 1 mm gegen das Raster verrutschen.
  Beim Zusammenbau mittig ausrichten (Filzstreifen an den Kanten).

## Verpackung

- Rückseite nennt einen „9-Achsen-Sensor“. Eingebaut ist der BMI160, der hat nur 6 Achsen.
