#include "Lightbound.h"

namespace echo {
namespace {
// Ported verbatim from src/core/game.js (v0.2.0). The host check compares both maps.
constexpr char Map[Lightbound::Height][Lightbound::Width + 1] = {
    "################",
    "#S#........G..##",
    "#.###.#######.##",
    "#...#.#....G#.##",
    "###.#.#.###.#.##",
    "#.#...#.#...#.##",
    "#.#####.#.###.##",
    "#.......#.#...##",
    "#.#######.#.####",
    "#......E#.....##",
    "################",
    "################",
};

uint16_t countdown(uint16_t remaining, uint32_t dt) {
    return remaining > dt ? remaining - dt : 0;
}
}

constexpr Cell Lightbound::Start;

char Lightbound::tileAt(Cell cell) {
    if (cell.x < 0 || cell.y < 0 || cell.x >= Width || cell.y >= Height) return '#';
    return Map[cell.y][cell.x];
}

bool Lightbound::walkable(Cell cell, bool dark) {
    const char tile = tileAt(cell);
    return tile != '#' && (tile != 'G' || dark);
}

void Lightbound::start() {
    *this = Lightbound{};
    result_ = Result::Playing;
}

void Lightbound::update(uint32_t dt, bool dark) {
    if (result_ != Result::Playing) return;
    elapsedMs_ += dt;
    cooldownMs_ = countdown(cooldownMs_, dt);
    noticeMs_ = countdown(noticeMs_, dt);
    bumpMs_ = countdown(bumpMs_, dt);
    if (!dark && pendingGate_) {
        position_ = entry_;
        pendingGate_ = 0;
        notice_ = Notice::GateClosed;
        noticeMs_ = 2000;
    }
}

bool Lightbound::move(Direction direction, bool dark) {
    if (result_ != Result::Playing || cooldownMs_ || direction == Direction::Neutral) return false;
    Cell next = position_;
    switch (direction) {
        case Direction::Up: --next.y; break;
        case Direction::Down: ++next.y; break;
        case Direction::Left: --next.x; break;
        case Direction::Right: ++next.x; break;
        case Direction::Neutral: return false;
    }
    cooldownMs_ = StepMs;
    const char tile = tileAt(next);
    if (!walkable(next, dark)) {
        bumpMs_ = 180;
        if (tile == 'G') {
            notice_ = Notice::CoverSensor;
            noticeMs_ = 2000;
        }
        return false;
    }
    if (tile == 'G') {
        entry_ = position_;
        pendingGate_ = next.y == 1 ? 1 : 2;
    } else if (pendingGate_) {
        if (next != entry_) gates_ |= pendingGate_;
        pendingGate_ = 0;
    }
    position_ = next;
    ++moves_;
    if (tile == 'E') result_ = Result::Won;
    return true;
}

void Lightbound::pause() { if (result_ == Result::Playing) result_ = Result::Paused; }
void Lightbound::resume() { if (result_ == Result::Paused) result_ = Result::Playing; }
void Lightbound::abandon() {
    if (result_ == Result::Playing || result_ == Result::Paused) result_ = Result::Abandoned;
}

GameEvent Lightbound::event() const {
    uint8_t crossed = (gates_ & 1u) + ((gates_ >> 1) & 1u);
    return {0, elapsedMs_, moves_, result_, crossed};
}
}
