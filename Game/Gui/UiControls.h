#pragma once

#include "D2DRenderer.h"
#include "GuiTheme.h"

#include <string>
#include <vector>

namespace gui {

struct HitRegion {
    int id = 0;
    Rect rect = makeRect(0, 0, 0, 0);
};

enum class ButtonVariant {
    Primary,
    Secondary,
    Ghost,
    SideA,
    SideB,
    Danger,
    Menu,
    MenuDisabled,
    Toolbar,
    ToolbarActive,
};

// 轻量立即模式 UI 上下文：只保存命中区域和鼠标位置，不持有业务状态。
class UiContext {
public:
    void beginFrame(float mouseX, float mouseY) {
        mouseX_ = mouseX;
        mouseY_ = mouseY;
        hits_.clear();
    }

    float mouseX() const { return mouseX_; }
    float mouseY() const { return mouseY_; }

    bool isHovered(const Rect& rect) const {
        return rectContains(rect, mouseX_, mouseY_);
    }

    void registerHit(int id, const Rect& rect) {
        if (id != 0 && !rectEmpty(rect)) {
            hits_.push_back(HitRegion{id, rect});
        }
    }

    int hitTest(float x, float y) const {
        for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
            if (rectContains(it->rect, x, y)) {
                return it->id;
            }
        }
        return 0;
    }

    bool hasHits() const { return !hits_.empty(); }

    void clearHits() { hits_.clear(); }

private:
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    std::vector<HitRegion> hits_;
};

inline void drawPanel(D2DRenderer& renderer, const Rect& rect, Color fill,
                      Color borderColor, float radius = theme::cornerRadius) {
    renderer.fillRoundedRect(rect, radius, fill);
    if (alphaOf(borderColor) > 0) {
        renderer.drawRoundedRect(rect, radius, borderColor, 1.0f);
    }
}

inline void drawProgressBar(D2DRenderer& renderer, const Rect& rect, float fraction,
                            Color fillColor, Color backColor = argb(0x222222)) {
    fraction = clampFloat(fraction, 0.0f, 1.0f);
    renderer.fillRoundedRect(rect, rectHeight(rect) * 0.5f, backColor);
    if (fraction > 0.001f) {
        const float width = rectWidth(rect) * fraction;
        const Rect filled = makeRect(rect.left, rect.top, rect.left + width, rect.bottom);
        renderer.fillRoundedRect(filled, rectHeight(rect) * 0.5f, fillColor);
    }
}

inline void drawButton(D2DRenderer& renderer, UiContext& ui, int id, const Rect& rect,
                       const std::wstring& label, ButtonVariant variant,
                       bool enabled = true, bool selected = false,
                       FontStyle fontStyle = FontStyle::Button) {
    const bool hover = enabled && ui.isHovered(rect);

    Color fill = theme::panelRaised;
    Color border = theme::borderStrong;
    Color textColor = theme::text;

    switch (variant) {
        case ButtonVariant::Primary:
            fill = hover ? theme::silverBright : theme::silver;
            border = fill;
            textColor = theme::accentText;
            break;
        case ButtonVariant::Secondary:
            fill = hover ? theme::panelHover : theme::panelRaised;
            border = hover ? theme::accent : theme::borderStrong;
            textColor = theme::text;
            break;
        case ButtonVariant::Ghost:
            fill = hover ? theme::panelHover : argb(0x000000, 0);
            border = hover ? theme::borderStrong : argb(0x000000, 0);
            textColor = hover ? theme::text : theme::textMuted;
            break;
        case ButtonVariant::SideA:
            fill = hover ? mixColor(theme::sideA, argb(0xFFFFFF), 0.10f)
                         : withAlpha(theme::sideA, 0x2E);
            border = theme::sideA;
            textColor = argb(0xD9E4EF);
            break;
        case ButtonVariant::SideB:
            fill = hover ? mixColor(theme::sideB, argb(0xFFFFFF), 0.10f)
                         : withAlpha(theme::sideB, 0x2E);
            border = theme::sideB;
            textColor = argb(0xF0DEDE);
            break;
        case ButtonVariant::Danger:
            fill = hover ? mixColor(theme::danger, argb(0xFFFFFF), 0.12f)
                         : withAlpha(theme::danger, 0x30);
            border = theme::danger;
            textColor = argb(0xF2E0E0);
            break;
        case ButtonVariant::Menu:
            fill = hover ? theme::panelHover : theme::panel;
            border = hover ? theme::accent : theme::border;
            textColor = theme::text;
            break;
        case ButtonVariant::MenuDisabled:
            fill = hover ? theme::panel : theme::panelAlt;
            border = theme::border;
            textColor = hover ? theme::textMuted : theme::textDim;
            break;
        case ButtonVariant::Toolbar:
            fill = hover ? theme::panelHover : theme::panelRaised;
            border = hover ? theme::borderStrong : theme::border;
            textColor = theme::text;
            break;
        case ButtonVariant::ToolbarActive:
            fill = hover ? theme::silverBright : theme::silver;
            border = fill;
            textColor = theme::accentText;
            break;
    }

    if (!enabled) {
        fill = withAlpha(fill, 0x40);
        border = withAlpha(border, 0x55);
        textColor = withAlpha(textColor, 0x70);
    } else if (selected) {
        fill = mixColor(fill, theme::accent, 0.22f);
        border = theme::accent;
        textColor = theme::text;
    }

    renderer.fillRoundedRect(rect, theme::buttonRadius, fill);
    if (alphaOf(border) > 0) {
        renderer.drawRoundedRect(rect, theme::buttonRadius, border, selected ? 1.5f : 1.0f);
    }
    renderer.drawText(label, insetRect(rect, 6.0f, 0.0f), fontStyle, textColor,
                      HAlign::Center, VAlign::Center);

    if (enabled) {
        ui.registerHit(id, rect);
    }
}

inline void drawDivider(D2DRenderer& renderer, float x1, float x2, float y,
                        Color color = theme::border) {
    renderer.drawLine(x1, y, x2, y, color, 1.0f);
}

} // namespace gui
