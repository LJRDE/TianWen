#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include "TextUtil.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace gui {

using Color = uint32_t;

constexpr Color argb(uint32_t rgb, uint32_t alpha = 0xFF) {
    return (alpha << 24) | (rgb & 0x00FFFFFFu);
}

constexpr uint32_t alphaOf(Color color) {
    return (color >> 24) & 0xFFu;
}

constexpr uint32_t redOf(Color color) {
    return (color >> 16) & 0xFFu;
}

constexpr uint32_t greenOf(Color color) {
    return (color >> 8) & 0xFFu;
}

constexpr uint32_t blueOf(Color color) {
    return color & 0xFFu;
}

constexpr Color withAlpha(Color color, int alpha) {
    const int clamped = alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha);
    return (color & 0x00FFFFFFu) | (static_cast<uint32_t>(clamped) << 24);
}

inline Color mixColor(Color a, Color b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    const auto mixChannel = [t](uint32_t x, uint32_t y) {
        return static_cast<uint32_t>(x + (y - x) * t + 0.5f);
    };
    return argb((mixChannel(redOf(a), redOf(b)) << 16) |
                    (mixChannel(greenOf(a), greenOf(b)) << 8) |
                    mixChannel(blueOf(a), blueOf(b)),
                mixChannel(alphaOf(a), alphaOf(b)));
}

inline D2D1_COLOR_F toD2DColor(Color color) {
    return D2D1::ColorF(redOf(color) / 255.0f,
                        greenOf(color) / 255.0f,
                        blueOf(color) / 255.0f,
                        alphaOf(color) / 255.0f);
}

using Rect = D2D1_RECT_F;

inline Rect makeRect(float left, float top, float right, float bottom) {
    return D2D1::RectF(left, top, right, bottom);
}

inline float rectWidth(const Rect& rect) {
    return rect.right - rect.left;
}

inline float rectHeight(const Rect& rect) {
    return rect.bottom - rect.top;
}

inline bool rectContains(const Rect& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

inline bool rectEmpty(const Rect& rect) {
    return rect.right <= rect.left || rect.bottom <= rect.top;
}

inline Rect insetRect(const Rect& rect, float dx, float dy) {
    return makeRect(rect.left + dx, rect.top + dy, rect.right - dx, rect.bottom - dy);
}

inline Rect offsetRect(const Rect& rect, float dx, float dy) {
    return makeRect(rect.left + dx, rect.top + dy, rect.right + dx, rect.bottom + dy);
}

inline float clampFloat(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

inline double clampDouble(double value, double low, double high) {
    return value < low ? low : (value > high ? high : value);
}

inline std::wstring toWide(const char* text) {
    if (!text) {
        return std::wstring();
    }
    return textutil::utf8ToWide(text);
}

} // namespace gui
