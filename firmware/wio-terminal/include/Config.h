#pragma once
#include <stdint.h>

namespace echo {
constexpr char PetName[] = "ECHO";
constexpr char Revision[] = "0.4.2";
constexpr uint8_t LcdRotation = 3;
constexpr uint16_t SensorPeriodMs = 20;
constexpr float TiltEnterG = 0.23f;
constexpr float TiltReleaseG = 0.15f;
constexpr uint16_t TiltDwellMs = 90;
constexpr uint16_t DarkBelow = 350;
constexpr uint16_t LightAbove = 550;
constexpr uint16_t MinimumLightSpan = 40;
}
