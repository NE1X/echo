#pragma once
#include "Sensors.h"
namespace echo {
struct DeviceInputs {
    Direction direction;
    bool dark, assisted, joystick;
};
inline DeviceInputs lightboundInputs(const Sensors &sensors, bool buttonsOnly, uint8_t edges,
                                     bool holdA) {
    DeviceInputs in{Direction::Neutral, holdA || (sensors.lightCalibrated() && sensors.dark()),
                    holdA || !sensors.lightCalibrated(), buttonsOnly || !sensors.tiltReady()};
    if (in.joystick)
        in.direction = (edges & 1)     ? Direction::Up
                       : (edges & 2)   ? Direction::Down
                       : (edges & 4)   ? Direction::Left
                       : (edges & 128) ? Direction::Right
                                       : Direction::Neutral;
    else
        in.direction = sensors.direction();
    return in;
}
} // namespace echo
