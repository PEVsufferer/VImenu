#pragma once

#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <string>
#include <unordered_map>

namespace vcl::ui {

constexpr D2D1_COLOR_F Hex(uint32_t rgb, float a = 1.0f) {
    return D2D1_COLOR_F{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                         static_cast<float>(rgb & 0xFF) / 255.0f, a };
}

// Palette: dark navy/charcoal with cyan-to-magenta neon synthwave accents.
namespace col {
constexpr D2D1_COLOR_F Bg = Hex(0x12131E);           // dark navy/charcoal
constexpr D2D1_COLOR_F Header = Hex(0x161826);
constexpr D2D1_COLOR_F Card = Hex(0x181A28);
constexpr D2D1_COLOR_F TableHdr = Hex(0x222536);
constexpr D2D1_COLOR_F Hover = Hex(0x262A3E);
constexpr D2D1_COLOR_F Border = Hex(0x353952);
constexpr D2D1_COLOR_F Input = Hex(0x121420);
constexpr D2D1_COLOR_F Text = Hex(0xFFFFFF);
constexpr D2D1_COLOR_F Muted = Hex(0xB8BED4);
constexpr D2D1_COLOR_F Faint = Hex(0x8289A4);
constexpr D2D1_COLOR_F Violet = Hex(0xB98CFF);
constexpr D2D1_COLOR_F Accent = Hex(0xE422A0);       // bright neon magenta
constexpr D2D1_COLOR_F AccentHover = Hex(0xF548B8);
constexpr D2D1_COLOR_F Cyan = Hex(0x14D8EC);         // bright neon cyan
constexpr D2D1_COLOR_F CyanHover = Hex(0x4EEBFF);
constexpr D2D1_COLOR_F Green = Hex(0x2CE874);        // vibrant emerald
constexpr D2D1_COLOR_F Hook = Hex(0x2AD89C);         // teal-green [HOOK]
constexpr D2D1_COLOR_F Amber = Hex(0xFFB020);
constexpr D2D1_COLOR_F Red = Hex(0xFF4D6D);
constexpr D2D1_COLOR_F DarkText = Hex(0x0B121C);     // high-contrast text on cyan button
} // namespace col

enum class Font { Title, Heading, Body, BodySemi, Small, Badge, Label, Value, Button, Script, Mono, Count };

inline D2D1_RECT_F Rect(float x, float y, float w, float h) {
    return D2D1::RectF(x, y, x + w, y + h);
}
inline bool Contains(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

// Direct2D + DirectWrite drawing in DIPs on an HWND.
class Canvas {
public:
    bool Init(HWND hwnd);
    void SetDpi(float dpi);
    void Resize();
    bool Begin();
    void End();  // presents; drops device resources when the target is lost

    float Width() const;
    float Height() const;

    void Fill(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius = 0.0f);
    void FillGradientH(const D2D1_RECT_F& r, const D2D1_COLOR_F& left, const D2D1_COLOR_F& right, float radius = 0.0f);
    // Soft neon halo around a rounded rect (layered translucent strokes).
    void Glow(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius, float spread = 8.0f);
    // Filled polygon with a top-to-bottom gradient.
    void Polygon(const D2D1_POINT_2F* pts, UINT32 count, const D2D1_COLOR_F& top, const D2D1_COLOR_F& bottom);
    void TextGradientH(const std::wstring& s, const D2D1_RECT_F& r, Font f, const D2D1_COLOR_F& left,
        const D2D1_COLOR_F& right, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    void Stroke(const D2D1_RECT_F& r, const D2D1_COLOR_F& c, float radius = 0.0f, float width = 1.0f);
    void StrokeGradientH(const D2D1_RECT_F& r, const D2D1_COLOR_F& left, const D2D1_COLOR_F& right,
        float radius = 0.0f, float width = 1.5f);
    void Circle(float cx, float cy, float radius, const D2D1_COLOR_F& top, const D2D1_COLOR_F& bottom);
    void Line(float x0, float y0, float x1, float y1, const D2D1_COLOR_F& c, float width = 1.0f);
    void LineGradientH(float x0, float y0, float x1, float y1, const D2D1_COLOR_F& left, const D2D1_COLOR_F& right,
        float width = 1.0f);
    void Triangle(float x, float y, float w, float h, const D2D1_COLOR_F& c);  // pointing down
    void Text(const std::wstring& s, const D2D1_RECT_F& r, Font f, const D2D1_COLOR_F& c,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    float Measure(const std::wstring& s, Font f);
    void Icon(const std::wstring& exePath, const D2D1_RECT_F& r);  // shell icon, cached
    void PushClip(const D2D1_RECT_F& r);
    void PopClip();

private:
    bool CreateTarget();
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> Gradient(D2D1_POINT_2F p0, D2D1_POINT_2F p1,
        const D2D1_COLOR_F& c0, const D2D1_COLOR_F& c1);

    HWND hwnd_ = nullptr;
    float dpi_ = 96.0f;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fonts_[static_cast<int>(Font::Count)];
    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> icons_;
};

} // namespace vcl::ui
