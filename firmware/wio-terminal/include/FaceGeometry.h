#pragma once
#include <cmath>
#include <algorithm>
#include <stdint.h>
namespace echo {
namespace face {
struct Point {
    float x, y;
};
// Web Canvas smile, slant and droop cubic controls, as percentages of width/height.
constexpr int8_t Contours[3][9][6] = {
    {
        {-50, -15},
        {-50, -36, -40, -51, -25, -51},
        {-8, -54, 10, -49, 25, -45},
        {41, -41, 50, -29, 50, -12},
        {51, 2, 50, 13, 45, 23},
        {41, 31, 33, 35, 24, 33},
        {8, 24, -10, 22, -25, 26},
        {-41, 30, -50, 20, -50, 8},
        {-51, 1, -50, -8, -50, -15},
    },
    {
        {-50, -28},
        {-50, -42, -46, -53, -36, -48},
        {-12, -38, 19, -10, 39, 6},
        {46, 12, 50, 15, 49, 22},
        {50, 31, 48, 37, 40, 40},
        {35, 46, 29, 48, 22, 48},
        {6, 50, -17, 50, -34, 45},
        {-46, 43, -50, 35, -50, 22},
        {-50, 6, -50, -13, -50, -28},
    },
    {
        {-50, -5},
        {-50, -23, -44, -35, -36, -32},
        {-11, -10, 13, -12, 35, -37},
        {44, -43, 50, -30, 50, -15},
        {50, 2, 48, 15, 43, 23},
        {39, 35, 30, 42, 22, 43},
        {6, 50, -16, 47, -30, 40},
        {-40, 35, -47, 30, -48, 19},
        {-51, 11, -50, 2, -50, -5},
    },
};
constexpr int EyeVertices = 40;
constexpr int FaceX = 64, FaceY = 51, FaceWidth = 192, FaceHeight = 111;

inline void eyePath(Point *out, float w, float h, float radius, float angle, float sign,
                    const float *weights) {
    const float r = fminf(radius, fminf(w / 2, h / 2));
    const float l = -w / 2, t = -h / 2, b = h / 2, right = w / 2, q = r * 0.44771525f;
    const float rest[9][6] = {{l, t + r},
                              {l, t + q, l + q, t, l + r, t},
                              {l + r, t, right - r, t, right - r, t},
                              {right - q, t, right, t + q, right, t + r},
                              {right, t + r, right, b - r, right, b - r},
                              {right, b - q, right - q, b, right - r, b},
                              {right - r, b, l + r, b, l + r, b},
                              {l + q, b, l, b - q, l, b - r},
                              {l, b - r, l, t + r, l, t + r}};
    const float neutral = 1 - weights[0] - weights[1] - weights[2];
    float path[9][6]{};
    for (int i = 0; i < 9; ++i) {
        for (int j = 0; j < (i == 0 ? 2 : 6); ++j) {
            const float axis = j % 2 ? h : w;
            path[i][j] = rest[i][j] * neutral;
            for (int k = 0; k < 3; ++k)
                path[i][j] += Contours[k][i][j] * 0.01f * axis * weights[k];
        }
    }
    const float c = cosf(angle), s = sinf(angle);
    unsigned index = 0;
    float prevX = path[0][0], prevY = path[0][1];
    for (int segment = 1; segment < 9; ++segment) {
        const float *p = path[segment];
        for (int step = 0; step < 5; ++step) {
            const float u = step * 0.2f, v = 1 - u;
            const float x = sign * (v * v * v * prevX + 3 * v * v * u * p[0] +
                                    3 * v * u * u * p[2] + u * u * u * p[4]);
            const float y =
                v * v * v * prevY + 3 * v * v * u * p[1] + 3 * v * u * u * p[3] + u * u * u * p[5];
            out[index++] = {x * c - y * s, x * s + y * c};
        }
        prevX = p[4];
        prevY = p[5];
    }
}

template <class Span>
bool eyeFill(const Point *outline, float cx, float cy, float scale, uint16_t color, Span span) {
    if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(scale) || scale < .5f ||
        scale > 2 || std::abs(cx) > 320 || std::abs(cy) > 240)
        return false;
    float minY = 100, maxY = -100;
    for (int i = 0; i < EyeVertices; ++i) {
        if (!std::isfinite(outline[i].x) || !std::isfinite(outline[i].y) ||
            std::abs(outline[i].x) > 256 || std::abs(outline[i].y) > 256)
            return false;
        minY = fminf(minY, outline[i].y);
        maxY = fmaxf(maxY, outline[i].y);
    }
    int first = std::max(0, int(floorf(cy + minY * scale))),
        last = std::min(FaceHeight - 1, int(ceilf(cy + maxY * scale)));
    for (int y = first; y <= last; ++y) {
        float local = (y + .5f - cy) / scale, intersections[EyeVertices];
        int count = 0;
        for (int i = 0; i < EyeVertices; ++i) {
            const Point a = outline[i], b = outline[(i + 1) % EyeVertices];
            if ((a.y > local) == (b.y > local))
                continue;
            float x = a.x + (b.x - a.x) * (local - a.y) / (b.y - a.y);
            if (!std::isfinite(x) || count >= EyeVertices)
                return false;
            int j = count++;
            while (j > 0 && intersections[j - 1] > x) {
                intersections[j] = intersections[j - 1];
                --j;
            }
            intersections[j] = x;
        }
        uint16_t rowColor = y % 3 == 1 ? (color & 0xf7deu) - ((color & 0xe71cu) >> 3) : color;
        for (int i = 0; i + 1 < count; i += 2) {
            int l = std::max(0, int(ceilf(cx + intersections[i] * scale))),
                r = std::min(FaceWidth - 1, int(floorf(cx + intersections[i + 1] * scale)));
            if (r >= l)
                span(l, y, r - l + 1, rowColor);
        }
    }
    return true;
}
} // namespace face
} // namespace echo
