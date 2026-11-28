#include "DebouncedKey.h"
#include "FaceGeometry.h"
#include "PhotoShutter.h"
#include "PhotoStudio.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace echo;

static void checkZoom() {
    PhotoStudio studio;
    studio.enter(0);
    assert(studio.active() && studio.count() == 0 && studio.currentZoom() == 1 &&
           studio.targetZoom() == 1);
    PhotoInput up;
    up.up = true;
    studio.update(50, up);
    assert(studio.currentZoom() > 1 && studio.currentZoom() < studio.targetZoom());
    for (uint32_t now = 100; now <= 1200; now += 50)
        studio.update(now, up);
    assert(studio.targetZoom() == 1.4f && studio.currentZoom() <= 1.4f);
    float before = studio.currentZoom();
    studio.update(1261, {});
    studio.update(1481, {});
    assert(studio.targetZoom() == 1.4f && studio.currentZoom() >= before);
    PhotoInput down;
    down.down = true;
    studio.update(1550, down);
    assert(studio.currentZoom() < 1.4f && studio.currentZoom() > studio.targetZoom());
    for (uint32_t now = 1699; now < 4500; now += 149)
        studio.update(now, down);
    assert(studio.targetZoom() == .7f && studio.currentZoom() >= .7f &&
           studio.currentZoom() < .71f);
    studio.update(500000, {});
    assert(studio.currentZoom() >= .7f && studio.currentZoom() <= 1.4f);
}

static void checkDebounceAndCapture() {
    PhotoStudio studio;
    studio.enter(0);
    DebouncedKey buttonA, buttonB;
    assert(!buttonB.update(true, 0));
    assert(!buttonB.update(false, 8)); // bouncing contact
    assert(!buttonB.update(true, 13));
    for (uint32_t now = 20; now <= 500; now += 5) {
        PhotoInput in;
        in.mood = buttonB.update(true, now);
        studio.update(now, in);
    }
    assert(studio.selectedMood() == Mood::Happy);
    studio.present();
    const auto snapshot = studio.shown();
    assert(snapshot.mood == Mood::Happy);
    for (uint32_t now = 510; now <= 1000; now += 5) {
        PhotoInput in;
        in.shutter = buttonA.update(true, now);
        in.mood = now == 560; // exposure must ignore B, center and zoom
        in.pause = now == 565;
        in.up = now > 535 && now < 835;
        bool captured = studio.update(now, in);
        if (now == 535)
            assert(captured && studio.state() == PhotoState::Flash && studio.count() == 1);
        else
            assert(!captured);
        if (now == 590)
            assert(studio.state() == PhotoState::Flash);
        if (now == 595 || now == 830)
            assert(studio.state() == PhotoState::Captured);
        if (now == 835)
            assert(studio.state() == PhotoState::Preview);
        if (now >= 535 && now < 835) {
            studio.present(); // cannot move frozen pixels
            assert(studio.shown().face.breath == snapshot.face.breath);
            assert(studio.shown().mood == snapshot.mood &&
                   studio.shown().face.zoom == snapshot.face.zoom);
        }
    }
    assert(studio.count() == 1 && studio.selectedMood() == Mood::Happy);
    assert(studio.theme().mood == Mood::Calm);
    PhotoInput next;
    next.mood = true;
    studio.update(1050, next);
    assert(studio.selectedMood() == Mood::Angry);
    studio.update(1100, next);
    assert(studio.selectedMood() == Mood::Surprised);
    studio.update(1150, next);
    assert(studio.selectedMood() == Mood::Calm);
    assert(!buttonA.update(false, 1200));
    assert(!buttonA.update(false, 1230)); // release never captures
    assert(!buttonA.update(true, 1300));
    next = {};
    next.shutter = buttonA.update(true, 1325);
    assert(studio.update(1325, next) && studio.count() == 2);
    next = {};
    next.exit = true;
    studio.update(1330, next);
    assert(!studio.active());
}

static void checkPoseAndPause() {
    PhotoStudio studio;
    Pet home;
    home.setMood(Mood::Sleepy, 0);
    studio.enter(0);
    PhotoInput next;
    next.mood = true;
    studio.update(50, next);
    studio.update(100, next);
    assert(studio.selectedMood() == Mood::Angry);
    for (uint32_t now = 150; now <= 4450; now += 50)
        studio.update(now, {});
    assert(studio.pose() == PhotoPose::Lens);
    next = {};
    next.pause = true;
    studio.update(4460, next);
    assert(studio.state() == PhotoState::Paused);
    next = {};
    next.shutter = true;
    next.mood = true;
    next.up = true;
    assert(!studio.update(24000, next));
    assert(studio.pose() == PhotoPose::Lens && studio.count() == 0 && studio.targetZoom() == 1);
    next = {};
    next.pause = true;
    studio.update(24100, next);
    assert(studio.state() == PhotoState::Preview);
    studio.update(24150, {});
    assert(studio.pose() == PhotoPose::Tilt);
    studio.present();
    assert(studio.shown().mood == Mood::Angry && home.mood() == Mood::Sleepy);
    for (uint32_t now = 24200; now <= 29350; now += 50)
        studio.update(now, {});
    assert(studio.pose() == PhotoPose::Blink);
    for (uint32_t now = 29400; now <= 34050; now += 50)
        studio.update(now, {});
    assert(studio.pose() == PhotoPose::Smile && studio.selectedMood() == Mood::Angry);
}

