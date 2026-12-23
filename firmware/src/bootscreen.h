#pragma once
// Boot screen after power-on, 10 s: a picture tube switches on, memory test, a green console types
// MAC and firmware version, OK, tube off. Ported from simulation/bootscreen.html.

namespace BootScreen {
void begin();
void stop();
bool active();
// gx/gy: gravity in g (matrix directions), dt in s
void render(float gx, float gy, float dt);
}
