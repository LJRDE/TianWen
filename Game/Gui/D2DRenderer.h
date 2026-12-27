#pragma once

#include "D2DTypes.h"

#include <wrl/client.h>

#include <unordered_map>
#include <vector>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

// windows.h 把 DrawText 宏定义为 DrawTextW，这里需要调用 ID2D1RenderTarget::DrawText 方法
#ifdef DrawText
#undef DrawText
#endif

namespace gui {

enum class FontStyle {
    Title,
    Subtitle,
    Heading,
    Body,
    BodyStrong,
    Small,
    Tiny,
    Button,
    BigNumber,
    Mono,
};

enum class HAlign {
    Left,
    Center,
    Right,
};

enum class VAlign {
    Top,
    Center,
    Bottom,
};

// Direct2D + DirectWrite 封装：只暴露基础图元和文字绘制，不关心业务。
class D2DRenderer {
public:
    bool initialize(HWND hwnd) {
        if (!hwnd) {
            return false;
        }
        hwnd_ = hwnd;
        if (!factory_) {
            ID2D1Factory* factory = nullptr;
            const HRESULT hr = D2D1CreateFactory(
                D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                nullptr, reinterpret_cast<void**>(&factory));
            if (FAILED(hr) || !factory) {
                return false;
            }
            factory_.Attach(factory);
        }
        if (!dwrite_) {
            IDWriteFactory* dwrite = nullptr;
            const HRESULT hr = DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(&dwrite));
            if (FAILED(hr) || !dwrite) {
                return false;
            }
            dwrite_.Attach(dwrite);
        }
        return true;
    }

    void setDpi(float dpi) {
        if (dpi <= 0.0f) {
            dpi = 96.0f;
        }
        if (std::fabs(dpi - dpi_) < 0.01f) {
            return;
        }
        dpi_ = dpi;
        updateLogicalSize();
        if (target_) {
            target_->SetDpi(dpi_, dpi_);
            if (pixelWidth_ > 0 && pixelHeight_ > 0) {
                target_->Resize(D2D1::SizeU(pixelWidth_, pixelHeight_));
            }
        }
    }

    float dipScale() const {
        return 96.0f / dpi_;
    }

    float logicalWidth() const {
        return logicalWidth_;
    }

    float logicalHeight() const {
        return logicalHeight_;
    }

    void resize(UINT pixelWidth, UINT pixelHeight) {
        pixelWidth_ = pixelWidth;
        pixelHeight_ = pixelHeight;
        updateLogicalSize();
        if (target_ && pixelWidth > 0 && pixelHeight > 0) {
            const HRESULT hr = target_->Resize(D2D1::SizeU(pixelWidth, pixelHeight));
            if (FAILED(hr)) {
                discardTarget();
            }
        }
    }

    bool beginDraw() {
        if (!ensureTarget()) {
            return false;
        }
        target_->BeginDraw();
        target_->SetTransform(D2D1::Matrix3x2F::Identity());
        return true;
    }

