#pragma once
#include "Sensors.h"
namespace echo {
enum class ShakeLevel : uint8_t { Idle, Shake, Angry };
namespace ShakeConfig {
constexpr float ModerateDelta = 0.14f, StrongDelta = 0.32f, ReverseDot = -0.008f;
constexpr uint32_t WindowMs = 3000, MinSpacingMs = 80, MinModerateMs = 400, MinStrongMs = 5000;
constexpr uint32_t CooldownMs = 2500, AngryMs = 6500;
constexpr uint32_t MaxStrongGapMs = 350, CoverageCapMs = 200, RecentEventMs = 200;
constexpr uint16_t RunStrongCount = 20, CoveragePercent = 80;
constexpr uint8_t ModerateCount = 4, StrongCount = 10;
} // namespace ShakeConfig
class ShakeDetector {
  public:
    ShakeLevel sample(uint32_t now, Acceleration a, bool valid, bool home);
    void reset();
    float metric() const {
        return metric_;
    }
    uint8_t events() const {
        return events_;
    }
    ShakeLevel level() const {
        return level_;
    }

  private:
    struct Event {
        uint32_t at;
        bool strong;
    };
    Event history_[40]{};
    uint8_t next_ = 0, events_ = 0;
    Acceleration previous_{}, lastImpulse_{};
    bool initialized_ = false, haveImpulse_ = false, haveReaction_ = false;
    uint32_t lastSample_ = 0, lastEvent_ = 0, lastReaction_ = 0, angrySince_ = 0;
    bool angry_ = false, strongRun_ = false;
    uint32_t strongStart_ = 0, strongLast_ = 0, strongCovered_ = 0;
    uint16_t strongRunCount_ = 0;
    float metric_ = 0, peakImpulse_ = 0;
    ShakeLevel level_ = ShakeLevel::Idle;
};
} // namespace echo
