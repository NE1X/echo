#include "PhotoStudio.h"
#include <algorithm>
#include <cmath>

namespace echo {
namespace {
constexpr Mood Moods[] = {Mood::Calm, Mood::Happy, Mood::Angry, Mood::Surprised};
constexpr PhotoTheme Themes[] = {{"HAPPY CLOSE-UP", Mood::Happy, 1.2f, PhotoPose::Smile},
                                 {"CALM PORTRAIT", Mood::Calm, 1.f, PhotoPose::Lens},
                                 {"ANGRY DETAIL", Mood::Angry, 1.35f, PhotoPose::Tilt},
                                 {"SURPRISE SNAP", Mood::Surprised, .85f, PhotoPose::Blink}};
constexpr uint16_t PoseLengths[] = {4500, 5200, 4700, 5600};
constexpr float MinZoom = .7f, MaxZoom = 1.4f;

float clamp(float x, float lo, float hi) {
    return std::max(lo, std::min(hi, x));
}
} // namespace

PhotoScore scorePhoto(const PhotoShot &shot, const PhotoTheme &theme) {
    PhotoScore result;
    result.mood = shot.mood == theme.mood ? 40 : 0;
    if (std::isfinite(shot.face.zoom) && std::isfinite(theme.zoom)) {
        const float error = std::abs(shot.face.zoom - theme.zoom);
        result.framing = static_cast<uint8_t>(std::lround(35 * (1 - clamp(error / .4f, 0, 1))));
    }
    if (!std::isfinite(shot.face.openness))
        return result;
    result.timing = shot.pose == theme.pose ? 18 : 6;
    const bool blink = theme.pose == PhotoPose::Blink;
    if (blink ? shot.face.openness <= .35f : shot.face.openness >= .9f)
        result.timing += 7;
    return result;
}

void PhotoStudio::enter(uint32_t now) {
    *this = PhotoStudio{};
    state_ = PhotoState::Preview;
    previous_ = now;
}

const PhotoTheme &PhotoStudio::theme() const {
    return Themes[theme_];
}
Mood PhotoStudio::selectedMood() const {
    return Moods[mood_];
}

bool PhotoStudio::update(uint32_t now, const PhotoInput &input) {
    const uint32_t elapsed = now - previous_;
    previous_ = now;
    if (!active())
        return false;
    if (input.exit) {
        state_ = PhotoState::Closed;
        return false;
    }
    if (state_ == PhotoState::Flash || state_ == PhotoState::Captured) {
        if (now - shutterAt_ >= 300) {
            state_ = PhotoState::Preview;
            theme_ = (theme_ + 1) % 4;
        } else if (now - shutterAt_ >= 60) {
            state_ = PhotoState::Captured;
        }
        return false; // no queued shutter, pause, zoom or mood changes during an exposure
    }
    if (input.pause) {
        state_ = state_ == PhotoState::Paused ? PhotoState::Preview : PhotoState::Paused;
        motionPending_ = 0;
        return false;
    }
    if (state_ == PhotoState::Paused)
        return false;
    if (input.shutter) {
        state_ = PhotoState::Flash;
        shutterAt_ = now;
        motionPending_ = 0;
        if (count_ < UINT32_MAX)
            ++count_;
        score_ = scorePhoto(shown_, theme());
        best_ = std::max<unsigned>(best_, score_.total());
        return true;
    }
    if (input.mood)
        mood_ = (mood_ + 1) % 4;
    const int8_t direction = input.up == input.down ? 0 : input.up ? 1 : -1;
    if (direction && direction != zoomDirection_)
        targetZoom_ = clamp(targetZoom_ + direction * .05f, MinZoom, MaxZoom);
    zoomDirection_ = direction;
    motionPending_ += std::min<uint32_t>(elapsed, 250);
    if (motionPending_ >= 50) {
        preview(motionPending_, input);
        motionPending_ = 0;
    }
    return false;
}

void PhotoStudio::preview(uint32_t elapsed, const PhotoInput &input) {
    const float dt = std::min<uint32_t>(elapsed, 250) * .001f;
    if (input.up != input.down)
        targetZoom_ = clamp(targetZoom_ + (input.up ? .65f : -.65f) * dt, MinZoom, MaxZoom);
    // Time-based easing with no overshoot, including after a long LCD frame.
    const float alpha = dt / (.075f + dt);
    currentZoom_ = clamp(currentZoom_ + (targetZoom_ - currentZoom_) * alpha, MinZoom, MaxZoom);
    if (std::abs(targetZoom_ - currentZoom_) < .001f)
        currentZoom_ = targetZoom_;
    const uint32_t step = std::min<uint32_t>(elapsed, 250);
    animationMs_ = (animationMs_ + step) % 26600; // common period of breath and natural blink
    poseMs_ += step;
    if (poseMs_ >= PoseLengths[static_cast<unsigned>(pose_)]) {
        poseMs_ -= PoseLengths[static_cast<unsigned>(pose_)];
        pose_ = static_cast<PhotoPose>((static_cast<unsigned>(pose_) + 1) % 4);
    }
    const float motion = dt / (.36f + dt);
    const float x = pose_ == PhotoPose::Tilt ? -5 : pose_ == PhotoPose::Smile ? 4 : 0;
    const float y = pose_ == PhotoPose::Smile ? -3 : 0;
    gazeX_ += motion * (x - gazeX_);
    gazeY_ += motion * (y - gazeY_);
    tilt_ += motion * ((pose_ == PhotoPose::Tilt ? .12f : 0) - tilt_);
    smile_ += motion * ((pose_ == PhotoPose::Smile ? .75f : 0) - smile_);
}

void PhotoStudio::present() {
    if (state_ != PhotoState::Preview)
        return;
    shown_.mood = selectedMood();
    shown_.pose = pose_;
    auto &face = shown_.face;
    transitionFace(face, shown_.mood);
    face.gazeX = gazeX_;
    face.gazeY = gazeY_;
    face.poseTilt = tilt_;
    face.smile = smile_;
    face.zoom = currentZoom_;
    face.breath = std::sin((animationMs_ % 3800) * .00165347f);
    // The Blink pose periodically offers a visible scoring window. Other poses blink independently.
    uint32_t phase = pose_ == PhotoPose::Blink ? poseMs_ % 1350 : animationMs_ % 3800;
    const uint32_t start = pose_ == PhotoPose::Blink ? 450 : 2800;
    const uint32_t duration = pose_ == PhotoPose::Blink ? 260 : 180;
    face.openness = 1;
    if (phase >= start && phase < start + duration)
        face.openness = std::max(.09f, std::abs(2.f * (phase - start) / duration - 1));
}
} // namespace echo
