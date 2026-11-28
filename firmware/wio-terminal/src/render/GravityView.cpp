#include "UiText.h"
#include "GravityView.h"
#include <stdio.h>
namespace echo {
namespace {
constexpr uint16_t Ink = 0x0843, Wall = 0x1948, Edge = 0x31ad, Mint = 0x7ff7, Violet = 0xb4ff,
                   Gold = 0xff4c, Red = 0xfaae, White = 0xe73f;
}
void GravityView::label(int x, int y, const char *s, uint16_t c, uint8_t size) {
    ui::drawText(
        s, x, y, size, c, [&](int px, int py, uint16_t color) { lcd_.drawPixel(px, py, color); },
        [&](int px, int py, int sz, char ch) {
            lcd_.setTextColor(c);
            lcd_.setTextSize(sz);
            lcd_.setCursor(px, py);
            char out[] = {ch, 0};
            lcd_.print(out);
        });
}
void GravityView::tile(uint8_t cell, const GravityShift &g, uint32_t now) {
    int x = 32 + (cell % 16) * 16, y = 24 + (cell / 16) * 16;
    char c = GravityLevels[g.levelIndex].map[cell];
    lcd_.fillRect(x, y, 16, 16, Ink);
    if (c == '#') {
        lcd_.fillRect(x + 1, y + 1, 14, 14, Wall);
        lcd_.drawFastHLine(x + 2, y + 1, 12, Edge);
        lcd_.drawPixel(x + 2, y + 13, Edge);
    } else {
        lcd_.drawPixel(x + 1, y + 14, 0x10a5);
        if (c == 'o') {
            uint8_t n = 0;
            for (int i = 0; i < cell; ++i)
                if (GravityLevels[g.levelIndex].map[i] == 'o')
                    ++n;
            if (!(g.position.cores & (1 << n))) {
                lcd_.drawCircle(x + 8, y + 8, 5, Edge);
                lcd_.fillRect(x + 6, y + 5, 4, 7, Mint);
                lcd_.drawFastHLine(x + 5, y + 7, 6, White);
            }
        }
        if (c == 'A') {
            lcd_.drawCircle(x + 8, y + 8, 5, Violet);
            lcd_.drawFastHLine(x + 3, y + 8, 11, Violet);
            lcd_.drawFastVLine(x + 8, y + 3, 11, Violet);
        }
        if (c >= 'a' && c <= 'c') {
            bool on = g.position.switches & (1 << (c - 'a'));
            lcd_.drawRect(x + 3, y + 3, 10, 10, Gold);
            if (on)
                lcd_.fillRect(x + 5, y + 5, 6, 6, Gold);
            label(x + 5, y + 4, c == 'a' ? "1" : c == 'b' ? "2" : "3", Gold);
        }
        if (c == 'D' || c == 'F' || c == 'G') {
            bool open = g.position.switches & (1 << (c == 'D' ? 0 : c == 'F' ? 1 : 2));
            lcd_.drawFastVLine(x + 1, y + 2, 12, Gold);
            lcd_.drawFastVLine(x + 14, y + 2, 12, Gold);
            if (!open)
                for (int j = 4; j < 13; j += 3)
                    lcd_.drawFastVLine(x + j, y + 2, 12, Gold);
        }
        if (c == '!') {
            lcd_.drawRect(x + 2, y + 2, 12, 12, Red);
            lcd_.drawLine(x + 4, y + 4, x + 11, y + 11, Red);
            lcd_.drawLine(x + 11, y + 4, x + 4, y + 11, Red);
        }
        if (c == 'S')
            lcd_.drawRect(x + 4, y + 4, 8, 8, Edge);
        if (c == 'E') {
            bool open = bitCount(g.position.cores) == GravityLevels[g.levelIndex].cores &&
                        bitCount(g.position.switches) == GravityLevels[g.levelIndex].switches;
            lcd_.drawRoundRect(x + 2, y + 1, 12, 14, 3, open ? Mint : Edge);
            if (open)
                lcd_.fillRect(x + 6, y + 5, 4, 6, Mint);
        }
    }
    if (cell == g.position.cell) {
        uint16_t color = g.motion == Motion::DAMAGE    ? Red
                         : g.motion == Motion::COLLECT ? Gold
                         : g.motion == Motion::ANCHOR  ? Violet
                                                       : Mint;
        int shift = g.motion == Motion::SLIDE ? (now / 80) % 2 : 0;
        lcd_.fillRoundRect(x + 2, y + 2 + shift, 12, 11, 3, Edge);
        int eyeH = g.motion == Motion::BUMP ? 2 : 4;
        lcd_.fillRoundRect(x + 4, y + 5 + shift, 3, eyeH, 1, color);
        lcd_.fillRoundRect(x + 9, y + 5 + shift, 3, eyeH, 1, color);
        if (g.motion == Motion::HAPPY) {
            lcd_.drawPixel(x + 6, y + 10, color);
            lcd_.drawFastHLine(x + 7, y + 11, 2, color);
            lcd_.drawPixel(x + 9, y + 10, color);
        } else
            lcd_.drawFastHLine(x + 7, y + 10 + shift, 2, color);
        if (g.motion == Motion::COLLECT)
            lcd_.drawRect(x, y, 16, 16, Gold);
    }
}
void GravityView::draw(uint32_t now, const GravityShift &g, const ProgressStore &store,
                       uint8_t selected, bool saved) {
    if (now - frame_ < 40 && !fresh_)
        return;
    frame_ = now;
    bool fresh = fresh_ || g.state != last_ || selected != selection_;
    fresh_ = false;
    last_ = g.state;
    selection_ = selected;
    char line[80];
    if (fresh) {
        lcd_.fillScreen(Ink);
        label(12, 7, "GRAVITY SHIFT / ECHO", Mint);
    }
    const auto state = g.state;
    if (state == GravityState::PLAYING || state == GravityState::MOVING) {
        bool mechanisms =
            previous_.cores != g.position.cores || previous_.switches != g.position.switches;
        for (int i = 0; i < 192; ++i)
            if (fresh || mechanisms || i == previous_.cell || i == g.position.cell)
                tile(i, g, now);
        snprintf(line, sizeof(line), "L%u  CORE %u/%u  %s  #%lu", g.levelIndex + 1,
                 bitCount(g.position.cores), GravityLevels[g.levelIndex].cores,
                 g.direction == Direction::Up      ? "UP"
                 : g.direction == Direction::Down  ? "DOWN"
                 : g.direction == Direction::Left  ? "LEFT"
                 : g.direction == Direction::Right ? "RIGHT"
                                                   : "READY",
                 (unsigned long)g.stats.instructions);
        lcd_.fillRect(0, 0, 320, 21, Ink);
        label(6, 7, line, Mint);
        label(8, 226,
              store.value.buttonsOnly ? (store.healthy ? "JOYSTICK | B: PAUSE | HOLD C: RESET"
                                                       : "JOYSTICK / UNSAVED | B: PAUSE")
                                      : (store.healthy ? "TILT: REARM | B: PAUSE | HOLD C: RESET"
                                                       : "TILT / UNSAVED | B: PAUSE"),
              White);
        previous_ = g.position;
        return;
    }
    if (!fresh && state != GravityState::LEVEL_COMPLETE && state != GravityState::GAME_COMPLETE)
        return;
    if (state == GravityState::LEVEL_SELECT) {
        for (int i = 0; i < 5; ++i) {
            snprintf(line, sizeof(line), "%c %d %s  %s", selected == i ? '>' : ' ', i + 1,
                     GravityLevels[i].name, i < store.value.unlocked ? "" : "LOCKED");
            label(12, 48 + i * 27, line, selected == i ? Mint : White);
        }
        label(12, 210, store.healthy ? "SD SAVED / OFFLINE READY" : "SD MISSING / UNSAVED",
              store.healthy ? Mint : Red);
    } else if (state == GravityState::LEVEL_INTRO) {
        label(12, 64, GravityLevels[selected].name, Violet, 2);
        label(12, 101, GravityLevels[selected].hint, White);
        snprintf(line, sizeof(line), "CORES %u  |  PAR %u COMMANDS", GravityLevels[selected].cores,
                 GravityLevels[selected].par);
        label(12, 132, line, Mint);
        label(12, 166,
              store.value.count >= 64 ? "QUEUE FULL: return home to sync."
                                      : "Tilt once, then return to neutral.",
              store.value.count >= 64 ? Red : White);
        label(12, 191, "CENTER/A: START | LEFT/B: RETURN", White);
    } else if (state == GravityState::PAUSED || state == GravityState::SENSOR_ERROR) {
        label(12, 74, state == GravityState::PAUSED ? "PAUSED" : "SENSOR UNAVAILABLE", Violet, 2);
        label(12, 114, "CENTER: TILT (calibrated)", White);
        label(12, 141, "A: JOYSTICK (no IMU needed)", Mint);
        label(12, 169, "B: LEVELS | HOLD C: RESET", White);
    } else {
        label(12, 58, state == GravityState::GAME_COMPLETE ? "CORE RESTORED!" : "REGION COMPLETE",
              Mint, 2);
        snprintf(line, sizeof(line), "RATING %u/3  |  COMMANDS %lu", g.rating(),
                 (unsigned long)g.stats.instructions);
        label(12, 103, line, Gold);
        snprintf(line, sizeof(line), "%lu CELLS | %lu HAZARDS | %lus", (unsigned long)g.stats.cells,
                 (unsigned long)g.stats.hazards, (unsigned long)(g.stats.durationMs / 1000));
        label(12, 131, line, White);
        const int bounce = (now / 240) % 2;
        lcd_.fillRect(241, 142, 66, 54, Ink);
        lcd_.fillRoundRect(247, 151 - bounce * 2, 17, 19, 7, Mint);
        lcd_.fillRoundRect(278, 151 - bounce * 2, 17, 19, 7, Mint);
        lcd_.drawLine(265, 178 - bounce * 2, 271, 181 - bounce * 2, Mint);
        lcd_.drawLine(271, 181 - bounce * 2, 277, 178 - bounce * 2, Mint);
        label(12, 160,
              saved ? "Saved. Queued for secure cloud sync." : "SD/QUEUE ERROR. CENTER: RETRY.",
              saved ? Mint : Red);
        label(12, 192, saved ? "CENTER: NEXT | B: ECHO HOME" : "CENTER: RETRY SAVE | B: HOME",
              White);
    }
}
} // namespace echo
