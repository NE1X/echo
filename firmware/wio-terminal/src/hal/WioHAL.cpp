#include "WioHAL.h"
#include "Config.h"
#include <cmath>

namespace echo {
namespace {
// Order matches the bits in Key. Remap here without changing application logic.
constexpr uint8_t Pins[] = { WIO_5S_UP, WIO_5S_DOWN, WIO_5S_LEFT, WIO_5S_PRESS,
                             WIO_KEY_A, WIO_KEY_B, WIO_KEY_C, WIO_5S_RIGHT };

bool isLis(uint8_t address) {
    Wire1.beginTransmission(address);
    Wire1.write(0x0f); // LIS3DH WHO_AM_I
    if (Wire1.endTransmission(false) != 0) return false;
    return Wire1.requestFrom(address, uint8_t(1)) == 1 && Wire1.read() == 0x33;
}
}

void WioHAL::begin() {
    lcd.begin();
    lcd.setRotation(LcdRotation);
    pinMode(LCD_BACKLIGHT, OUTPUT);
    digitalWrite(LCD_BACKLIGHT, HIGH);
    for (uint8_t pin : Pins) pinMode(pin, INPUT_PULLUP);
    pinMode(WIO_LIGHT, INPUT);
    analogReadResolution(10);
    Wire1.begin();
    probe();
}

void WioHAL::probe() {
    if (isLis(LIS3DHTR_DEFAULT_ADDRESS)) address_ = LIS3DHTR_DEFAULT_ADDRESS;
    else if (isLis(LIS3DHTR_ADDRESS_UPDATED)) address_ = LIS3DHTR_ADDRESS_UPDATED;
    else { address_ = 0; return; }
    imu_.begin(Wire1, address_);
    imu_.setFullScaleRange(LIS3DHTR_RANGE_2G);
    imu_.setOutputDataRate(LIS3DHTR_DATARATE_50HZ);
}

void WioHAL::pollSensors(uint32_t now, Sensors& sensors) {
    if (now - lastSample_ < SensorPeriodMs) return;
    lastSample_ = now;
    if (!address_ && now - lastProbe_ >= 1000) {
        lastProbe_ = now;
        probe();
    }
    if (address_ && imu_.available()) {
        imu_.getAcceleration(&accel_.x, &accel_.y, &accel_.z);
        const float length2 = accel_.x*accel_.x + accel_.y*accel_.y + accel_.z*accel_.z;
        accelValid_ = std::isfinite(length2) && length2 > 0.01f;
        lastAccel_ = now;
    }
    if (now - lastAccel_ > 200) accelValid_ = false;
    if (address_ && now - lastProbe_ >= 1000) {
        lastProbe_ = now;
        if (!isLis(address_)) { address_ = 0; accelValid_ = false; }
    }
    sensors.imuAvailable=address_!=0;
    sensors.sample(now, accel_, accelValid_, analogRead(WIO_LIGHT));
}

uint8_t WioHAL::buttons(uint32_t now) {
    uint8_t edges = 0;
    for (uint8_t i = 0; i < sizeof(Pins); ++i) {
        Button& button = buttons_[i];
        const bool pressed = digitalRead(Pins[i]) == LOW;
        if (button.raw != pressed) {
            button.raw = pressed;
            button.changed = now;
        }
        if (button.raw != button.down && now - button.changed >= 25) {
            button.down = button.raw;
            if (button.down) edges |= 1u << i;
        }
    }
    return edges;
}
}
