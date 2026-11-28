#pragma once
#include "EchoCore.h"

namespace echo {
// All parameters needed to draw a face at an instant. Holds no LCD pixels.
struct FaceFrame {
    float width = 44, height = 49, radius = 18, tilt = 0, curious = 0;
    float colors[3]{137, 217, 255}, weights[3]{};
    float gazeX = 0, gazeY = 0, openness = 1, breath = 0;
    float zoom = 1, poseTilt = 0, smile = 0;
};

void transitionFace(FaceFrame &frame, Mood target);
bool validFace(const FaceFrame &frame);
} // namespace echo
