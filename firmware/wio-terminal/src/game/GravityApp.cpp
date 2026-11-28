#include "GravityApp.h"
#include "EchoCore.h"
#include "InputMode.h"
namespace echo {
void GravityApp::start() {
    if (store_.value.count >= 64) {
        game.state = GravityState::LEVEL_INTRO;
        return;
    }
    game.start(selected_);
    saved_ = attempted_ = false;
}
void GravityApp::tick(uint32_t now, uint32_t dt, uint8_t keys, bool cHeld, const Sensors &sensors,
                      Pet &pet) {
    if (!active)
        return;
    if (cHeld) {
        if (!cSince_)
            cSince_ = now;
        if (now - cSince_ >= 1000 && !resetHeld_) {
            resetHeld_ = true;
            if (game.state == GravityState::PLAYING || game.state == GravityState::MOVING ||
                game.state == GravityState::PAUSED || game.state == GravityState::SENSOR_ERROR)
                start();
        }
    } else {
        cSince_ = 0;
        resetHeld_ = false;
    }
    auto s = game.state;
    if (s == GravityState::LEVEL_SELECT) {
        if (keys & Key::Up)
            selected_ = (selected_ + 4) % 5;
        if (keys & Key::Down)
            selected_ = (selected_ + 1) % 5;
        if (keys & (Key::Back | Key::Home)) {
            active = false;
            pet.interact(now);
            return;
        }
        if ((keys & (Key::Confirm | Key::Interact)) && selected_ < store_.value.unlocked)
            game.state = GravityState::LEVEL_INTRO;
    } else if (s == GravityState::LEVEL_INTRO) {
        if (keys & (Key::Back | Key::Home))
            game.state = GravityState::LEVEL_SELECT;
        if (keys & (Key::Confirm | Key::Interact)) {
            if (selected_ == 0 && store_.available)
                store_.newCampaign();
            start();
            if (!sensors.tiltReady() && !store_.value.buttonsOnly)
                game.sensorFault();
        }
    } else if (s == GravityState::PAUSED || s == GravityState::SENSOR_ERROR) {
        if (keys & Key::Home)
            game.state = GravityState::LEVEL_SELECT;
        else if (keys & Key::Interact) {
            selectInputMode(store_.value.buttonsOnly, InputMode::Joystick, sensors.tiltReady());
            store_.save();
            game.resume();
        } else if ((keys & Key::Confirm) && sensors.tiltReady()) {
            selectInputMode(store_.value.buttonsOnly, InputMode::Tilt, true);
            store_.save();
            game.resume();
        }
    } else if (s == GravityState::PLAYING || s == GravityState::MOVING) {
        if (keys & Key::Home)
            game.pause();
        else if (!store_.value.buttonsOnly && !sensors.tiltReady())
            game.sensorFault();
        else {
            game.update(dt);
            if (store_.value.buttonsOnly) {
                if (keys & Key::Up)
                    game.command(Direction::Up);
                else if (keys & Key::Down)
                    game.command(Direction::Down);
                else if (keys & Key::Back)
                    game.command(Direction::Left);
                else if (keys & Key::Right)
                    game.command(Direction::Right);
            } else
                game.tilt(sensors.direction());
        }
    } else if (s == GravityState::LEVEL_COMPLETE || s == GravityState::GAME_COMPLETE) {
        if (!attempted_) {
            attempted_ = true;
            saved_ = store_.complete(game);
            pet.setMood(Mood::Happy, now);
            if (selected_ == 4)
                game.state = GravityState::GAME_COMPLETE;
        }
        if (keys & Key::Home) {
            active = false;
            pet.setMood(Mood::Happy, now);
            return;
        }
        if (keys & (Key::Confirm | Key::Interact)) {
            if (!saved_)
                saved_ = store_.complete(game);
            else if (selected_ < 4) {
                ++selected_;
                game.state = GravityState::LEVEL_INTRO;
            } else {
                active = false;
                pet.setMood(Mood::Happy, now);
                return;
            }
            view_.invalidate();
        }
    }
    view_.draw(now, game, store_, selected_, saved_);
}
} // namespace echo
