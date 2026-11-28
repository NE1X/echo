#include "ShakeDetector.h"
#include <cmath>
namespace echo {
void ShakeDetector::reset() {
    *this = ShakeDetector{};
}
ShakeLevel ShakeDetector::sample(uint32_t now, Acceleration a, bool valid, bool home) {
    using namespace ShakeConfig;
    if (!home || !valid || !std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z)) {
        reset();
        return ShakeLevel::Idle;
    }
    if (!initialized_ || now - lastSample_ > 200) {
        reset();
        previous_ = a;
        lastSample_ = now;
        initialized_ = true;
        return ShakeLevel::Idle;
    }
    if (now - lastSample_ < 15)
        return ShakeLevel::Idle;
    Acceleration delta{a.x - previous_.x, a.y - previous_.y, a.z - previous_.z};
    previous_ = a;
    lastSample_ = now;
    metric_ = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);

    if (strongRun_ && now - strongLast_ > MaxStrongGapMs) {
        strongRun_ = false;
        strongRunCount_ = 0;
        strongCovered_ = 0;
    }
    if (metric_ > peakImpulse_)
        peakImpulse_ = metric_;
    if (metric_ >= ModerateDelta && now - lastEvent_ >= MinSpacingMs) {
        float dot = delta.x * lastImpulse_.x + delta.y * lastImpulse_.y + delta.z * lastImpulse_.z;
        if (haveImpulse_ && dot < ReverseDot) {
            const bool strongEvent = peakImpulse_ >= StrongDelta;
            history_[next_] = {now, strongEvent};
            if (strongEvent) {
                if (!strongRun_) {
                    strongRun_ = true;
                    strongStart_ = now;
                    strongRunCount_ = 0;
                    strongCovered_ = 0;
                } else {
                    uint32_t gap = now - strongLast_;
                    strongCovered_ += gap < CoverageCapMs ? gap : CoverageCapMs;
                }
                strongLast_ = now;
                if (strongRunCount_ < 65535)
                    ++strongRunCount_;
            }
            peakImpulse_ = metric_;
            next_ = (next_ + 1) % 40;
            lastEvent_ = now;
        }
        // Keep the last qualifying direction, rather than treating each sample as an event.
        lastImpulse_ = delta;
        haveImpulse_ = true;
    }
    uint8_t strong = 0;
    uint32_t oldest = 0, oldestStrong = 0, newest = WindowMs, newestStrong = WindowMs;
    events_ = 0;
    for (const auto &e : history_)
        if (e.at && now - e.at <= WindowMs) {
            ++events_;
            if (now - e.at < newest)
                newest = now - e.at;
            if (now - e.at > oldest)
                oldest = now - e.at;
            if (e.strong) {
                ++strong;
                if (now - e.at < newestStrong)
                    newestStrong = now - e.at;
                if (now - e.at > oldestStrong)
                    oldestStrong = now - e.at;
            }
        }
    if (!angry_ && (events_ < ModerateCount || now - lastEvent_ > RecentEventMs))
        level_ = ShakeLevel::Idle;
    if (angry_) {
        if (now - angrySince_ < AngryMs)
            return ShakeLevel::Idle;
        angry_ = false;
        level_ = ShakeLevel::Idle;
        lastReaction_ = now;
        haveReaction_ = true;
    }
    if (strong >= StrongCount && strongRun_ && strongRunCount_ >= RunStrongCount &&
        now - strongStart_ >= MinStrongMs &&
        uint64_t(strongCovered_) * 100 >= uint64_t(now - strongStart_) * CoveragePercent &&
        now - lastEvent_ <= RecentEventMs) {
        angry_ = true;
        angrySince_ = lastReaction_ = now;
        haveReaction_ = true;
        level_ = ShakeLevel::Angry;
        return ShakeLevel::Angry;
    } else if (events_ >= ModerateCount && oldest - newest >= MinModerateMs &&
               now - lastEvent_ <= RecentEventMs &&
               (!haveReaction_ || now - lastReaction_ >= CooldownMs)) {
        lastReaction_ = now;
        haveReaction_ = true;
        level_ = ShakeLevel::Shake;
        return ShakeLevel::Shake;
    }
    return ShakeLevel::Idle;
}
} // namespace echo