    void endDraw() {
        if (!target_) {
            return;
        }
        const HRESULT hr = target_->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            discardTarget();
        }
    }

    void discardTarget() {
        brushes_.clear();
        target_.Reset();
    }

    void clear(Color color) {
        if (target_) {
            target_->Clear(toD2DColor(color));
        }
    }

    void pushClip(const Rect& rect) {
        if (target_) {
            target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            clipDepth_++;
        }
    }

    void popClip() {
        if (target_ && clipDepth_ > 0) {
            target_->PopAxisAlignedClip();
            clipDepth_--;
        }
    }

    void fillRect(const Rect& rect, Color color) {
        if (!target_ || rectEmpty(rect)) {
            return;
        }
        target_->FillRectangle(rect, brush(color));
    }

    void drawRect(const Rect& rect, Color color, float strokeWidth = 1.0f) {
        if (!target_) {
            return;
        }
        target_->DrawRectangle(rect, brush(color), strokeWidth);
    }

    void fillRoundedRect(const Rect& rect, float radius, Color color) {
        if (!target_ || rectEmpty(rect)) {
            return;
        }
        if (radius <= 0.0f) {
            fillRect(rect, color);
            return;
        }
        target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush(color));
    }

    void drawRoundedRect(const Rect& rect, float radius, Color color, float strokeWidth = 1.0f) {
        if (!target_) {
            return;
        }
        if (radius <= 0.0f) {
            drawRect(rect, color, strokeWidth);
            return;
        }
        target_->DrawRoundedRectangle(
            D2D1::RoundedRect(rect, radius, radius), brush(color), strokeWidth);
    }

    void fillCircle(float cx, float cy, float radius, Color color) {
        if (!target_ || radius <= 0.0f) {
            return;
        }
        target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius),
                             brush(color));
    }

    void drawCircle(float cx, float cy, float radius, Color color, float strokeWidth = 1.0f) {
        if (!target_ || radius <= 0.0f) {
            return;
        }
        target_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius),
                             brush(color), strokeWidth);
    }

    void drawLine(float x1, float y1, float x2, float y2, Color color,
                  float strokeWidth = 1.0f) {
        if (!target_) {
            return;
        }
        target_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2),
                          brush(color), strokeWidth);
    }

    void fillPolygon(const D2D1_POINT_2F* points, int count, Color fillColor,
                     Color strokeColor, float strokeWidth = 1.0f) {
        if (!target_ || !factory_ || !points || count < 3) {
            return;
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
        if (FAILED(factory_->CreatePathGeometry(&geometry)) || !geometry) {
            return;
        }
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geometry->Open(&sink)) || !sink) {
            return;
        }
        sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_FILLED);
        for (int i = 1; i < count; ++i) {
            sink->AddLine(points[i]);
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        if (alphaOf(fillColor) > 0) {
            target_->FillGeometry(geometry.Get(), brush(fillColor));
        }
        if (alphaOf(strokeColor) > 0 && strokeWidth > 0.0f) {
            target_->DrawGeometry(geometry.Get(), brush(strokeColor), strokeWidth);
        }
    }

    void drawText(const std::wstring& text, const Rect& rect, FontStyle style,
                  Color color, HAlign hAlign = HAlign::Left,
                  VAlign vAlign = VAlign::Center, bool clip = true) {
        if (!target_ || text.empty() || rectEmpty(rect)) {
            return;
        }
        IDWriteTextFormat* textFormat = format(style, hAlign, vAlign);
        if (!textFormat) {
            return;
        }
        const D2D1_DRAW_TEXT_OPTIONS options =
            clip ? D2D1_DRAW_TEXT_OPTIONS_CLIP : D2D1_DRAW_TEXT_OPTIONS_NONE;
        target_->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), textFormat,
                           rect, brush(color), options, DWRITE_MEASURING_MODE_NATURAL);
    }

    void drawTextUtf8(const std::string& text, const Rect& rect, FontStyle style,
                      Color color, HAlign hAlign = HAlign::Left,
                      VAlign vAlign = VAlign::Center, bool clip = true) {
        drawText(textutil::utf8ToWide(text), rect, style, color, hAlign, vAlign, clip);
    }

