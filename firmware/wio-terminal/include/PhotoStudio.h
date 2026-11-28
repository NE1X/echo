#pragma once
#include "FaceFrame.h"

namespace echo {
enum class PhotoState { Closed, Preview, Flash, Captured, Paused };
enum class PhotoPose : uint8_t { Lens, Tilt, Blink, Smile };
struct PhotoTheme {
    const char *name;
    Mood mood;
    float zoom;
    PhotoPose pose;
};
struct PhotoInput {
    bool up = false, down = false, shutter = false, mood = false, exit = false, pause = false;
};
struct PhotoShot {
    FaceFrame face;
    Mood mood = Mood::Calm;
    PhotoPose pose = PhotoPose::Lens;
};
struct PhotoScore {
    uint8_t mood = 0, framing = 0, timing = 0;
    unsigned total() const {
        return mood + framing + timing;
    }
};

PhotoScore scorePhoto(const PhotoShot &shot, const PhotoTheme &theme);

class PhotoStudio {
  public:
    void enter(uint32_t now);
    bool update(uint32_t now, const PhotoInput &input); // true on a single accepted shutter edge
    void present(); // update the snapshot used by the next exposure
    PhotoState state() const {
        return state_;
    }
    bool active() const {
        return state_ != PhotoState::Closed;
    }
    const PhotoShot &shown() const {
        return shown_;
    }
    const PhotoTheme &theme() const;
    PhotoScore score() const {
        return score_;
    }
    unsigned best() const {
        return best_;
    }
    uint32_t count() const {
        return count_;
    }
    float targetZoom() const {
        return targetZoom_;
    }
    float currentZoom() const {
        return currentZoom_;
    }
    Mood selectedMood() const;
    PhotoPose pose() const {
        return pose_;
    }

  private:
    PhotoState state_ = PhotoState::Closed;
    PhotoShot shown_;
    PhotoScore score_;
    uint32_t previous_ = 0, shutterAt_ = 0, poseMs_ = 0, animationMs_ = 0, count_ = 0;
    uint8_t mood_ = 0, theme_ = 0, best_ = 0;
    uint16_t motionPending_ = 0;
    int8_t zoomDirection_ = 0;
    PhotoPose pose_ = PhotoPose::Lens;
    float targetZoom_ = 1, currentZoom_ = 1;
    float gazeX_ = 0, gazeY_ = 0, tilt_ = 0, smile_ = 0;
    void preview(uint32_t elapsed, const PhotoInput &input);
};
} // namespace echo
