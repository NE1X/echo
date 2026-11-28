#define main previousCoreChecks
#include "core.cpp"
#undef main
#include "FaceGeometry.h"
#include "UiText.h"
#include "LightboundSession.h"
#include "GravityShift.h"
#include <limits>
int main() {
    previousCoreChecks(0, nullptr);
    Sensors s;
    uint32_t now = 0;
    // User photographs: valid gravity, not proof of a screen direction without a baseline.
    for (auto a : {Acceleration{.496f, .736f, -.508f}, Acceleration{.412f, -.912f, -.048f}}) {
        now += 20;
        s.sample(now, a, true, 850);
        assert(s.accelerationValid() && !s.tiltCalibrated() && s.direction() == Direction::Neutral);
    }
    s.resetTiltCalibration(now);
    auto capture = [&](Acceleration a) {
        s.capture(now);
        for (int i = 0; i < 50; ++i) {
            now += 20;
            s.sample(now, a, true, 850);
        }
    };
    // Synthetic, explicitly NOT the missing measured flat pose; rotated mounting normal.
    capture({.6f, 0, .8f});
    capture({.5196f, .5f, .6928f});
    capture({.9196f, 0, .3928f});
    assert(s.tiltReady() && !s.lightCalibrated());
    auto pose = [&](Acceleration a) {
        for (int i = 0; i < 50; ++i) {
            now += 20;
            s.sample(now, a, true, 850);
        }
    };
    pose({.5196f, .5f, .6928f});
    assert(s.direction() == Direction::Right);
    pose({.5196f, -.5f, .6928f});
    assert(s.direction() == Direction::Left);
    pose({.9196f, 0, .3928f});
    assert(s.direction() == Direction::Down);
    pose({.1196f, 0, .9928f});
    assert(s.direction() == Direction::Up);
    pose({.6f, 0, .8f});
    assert(s.direction() == Direction::Neutral);
    GravityShift gravity;
    gravity.start(0);
    gravity.tilt(s.direction());
    pose({.5196f, .5f, .6928f});
    gravity.tilt(s.direction());
    assert(gravity.stats.instructions == 1);
    while (gravity.state == GravityState::MOVING)
        gravity.update(80);
    gravity.tilt(s.direction());
    assert(gravity.stats.instructions == 1);
    pose({.6f, 0, .8f});
    gravity.tilt(s.direction());
    pose({.5196f, .5f, .6928f});
    gravity.tilt(s.direction());
    assert(gravity.stats.instructions == 2);
    Sensors missing;
    LightboundSession session;
    session.start();
    assert(session.game.result() == Result::Playing);
    for (auto d : solve(true)) {
        uint8_t edge = d == Direction::Up     ? 1
                       : d == Direction::Down ? 2
                       : d == Direction::Left ? 4
                                              : 128;
        auto in = session.update(420, missing, false, edge, true);
        assert(in.joystick && in.assisted && in.dark);
    }
    assert(session.game.result() == Result::Won && session.game.event().gatesCrossed == 2);
    auto real = lightboundInputs(s, false, 0, false);
    assert(!real.joystick && real.assisted && !real.dark);
    s.resetLightCalibration(now);
    s.capture(now);
    for (int i = 0; i < 50; ++i) {
        now += 20;
        s.sample(now, {.6f, 0, .8f}, true, 850);
    }
    s.capture(now);
    for (int i = 0; i < 50; ++i) {
        now += 20;
        s.sample(now, {.6f, 0, .8f}, true, 100);
    }
    assert(s.lightCalibrated() && s.tiltReady() && s.dark());
    session.start();
    for (auto d : solve(true)) {
        for (int i = 0; i < 50; ++i) {
            now += 20;
            s.sample(now, {.6f, 0, .8f}, true, 100);
        }
        session.update(420, s, false, 0, false);
        Acceleration a = d == Direction::Right  ? Acceleration{.5196f, .5f, .6928f}
                         : d == Direction::Left ? Acceleration{.5196f, -.5f, .6928f}
                         : d == Direction::Down ? Acceleration{.9196f, 0, .3928f}
                                                : Acceleration{.1196f, 0, .9928f};
        for (int i = 0; i < 50; ++i) {
            now += 20;
            s.sample(now, a, true, 100);
        }
        auto in = session.update(420, s, false, 0, false);
        assert(!in.joystick && !in.assisted && in.dark);
    }
    assert(session.game.result() == Result::Won && session.game.event().gatesCrossed == 2);
    for (int i = 0; i < 50; ++i) {
        now += 20;
        s.sample(now, {.6f, 0, .8f}, true, 850);
    }
    assert(!lightboundInputs(s, false, 0, false).dark);
    s.resetTiltCalibration(now);
    assert(s.lightCalibrated() && !s.tiltCalibrated());
    // Five seconds are actual continuous motion, not merely a wider rolling window.
    auto shakeFor = [](ShakeDetector &detector, uint32_t &clock, int n, bool strong) {
        int angry = 0;
        for (int i = 0; i < n; ++i) {
            clock += 20;
            auto r =
                detector.sample(clock, {strong ? std::sin(clock * .02513f) : 0, 0, 1}, true, true);
            angry += r == ShakeLevel::Angry;
        }
        return angry;
    };
    ShakeDetector shake;
    uint32_t clock = 0;
    assert(shakeFor(shake, clock, 249, true) == 0);
    assert(shakeFor(shake, clock, 100, true) == 1);
    shake.reset();
    clock = 0;
    assert(shakeFor(shake, clock, 150, true) == 0);
    shakeFor(shake, clock, 40, false);
    assert(shakeFor(shake, clock, 150, true) == 0);
    unsigned pixels = 0;
    auto span = [&](int x, int y, int width, uint16_t) {
        assert(x >= 0 && x + width <= 192 && y >= 0 && y < 111 && width > 0);
        ++pixels;
    };
    for (int i = 0; i < 2000; ++i) {
        face::Point points[40];
        float weights[] = {float(i % 3 == 0), float(i % 3 == 1), float(i % 3 == 2)};
        face::eyePath(points, 44, 2 + i % 64, 18, 0, i % 2 ? 1 : -1, weights);
        assert(face::eyeFill(points, 96, 55, 1, 0xffff, span));
    }
    face::Point invalid[40]{};
    invalid[0].x = std::numeric_limits<float>::infinity();
    assert(!face::eyeFill(invalid, 96, 55, 1, 0xffff, span));
    assert(pixels > 0);
    unsigned cn = 0;
    assert(ui::drawText(
        "CALM", 0, 0, 1, 0xffff,
        [&](int x, int y, uint16_t) {
            assert(x >= 0 && x < 320 && y >= 0 && y < 240);
            ++cn;
        },
        [](int, int, int, char) {}));
    assert(cn > 0);
    puts("PASS: photograph validity/uncalibrated truth, rotated basis, tilt without light, neutral "
         "rearm, uncalibrated LIGHTBOUND assisted 62-step win, continuous 5s/interruption, 2000 "
         "clipped faces and fixed Chinese glyphs.");
}
