#include "FaceGeometry.h"
#include "UiText.h"
#include "View.h"
#include "Config.h"
#include <math.h>
#include <stdio.h>

namespace echo {
namespace {
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 248u) << 8) | ((g & 252u) << 3) | (b >> 3);
}
constexpr uint16_t Ink = rgb(5, 9, 19), FaceInk = rgb(9, 17, 30), Wall = rgb(18, 22, 43);
constexpr uint16_t Edge = rgb(34, 42, 71), Floor = rgb(12, 19, 38), Text = rgb(219, 229, 247);
constexpr uint16_t Muted = rgb(127, 149, 180), Violet = rgb(189, 157, 255),
                   Mint = rgb(106, 239, 214);

struct Style {
    float width, height, radius, tilt;
    uint8_t r, g, b;
};
constexpr Style Styles[] = {{44, 49, 18, 0, 137, 217, 255},      {44, 40, 20, 0, 140, 235, 212},
                            {40, 56, 18, -0.10f, 189, 157, 255}, {49, 28, 11, 0, 255, 131, 156},
                            {48, 14, 10, 0, 139, 149, 198},      {38, 65, 19, 0, 255, 217, 149}};
using namespace face;

const char *calibrationTitle(Calibration stage) {
    switch (stage) {
    case Calibration::Neutral:
        return "LAY SCREEN FLAT";
    case Calibration::Right:
        return "TILT SCREEN RIGHT";
    case Calibration::Down:
        return "TILT SCREEN DOWN";
    case Calibration::Bright:
        return "EXPOSE LIGHT SENSOR";
    case Calibration::Covered:
        return "COVER LIGHT SENSOR";
    default:
        return "Calibration complete";
    }
}
} // namespace

void View::recordFrame(uint32_t now, uint32_t us) {
    ++frames_;
    renderTotal_ += us;
    if (us > maxRender_)
        maxRender_ = us;
    if (us > 50000)
        ++renderErrors_;
    renderHealth_.record(now, us);
}
void View::begin() {
    face_.setColorDepth(16);
    faceReady_ = face_.createSprite(FaceWidth, FaceHeight) != nullptr;
    if (!faceReady_)
        renderHealth_.degrade(0, RenderFault::Allocation);
}

void View::label(int x, int y, const char *text, uint16_t color, uint8_t size) {
    ui::drawText(
        text, x, y, size, color, [&](int px, int py, uint16_t c) { lcd_.drawPixel(px, py, c); },
        [&](int px, int py, int sz, char c) {
            lcd_.setTextColor(color);
            lcd_.setTextSize(sz);
            lcd_.setCursor(px, py);
            char out[] = {c, 0};
            lcd_.print(out);
        });
}

void View::networkBusy(const char *message) {
    lcd_.fillRect(18, 182, 284, 26, Ink);
    label(18, 185, message, Mint);
}

void View::frame(const char *title, const char *footer) {
    lcd_.fillScreen(Ink);
    lcd_.setTextWrap(false);
    label(18, 17, title, Text, 2);
    lcd_.drawFastHLine(18, 43, 284, Edge);
    lcd_.drawFastHLine(18, 210, 284, Edge);
    label(18, 220, footer, Muted);
}

