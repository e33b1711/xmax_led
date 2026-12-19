#pragma once
// Lagesensor BMI160 oder ICM-20948 (wird automatisch erkannt): Schwerkraft in Matrix-Richtung, Bewegungserkennung.
#include <Arduino.h>

namespace Imu {
bool begin();          // false = kein Sensor gefunden (Sanduhr läuft dann wie senkrecht stehend)
void update();
bool ok();
// Schwerkraft in Matrix-Richtung (x rechts, y unten), in g, geglättet
float gx();
float gy();
float gz();            // senkrecht zur Matrix (liegt die Sanduhr flach, ist das ~1)
float spin();           // Drehrate in der Matrixebene in rad/s (positiv = von +x nach +y), 0 ohne Gyro
uint32_t lastMotionMs();   // millis() der letzten spürbaren Bewegung
// Mounting calibration from two resting poses; each call measures for about 1 s.
// They return nullptr on success, otherwise a message for the user.
const char *calibrateUpright();    // standing upright, top edge of the matrix up
const char *calibrateFaceDown();   // lying on its face; computes and saves the mounting
void resetMount();                 // back to the default mounting from config.h
bool calibrated();                 // false = default mounting
void debugPrint();     // Rohwerte auf die serielle Konsole, um die Achsen festzulegen
}
