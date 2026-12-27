#pragma once

#include "D2DTypes.h"
#include "../BattleZone.h"

namespace gui {

// 世界坐标（单位 km，y 轴向上）与屏幕坐标（像素/DIP，y 轴向下）之间的变换。
class BattleCamera {
public:
    void setViewport(const Rect& viewport) {
        viewport_ = viewport;
    }

    const Rect& viewport() const {
        return viewport_;
    }

    void setAutoFit(bool enabled) {
        autoFit_ = enabled;
    }

    bool autoFit() const {
        return autoFit_;
    }

    double scale() const {
        return scale_;
    }

    double centerX() const {
        return centerX_;
    }

    double centerY() const {
        return centerY_;
    }

    // 根据世界包围盒自动适配视口（仅在 autoFit 开启时修改视角）。
    void fitBounds(double minX, double minY, double maxX, double maxY,
                   float padding = 84.0f) {
        const double viewW = static_cast<double>(rectWidth(viewport_));
        const double viewH = static_cast<double>(rectHeight(viewport_));
        if (viewW <= 1.0 || viewH <= 1.0) {
            return;
        }

        double spanX = std::max(1.0, maxX - minX);
        double spanY = std::max(1.0, maxY - minY);
        // 单点或过于扁平的阵型也保留合理视野
        const double minSpan = 2000.0;
        if (spanX < minSpan) {
            const double grow = (minSpan - spanX) * 0.5;
            minX -= grow;
            maxX += grow;
            spanX = minSpan;
        }
        if (spanY < minSpan) {
            const double grow = (minSpan - spanY) * 0.5;
            minY -= grow;
            maxY += grow;
            spanY = minSpan;
        }

        const double usableW = std::max(1.0, viewW - padding * 2.0);
        const double usableH = std::max(1.0, viewH - padding * 2.0);
        double fit = std::min(usableW / spanX, usableH / spanY);
        if (!std::isfinite(fit) || fit <= 0.0) {
            fit = 1.0;
        }
        fitScale_ = fit;
        hasFit_ = true;

        if (autoFit_) {
            scale_ = fit;
            centerX_ = (minX + maxX) * 0.5;
            centerY_ = (minY + maxY) * 0.5;
        }
    }

    D2D1_POINT_2F worldToScreen(double wx, double wy) const {
        const float midX = (viewport_.left + viewport_.right) * 0.5f;
        const float midY = (viewport_.top + viewport_.bottom) * 0.5f;
        const double sx = (wx - centerX_) * scale_ + midX;
        const double sy = midY - (wy - centerY_) * scale_;
        return D2D1::Point2F(static_cast<float>(sx), static_cast<float>(sy));
    }

    Position2D screenToWorld(float sx, float sy) const {
        const float midX = (viewport_.left + viewport_.right) * 0.5f;
        const float midY = (viewport_.top + viewport_.bottom) * 0.5f;
        Position2D result;
        result.x = (static_cast<double>(sx) - midX) / scale_ + centerX_;
        result.y = centerY_ - (static_cast<double>(sy) - midY) / scale_;
        return result;
    }

    void panByPixels(float dx, float dy) {
        if (scale_ <= 0.0) {
            return;
        }
        centerX_ -= static_cast<double>(dx) / scale_;
        centerY_ += static_cast<double>(dy) / scale_;
        autoFit_ = false;
    }

    void zoomAt(float screenX, float screenY, double factor) {
        if (scale_ <= 0.0 || factor <= 0.0) {
            return;
        }
        const Position2D before = screenToWorld(screenX, screenY);
        double nextScale = scale_ * factor;
        const double minScale = hasFit_ ? fitScale_ * 0.05 : 1e-9;
        const double maxScale = hasFit_ ? fitScale_ * 60.0 : 1e6;
        nextScale = clampDouble(nextScale, minScale, maxScale);
        if (nextScale == scale_) {
            return;
        }
        scale_ = nextScale;
        const float midX = (viewport_.left + viewport_.right) * 0.5f;
        const float midY = (viewport_.top + viewport_.bottom) * 0.5f;
        centerX_ = before.x - (static_cast<double>(screenX) - midX) / scale_;
        centerY_ = before.y + (static_cast<double>(screenY) - midY) / scale_;
        autoFit_ = false;
    }

    void resetAutoFit() {
        autoFit_ = true;
    }

private:
    Rect viewport_ = makeRect(0, 0, 1, 1);
    double centerX_ = 0.0;
    double centerY_ = 0.0;
    double scale_ = 1.0;
    double fitScale_ = 1.0;
    bool hasFit_ = false;
    bool autoFit_ = true;
};

} // namespace gui
