#include "EchoCore.h"
#include "InputMode.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
using namespace echo;
int main() {
    Sensors s;
    uint32_t now = 0;
    auto samples = [&](Acceleration a, int light = 800, int n = 50) {
        while (n--) {
            now += 20;
            s.sample(now, a, true, light);
        }
    };
    auto capture = [&](Acceleration a, int light = 800) {
        s.capture(now);
        samples(a, light);
    };
    s.resetCalibration(now);
    samples({.6f, 0, .8f});
    assert(s.stage() == Calibration::Neutral && s.reading() == Reading::Waiting);
    capture({.6f, 0, .8f});
    assert(s.stage()==Calibration::Right);s.resetCalibration(now);
    s.capture(now);
    now += 2300;
    s.tick(now);
    assert(s.error() == CalibrationError::SamplingTimeout);
    s.capture(now);
    now += 320;
    s.sample(now, {}, false, 800);
    assert(s.error() == CalibrationError::ImuUnavailable);
    s.capture(now);
    for (int i = 0; i < 50; ++i) {
        now += 20;
        s.sample(now, {i % 2 ? .2f : 0, 0, 1}, true, 800);
    }
    assert(s.error() == CalibrationError::DeviceMoving);
    capture({0, 0, 1});
    assert(s.stage() == Calibration::Right);
    capture({.1f, 0, .995f});
    assert(s.error() == CalibrationError::TiltTooSmall);

    capture({0, -.5f, .866f});
    assert(s.stage() == Calibration::Down);
    capture({0, .5f, .866f});
    assert(s.error() == CalibrationError::WrongDirection);
    capture({.5f, 0, .866f});
    assert(s.stage() == Calibration::Bright);
    capture({0, 0, 1}, 800);
    capture({0, 0, 1}, 801);
    assert(s.error() == CalibrationError::LightContrastLow && s.stage() == Calibration::Covered);
    capture({0, 0, 1}, 100);
    assert(s.ready());
    for (int axis = 0; axis < 2; ++axis)
        for (int sign = -1; sign <= 1; sign += 2) {
            samples({0, 0, 1});
            for (int k = 0; k <= 50; ++k)
                samples(axis ? Acceleration{sign * k * .01f, 0, 1}
                             : Acceleration{0, -sign * k * .01f, 1},
                        800, 1);
            samples(axis ? Acceleration{sign * .5f, 0, .866f}
                         : Acceleration{0, -sign * .5f, .866f});
            assert(s.direction() == (axis ? (sign > 0 ? Direction::Down : Direction::Up)
                                          : (sign > 0 ? Direction::Right : Direction::Left)));
        }
    samples({0, 0, 1});
    assert(s.direction() == Direction::Neutral);
    s.sample(now + 20, {std::numeric_limits<float>::quiet_NaN(), 0, 1}, true, 800);
    assert(!s.ready() && s.direction() == Direction::Neutral);
    ShakeDetector detector;
    Pet pet;
    Sensors uncalibrated;
    int medium = 0, angry = 0;
    auto feed = [&](Acceleration a, bool home = true, bool valid = true) {
        now += 20;
        auto level = detector.sample(now, a, valid, home);
        if (level == ShakeLevel::Shake)
            ++medium;
        if (level == ShakeLevel::Angry)
            ++angry;
        pet.reactToShake(level, now);
        pet.update(now, uncalibrated);
    };
    for (int i = 0; i < 250; ++i)
        feed({.01f * std::sin(float(i)), 0, 1});
    assert(!medium && !angry);
    for (int i = 0; i < 200; ++i)
        feed({.7f * std::sin(i * .01f), 0, .8f});
    assert(!medium && !angry);
    feed({1.9f, 0, 1});
    feed({0, 0, 1});
    for (int i = 0; i < 200; ++i)
        feed({0, 0, 1});
    assert(!medium && !angry);
    for (int i = 0; i < 150; ++i)
        feed({(.45f * std::sin(i * .377f)), 0, 1});
    assert(medium >= 1 && medium <= 2 && !angry);
    detector.reset();
    medium = 0;
    for (int i = 0; i < 150; ++i)
        feed({(1.0f * std::sin(i * .503f)), 0, 1});
    assert(angry==0);
    for(int i=150;i<350;++i)feed({std::sin(i*.503f),0,1});
    assert(angry == 1 && pet.mood() == Mood::Angry);
    pet.setMood(Mood::Happy, now);
    assert(pet.mood() == Mood::Angry);
    for (int i = 0; i < 100; ++i)
        feed({0, 0, 1});
    assert(angry == 1 && pet.mood() == Mood::Angry);
    for (int i = 0; i < 400; ++i)
        feed({0, 0, 1});
    assert(pet.mood() != Mood::Angry);
    detector.reset();
    angry = medium = 0;
    for (int i = 0; i < 200; ++i)
        feed({(1.0f * std::sin(i * .503f)), 0, 1}, false);
    assert(!angry && !medium);
    feed({0, 0, 1});
    assert(!angry && !medium);
    feed({0, 0, 1}, true, false);
    feed({0, 0, 1});
    assert(detector.events() == 0);
    bool buttons = true;
    assert(!selectInputMode(buttons, InputMode::Tilt, false) && buttons);
    assert(selectInputMode(buttons, InputMode::Tilt, true) && !buttons);
    assert(selectInputMode(buttons, InputMode::Joystick, false) && buttons);
    puts("PASS: manual calibration, flat/ambiguous/small/wrong poses, timeout/retry, four slow "
         "tilts, light contrast, invalid IMU; quiet/pick-up/peak/noise/moderate/strong/rest/game "
         "isolation; anger hold/cooldown and input modes.");
}
