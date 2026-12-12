#pragma once
// Nebelkammer: nachleuchtende Spuren von Elementarteilchen im Magnetfeld. Myonen kommen von oben
// (gegen die Schwerkraft), Elektronen drehen sich zu Spiralen ein, Paarbildung und V-Zerfälle
// verzweigen sich. Schütteln löst einen Teilchenschauer aus. Übertragen aus simulation/nebelkammer.html.
#include <Arduino.h>

namespace Chamber {
void begin(int height);
void reset();
// gx/gy: Schwerkraft in g (Matrix-Richtung), dt in s
void step(float gx, float gy, float dt);
void render(float dt);
}