static void checkScoringAndSound() {
    PhotoStudio studio;
    studio.enter(0);
    auto theme = studio.theme();
    PhotoShot shot;
    shot.mood = theme.mood;
    shot.pose = theme.pose;
    shot.face.zoom = theme.zoom;
    assert(scorePhoto(shot, theme).total() == 100);
    shot.mood = Mood::Angry;
    shot.face.zoom = .7f;
    shot.pose = PhotoPose::Lens;
    assert(scorePhoto(shot, theme).total() == 13);
    PhotoTheme blink{"SNAP", Mood::Angry, .7f, PhotoPose::Blink};
    shot.pose = PhotoPose::Blink;
    shot.face.openness = .1f;
    assert(scorePhoto(shot, blink).total() == 100);
    shot.face.openness = 1;
    assert(scorePhoto(shot, blink).total() == 93);

    PhotoShutter audio;
    uint16_t freq = 0;
    uint32_t duration = 0;
    int calls = 0;
    auto sink = [&](uint16_t hz, uint32_t ms) {
        freq = hz;
        duration = ms;
        ++calls;
    };
    audio.start(UINT32_MAX - 40, sink);
    assert(freq == 2250 && duration == 32);
    audio.tick(UINT32_MAX - 2, sink);
    assert(freq == 1600 && duration == 48);
    audio.tick(45, sink);
    assert(freq == 0 && calls == 3);
    audio.start(100, sink);
    audio.stop(sink); // same stop used by C in the application
    assert(freq == 0 && calls == 5);
    audio.tick(180, sink);
    assert(calls == 5);
    audio.start(200, sink);
    audio.tick(300, sink); // a delayed loop must skip the already expired low tone
    assert(freq == 0 && calls == 7);
}

static void checkGeometryAndSessions() {
    static_assert(sizeof(PhotoShot) < 128, "a photo must remain geometry only");
    static_assert(sizeof(PhotoStudio) < 256, "session must stay fixed and small");
    PhotoStudio studio;
    uint32_t now = 0;
    for (int session = 0; session < 128; ++session) {
        studio.enter(now);
        assert(studio.count() == 0 && studio.best() == 0 && studio.selectedMood() == Mood::Calm);
        for (int sample = 0; sample < 80; ++sample) {
            PhotoInput input;
            input.up = sample < 40;
            input.down = sample >= 40;
            input.mood = sample % 7 == 0;
            studio.update(now += 50, input);
            studio.present();
            const auto &f = studio.shown().face;
            assert(validFace(f));
            for (int sign : {-1, 1}) {
                face::Point outline[face::EyeVertices];
                face::eyePath(outline, f.width, std::max(2.f, f.height * f.openness), f.radius,
                              f.tilt * sign + f.poseTilt, sign, f.weights);
                assert(face::eyeFill(outline, 96 + (-43 * sign + f.gazeX) * f.zoom,
                                     51 + f.gazeY * f.zoom, f.zoom * 1.12f, 0xffff,
                                     [](int x, int y, int w, uint16_t) {
                                         assert(x >= 0 && w > 0 && x + w <= face::FaceWidth &&
                                                y >= 0 && y < face::FaceHeight);
                                     }));
            }
        }
        PhotoInput exit;
        exit.exit = true;
        studio.update(++now, exit);
        assert(!studio.active());
    }
    FaceFrame invalid;
    invalid.zoom = std::numeric_limits<float>::quiet_NaN();
    assert(!validFace(invalid));
    invalid.zoom = 1.41f;
    assert(!validFace(invalid));
    invalid.zoom = 1;
    invalid.gazeX = std::numeric_limits<float>::infinity();
    assert(!validFace(invalid));
}

int main() {
    checkZoom();
    checkDebounceAndCapture();
    checkPoseAndPause();
    checkScoringAndSound();
    checkGeometryAndSessions();
    puts("PASS: photo entry/exit, bounded zoom, debounced keys, poses and pause, 60/300ms freeze, "
         "scoring, timed audio, repeated sessions and clipped geometry.");
}
