#pragma once
#include "WioHAL.h"
#include "EchoCore.h"
#include "CloudClient.h"
#include "DeviceInputs.h"
#include "RenderHealth.h"
#include "PhotoStudio.h"

namespace echo {
enum class Screen : uint8_t {
    Home,
    Menu,
    Intro,
    PhotoIntro,
    Game,
    Pause,
    Results,
    Calibration,
    Diagnostics,
    LcdTest
};

enum class MenuItem : uint8_t {
    Lightbound,
    GravityShift,
    PhotoStudio,
    Calibration,
    Diagnostics,
    Count
};

struct NetworkPanel {
    const char *wifi, *server, *pair, *result;
    bool heartbeat;
    int http;
};

class View {
  public:
    explicit View(TFT_eSPI &lcd) : lcd_(lcd), face_(&lcd) {}
    void begin();
    void invalidate() {
        page_ = Screen::LcdTest;
        lastInfo_ = -1;
        photoFresh_ = true;
    }
    void draw(uint32_t now, Screen page, uint8_t choice, const Pet &pet, const Sensors &sensors,
              const Lightbound &game, const EventLog &log, NetworkState network,
              const DeviceInputs *inputs = nullptr, const NetworkPanel *panel = nullptr);
    uint32_t frames() const {
        return frames_;
    }
    uint32_t meanRenderUs() const {
        return frames_ ? renderTotal_ / frames_ : 0;
    }
    uint32_t maxRenderUs() const {
        return maxRender_;
    }
    uint32_t renderErrors() const {
        return renderErrors_;
    }
    bool lightweight() const {
        return renderHealth_.lightweight();
    }
    RenderMode renderMode() const {
        return renderHealth_.mode();
    }
    RenderFault renderFault() const {
        return renderHealth_.fault();
    }
    void drawPhotoStudio(uint32_t now, PhotoStudio &studio);
    void networkBusy(const char *message);
    bool faceReady() const {
        return faceReady_;
    }

  private:
    TFT_eSPI &lcd_;
    TFT_eSprite face_;
    uint32_t frames_ = 0, maxRender_ = 0, renderErrors_ = 0;
    uint64_t renderTotal_ = 0;
    RenderHealth renderHealth_;
    void recordFrame(uint32_t now, uint32_t us);
    bool faceReady_ = false;
    Screen page_ = Screen::LcdTest;
    uint32_t lastFrame_ = 0, lastStatus_ = 0, lastSeconds_ = UINT32_MAX;
    int lastInfo_ = -1;
    Cell previous_{-1, -1};
    Notice notice_ = Notice::None;
    bool joystick_ = false, assisted_ = false;
    bool wasDark_ = false, bumped_ = false;
    FaceFrame homeFace_;
    PhotoState previousPhoto_ = PhotoState::Closed;
    uint32_t lastPhotoFrame_ = 0;
    bool photoFresh_ = true;
    unsigned photoZoomLabel_ = 0;
    Mood photoMoodLabel_ = Mood::Count;
    PhotoPose photoPoseLabel_ = PhotoPose::Lens;

    void frame(const char *title, const char *footer);
    void label(int x, int y, const char *text, uint16_t color, uint8_t size = 1);
    void petFace(uint32_t now, const Pet &pet);
    void paintFace(uint32_t now, const FaceFrame &face, int top, bool studio);
    void tile(Cell p, bool dark);
    void maze(const Lightbound &game, bool dark, bool fresh);
};
} // namespace echo
