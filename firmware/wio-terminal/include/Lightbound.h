#pragma once
#include <stdint.h>

namespace echo {
enum class Direction : uint8_t { Neutral, Up, Down, Left, Right };
enum class Result : uint8_t { Ready, Playing, Paused, Won, Abandoned };
enum class Notice : uint8_t { None, CoverSensor, GateClosed };

struct Cell {
    int8_t x, y;
    bool operator==(Cell other) const { return x == other.x && y == other.y; }
    bool operator!=(Cell other) const { return !(*this == other); }
};

struct GameEvent {
    uint32_t sequence, duration_ms, movement_count;
    Result result;
    uint8_t gatesCrossed;
    bool shadow_gate_used() const { return gatesCrossed > 0; }
};

class Lightbound {
public:
    static constexpr uint8_t Width = 16, Height = 12, TileSize = 20;
    static constexpr uint16_t StepMs = 420;
    static constexpr Cell Start{1, 1};
    static char tileAt(Cell cell);
    static bool walkable(Cell cell, bool dark);

    void start();
    void update(uint32_t elapsedMs, bool dark);
    bool move(Direction direction, bool dark);
    void pause();
    void resume();
    void abandon();
    GameEvent event() const;
    Cell position() const { return position_; }
    Result result() const { return result_; }
    Notice notice() const { return noticeMs_ ? notice_ : Notice::None; }
    bool bump() const { return bumpMs_ != 0; }
    uint32_t elapsed() const { return elapsedMs_; }
    uint32_t moves() const { return moves_; }

private:
    Cell position_ = Start, entry_ = Start;
    Result result_ = Result::Ready;
    Notice notice_ = Notice::None;
    uint8_t gates_ = 0, pendingGate_ = 0;
    uint32_t elapsedMs_ = 0, moves_ = 0;
    uint16_t cooldownMs_ = 0, noticeMs_ = 0, bumpMs_ = 0;
};
}