void View::petFace(uint32_t now, const Pet &pet) {
    const uint32_t started = micros();
    renderHealth_.prepare(now);
    bool invalid = !std::isfinite(pet.gazeX()) || !std::isfinite(pet.gazeY()) ||
                   !std::isfinite(pet.openness(now)) ||
                   static_cast<uint8_t>(pet.mood()) >= static_cast<uint8_t>(Mood::Count);
    invalid = invalid || !std::isfinite(width_) || !std::isfinite(height_) ||
              !std::isfinite(radius_) || !std::isfinite(tilt_) || !std::isfinite(curious_);
    for (float v : weights_)
        invalid = invalid || !std::isfinite(v);
    for (float v : colors_)
        invalid = invalid || !std::isfinite(v);
    invalid = invalid || width_ < 1 || width_ > 100 || height_ < 1 || height_ > 100 ||
              radius_ < 0 || radius_ > 50 || fabsf(tilt_) > 2 || fabsf(curious_) > 1 ||
              fabsf(pet.gazeX()) > 32 || fabsf(pet.gazeY()) > 32 || pet.openness(now) < 0 ||
              pet.openness(now) > 1;
    for (float v : weights_)
        invalid = invalid || v < 0 || v > 1.01f;
    for (float v : colors_)
        invalid = invalid || v < 0 || v > 255;
    if (invalid) {
        // Repair transition state before the next full render probe.
        width_ = 44;
        height_ = 49;
        radius_ = 18;
        tilt_ = curious_ = 0;
        colors_[0] = 137;
        colors_[1] = 217;
        colors_[2] = 255;
        for (float &weight : weights_)
            weight = 0;
        ++renderErrors_;
        renderHealth_.degrade(now, RenderFault::Geometry);
    }
    if (!faceReady_) {
        lcd_.fillRect(FaceX, FaceY, FaceWidth, FaceHeight, FaceInk);
        lcd_.fillRoundRect(100, 80, 38, 32, 12, Mint);
        lcd_.fillRoundRect(182, 80, 38, 32, 12, Mint);
        ++renderErrors_;
        return;
    }
    if (renderHealth_.lightweight() && renderHealth_.fault() != RenderFault::Slow) {
        face_.fillSprite(FaceInk);
        int h = invalid ? 24 : (std::max)(3, int(30 * pet.openness(now)));
        face_.fillRoundRect(36, 35, 38, h, 8, Mint);
        face_.fillRoundRect(118, 35, 38, h, 8, Mint);
        face_.pushSprite(FaceX, FaceY);
        recordFrame(now, micros() - started);
        return;
    }
    const Style &style = Styles[static_cast<uint8_t>(pet.mood())];
    width_ += .23f * (style.width - width_);
    height_ += .23f * (style.height - height_);
    radius_ += .23f * (style.radius - radius_);
    tilt_ += .23f * (style.tilt - tilt_);
    curious_ += .23f * ((pet.mood() == Mood::Curious ? .25f : 0) - curious_);
    const float target[] = {float(style.r), float(style.g), float(style.b)};
    for (int i = 0; i < 3; ++i)
        colors_[i] += .23f * (target[i] - colors_[i]);
    const Mood shapes[] = {Mood::Happy, Mood::Angry, Mood::Sleepy};
    for (int i = 0; i < 3; ++i)
        weights_[i] += .23f * ((pet.mood() == shapes[i] ? 1.0f : 0) - weights_[i]);
    const float breath = sinf((now % 3800) * .00165347f);
    const float lift = weights_[0] * -2.5f * fabsf(breath);
    const float eyeY = 102 - FaceY + pet.gazeY() + 1.5f * breath + lift;
    const auto tint = [&](float strength) {
        return rgb(9 + (colors_[0] - 9) * strength, 17 + (colors_[1] - 17) * strength,
                   30 + (colors_[2] - 30) * strength);
    };
    face_.fillSprite(FaceInk);
    for (int side = 0; side < 2; ++side) {
        const int sign = side ? -1 : 1;
        const float eyeX = 160 - FaceX - 43 * sign + pet.gazeX();
        const float h =
            fmaxf(2, (height_ + breath) * pet.openness(now) * (side ? 1 - curious_ : 1));
        Point outline[EyeVertices];
        eyePath(outline, width_ + .65f * breath, h, radius_, tilt_ * sign, sign, weights_);
        const float halo = 1 - .4f * weights_[2];
        if (!renderHealth_.lightweight() &&
            !eyeFill(outline, eyeX, eyeY, 1 + .12f * halo, tint(.21f * halo),
                     [&](int x, int y, int w, uint16_t c) { face_.drawFastHLine(x, y, w, c); })) {
            ++renderErrors_;
            renderHealth_.degrade(now, RenderFault::Geometry);
        }
        if (!eyeFill(outline, eyeX, eyeY, 1, tint(1 - .18f * weights_[2]),
                     [&](int x, int y, int w, uint16_t c) { face_.drawFastHLine(x, y, w, c); })) {
            ++renderErrors_;
            renderHealth_.degrade(now, RenderFault::Geometry);
        }
    }
    for (int x = -8; x <= 8; ++x) {
        const int y = 149 - FaceY + lroundf(breath + weights_[0] * 4.0f * (1 - x * x / 64.0f));
        face_.drawFastVLine(160 - FaceX + x, y, 2, tint(.37f + .32f * weights_[0]));
    }
    face_.pushSprite(FaceX, FaceY);
    recordFrame(now, micros() - started);
}

