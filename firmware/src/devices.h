#pragma once
// The devices we built, told apart by their MAC (same firmware for all of them).

namespace Devices {
void macHex(char out[13]); // MAC as 12 hex digits
const char *nickname();   // nickname of this device, nullptr if the MAC is unknown
}
