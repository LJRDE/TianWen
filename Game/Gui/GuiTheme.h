#pragma once

#include "D2DTypes.h"

namespace gui {
namespace theme {

// 基础色板：深灰与黑的战术风格，银色作为强调色
constexpr Color background = argb(0x080808);
constexpr Color panel = argb(0x111111);
constexpr Color panelAlt = argb(0x0C0C0C);
constexpr Color panelRaised = argb(0x1D1D1D);
constexpr Color panelHover = argb(0x282828);
constexpr Color border = argb(0x2B2B2B);
constexpr Color borderStrong = argb(0x4A4A4A);
constexpr Color text = argb(0xECECEC);
constexpr Color textMuted = argb(0xA2A2A2);
constexpr Color textDim = argb(0x6D6D6D);
constexpr Color accent = argb(0xC6CBD0);
constexpr Color accentSoft = argb(0x34383C);
constexpr Color accentText = argb(0x0A0A0A);
constexpr Color silver = argb(0xD2D7DC);
constexpr Color silverBright = argb(0xECEFF2);

constexpr Color sideA = argb(0x8FB0CF);
constexpr Color sideASoft = argb(0x202B36);
constexpr Color sideB = argb(0xD98080);
constexpr Color sideBSoft = argb(0x382325);

constexpr Color success = argb(0x79BF8B);
constexpr Color warning = argb(0xD8B468);
constexpr Color danger = argb(0xD96C6C);

constexpr Color canvas = argb(0x050505);
constexpr Color grid = argb(0x151515);
constexpr Color gridStrong = argb(0x272727);
constexpr Color missile = argb(0xD8C08A);

// 布局参数
constexpr float topBarHeight = 56.0f;
constexpr float leftPanelWidth = 300.0f;
constexpr float rightPanelWidth = 300.0f;
constexpr float panelPadding = 14.0f;
constexpr float cornerRadius = 6.0f;
constexpr float buttonRadius = 0.0f;

} // namespace theme
} // namespace gui
