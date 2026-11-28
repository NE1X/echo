#include "Sensors.h"
#include "Config.h"
#include <algorithm>
#include <cmath>

namespace echo {
const char *calibrationErrorName(CalibrationError error) {
    const char *names[] = {"READY TO CAPTURE",   "IMU UNAVAILABLE",  "DEVICE MOVING",
                           "TILT TOO SMALL",     "WRONG DIRECTION",  "AXIS CONFLICT",
                           "LIGHT CONTRAST LOW", "SAMPLING TIMEOUT", "LAY SCREEN FLAT"};
    return names[static_cast<uint8_t>(error)];
}
void Sensors::tick(uint32_t now) {
    if (reading_ == Reading::Sampling && now - captureStart_ > 2200)
        fail(CalibrationError::SamplingTimeout);
}
void Sensors::resetCalibration(uint32_t now) {
    tiltCalibrated_ = lightCalibrated_ = tiltOnly_ = false;
    stage_ = Calibration::Neutral;
    dark_ = false;
    direction_ = candidate_ = Direction::Neutral;
    bright_ = covered_ = lightLevel_ = 0;
    reading_ = Reading::Waiting;
    error_ = CalibrationError::None;
    count_ = 0;
    captureStart_ = now;
    x_ = y_ = 0;
}

void Sensors::resetTiltCalibration(uint32_t now) {
    const bool light = lightCalibrated_;
    const uint16_t b = bright_, c = covered_;
    resetCalibration(now);
    lightCalibrated_ = light;
    bright_ = b;
    covered_ = c;
    tiltOnly_ = true;
}
void Sensors::resetLightCalibration(uint32_t now) {
    stage_ = Calibration::Bright;
    reading_ = Reading::Waiting;
    count_ = 0;
    error_ = CalibrationError::None;
    captureStart_ = now;
    lightCalibrated_ = false;
}
void Sensors::capture(uint32_t now) {
    if (stage_ == Calibration::Idle || stage_ == Calibration::Done)
        return;
    error_ = CalibrationError::None;
    reading_ = Reading::Sampling;
    lastCaptureSample_ = now;
    captureStart_ = now;
    count_ = 0;
    for (unsigned i = 0; i < 4; ++i) {
        sum_[i] = 0;
        lo_[i] = 4096;
        hi_[i] = -4096;
    }
}

void Sensors::sample(uint32_t now, Acceleration accel, bool valid, uint16_t light) {
    ++sequence;
    valid = valid && std::isfinite(accel.x) && std::isfinite(accel.y) && std::isfinite(accel.z);
    if (valid) {
        float g = accel.x * accel.x + accel.y * accel.y + accel.z * accel.z;
        valid = g > 0.01f && g < 13;
    }
    tick(now);
    rawLight = light;
    raw = valid ? accel : Acceleration{};
    accelOk = valid;
    if (!initialized_ && valid) {
        initialized_ = true;
        filter_ = accel;
        lightFilter_ = light;
    }
    lightFilter_ += 0.23f * (light - lightFilter_);
    if (valid) {
        filter_.x += 0.24f * (accel.x - filter_.x);
        filter_.y += 0.24f * (accel.y - filter_.y);
        filter_.z += 0.24f * (accel.z - filter_.z);
    }
    if (reading_ == Reading::Sampling && now - captureStart_ >= 300 &&
        now - lastCaptureSample_ >= 15) {
        lastCaptureSample_ = now;
        const bool measuringLight = stage_ == Calibration::Bright || stage_ == Calibration::Covered;
        if (!measuringLight && !valid) {
            fail(CalibrationError::ImuUnavailable);
        } else {
            const float values[] = {accel.x, accel.y, accel.z, static_cast<float>(light)};
            for (unsigned i = 0; i < 4; ++i) {
                sum_[i] += values[i];
                lo_[i] = std::min(lo_[i], values[i]);
                hi_[i] = std::max(hi_[i], values[i]);
            }
            if (++count_ == 25)
                finishCapture();
        }
    }
    Acceleration delta{filter_.x - zero_.x, filter_.y - zero_.y, filter_.z - zero_.z};
    x_ =
        valid && tiltCalibrated_ ? delta.x * right_.x + delta.y * right_.y + delta.z * right_.z : 0;
    y_ = valid && tiltCalibrated_ ? delta.x * down_.x + delta.y * down_.y + delta.z * down_.z : 0;
    if (lightCalibrated_ && std::abs(int(bright_) - int(covered_)) >= MinimumLightSpan) {
        const float scaled = (lightFilter_ - covered_) * 1000 / (int(bright_) - int(covered_));
        lightLevel_ = static_cast<uint16_t>(std::max(0.0f, std::min(1000.0f, scaled)));
        if (lightLevel_ < DarkBelow)
            dark_ = true;
        else if (lightLevel_ > LightAbove)
            dark_ = false;
    }
    updateDirection(now);
}

void Sensors::finishCapture() {
    const bool lightStage = stage_ == Calibration::Bright || stage_ == Calibration::Covered;
    const float average[] = {sum_[0] / count_, sum_[1] / count_, sum_[2] / count_,
                             sum_[3] / count_};
    if (lightStage) {
        if (hi_[3] - lo_[3] > 32) {
            fail(CalibrationError::DeviceMoving);
            return;
        }
        const uint16_t level = static_cast<uint16_t>(average[3] + 0.5f);
        if (stage_ == Calibration::Bright) {
            bright_ = level;
            stage_ = Calibration::Covered;
        } else if (std::abs(int(bright_) - int(level)) >= MinimumLightSpan) {
            covered_ = level;
            lightCalibrated_ = true;
            stage_ = Calibration::Done;
        } else {
            fail(CalibrationError::LightContrastLow);
            return;
        }
    } else {
        const float length2 =
            average[0] * average[0] + average[1] * average[1] + average[2] * average[2];
        if (hi_[0] - lo_[0] > 0.11f || hi_[1] - lo_[1] > 0.11f || hi_[2] - lo_[2] > 0.11f ||
            length2 < 0.65f || length2 > 1.44f) {
            fail(CalibrationError::DeviceMoving);
            return;
        }
        if (stage_ == Calibration::Neutral) {
            // The user confirms screen-up flat. No assumption that the IMU normal is Z.
            zero_ = {average[0], average[1], average[2]};
            const float len = std::sqrt(length2);
            normal_ = {zero_.x / len, zero_.y / len, zero_.z / len};
            stage_ = Calibration::Right;
        } else {
            Acceleration d{average[0] - zero_.x, average[1] - zero_.y, average[2] - zero_.z};
            float dot = d.x * normal_.x + d.y * normal_.y + d.z * normal_.z;
            d = {d.x - dot * normal_.x, d.y - dot * normal_.y, d.z - dot * normal_.z};
            float length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (!std::isfinite(length) || length < .25f) {
                fail(CalibrationError::TiltTooSmall);
                return;
            }
            if (stage_ == Calibration::Right) {
                right_ = {d.x / length, d.y / length, d.z / length};
                stage_ = Calibration::Down;
            } else {
                float cross = d.x * right_.x + d.y * right_.y + d.z * right_.z;
                if (std::abs(cross) > length * .55f) {
                    fail(cross < 0 ? CalibrationError::WrongDirection
                                   : CalibrationError::AxisConflict);
                    return;
                }
                d = {d.x - cross * right_.x, d.y - cross * right_.y, d.z - cross * right_.z};
                length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                if (!std::isfinite(length) || length < .25f) {
                    fail(CalibrationError::AxisConflict);
                    return;
                }
                down_ = {d.x / length, d.y / length, d.z / length};
                tiltCalibrated_ = true;
                stage_ = tiltOnly_ ? Calibration::Done : Calibration::Bright;
            }
        }
    }
    reading_ = Reading::Waiting;
    if (stage_ != Calibration::Done)
        count_ = 0;
    error_ = CalibrationError::None;
}

void Sensors::updateDirection(uint32_t now) {
    if (!tiltReady()) {
        direction_ = candidate_ = Direction::Neutral;
        return;
    }
    Direction wanted = Direction::Neutral;
    if (std::max(std::abs(x_), std::abs(y_)) >= TiltEnterG) {
        wanted = std::abs(x_) > std::abs(y_) ? (x_ > 0 ? Direction::Right : Direction::Left)
                                             : (y_ > 0 ? Direction::Down : Direction::Up);
    }
    const bool retaining = (direction_ == Direction::Right && x_ >= TiltReleaseG) ||
                           (direction_ == Direction::Left && x_ <= -TiltReleaseG) ||
                           (direction_ == Direction::Down && y_ >= TiltReleaseG) ||
                           (direction_ == Direction::Up && y_ <= -TiltReleaseG);
    if (wanted == Direction::Neutral && retaining)
        wanted = direction_;
    if (!retaining)
        direction_ = Direction::Neutral;
    if (wanted != candidate_) {
        candidate_ = wanted;
        candidateSince_ = now;
    }
    if (now - candidateSince_ >= TiltDwellMs)
        direction_ = candidate_;
}
} // namespace echo
