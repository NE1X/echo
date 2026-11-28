#pragma once
namespace echo {
enum class InputMode { Tilt, Joystick };
inline bool selectInputMode(bool &buttonsOnly, InputMode mode, bool tiltReady) {
    if (mode == InputMode::Tilt && !tiltReady)
        return false;
    buttonsOnly = mode == InputMode::Joystick;
    return true;
}
} // namespace echo
