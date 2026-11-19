#pragma once
#include "Lightbound.h"

namespace echo {
struct Acceleration { float x, y, z; };
enum class Calibration : uint8_t { Idle, Neutral, Right, Down, Bright, Covered, Done };
enum class Reading : uint8_t { Waiting, Sampling, Retry };

class Sensors {
public:
    void resetCalibration(uint32_t now);
    void capture(uint32_t now);
    void sample(uint32_t now, Acceleration accel, bool accelOk, uint16_t light);
    Direction direction() const { return direction_; }
    Calibration stage() const { return stage_; }
    Reading reading() const { return reading_; }
    bool ready() const { return stage_ == Calibration::Done && accelOk; }
    bool dark() const { return dark_; }
    float screenX() const { return x_; }
    float screenY() const { return y_; }
    uint16_t lightLevel() const { return lightLevel_; }
    uint16_t brightReference() const { return bright_; }
    uint16_t coveredReference() const { return covered_; }
    Acceleration raw{};
    bool accelOk = false;
    uint16_t rawLight = 0;

private:
    void finishCapture();
    void updateDirection(uint32_t now);
    Calibration stage_ = Calibration::Idle;
    Reading reading_ = Reading::Waiting;
    Acceleration zero_{}, filter_{};
    float sum_[4]{}, lo_[4]{}, hi_[4]{};
    float x_ = 0, y_ = 0, lightFilter_ = 0;
    uint8_t count_ = 0, xAxis_ = 0, yAxis_ = 1;
    int8_t xSign_ = 1, ySign_ = 1;
    uint16_t bright_ = 0, covered_ = 0, lightLevel_ = 0;
    bool dark_ = false, initialized_ = false;
    Direction candidate_ = Direction::Neutral, direction_ = Direction::Neutral;
    uint32_t captureStart_ = 0, candidateSince_ = 0;
};
}
