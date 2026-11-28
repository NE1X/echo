#include "FaceGeometry.h"
#include "View.h"
#include <stdio.h>

namespace echo {
namespace {
constexpr uint16_t Night = 0x0864, Panel = 0x0884, FaceBackground = 0x0883;
constexpr uint16_t Guides = 0x5d17, Violet = 0xb53f, Ice = 0xceff, Mint = 0x86fa;
constexpr uint16_t Pink = 0xf495, Muted = 0x7bf3;
constexpr int FaceTop = 55;
const char *poseName(PhotoPose pose) {
    constexpr const char *names[] = {"LENS", "HEAD TILT", "BLINK", "SMILE"};
    return names[static_cast<unsigned>(pose)];
}
const char *rating(unsigned score) {
    if (score >= 90)
        return "PERFECT PORTRAIT";
    if (score >= 75)
        return "GREAT PHOTO";
    if (score >= 50)
        return "NICE SNAP";
    return "TRY ANOTHER SHOT";
}
} // namespace

void View::drawPhotoStudio(uint32_t now, PhotoStudio &studio) {
    const auto state = studio.state();
    const bool changed = state != previousPhoto_;
    const bool redraw = photoFresh_ || previousPhoto_ == PhotoState::Flash;
    previousPhoto_ = state;
    photoFresh_ = false;
    if (state == PhotoState::Flash) {
        if (changed)
            lcd_.fillScreen(TFT_WHITE);
        return;
    }
    if (!redraw && !changed &&
        (state != PhotoState::Preview || now - lastPhotoFrame_ < renderHealth_.interval()))
        return;
    lastPhotoFrame_ = now;
    if (redraw) {
        lcd_.fillScreen(Night);
        lcd_.setTextWrap(false);
        lcd_.fillRect(20, 48, 280, 124, FaceBackground);
        lcd_.drawFastHLine(20, 45, 280, Guides);
        lcd_.drawFastHLine(20, 222, 280, Guides);
        for (int x : {28, 291}) {
            const int start = x == 28 ? x : x - 13;
            for (int y : {53, 166}) {
                lcd_.drawFastHLine(start, y, 14, Guides);
                lcd_.drawFastVLine(x, y == 53 ? y : y - 12, 13, Guides);
            }
        }
        label(16, 12, "ECHO PHOTO STUDIO", Violet, 2);
        label(20, 229, "UP/DOWN ZOOM  B MOOD  A SHUTTER", Ice);
        label(219, 229, "CTR PAUSE C EXIT", Muted);
        lcd_.drawFastHLine(52, 110, 5, Guides);
        lcd_.drawFastHLine(263, 110, 5, Guides);
    }
    if (state == PhotoState::Preview)
        studio.present();
    // Flash erases the whole LCD. Restore the captured pose from its parameters once.
    if (state == PhotoState::Preview || redraw)
        paintFace(now, studio.shown().face, FaceTop, true);

    char line[52];
    const auto &shot = studio.shown();
    if (redraw || changed) {
        lcd_.fillRect(223, 13, 97, 12, Night);
        snprintf(line, sizeof(line), "PHOTO %03lu", static_cast<unsigned long>(studio.count()));
        label(223, 13, line, Mint);
        lcd_.fillRect(20, 30, 280, 14, Night);
        label(20, 30, studio.theme().name, Pink);
        snprintf(line, sizeof(line), "%s %.2fx %s", moodName(studio.theme().mood),
                 studio.theme().zoom, poseName(studio.theme().pose));
        label(154, 32, line, Muted);
        lcd_.fillRect(20, 174, 280, 46, Panel);
    }
    const float zoom = shot.face.zoom;
    const unsigned zoomLabel = std::isfinite(zoom) && zoom >= .7f && zoom <= 1.4f
                                   ? std::lround(zoom * 100)
                                   : 100;
    if (redraw || changed || photoZoomLabel_ != zoomLabel || photoMoodLabel_ != shot.mood ||
        photoPoseLabel_ != shot.pose) {
        photoZoomLabel_ = zoomLabel;
        photoMoodLabel_ = shot.mood;
        photoPoseLabel_ = shot.pose;
        lcd_.fillRect(20, 174, 280, 13, Panel);
        snprintf(line, sizeof(line), "ZOOM %u.%02ux", zoomLabel / 100, zoomLabel % 100);
        label(26, 176, line, Ice);
        label(117, 174, moodName(shot.mood), Mint);
        label(174, 174, poseName(shot.pose), Ice);
        label(234, 174,
              state == PhotoState::Paused     ? "PAUSED"
              : state == PhotoState::Captured ? "CAPTURED"
                                              : "PREVIEW",
              Pink);
    }
    if (!redraw && !changed)
        return;
    if (studio.count()) {
        const auto score = studio.score();
        snprintf(line, sizeof(line), "SCORE %u  BEST %u", score.total(), studio.best());
        label(26, 190, line, Ice);
        label(161, 188, rating(score.total()), Violet);
        snprintf(line, sizeof(line), "MOOD %u/40  FRAME %u/35  TIME %u/25", score.mood,
                 score.framing, score.timing);
        label(26, 205, line, Muted);
    } else {
        label(26, 194, "CENTER PAUSE / RESUME   C EXIT", Muted);
    }
}
} // namespace echo