void View::tile(Cell p, bool dark) {
    const char kind = Lightbound::tileAt(p);
    const int x = p.x * 20, y = p.y * 20;
    lcd_.fillRect(x, y, 20, 20, kind == '#' ? Wall : Floor);
    if (kind == '#') {
        lcd_.drawFastHLine(x, y, 20, Edge);
        lcd_.drawFastVLine(x, y, 20, Edge);
    } else if (kind == 'G') {
        lcd_.drawRect(x + 2, y + 2, 16, 16, dark ? Mint : Violet);
        if (dark)
            lcd_.fillRect(x + 8, y + 8, 4, 4, Mint);
        else
            for (int i = 5; i < 17; i += 4)
                lcd_.fillRect(x + i, y + 4, 2, 12, Violet);
    } else if (kind == 'E' || kind == 'S') {
        lcd_.drawRect(x + 3, y + 2, 14, 16, kind == 'E' ? Mint : Edge);
        if (kind == 'E')
            lcd_.drawRect(x + 6, y + 5, 8, 10, Mint);
    }
}

void View::maze(const Lightbound &game, bool dark, bool fresh) {
    if (fresh) {
        lcd_.fillScreen(Ink);
        for (int8_t y = 1; y < 10; ++y)
            for (int8_t x = 0; x < Lightbound::Width; ++x)
                tile({x, y}, dark);
        label(8, 6, "LIGHTBOUND / SECTOR 01", Violet);
        previous_ = {-1, -1};
        lastSeconds_ = UINT32_MAX;
    }
    const Cell p = game.position();
    if (!fresh && dark != wasDark_) {
        tile({11, 1}, dark);
        tile({11, 3}, dark);
    }
    if (fresh || p != previous_ || game.bump() != bumped_ || dark != wasDark_) {
        if (previous_.x >= 0)
            tile(previous_, dark);
        tile(p, dark);
        const int x = p.x * 20 + 4, y = p.y * 20 + 4;
        lcd_.fillRoundRect(x - 1, y - 1, 14, 14, 3, Violet);
        lcd_.fillRoundRect(x, y, 12, 12, 3, game.bump() ? Violet : Mint);
        lcd_.fillRect(x + 2, y + 3, 3, 4, Ink);
        lcd_.fillRect(x + 7, y + 3, 3, 4, Ink);
        previous_ = p;
        bumped_ = game.bump();
    }
    const uint32_t seconds = game.elapsed() / 1000;
    if (fresh || seconds != lastSeconds_) {
        char line[18];
        snprintf(line, sizeof(line), "%02lu:%02lu", static_cast<unsigned long>(seconds / 60),
                 static_cast<unsigned long>(seconds % 60));
        lcd_.fillRect(258, 2, 62, 14, Ink);
        label(264, 6, line, Text);
        lastSeconds_ = seconds;
    }
    if (fresh || dark != wasDark_ || notice_ != game.notice()) {
        lcd_.fillRect(0, 202, 320, 38, Ink);
        notice_ = game.notice();
        if (notice_ == Notice::CoverSensor)
            label(8, 206, "Cover rear sensor to open gate", Violet);
        if (notice_ == Notice::GateClosed)
            label(8, 206, "Gate closed - returned to safe tile", Violet);
        label(8, 226, dark ? "DARK / GATES OPEN" : "LIGHT / GATES SEALED", dark ? Mint : Muted);
        label(8, 206, joystick_ ? "JOYSTICK | CENTER: PAUSE" : "TILT | CENTER: PAUSE", Text);
        label(190, 226, assisted_ ? "ASSIST: HOLD A" : "REAL LIGHT", Mint);
    }
    wasDark_ = dark;
}

