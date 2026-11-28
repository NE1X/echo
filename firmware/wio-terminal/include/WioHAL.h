#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include <LIS3DHTR.h>
#include "Sensors.h"
#include "DebouncedKey.h"

namespace echo {
enum Key : uint8_t { Up = 1, Down = 2, Back = 4, Confirm = 8, Interact = 16, Home = 32, Extra = 64, Right = 128 };

class WioHAL {
public:
    void begin();
    uint8_t buttons(uint32_t now);
    void pollSensors(uint32_t now, Sensors& sensors);
    bool aHeld() const {return buttons_[4].down;}
    bool cHeld() const {return buttons_[6].down;}
    bool upHeld() const {return buttons_[0].down;}
    bool downHeld() const {return buttons_[1].down;}
    TFT_eSPI lcd;

private:
    DebouncedKey buttons_[8];
    LIS3DHTR<TwoWire> imu_;
    Acceleration accel_{};
    uint8_t address_ = 0;
    uint32_t lastSample_ = 0, lastProbe_ = 0, lastAccel_ = 0;
    bool accelValid_ = false;
    void probe();
};
}
