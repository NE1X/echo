#pragma once
#include "UiGlyphs.h"
namespace echo {
namespace ui {
// Bounded UTF-8 subset renderer. Unknown glyphs use '?' rather than broken UTF-8.
template <class Pixel, class Ascii>
bool drawText(const char *text, int x, int y, int size, uint16_t color, Pixel pixel, Ascii ascii) {
    text = translate(text);
    if (size < 1 || size > 2)
        return false;
    bool ok = true;
    for (unsigned budget = 0; *text && budget < 160; ++budget) {
        uint32_t code = static_cast<uint8_t>(*text++);
        if (code >= 0xe0 && code < 0xf0) {
            if (!text[0] || !text[1] || (uint8_t(text[0]) & 0xc0) != 0x80 ||
                (uint8_t(text[1]) & 0xc0) != 0x80) {
                code = '?';
                ok = false;
            } else {
                code =
                    ((code & 15) << 12) | ((uint8_t(text[0]) & 63) << 6) | (uint8_t(text[1]) & 63);
                text += 2;
            }
        } else if (code >= 128) {
            code = '?';
            ok = false;
        }
        int w = (code < 128 ? 6 : 12) * size;
        if (x + w > 320)
            return ok;
        if (code < 128) {
            if (x >= 0 && y >= 0 && y + 8 * size <= 240)
                ascii(x, y, size, char(code));
        } else {
            const Glyph *glyph = nullptr;
            for (const auto &g : Glyphs)
                if (g.code == code) {
                    glyph = &g;
                    break;
                }
            if (!glyph) {
                ok = false;
                if (x >= 0 && y >= 0 && y + 8 * size <= 240)
                    ascii(x, y, size, '?');
            } else
                for (int row = 0; row < 12; ++row)
                    for (int col = 0; col < 12; ++col)
                        if (glyph->rows[row] & (1 << (11 - col)))
                            for (int dy = 0; dy < size; ++dy)
                                for (int dx = 0; dx < size; ++dx) {
                                    int px = x + col * size + dx, py = y + row * size + dy;
                                    if (px >= 0 && px < 320 && py >= 0 && py < 240)
                                        pixel(px, py, color);
                                }
        }
        x += w;
    }
    return ok;
}
} // namespace ui
} // namespace echo
