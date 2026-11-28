#pragma once
#include "DeviceInputs.h"
namespace echo {
class LightboundSession {
  public:
    Lightbound game;
    void start() {
        game.start();
        neutral_ = false;
    }
    DeviceInputs update(uint32_t dt, const Sensors &sensors, bool buttonsOnly, uint8_t edges,
                        bool holdA) {
        auto in = lightboundInputs(sensors, buttonsOnly, edges, holdA);
        game.update(dt, in.dark);
        if (!sensors.tiltReady())
            neutral_ = false;
        if (sensors.tiltReady() && sensors.direction() == Direction::Neutral)
            neutral_ = true;
        if (in.joystick || neutral_)
            game.move(in.direction, in.dark);
        return in;
    }

  private:
    bool neutral_ = false;
};
} // namespace echo
