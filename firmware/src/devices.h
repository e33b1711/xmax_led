#pragma once
// The devices we built, told apart by their MAC (same firmware for all of them).

namespace Devices {
const char *nickname();   // nickname of this device, nullptr if the MAC is unknown
}
