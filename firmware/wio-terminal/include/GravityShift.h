#pragma once
#include "Lightbound.h"

namespace echo {
enum class GravityState : uint8_t {
    HOME,
    GAME_SELECT,
    LEVEL_SELECT,
    LEVEL_INTRO,
    PLAYING,
    MOVING,
    PAUSED,
    LEVEL_COMPLETE,
    GAME_COMPLETE,
    SENSOR_ERROR
};
enum class Motion : uint8_t { IDLE, SLIDE, BUMP, COLLECT, ANCHOR, DAMAGE, HAPPY };
struct GravityLevel {
    const char *name;
    const char *hint;
    const char *map;
    uint8_t cores, switches, par;
};
extern const GravityLevel GravityLevels[5];
struct GravityPosition {
    uint8_t cell = 0, cores = 0, switches = 0;
    bool won = false;
};
struct GravityStats {
    uint32_t instructions = 0, cells = 0, hazards = 0, durationMs = 0;
};
// One cell of the same transition used by the runtime and exhaustive host solver.
struct GravityStep {
    GravityPosition next;
    Motion motion;
    bool stopped;
    bool entered;
};
GravityPosition gravityStart(const GravityLevel &level);
GravityStep gravityStep(const GravityLevel &level, GravityPosition p, Direction dir);
uint8_t bitCount(uint8_t n);
class GravityShift {
  public:
    void start(uint8_t level);
    bool command(Direction dir);
    void tilt(Direction dir); // neutral must be observed while stationary
    void update(uint32_t dt);
    void pause();
    void resume();
    void sensorFault();
    uint8_t rating() const;
    GravityState state = GravityState::LEVEL_SELECT;
    GravityPosition position;
    GravityStats stats;
    Motion motion = Motion::IDLE;
    Direction direction = Direction::Neutral;
    uint8_t levelIndex = 0;

  private:
    bool armed_ = false;
    GravityState resume_ = GravityState::PLAYING;
    uint32_t stepMs_ = 0, effectMs_ = 0;
};
} // namespace echo
