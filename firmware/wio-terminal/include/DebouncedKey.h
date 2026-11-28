#pragma once
#include <stdint.h>

namespace echo {
struct DebouncedKey {
    bool down = false;

    bool update(bool pressed, uint32_t now) {
        if (raw_ != pressed) {
            raw_ = pressed;
            changed_ = now;
        }
        if (raw_ == down || now - changed_ < 25)
            return false;
        down = raw_;
        return down;
    }

  private:
    bool raw_ = false;
    uint32_t changed_ = 0;
};
} // namespace echo
