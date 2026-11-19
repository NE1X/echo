#include "Config.h"
#include "View.h"
#include <string.h>

namespace {
using namespace echo;
WioHAL hardware;
View view(hardware.lcd);
Sensors sensors;
Lightbound game;
Pet pet;
EventLog journal;
OfflineCloudClient cloud;
Screen screen = Screen::Home;
Screen afterCalibration = Screen::Menu;
uint8_t menuItem = 0, nextMood = 1;
uint32_t previousTime = 0, petTime = 0, winTime = 0;
bool neutralSeen = false;
char input[48];
uint8_t inputSize = 0;
bool overflow = false;
enum class Trace : uint8_t { None, Accel, Light };
Trace trace = Trace::None;
uint32_t traceStart = 0, traceLast = 0;

void closeRun() {
    if (game.result() != Result::Playing && game.result() != Result::Paused) return;
    game.abandon();
    journal.append(game.event());
}

void goHome(uint32_t now) {
    closeRun();
    if (screen == Screen::Results) pet.setMood(Mood::Happy, now);
    pet.interact(now);
    screen = Screen::Home;
}

void enterCalibration(uint32_t now, Screen next, bool restart) {
    closeRun();
    afterCalibration = next;
    if (restart) sensors.resetCalibration(now);
    screen = Screen::Calibration;
}

void startGame() {
    closeRun();
    game.start();
    neutralSeen = false;
    screen = Screen::Game;
}

void handleKeys(uint8_t keys, uint32_t now) {
    if (!keys) return;
    pet.interact(now);
    if (keys & Key::Home) { goHome(now); return; }
    switch (screen) {
        case Screen::Home:
            if (keys & Key::Confirm) screen = Screen::Menu;
            else if (keys & Key::Extra) screen = Screen::Diagnostics;
            else if (keys & Key::Interact) {
                pet.setMood(static_cast<Mood>(nextMood), now);
                nextMood = (nextMood + 1) % static_cast<uint8_t>(Mood::Count);
            }
            break;
        case Screen::Menu:
            if (keys & Key::Back) goHome(now);
            else if (keys & Key::Up) menuItem = (menuItem + 2) % 3;
            else if (keys & Key::Down) menuItem = (menuItem + 1) % 3;
            else if (keys & Key::Confirm) {
                if (menuItem == 2) screen = Screen::Diagnostics;
                else if (menuItem == 1) enterCalibration(now, Screen::Menu, true);
                else if (sensors.ready()) screen = Screen::Intro;
                else enterCalibration(now, Screen::Intro, sensors.stage() == Calibration::Done);
            }
            break;
        case Screen::Intro:
            if (keys & Key::Back) screen = Screen::Menu;
            else if (keys & Key::Confirm) {
                if (sensors.ready()) startGame();
                else enterCalibration(now, Screen::Intro, true);
            }
            break;
        case Screen::Calibration:
            if (keys & Key::Back) screen = Screen::Menu;
            else if ((keys & Key::Confirm) && sensors.reading() != Reading::Sampling) sensors.capture(now);
            break;
        case Screen::Game:
            if (keys & (Key::Back | Key::Confirm)) { game.pause(); screen = Screen::Pause; }
            else if (keys & Key::Extra) startGame();
            break;
        case Screen::Pause:
            if (keys & Key::Back) goHome(now);
            else if (keys & Key::Confirm) { game.resume(); neutralSeen = false; screen = Screen::Game; }
            else if (keys & Key::Extra) startGame();
            break;
        case Screen::Results:
            if (keys & (Key::Confirm | Key::Back)) goHome(now);
            else if (keys & Key::Extra) { pet.setMood(Mood::Happy, now); screen = Screen::Intro; }
            break;
        case Screen::Diagnostics:
            if (keys & Key::Back) goHome(now);
            else if (keys & Key::Confirm) screen = Screen::LcdTest;
            break;
        case Screen::LcdTest:
            if (keys & Key::Back) screen = Screen::Diagnostics;
            break;
    }
}

const char* calibrationName() {
    switch (sensors.stage()) {
        case Calibration::Neutral: return "neutral";
        case Calibration::Right: return "right";
        case Calibration::Down: return "down";
        case Calibration::Bright: return "bright";
        case Calibration::Covered: return "covered";
        case Calibration::Done: return "done";
        default: return "idle";
    }
}

void printAccel() {
    Serial.print(sensors.accelOk ? "accel g: " : "accel unavailable: ");
    Serial.print(sensors.raw.x, 3); Serial.print(' ');
    Serial.print(sensors.raw.y, 3); Serial.print(' ');
    Serial.print(sensors.raw.z, 3);
    Serial.print(" | screen x/y: "); Serial.print(sensors.screenX(), 3);
    Serial.print(' '); Serial.print(sensors.screenY(), 3);
    Serial.print(" | direction: ");
    const char* directions[] = {"neutral", "up", "down", "left", "right"};
    Serial.println(directions[static_cast<uint8_t>(sensors.direction())]);
}

void printLight() {
    Serial.print("light ADC: "); Serial.print(sensors.rawLight);
    Serial.print(" | normalized: "); Serial.print(sensors.lightLevel());
    Serial.print(" | exposed/covered ADC: "); Serial.print(sensors.brightReference());
    Serial.print('/'); Serial.print(sensors.coveredReference());
    Serial.print(" | ");
    Serial.println(sensors.stage() == Calibration::Done ? (sensors.dark() ? "DARK" : "LIGHT") : "uncalibrated");
}

void command(const char* line, uint32_t now) {
    if (!strcmp(line, "help")) {
        Serial.println("help | status | test lcd | test accel | test light | calibrate");
    } else if (!strcmp(line, "status")) {
        Serial.print(PetName); Serial.print(" "); Serial.println(Revision);
        Serial.print("LCD: "); Serial.print(hardware.lcd.width()); Serial.print("x");
        Serial.print(hardware.lcd.height()); Serial.println(view.faceReady() ? " RGB565" : " RGB565 (sprite unavailable)");
        Serial.print("network: local/offline | mood: "); Serial.println(moodName(pet.mood()));
        Serial.print("calibration: "); Serial.println(calibrationName());
        printAccel();
        printLight();
        Serial.print("local events: "); Serial.println(journal.size());
        if (const GameEvent* recent = journal.recent()) {
            Serial.print("last result: "); Serial.print(recent->result == Result::Won ? "WIN" : "ABANDON");
            Serial.print(" ms="); Serial.print(recent->duration_ms);
            Serial.print(" moves="); Serial.print(recent->movement_count);
            Serial.print(" gates="); Serial.println(recent->gatesCrossed);
        }
    } else if (!strcmp(line, "test lcd") || !strcmp(line, "calibrate")) {
        if (screen == Screen::Game || screen == Screen::Pause) {
            Serial.println("Return home before changing display or calibration.");
        } else if (!strcmp(line, "test lcd")) {
            screen = Screen::LcdTest;
            Serial.println("LCD color bars requested. Inspect screen; B returns home.");
        } else {
            enterCalibration(now, Screen::Home, true);
            Serial.println("Follow LCD prompts. Lay flat, then tilt right/down and record exposed/covered light.");
        }
    } else if (!strcmp(line, "test accel") || !strcmp(line, "test light")) {
        trace = !strcmp(line, "test accel") ? Trace::Accel : Trace::Light;
        traceStart = now;
        traceLast = now-250;
    } else Serial.println("Unknown command. Enter help.");
}

void pollSerial(uint32_t now) {
    // The Seeed USB CDC boolean conversion can sleep for 10 ms on each call.
    if (!Serial.dtr()) { trace = Trace::None; return; }
    for (uint8_t budget = 0; budget < 32 && Serial.available(); ++budget) {
        const int c = Serial.read();
        if (c == '\n' || c == '\r') {
            if (overflow) Serial.println("Command too long. Enter help.");
            else if (inputSize) { input[inputSize] = '\0'; command(input, now); }
            overflow = false;
            inputSize = 0;
        } else if (!overflow && c >= 32 && c < 127) {
            if (inputSize < sizeof(input) - 1) input[inputSize++] = c;
            else overflow = true;
        }
    }
    if (trace == Trace::None) return;
    if (now - traceStart >= 4000) { trace = Trace::None; return; }
    if (now - traceLast < 250) return;
    traceLast = now;
    if (trace == Trace::Accel) printAccel();
    else printLight();
}
}

