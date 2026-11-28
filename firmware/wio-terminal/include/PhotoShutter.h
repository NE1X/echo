#pragma once
#include <stdint.h>

namespace echo {
// The sink uses duration-limited hardware tones. Even if an LCD transfer
// delays tick(), the buzzer cannot continue playing indefinitely.
class PhotoShutter {
  public:
    template <class Sink> void start(uint32_t now, Sink &sink) {
        started_ = now;
        stage_ = High;
        sink(2250, 32);
    }

    template <class Sink> void tick(uint32_t now, Sink &sink) {
        if (stage_ == Silent)
            return;
        const uint32_t elapsed = now - started_;
        if (elapsed >= 86)
            stop(sink);
        else if (elapsed >= 38 && stage_ == High) {
            stage_ = Low;
            sink(1600, 86 - elapsed);
        }
    }

    template <class Sink> void stop(Sink &sink) {
        if (stage_ == Silent)
            return;
        stage_ = Silent;
        sink(0, 0);
    }

  private:
    enum Stage : uint8_t { Silent, High, Low };
    Stage stage_ = Silent;
    uint32_t started_ = 0;
};
} // namespace echo
