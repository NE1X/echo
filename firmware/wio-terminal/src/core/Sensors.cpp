#include "Sensors.h"
#include "Config.h"
#include <algorithm>
#include <cmath>

namespace echo {
void Sensors::resetCalibration(uint32_t now) {
    stage_ = Calibration::Neutral;
    dark_ = false;
    direction_ = candidate_ = Direction::Neutral;
    bright_ = covered_ = lightLevel_ = 0;
    capture(now);
}

void Sensors::capture(uint32_t now) {
    if (stage_ == Calibration::Idle || stage_ == Calibration::Done) return;
    reading_ = Reading::Sampling;
    captureStart_ = now;
    count_ = 0;
    for (unsigned i = 0; i < 4; ++i) {
        sum_[i] = 0;
        lo_[i] = 4096;
        hi_[i] = -4096;
    }
}

void Sensors::sample(uint32_t now, Acceleration accel, bool valid, uint16_t light) {
    rawLight = light;
    raw = accel;
    accelOk = valid;
    if (!initialized_) {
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
    if (reading_ == Reading::Sampling && now - captureStart_ >= 300) {
        const bool measuringLight = stage_ == Calibration::Bright || stage_ == Calibration::Covered;
        if (!measuringLight && !valid) {
            reading_ = Reading::Retry;
        } else {
            const float values[] = {accel.x, accel.y, accel.z, static_cast<float>(light)};
            for (unsigned i = 0; i < 4; ++i) {
                sum_[i] += values[i];
                lo_[i] = std::min(lo_[i], values[i]);
                hi_[i] = std::max(hi_[i], values[i]);
            }
            if (++count_ == 25) finishCapture();
        }
    }
    const float axes[] = {filter_.x - zero_.x, filter_.y - zero_.y, filter_.z - zero_.z};
    x_ = valid ? xSign_ * axes[xAxis_] : 0;
    y_ = valid ? ySign_ * axes[yAxis_] : 0;
    if (stage_ == Calibration::Done) {
        const float scaled = (lightFilter_ - covered_) * 1000 / (int(bright_) - int(covered_));
        lightLevel_ = static_cast<uint16_t>(std::max(0.0f, std::min(1000.0f, scaled)));
        if (lightLevel_ < DarkBelow) dark_ = true;
        else if (lightLevel_ > LightAbove) dark_ = false;
    }
    updateDirection(now);
}

void Sensors::finishCapture() {
    const bool lightStage = stage_ == Calibration::Bright || stage_ == Calibration::Covered;
    const float average[] = {sum_[0] / count_, sum_[1] / count_, sum_[2] / count_, sum_[3] / count_};
    if (lightStage) {
        if (hi_[3] - lo_[3] > 32) {
            reading_ = Reading::Retry;
            return;
        }
        const uint16_t level = static_cast<uint16_t>(average[3] + 0.5f);
        if (stage_ == Calibration::Bright) {
            bright_ = level;
            stage_ = Calibration::Covered;
        } else if (std::abs(int(bright_) - int(level)) >= MinimumLightSpan) {
            covered_ = level;
            stage_ = Calibration::Done;
        } else {
            stage_ = Calibration::Bright;
            reading_ = Reading::Retry;
            return;
        }
    } else {
        const float length2 = average[0]*average[0] + average[1]*average[1] + average[2]*average[2];
        if (hi_[0]-lo_[0] > 0.11f || hi_[1]-lo_[1] > 0.11f || hi_[2]-lo_[2] > 0.11f ||
            length2 < 0.65f || length2 > 1.44f) {
            reading_ = Reading::Retry;
            return;
        }
        if (stage_ == Calibration::Neutral) {
            zero_ = {average[0], average[1], average[2]};
            stage_ = Calibration::Right;
        } else {
            const float delta[] = {average[0]-zero_.x, average[1]-zero_.y, average[2]-zero_.z};
            // In the neutral screen-up pose the gravity axis is not an input axis.
            const float neutral[] = {std::abs(zero_.x), std::abs(zero_.y), std::abs(zero_.z)};
            const uint8_t normal = std::max_element(neutral, neutral + 3) - neutral;
            int axis = -1;
            for (uint8_t i = 0; i < 3; ++i)
                if (i != normal && (axis < 0 || std::abs(delta[i]) > std::abs(delta[axis]))) axis = i;
            if (std::abs(delta[axis]) < 0.25f || (stage_ == Calibration::Down && axis == xAxis_)) {
                reading_ = Reading::Retry;
                return;
            }
            const int8_t sign = delta[axis] > 0 ? 1 : -1;
            if (stage_ == Calibration::Right) {
                xAxis_ = axis;
                xSign_ = sign;
                stage_ = Calibration::Down;
            } else {
                yAxis_ = axis;
                ySign_ = sign;
                stage_ = Calibration::Bright;
            }
        }
    }
    reading_ = Reading::Waiting;
}

void Sensors::updateDirection(uint32_t now) {
    if (!ready()) {
        direction_ = candidate_ = Direction::Neutral;
        return;
    }
    Direction wanted = Direction::Neutral;
    if (std::max(std::abs(x_), std::abs(y_)) >= TiltEnterG) {
        wanted = std::abs(x_) > std::abs(y_) ?
            (x_ > 0 ? Direction::Right : Direction::Left) :
            (y_ > 0 ? Direction::Down : Direction::Up);
    }
    const bool retaining =
        (direction_ == Direction::Right && x_ >= TiltReleaseG) ||
        (direction_ == Direction::Left && x_ <= -TiltReleaseG) ||
        (direction_ == Direction::Down && y_ >= TiltReleaseG) ||
        (direction_ == Direction::Up && y_ <= -TiltReleaseG);
    if (wanted == Direction::Neutral && retaining) wanted = direction_;
    if (!retaining) direction_ = Direction::Neutral;
    if (wanted != candidate_) {
        candidate_ = wanted;
        candidateSince_ = now;
    }
    if (now - candidateSince_ >= TiltDwellMs) direction_ = candidate_;
}
}