void setup() {
    hardware.begin();
    view.begin();
    Serial.begin(115200);
    const uint32_t now = millis();
    previousTime = petTime = now;
    sensors.resetCalibration(now);
    view.draw(now, screen, menuItem, pet, sensors, game, journal, cloud.state());
}

void loop() {
    const uint32_t now = millis();
    const uint32_t dt = now - previousTime;
    previousTime = now;
    hardware.pollSensors(now, sensors);
    if (now - petTime >= 20) {
        petTime = now;
        pet.update(now, sensors);
    }
    const Screen previous = screen;
    handleKeys(hardware.buttons(now), now);
    pollSerial(now);
    if (screen == Screen::Calibration && sensors.ready()) screen = afterCalibration;
    if (screen == Screen::Game) {
        if (previous == Screen::Game) game.update(dt, sensors.dark());
        if (!sensors.ready()) neutralSeen = false;
        if (sensors.direction() == Direction::Neutral && sensors.ready()) neutralSeen = true;
        if (neutralSeen) game.move(sensors.direction(), sensors.dark());
        if (game.result() == Result::Won) {
            journal.append(game.event());
            pet.setMood(Mood::Happy, now);
            screen = Screen::Results;
            winTime = now;
        }
    } else if (screen == Screen::Results && now - winTime >= 5000) goHome(now);
    view.draw(now, screen, menuItem, pet, sensors, game, journal, cloud.state());
}
