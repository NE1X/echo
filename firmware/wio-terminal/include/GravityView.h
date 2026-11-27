#pragma once
#include "WioHAL.h"
#include "GravityShift.h"
#include "ProgressStore.h"
namespace echo {
class GravityView {
  public:
    explicit GravityView(TFT_eSPI &lcd) : lcd_(lcd) {}
    void draw(uint32_t now, const GravityShift &game, const ProgressStore &store, uint8_t selected,
              bool saved);
    void invalidate() {
        fresh_ = true;
    }

  private:
    TFT_eSPI &lcd_;
    GravityState last_ = GravityState::HOME;
    GravityPosition previous_;
    uint8_t selection_ = 255;
    uint32_t frame_ = 0;
    bool fresh_ = true;
    void tile(uint8_t cell, const GravityShift &game, uint32_t now);
    void label(int x, int y, const char *s, uint16_t color, uint8_t size = 1);
};
} // namespace echo