private:
    HWND hwnd_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;

    std::unordered_map<Color, Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>> brushes_;
    std::unordered_map<int, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;

    UINT pixelWidth_ = 0;
    UINT pixelHeight_ = 0;
    float logicalWidth_ = 0.0f;
    float logicalHeight_ = 0.0f;
    float dpi_ = 96.0f;
    int clipDepth_ = 0;

    void updateLogicalSize() {
        logicalWidth_ = static_cast<float>(pixelWidth_) * 96.0f / dpi_;
        logicalHeight_ = static_cast<float>(pixelHeight_) * 96.0f / dpi_;
    }

    bool ensureTarget() {
        if (target_) {
            return true;
        }
        if (!factory_ || !hwnd_ || pixelWidth_ == 0 || pixelHeight_ == 0) {
            return false;
        }

        D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi_, dpi_,
            D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
        D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProperties =
            D2D1::HwndRenderTargetProperties(
                hwnd_, D2D1::SizeU(pixelWidth_, pixelHeight_),
                D2D1_PRESENT_OPTIONS_NONE);
        ID2D1HwndRenderTarget* target = nullptr;
        HRESULT hr = factory_->CreateHwndRenderTarget(properties, hwndProperties, &target);
        if (FAILED(hr) || !target) {
            // 某些远程桌面/虚拟机环境无法创建硬件目标，退化为软件渲染。
            properties = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(), dpi_, dpi_,
                D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
            hr = factory_->CreateHwndRenderTarget(properties, hwndProperties, &target);
        }
        if (FAILED(hr) || !target) {
            return false;
        }
        target_.Attach(target);
        brushes_.clear();
        clipDepth_ = 0;
        return true;
    }

    ID2D1SolidColorBrush* brush(Color color) {
        auto it = brushes_.find(color);
        if (it != brushes_.end()) {
            return it->second.Get();
        }
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushPtr;
        if (FAILED(target_->CreateSolidColorBrush(toD2DColor(color), &brushPtr)) ||
            !brushPtr) {
            return nullptr;
        }
        ID2D1SolidColorBrush* raw = brushPtr.Get();
        brushes_.emplace(color, brushPtr);
        return raw;
    }

    static float fontSize(FontStyle style) {
        switch (style) {
            case FontStyle::Title: return 30.0f;
            case FontStyle::Subtitle: return 19.0f;
            case FontStyle::Heading: return 16.0f;
            case FontStyle::Body: return 14.0f;
            case FontStyle::BodyStrong: return 14.0f;
            case FontStyle::Small: return 12.0f;
            case FontStyle::Tiny: return 11.0f;
            case FontStyle::Button: return 13.5f;
            case FontStyle::BigNumber: return 24.0f;
            case FontStyle::Mono: return 13.0f;
        }
        return 14.0f;
    }

    static DWRITE_FONT_WEIGHT fontWeight(FontStyle style) {
        switch (style) {
            case FontStyle::Title:
            case FontStyle::Subtitle:
            case FontStyle::Heading:
            case FontStyle::BodyStrong:
            case FontStyle::Button:
            case FontStyle::BigNumber:
                return DWRITE_FONT_WEIGHT_DEMI_BOLD;
            default:
                return DWRITE_FONT_WEIGHT_NORMAL;
        }
    }

    const wchar_t* fontFamily(FontStyle style) const {
        if (style == FontStyle::Mono) {
            return L"Consolas";
        }
        return L"Microsoft YaHei UI";
    }

    IDWriteTextFormat* format(FontStyle style, HAlign hAlign, VAlign vAlign) {
        const int alignmentIndex =
            static_cast<int>(hAlign) * 3 + static_cast<int>(vAlign);
        const int key = static_cast<int>(style) * 9 + alignmentIndex;
        auto it = formats_.find(key);
        if (it != formats_.end()) {
            return it->second.Get();
        }
        if (!dwrite_) {
            return nullptr;
        }
        IDWriteTextFormat* raw = nullptr;
        const HRESULT hr = dwrite_->CreateTextFormat(
            fontFamily(style), nullptr, fontWeight(style), DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, fontSize(style), L"zh-CN", &raw);
        if (FAILED(hr) || !raw) {
            return nullptr;
        }
        switch (hAlign) {
            case HAlign::Left:
                raw->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                break;
            case HAlign::Center:
                raw->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                break;
            case HAlign::Right:
                raw->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                break;
        }
        switch (vAlign) {
            case VAlign::Top:
                raw->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                break;
            case VAlign::Center:
                raw->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                break;
            case VAlign::Bottom:
                raw->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);
                break;
        }
        raw->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        Microsoft::WRL::ComPtr<IDWriteTextFormat> holder;
        holder.Attach(raw);
        formats_.emplace(key, holder);
        return raw;
    }
};

} // namespace gui
