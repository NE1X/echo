#include "FaceFrame.h"
#include <cmath>

namespace echo {
namespace {
struct Style {
    float width, height, radius, tilt;
    uint8_t r, g, b;
};
constexpr Style Styles[] = {{44, 49, 18, 0, 137, 217, 255},      {44, 40, 20, 0, 140, 235, 212},
                            {40, 56, 18, -0.10f, 189, 157, 255}, {49, 28, 11, 0, 255, 131, 156},
                            {48, 14, 10, 0, 139, 149, 198},      {38, 65, 19, 0, 255, 217, 149}};

bool bounded(float value, float low, float high) {
    return std::isfinite(value) && value >= low && value <= high;
}
} // namespace

void transitionFace(FaceFrame &f, Mood target) {
    auto index = static_cast<unsigned>(target);
    if (index >= static_cast<unsigned>(Mood::Count))
        return;
    const auto &style = Styles[index];
    f.width += .23f * (style.width - f.width);
    f.height += .23f * (style.height - f.height);
    f.radius += .23f * (style.radius - f.radius);
    f.tilt += .23f * (style.tilt - f.tilt);
    f.curious += .23f * ((target == Mood::Curious ? .25f : 0) - f.curious);
    const float colors[] = {float(style.r), float(style.g), float(style.b)};
    const Mood shapes[] = {Mood::Happy, Mood::Angry, Mood::Sleepy};
    for (int i = 0; i < 3; ++i) {
        f.colors[i] += .23f * (colors[i] - f.colors[i]);
        f.weights[i] += .23f * ((target == shapes[i] ? 1.0f : 0) - f.weights[i]);
    }
}

bool validFace(const FaceFrame &f) {
    if (!bounded(f.width, 1, 100) || !bounded(f.height, 1, 100) || !bounded(f.radius, 0, 50) ||
        !bounded(f.tilt, -2, 2) || !bounded(f.curious, 0, 1) || !bounded(f.gazeX, -32, 32) ||
        !bounded(f.gazeY, -32, 32) || !bounded(f.openness, 0, 1) || !bounded(f.breath, -1, 1) ||
        !bounded(f.zoom, .7f, 1.4f) || !bounded(f.poseTilt, -.3f, .3f) || !bounded(f.smile, 0, 1))
        return false;
    for (float w : f.weights)
        if (!bounded(w, 0, 1.01f))
            return false;
    for (float c : f.colors)
        if (!bounded(c, 0, 255))
            return false;
    return true;
}
} // namespace echo
