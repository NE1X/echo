#include "Config.h"
#include "View.h"
#include "GravityApp.h"
#include "WioCloud.h"
#include "InputMode.h"
#include <string.h>

namespace {
using namespace echo;
WioHAL hardware;
View view(hardware.lcd);
ProgressStore storage;
GravityApp gravity(hardware.lcd,storage);
Sensors sensors;
ShakeDetector shake;
bool wasShakeHome=false;
uint32_t shakeSequence=0;
Lightbound game;
Pet pet;
EventLog journal;
WioCloud cloud(storage);
Screen screen = Screen::Home;
Screen afterCalibration = Screen::Menu;
uint8_t menuItem = 0, nextMood = 1;
uint32_t previousTime = 0, petTime = 0, winTime = 0;
bool neutralSeen = false;
char input[48];
uint8_t inputSize = 0;
bool overflow = false;
enum class Trace : uint8_t { None, Accel, Light, Shake };
Trace trace = Trace::None;
uint32_t traceStart = 0, traceLast = 0;

void closeRun() {
    if (game.result() != Result::Playing && game.result() != Result::Paused) return;
    game.abandon();
    journal.append(game.event());
    if (!cloud.uploadGame(game.event())) Serial.println("LIGHTBOUND result not saved: check SD / queue.");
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
    if (restart) {
        sensors.resetCalibration(now);
    }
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
            else if (keys & Key::Up) menuItem = (menuItem + 3) % 4;
            else if (keys & Key::Down) menuItem = (menuItem + 1) % 4;
            else if (keys & Key::Confirm) {
                if (menuItem == 3) screen = Screen::Diagnostics;
                else if (menuItem == 1) {
                    gravity.enter();
                    pet.setMood(Mood::Curious, now);
                }
                else if (menuItem == 2) enterCalibration(now, Screen::Menu, true);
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
            if(sensors.ready()&&(keys&(Key::Confirm|Key::Interact))){
                selectInputMode(storage.value.buttonsOnly,(keys&Key::Interact)?InputMode::Joystick:InputMode::Tilt,true);
                storage.save();screen=afterCalibration;break;
            }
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
    if (!strncmp(line, "pair ", 5) || !strcmp(line, "sync")) {
        if (gravity.active || screen != Screen::Home) {
            Serial.println("Return to ECHO home before networking.");
            return;
        }
        bool ok = false;
        if (!strncmp(line, "pair ", 5)) ok = cloud.pair(line + 5);
        else { CloudSnapshot snapshot{}; ok = cloud.sync(snapshot); }
        Serial.print(ok ? "Cloud operation complete. HTTP " : "Cloud operation pending/failed. HTTP ");
        Serial.println(cloud.lastStatus);
        return;
    }
    if (!strcmp(line,"stop")) {trace=Trace::None;return;}
    if (!strcmp(line, "help")) {
        Serial.println("help | status | test lcd | test accel | test light | calibrate | test shake | stop | pair CODE | sync");
    } else if (!strcmp(line, "status")) {
        Serial.print(PetName); Serial.print(" "); Serial.println(Revision);
        Serial.print("LCD: "); Serial.print(hardware.lcd.width()); Serial.print("x");
        Serial.print(hardware.lcd.height()); Serial.println(view.faceReady() ? " RGB565" : " RGB565 (sprite unavailable)");
        Serial.print("network: local/offline | mood: "); Serial.println(moodName(pet.mood()));
        Serial.print("calibration: "); Serial.println(calibrationName());
        printAccel();
        printLight();
        Serial.print("calibration reason: ");Serial.println(calibrationErrorName(sensors.error()));
        Serial.print("input mode: ");Serial.println(storage.value.buttonsOnly?"JOYSTICK":"TILT");
        Serial.print("SD: "); Serial.print(storage.healthy ? "saved" : "unavailable");
        Serial.print(" | pending device events: "); Serial.println(storage.value.count);
        if (gravity.active) {
            Serial.print("GRAVITY L"); Serial.print(gravity.game.levelIndex + 1);
            Serial.print(" state="); Serial.print(static_cast<uint8_t>(gravity.game.state));
            Serial.print(" x/y="); Serial.print(gravity.game.position.cell % 16);
            Serial.print('/'); Serial.print(gravity.game.position.cell / 16);
            Serial.print(" commands="); Serial.print(gravity.game.stats.instructions);
            Serial.print(" cells="); Serial.print(gravity.game.stats.cells);
            Serial.print(" hazards="); Serial.print(gravity.game.stats.hazards);
            Serial.print(" ms="); Serial.println(gravity.game.stats.durationMs);
        }
        Serial.print("local events: "); Serial.println(journal.size());
        if (const GameEvent* recent = journal.recent()) {
            Serial.print("last result: "); Serial.print(recent->result == Result::Won ? "WIN" : "ABANDON");
            Serial.print(" ms="); Serial.print(recent->duration_ms);
            Serial.print(" moves="); Serial.print(recent->movement_count);
            Serial.print(" gates="); Serial.println(recent->gatesCrossed);
        }
    } else if (!strcmp(line, "test lcd") || !strcmp(line, "calibrate")) {
        if (gravity.active || screen == Screen::Game || screen == Screen::Pause) {
            Serial.println("Return home before changing display or calibration.");
        } else if (!strcmp(line, "test lcd")) {
            screen = Screen::LcdTest;
            Serial.println("LCD color bars requested. Inspect screen; B returns home.");
        } else {
            enterCalibration(now, Screen::Home, true);
            Serial.println("Follow LCD prompts. Lay flat, then tilt right/down and record exposed/covered light.");
        }
    } else if (!strcmp(line, "test accel") || !strcmp(line, "test light") || !strcmp(line,"test shake")) {
        trace = !strcmp(line,"test shake")?Trace::Shake:!strcmp(line, "test accel") ? Trace::Accel : Trace::Light;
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
    if (now - traceStart >= (trace==Trace::Shake?60000u:4000u)) { trace = Trace::None; return; }
    if (now - traceLast < (trace==Trace::Shake?150u:250u)) return;
    traceLast = now;
    if (trace == Trace::Accel) printAccel();
    else if(trace==Trace::Light) printLight();
    else {
        printAccel();Serial.print("delta=");Serial.print(shake.metric(),3);
        Serial.print(" events3s=");Serial.print(shake.events());
        Serial.print(" level=");Serial.print(static_cast<uint8_t>(shake.level()));
        Serial.print(" mood=");Serial.print(moodName(pet.mood()));
        Serial.print(" mode=");Serial.println(storage.value.buttonsOnly?"JOYSTICK":"TILT");
    }
}
}

void setup() {
    hardware.begin();
    view.begin();
    Serial.begin(115200);
    storage.begin();
    const uint32_t now = millis();
    previousTime = petTime = now;
    sensors.resetCalibration(now);
    view.draw(now, screen, menuItem, pet, sensors, game, journal, cloud.state());
    cloud.tick(now, screen == Screen::Home);
}

void loop() {
    const uint32_t now = millis();
    const uint32_t dt = now - previousTime;
    previousTime = now;
    hardware.pollSensors(now, sensors);
    sensors.tick(now);
    const bool shakeHome=screen==Screen::Home&&!gravity.active;
    if(shakeHome!=wasShakeHome){shake.reset();pet.clearShake();wasShakeHome=shakeHome;shakeSequence=sensors.sequence;}
    if(shakeHome&&shakeSequence!=sensors.sequence){
        shakeSequence=sensors.sequence;
        pet.reactToShake(shake.sample(now,sensors.raw,sensors.accelOk,true),now);
    }
    if (now - petTime >= 20) {
        petTime = now;
        pet.update(now, sensors);
    }
    const Screen previous = screen;
    const uint8_t keys = hardware.buttons(now);
    if (gravity.active) {
        pollSerial(now);
        gravity.tick(now, dt, keys, hardware.cHeld(), sensors, pet);
        if (!gravity.active) { screen = Screen::Home; view.invalidate(); }
        return;
    }
    gravity.game.state = screen == Screen::Home ? GravityState::HOME : GravityState::GAME_SELECT;
    handleKeys(keys, now);
    if (gravity.active) return;
    pollSerial(now);
    if (screen == Screen::Game) {
        if (previous == Screen::Game) game.update(dt, sensors.dark());
        if (!sensors.ready()) neutralSeen = false;
        if (sensors.direction() == Direction::Neutral && sensors.ready()) neutralSeen = true;
        if (neutralSeen) game.move(sensors.direction(), sensors.dark());
        if (game.result() == Result::Won) {
            journal.append(game.event());
            if (!cloud.uploadGame(game.event())) Serial.println("LIGHTBOUND result not saved: check SD / queue.");
            pet.setMood(Mood::Happy, now);
            screen = Screen::Results;
            winTime = now;
        }
    } else if (screen == Screen::Results && now - winTime >= 5000) goHome(now);
    view.draw(now, screen, menuItem, pet, sensors, game, journal, cloud.state());
    cloud.tick(now, screen == Screen::Home);
}
