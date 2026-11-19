#include "Lightbound.h"
#include "Sensors.h"
#include "EchoCore.h"
#include "CloudClient.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <queue>
#include <vector>

using namespace echo;
constexpr Direction Directions[] = {Direction::Up, Direction::Down, Direction::Left, Direction::Right};
constexpr Cell Offsets[] = {{0,-1},{0,1},{-1,0},{1,0}};

std::vector<Direction> solve(bool dark) {
    struct Step { Cell cell; std::vector<Direction> directions; };
    std::queue<Step> queue;
    queue.push({Lightbound::Start, {}});
    bool seen[Lightbound::Height][Lightbound::Width]{};
    seen[1][1] = true;
    while (!queue.empty()) {
        const Step from = queue.front();
        queue.pop();
        if (Lightbound::tileAt(from.cell) == 'E') return from.directions;
        for (int d = 0; d < 4; ++d) {
            const Cell next{static_cast<int8_t>(from.cell.x + Offsets[d].x),
                            static_cast<int8_t>(from.cell.y + Offsets[d].y)};
            if (!Lightbound::walkable(next, dark) || seen[next.y][next.x]) continue;
            seen[next.y][next.x] = true;
            auto path = from.directions;
            path.push_back(Directions[d]);
            queue.push({next, path});
        }
    }
    return {};
}

void testGame() {
    assert(solve(false).empty());
    const auto route = solve(true);
    assert(route.size() == 62);
    Lightbound game;
    game.start();
    assert(!game.move(Direction::Right, false));
    assert(!game.move(route.front(), true)); // blocked moves also consume cooldown
    for (Direction step : route) {
        game.update(Lightbound::StepMs, true);
        assert(game.move(step, true));
    }
    const GameEvent win = game.event();
    assert(win.result == Result::Won && win.gatesCrossed == 2 && win.shadow_gate_used());
    assert(win.movement_count == 62 && win.duration_ms == 62 * 420);
    game.update(9000, false);
    assert(game.event().duration_ms == win.duration_ms);
    game.start();
    for (Direction step : route) {
        game.update(420, true);
        const Cell entry = game.position();
        assert(game.move(step, true));
        if (Lightbound::tileAt(game.position()) != 'G') continue;
        assert(game.event().gatesCrossed == 0);
        game.update(420, false);
        assert(game.position() == entry && game.notice() == Notice::GateClosed);
        assert(!game.move(step, false) && game.notice() == Notice::CoverSensor);
        assert(game.event().gatesCrossed == 0);
        break;
    }
    game.pause();
    const auto elapsed = game.elapsed();
    game.update(1234, false);
    assert(game.elapsed() == elapsed);
    game.resume();
    game.abandon();
    assert(game.event().result == Result::Abandoned);
    EventLog log;
    for (int i = 0; i < 10; ++i) log.append(win);
    assert(log.size() == 8 && log.recent()->sequence == 10 && log.recent(7)->sequence == 3);
}

void testCalibration() {
    Sensors sensors;
    uint32_t now = 0;
    const Acceleration neutral{0,0,1}, right{0,-.5f,.866f}, down{.5f,0,.866f};
    auto samples = [&](Acceleration a, uint16_t light, int n = 45) {
        while (n--) { now += 20; sensors.sample(now, a, true, light); }
    };
    const auto capture = [&](Acceleration a, uint16_t light) {
        sensors.capture(now);
        samples(a, light);
    };
    sensors.resetCalibration(now);
    samples(neutral, 150);
    assert(sensors.stage() == Calibration::Right);
    capture(right, 150);
    assert(sensors.stage() == Calibration::Down);
    capture(right, 150); // cannot reuse the screen-right axis for screen-down
    assert(sensors.reading() == Reading::Retry && sensors.stage() == Calibration::Down);
    capture(down, 150);
    assert(sensors.stage() == Calibration::Bright);
    capture(neutral, 150);
    capture(neutral, 160); // insufficient contrast
    assert(sensors.reading() == Reading::Retry && sensors.stage() == Calibration::Bright);
    capture(neutral, 150);
    capture(neutral, 850); // inverted ADC polarity must work too
    assert(sensors.ready() && sensors.dark());
    samples(neutral, 550); // 429/1000: hysteresis retains prior dark state
    assert(sensors.dark());
    samples(neutral, 150);
    assert(!sensors.dark());
    samples(neutral, 550);
    assert(!sensors.dark());
    samples(right, 150, 2);
    assert(sensors.direction() == Direction::Neutral);
    samples(right, 150);
    assert(sensors.direction() == Direction::Right);
    samples(down, 150);
    assert(sensors.direction() == Direction::Down);
    samples(neutral, 150);
    assert(sensors.direction() == Direction::Neutral);
    sensors.sample(now + 20, {}, false, 150);
    assert(!sensors.ready() && sensors.direction() == Direction::Neutral);
}

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--map") == 0) {
        for (int8_t y = 0; y < Lightbound::Height; ++y) {
            for (int8_t x = 0; x < Lightbound::Width; ++x) std::cout << Lightbound::tileAt({x,y});
            std::cout << '\n';
        }
        return 0;
    }
    testGame();
    testCalibration();
    Pet pet;
    for (uint8_t i = 0; i < static_cast<uint8_t>(Mood::Count); ++i) {
        pet.setMood(static_cast<Mood>(i), 0);
        assert(*moodName(pet.mood()));
    }
    OfflineCloudClient client;
    assert(client.state() == NetworkState::Offline && !client.uploadGame({}));
    std::cout << "Host checks passed: 62 moves, both gates, timer, calibration, hysteresis, log, moods and offline transport.\n";
}
