#pragma once
#include "Sensors.h"
#include "ShakeDetector.h"

namespace echo {
enum class Mood : uint8_t { Calm, Happy, Curious, Angry, Sleepy, Surprised, Count };
const char *moodName(Mood mood);

class Pet {
  public:
    void interact(uint32_t now);
    void setMood(Mood mood, uint32_t now);
    void update(uint32_t now, const Sensors &sensors);
    void reactToShake(ShakeLevel level, uint32_t now);
    void clearShake() {
        if (shakeHeld_)
            mood_ = Mood::Calm;
        shakeHeld_ = false;
    }
    const char *shakeMessage(uint32_t now) const;
    Mood mood() const {
        return mood_;
    }
    float openness(uint32_t now) const;
    float gazeX() const {
        return gazeX_;
    }
    float gazeY() const {
        return gazeY_;
    }

  private:
    Mood mood_ = Mood::Calm;
    uint32_t lastInteraction_ = 0, moodSince_ = 0, blinkAt_ = 2300;
    uint32_t darkSince_ = 0, nextGaze_ = 2000, rng_ = 83119;
    float gazeX_ = 0, gazeY_ = 0, wanderX_ = 0, wanderY_ = 0;
    bool darkBefore_ = false, blinking_ = false;
    uint32_t randomWord();
    bool shakeHeld_ = false;
    uint32_t shakeSince_ = 0, shakeDuration_ = 0;
};
} // namespace echo
