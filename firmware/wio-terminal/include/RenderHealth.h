#pragma once
#include <stdint.h>

namespace echo {
enum class RenderMode { Normal, Degraded, Recovery };
enum class RenderFault { None, Slow, Geometry, Allocation };

class RenderHealth {
  public:
    RenderMode mode() const {
        return mode_;
    }
    RenderFault fault() const {
        return fault_;
    }
    bool lightweight() const {
        return mode_ == RenderMode::Degraded;
    }
    uint32_t interval() const {
        return mode_ == RenderMode::Normal && !slow_ ? 75 : 125;
    }

    void prepare(uint32_t now) {
        if (lightweight() && fault_ != RenderFault::Allocation && now - since_ >= 2500) {
            mode_ = RenderMode::Recovery;
            good_ = 0;
        }
    }

    void record(uint32_t now, uint32_t us) {
        if (lightweight())
            return;
        if (us > 50000) {
            if (++slow_ >= 3)
                degrade(now, RenderFault::Slow);
            good_ = 0;
        } else {
            slow_ = 0;
            if (mode_ == RenderMode::Recovery && ++good_ >= 4) {
                mode_ = RenderMode::Normal;
                fault_ = RenderFault::None;
            }
        }
    }

    void degrade(uint32_t now, RenderFault why) {
        mode_ = RenderMode::Degraded;
        fault_ = why;
        since_ = now;
        slow_ = good_ = 0;
    }

  private:
    RenderMode mode_ = RenderMode::Normal;
    RenderFault fault_ = RenderFault::None;
    uint32_t since_ = 0;
    uint8_t slow_ = 0, good_ = 0;
};
} // namespace echo
