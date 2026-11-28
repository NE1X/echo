#include "EchoCore.h"
#include <algorithm>
#include <cmath>

namespace echo {
const char *moodName(Mood mood) {
    constexpr const char *Names[] = {"CALM", "HAPPY", "CURIOUS", "ANGRY", "SLEEPY", "SURPRISED"};
    return Names[static_cast<uint8_t>(mood)];
}

void Pet::interact(uint32_t now) {
    lastInteraction_ = now;
}
void Pet::setMood(Mood mood, uint32_t now) {
    if (shakeHeld_ && now - shakeSince_ < shakeDuration_)
        return;
    mood_ = mood;
    moodSince_ = now;
}
void Pet::reactToShake(ShakeLevel level, uint32_t now) {
    if (level == ShakeLevel::Idle)
        return;
    if (shakeHeld_ && mood_ == Mood::Angry && now - shakeSince_ < shakeDuration_)
        return;
    shakeHeld_ = true;
    shakeSince_ = now;
    shakeDuration_ = level == ShakeLevel::Angry ? ShakeConfig::AngryMs : 1700;
    mood_ = level == ShakeLevel::Angry ? Mood::Angry : Mood::Surprised;
    moodSince_ = lastInteraction_ = now;
}
const char *Pet::shakeMessage(uint32_t now) const {
    return shakeHeld_ && now - shakeSince_ < shakeDuration_
               ? (mood_ == Mood::Angry ? "Stop shaking me!" : "Whoa!")
               : "";
}

uint32_t Pet::randomWord() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return rng_;
}

void Pet::update(uint32_t now, const Sensors &sensors) {
    if (static_cast<int32_t>(now - blinkAt_) >= 0) {
        blinking_ = !blinking_;
        blinkAt_ = now + (blinking_ ? 170 : 2200 + randomWord() % 3800);
    }
    if (sensors.dark() && !darkBefore_)
        darkSince_ = now;
    darkBefore_ = sensors.dark();
    const bool held = shakeHeld_ && now - shakeSince_ < shakeDuration_;
    const bool released = shakeHeld_ && !held;
    if (released)
        shakeHeld_ = false;
    if (!held && (released || now - moodSince_ > 7000)) {
        const bool sleepy =
            now - lastInteraction_ > 75000 || (darkBefore_ && now - darkSince_ > 5000);
        mood_ = sleepy ? Mood::Sleepy
                       : (sensors.direction() != Direction::Neutral ? Mood::Curious : Mood::Calm);
    }
    if (static_cast<int32_t>(now - nextGaze_) >= 0) {
        wanderX_ = static_cast<int>(randomWord() % 9) - 4;
        wanderY_ = static_cast<int>(randomWord() % 5) - 2;
        nextGaze_ = now + 2200 + randomWord() % 2500;
    }
    const float targetX = std::max(-10.0f, std::min(10.0f, sensors.screenX() * 13 + wanderX_));
    const float targetY = std::max(-7.0f, std::min(7.0f, sensors.screenY() * 10 + wanderY_));
    gazeX_ += 0.15f * (targetX - gazeX_);
    gazeY_ += 0.15f * (targetY - gazeY_);
}

float Pet::openness(uint32_t now) const {
    if (!blinking_)
        return 1;
    const float progress = 1 - (blinkAt_ - now) / 170.0f;
    return std::max(0.09f, std::abs(2 * progress - 1));
}
} // namespace echo
