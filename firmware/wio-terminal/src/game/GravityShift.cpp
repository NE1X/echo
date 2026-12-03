#include "GravityShift.h"
namespace echo {
uint8_t bitCount(uint8_t n) {
    uint8_t count = 0;
    for (; n; n >>= 1)
        count += n & 1;
    return count;
}
GravityPosition gravityStart(const GravityLevel &l) {
    GravityPosition p;
    for (unsigned i = 0; i < 192; ++i)
        if (l.map[i] == 'S')
            p.cell = i;
    return p;
}
GravityStep gravityStep(const GravityLevel &l, GravityPosition p, Direction d) {
    GravityStep out{p, Motion::BUMP, true, false};
    if (d == Direction::Neutral || p.won)
        return out;
    int dx = d == Direction::Left ? -1 : d == Direction::Right ? 1 : 0;
    int dy = d == Direction::Up ? -1 : d == Direction::Down ? 1 : 0;
    int x = p.cell % 16 + dx, y = p.cell / 16 + dy;
    if (x < 0 || x >= 16 || y < 0 || y >= 12)
        return out;
    int n = y * 16 + x;
    char tile = l.map[n];
    if (tile == '#' ||
        ((tile == 'D' || tile == 'F' || tile == 'G') && !(p.switches & (1 << (tile == 'D'   ? 0
                                                                              : tile == 'F' ? 1
                                                                                            : 2)))))
        return out;
    out.next.cell = n;
    out.entered = true;
    out.stopped = false;
    out.motion = Motion::SLIDE;
    if (tile == 'o') {
        unsigned k = 0;
        for (int i = 0; i < n; ++i)
            if (l.map[i] == 'o')
                ++k;
        if (!(p.cores & (1 << k)))
            out.motion = Motion::COLLECT;
        out.next.cores |= 1 << k;
    }
    if (tile >= 'a' && tile <= 'c') {
        out.next.switches |= 1 << (tile - 'a');
        out.motion = Motion::COLLECT;
    }
    if (tile == 'A') {
        out.motion = Motion::ANCHOR;
        out.stopped = true;
    }
    if (tile == '!') {
        out.next.cell = gravityStart(l).cell;
        out.motion = Motion::DAMAGE;
        out.stopped = true;
    }
    if (tile == 'E' && bitCount(out.next.cores) == l.cores &&
        bitCount(out.next.switches) == l.switches) {
        out.next.won = true;
        out.stopped = true;
        out.motion = Motion::HAPPY;
    }
    return out;
}
void GravityShift::start(uint8_t level) {
    levelIndex = level < 5 ? level : 0;
    position = gravityStart(GravityLevels[levelIndex]);
    stats = {};
    direction = Direction::Neutral;
    motion = Motion::IDLE;
    state = GravityState::PLAYING;
    armed_ = false;
    stepMs_ = effectMs_ = 0;
}
bool GravityShift::command(Direction d) {
    if (state != GravityState::PLAYING || d == Direction::Neutral)
        return false;
    direction = d;
    state = GravityState::MOVING;
    ++stats.instructions;
    stepMs_ = 80;
    armed_ = false;
    return true;
}
void GravityShift::tilt(Direction d) {
    if (state != GravityState::PLAYING) {
        armed_ = false;
        return;
    }
    if (d == Direction::Neutral)
        armed_ = true;
    else if (armed_)
        command(d);
}
void GravityShift::update(uint32_t dt) {
    if (state != GravityState::PLAYING && state != GravityState::MOVING)
        return;
    stats.durationMs += dt;
    if (effectMs_ > dt)
        effectMs_ -= dt;
    else {
        effectMs_ = 0;
        if (state == GravityState::PLAYING)
            motion = Motion::IDLE;
    }
    if (state != GravityState::MOVING)
        return;
    stepMs_ += dt;
    if (stepMs_ < 80)
        return;
    stepMs_ = 0; // never fast-forward across an unrendered hazard or mechanism
    const auto s = gravityStep(GravityLevels[levelIndex], position, direction);
    position = s.next;
    motion = s.motion;
    effectMs_ = 240;
    if (s.entered)
        ++stats.cells;
    if (s.motion == Motion::DAMAGE)
        ++stats.hazards;
    if (position.won)
        state = GravityState::LEVEL_COMPLETE;
    else if (s.stopped)
        state = GravityState::PLAYING;
}
void GravityShift::pause() {
    if (state == GravityState::PLAYING || state == GravityState::MOVING) {
        resume_ = state;
        state = GravityState::PAUSED;
        armed_ = false;
    }
}
void GravityShift::sensorFault() {
    pause();
    if (state == GravityState::PAUSED)
        state = GravityState::SENSOR_ERROR;
}
void GravityShift::resume() {
    if (state == GravityState::PAUSED || state == GravityState::SENSOR_ERROR) {
        state = resume_;
        armed_ = false;
    }
}
uint8_t GravityShift::rating() const {
    auto par = GravityLevels[levelIndex].par;
    return stats.instructions <= par ? 3 : stats.instructions <= par * 2 ? 2 : 1;
}
} // namespace echo
