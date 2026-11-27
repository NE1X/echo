#pragma once
#include "GravityView.h"
#include "EchoCore.h"
namespace echo {
class GravityApp {
  public:
    GravityApp(TFT_eSPI &lcd, ProgressStore &storage) : view_(lcd), store_(storage) {}
    void enter() {
        active = true;
        game.state = GravityState::LEVEL_SELECT;
        view_.invalidate();
    }
    void tick(uint32_t now, uint32_t dt, uint8_t keys, bool cHeld, const Sensors &sensors,
              Pet &pet);
    bool active = false;
    GravityShift game;

  private:
    GravityView view_;
    ProgressStore &store_;
    uint8_t selected_ = 0;
    uint32_t cSince_ = 0;
    bool resetHeld_ = false, saved_ = false, attempted_ = false;
    void start();
};
} // namespace echo