void View::draw(uint32_t now, Screen page, uint8_t choice, const Pet &pet, const Sensors &sensors,
                const Lightbound &game, const EventLog &log, NetworkState network,
                const DeviceInputs *inputs, const NetworkPanel *panel) {
    const bool modeChanged =
        inputs && (joystick_ != inputs->joystick || assisted_ != inputs->assisted);
    if (inputs) {
        joystick_ = inputs->joystick;
        assisted_ = inputs->assisted;
    }
    const bool fresh = page != page_ || (page == Screen::Game && modeChanged);
    page_ = page;
    if (fresh)
        lastInfo_ = -1;
    char line[56];
    switch (page) {
    case Screen::Home:
        if (fresh) {
            frame(PetName, "CENTER: GAMES       A: INTERACT       C: STATUS");
            label(223, 22, network == NetworkState::Offline ? "LOCAL / OFFLINE" : "TLS OK", Mint);
            lcd_.fillRect(FaceX, FaceY, FaceWidth, FaceHeight, FaceInk);
            if (!faceReady_)
                label(89, 104, "Face buffer unavailable", Violet);
        }
        if (fresh || now - lastFrame_ >= renderHealth_.interval()) {
            lastFrame_ = now;
            petFace(now, pet);
        }
        if (fresh || lastInfo_ != static_cast<int>(pet.mood()) || now - lastStatus_ >= 350) {
            lcd_.fillRect(222, 22, 98, 9, Ink);
            label(223, 22,
                  network == NetworkState::Online       ? "TLS OK"
                  : network == NetworkState::Connecting ? "CONNECTING"
                                                        : "LOCAL/OFFLINE",
                  Mint);
            lastInfo_ = static_cast<int>(pet.mood());
            lastStatus_ = now;
            lcd_.fillRect(18, 168, 284, 36, Ink);
            label(18, 172, moodName(pet.mood()), Violet);
            const GameEvent *recent = log.recent();
            if (*pet.shakeMessage(now))
                label(18, 190, pet.shakeMessage(now), Mint);
            else if (recent && recent->result == Result::Won) {
                snprintf(line, sizeof(line), "Last win: %lu steps / %lu s",
                         static_cast<unsigned long>(recent->movement_count),
                         static_cast<unsigned long>(recent->duration_ms / 1000));
                label(18, 190, line, Muted);
            } else
                label(18, 190,
                      sensors.tiltReady() ? "Ready for another expedition"
                                          : "JOYSTICK ready / calibrate for TILT",
                      Muted);
        }
        break;
    case Screen::Menu: {
        if (fresh)
            frame("ECHO / GAMES", "UP/DOWN: SELECT      CENTER: OK      LEFT: BACK");
        if (fresh || lastInfo_ != choice) {
            lastInfo_ = choice;
            constexpr const char *items[] = {"LIGHTBOUND", "GRAVITY SHIFT", "Calibrate sensors",
                                             "Device status"};
            for (int i = 0; i < 4; ++i) {
                lcd_.fillRoundRect(18, 47 + i * 38, 284, 33, 4, i == choice ? Edge : Ink);
                label(30, 57 + i * 38, items[i], i == choice ? Mint : Text, 2);
            }
        }
        break;
    }
    case Screen::Intro:
        if (fresh) {
            frame("LIGHTBOUND", "CENTER: START   LEFT: BACK");
            label(18, 67, "Find the mint exit.", Mint, 2);
            label(18, 103, "TILT ready, otherwise JOYSTICK fallback.", Text);
            label(18, 127, "Cover rear sensor above microSD to open gates.", Violet);
            label(18, 151, "Hold A for clearly marked assisted darkness.", Text);
            label(18, 175, "Level the screen before the first move.", Muted);
        }
        break;
    case Screen::Game:
        maze(game, inputs ? inputs->dark : sensors.dark(), fresh);
        break;
    case Screen::Pause:
        if (fresh) {
            frame("PAUSED", "CENTER: TILT / A: JOYSTICK       C: RESTART       LEFT: EXIT");
            label(18, 95, "Take a breath.", Mint, 2);
        }
        break;
    case Screen::Results:
        if (fresh) {
            frame("LIGHTBOUND / WON", "CENTER: HOME                          C: REPLAY");
            label(18, 72, "You found the light!", Mint, 2);
            snprintf(line, sizeof(line), "%lu steps / %lu.%lu s",
                     static_cast<unsigned long>(game.moves()),
                     static_cast<unsigned long>(game.elapsed() / 1000),
                     static_cast<unsigned long>((game.elapsed() / 100) % 10));
            label(18, 116, line, Text, 2);
            snprintf(line, sizeof(line), "Shadow gates crossed: %u", game.event().gatesCrossed);
            label(18, 154, line, Violet);
        }
        break;
    case Screen::Calibration: {
        if (fresh)
            frame("SENSOR CALIBRATION", "CENTER: CAPTURE                      LEFT: BACK");
        if (fresh || now - lastStatus_ >= 100) {
            lastStatus_ = now;
            lcd_.fillRect(12, 55, 300, 157, Ink);
            label(12, 60, calibrationTitle(sensors.stage()), Mint);
            snprintf(line, sizeof(line), "STAGE %u/5  SAMPLE %u%%",
                     (sensors.stage() == Calibration::Done
                          ? 5u
                          : static_cast<unsigned>(sensors.stage())),
                     sensors.progress());
            label(12, 83, line, Text);
            if (sensors.accelOk) {
                snprintf(line, sizeof(line), "g x/y/z: %.2f %.2f %.2f", sensors.raw.x,
                         sensors.raw.y, sensors.raw.z);
                label(12, 105, line, Text);
            } else
                label(12, 105, "IMU UNAVAILABLE", Violet);
            snprintf(line, sizeof(line), "ADC %u | DIR %s", sensors.rawLight,
                     sensors.tiltReady() ? (sensors.direction() == Direction::Neutral ? "NEUTRAL"
                                            : sensors.direction() == Direction::Right ? "RIGHT"
                                            : sensors.direction() == Direction::Left  ? "LEFT"
                                            : sensors.direction() == Direction::Up    ? "UP"
                                                                                      : "DOWN")
                                         : "UNCALIBRATED");
            label(12, 125, line, Muted);
            label(12, 148,
                  sensors.reading() == Reading::Sampling ? "SAMPLING: HOLD STILL"
                                                         : calibrationErrorName(sensors.error()),
                  Violet);
            label(12, 172,
                  sensors.ready()       ? "CENTER: TILT | A: JOYSTICK"
                  : sensors.tiltReady() ? "TILT READY: C to use / CENTER light"
                                        : "Set pose, then CENTER to sample.",
                  Mint);
            label(12, 194,
                  sensors.ready() ? "Mode changes now; SD saves if writable."
                                  : "RIGHT/DOWN: lower that edge 20-40 deg.",
                  Muted);
        }
        break;
    }
    case Screen::Diagnostics:
        if (fresh)
            frame("DEVICE STATUS", "CENTER: LCD  A: WIFI  C: SYNC");
        if (fresh || now - lastStatus_ >= 250) {
            lastStatus_ = now;
            lcd_.fillRect(18, 56, 284, 153, Ink);
            snprintf(line, sizeof(line), "v%s | 320x240 RGB565 | LOCAL", Revision);
            label(18, 63, line, Violet);
            snprintf(line, sizeof(line), "IMU %s | TILT %s | LIGHT %s",
                     sensors.imuAvailable ? "OK" : "MISSING",
                     sensors.tiltReady()        ? "READY"
                     : sensors.tiltCalibrated() ? "FAULT"
                                                : "NEEDED",
                     sensors.lightCalibrated() ? "READY" : "ASSIST");
            label(18, 87, line, Text);
            snprintf(line, sizeof(line), "Raw g x/y/z (x1000): %d %d %d", int(sensors.raw.x * 1000),
                     int(sensors.raw.y * 1000), int(sensors.raw.z * 1000));
            label(18, 105, line, Text);
            snprintf(line, sizeof(line), "ADC %u | Level %u | %s", sensors.rawLight,
                     sensors.lightLevel(),
                     sensors.lightCalibrated() ? (sensors.dark() ? "DARK" : "LIGHT")
                                               : "UNCALIBRATED");
            label(18, 125, line, Text);
            snprintf(line, sizeof(line), "DIR %s | MODE %s", directionName(sensors.direction()),
                     joystick_ ? "JOYSTICK" : "TILT");
            label(18, 143, line, Mint);
            if (panel) {
                label(18, 157, panel->wifi, Mint);
                label(158, 157, panel->server, Muted);
                label(18, 173, panel->pair, Text);
                label(158, 173, panel->heartbeat ? "HEARTBEAT RECENT" : "NO RECENT HEARTBEAT",
                      Text);
                label(18, 190, panel->result, Violet);
                if (panel->http) {
                    snprintf(line, sizeof(line), "HTTP %d", panel->http);
                    label(248, 190, line, Muted);
                }
            }
        }
        break;
    case Screen::LcdTest:
        if (fresh) {
            frame("LCD COLOR TEST", "LEFT: STATUS                          B: HOME");
            const uint16_t bars[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE, TFT_BLACK};
            for (int i = 0; i < 5; ++i)
                lcd_.fillRect(20 + i * 56, 57, 56, 136, bars[i]);
            lcd_.drawRect(20, 57, 280, 136, Muted);
        }
        break;
    }
}
} // namespace echo
