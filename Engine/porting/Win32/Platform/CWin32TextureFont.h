#ifndef KLB_WIN32_TEXTURE_FONT_H
#define KLB_WIN32_TEXTURE_FONT_H

#include <stdint.h>
#include <string>
#include <vector>
#include <windows.h>
#include "FontRendering.h"

// Native texture fonts are independent of the engine's FreeType registry.
// Use a private memory DC: selecting a font into the game window's DC would
// change subsequent measurements and keep the selected font alive.
class CWin32TextureFont : public FontRasterizer {
public:
    CWin32TextureFont(int size, int option)
        : m_dc(CreateCompatibleDC(NULL)), m_font(NULL), m_metrics() {
        if (!m_dc || size <= 0) return;

        // FontManager.setTextSize uses 5/6 of the requested size; native
        // CreatePaint requests synthetic bold only for weights above 3.
        const int em = MulDiv(size, 5, 6);
        if (em <= 0) return;
        m_font = CreateFontW(-em, 0, 0, 0, option > 3 ? FW_BOLD : FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (!m_font || !SelectObject(m_dc, m_font) || !GetTextMetricsW(m_dc, &m_metrics)) return;
        SetTextAlign(m_dc, TA_LEFT | TA_BASELINE | TA_NOUPDATECP);
        SetTextColor(m_dc, RGB(255, 255, 255));
        SetBkMode(m_dc, TRANSPARENT);
    }

    ~CWin32TextureFont() {
        if (m_dc) DeleteDC(m_dc);
        if (m_font) DeleteObject(m_font);
    }

    float getAscent() const { return (float)m_metrics.tmAscent; }
    void release() override { CWin32TextureFont* self = this; KLBDELETE(self); }

    void getTextInfo(const char* text, STextInfo* result) override {
        STextInfo& info = *result;
        info = STextInfo();
        if (!m_metrics.tmHeight) return;
        const std::wstring line = toWide(text);
        SIZE extent = {};
        if (!line.empty() && !GetTextExtentPoint32W(m_dc, line.c_str(), (int)line.size(), &extent)) return;
        info.width = (float)extent.cx;
        info.height = (float)m_metrics.tmHeight;
        info.ascent = info.top = (float)m_metrics.tmAscent;
        info.descent = info.bottom = -(float)m_metrics.tmDescent;
    }

    bool getTextAdvances(const char* text, u32* advances, u32 count) override {
        const std::wstring line = toWide(text);
        if (line.empty()) return count == 0;
        std::vector<int> widths(line.size());
        SIZE extent = {};
        int fit = 0;
        if (!m_metrics.tmHeight || !GetTextExtentExPointW(m_dc, line.c_str(), (int)line.size(),
            INT_MAX, &fit, &widths[0], &extent) || fit != (int)line.size()) return false;
        u32 n = 0;
        for (size_t i = 0; i < line.size(); ++i) {
            if (n == count) return false;
            // The Win32 array is indexed by UTF-16 code unit, not codepoint.
            if (line[i] >= 0xd800 && line[i] <= 0xdbff && i + 1 < line.size()) ++i;
            advances[n++] = (u32)widths[i] << 6;
        }
        return n == count;
    }

    void renderText(s32 x, s32 y, const char* text, u8* buffer, u32 color, u32 width, u32 height,
                    s32 stride, bool use4444) override {
        const int w = (int)width, h = (int)height;
        const int bpp = use4444 ? 2 : 4;
        if (!m_metrics.tmHeight || !buffer || !(color >> 24) || w <= 0 || h <= 0 ||
            stride / bpp < w || (size_t)h > SIZE_MAX / (size_t)stride) return;
        const std::wstring line = toWide(text);
        if (line.empty()) return;

        // TextOutW clips the run at the tile edges. Keep only this line's
        // scanlines, including a margin for fallback glyphs and accents.
        const int pad = m_metrics.tmHeight;
        const long long top = (long long)y - m_metrics.tmAscent - pad;
        const long long bottom = (long long)y + m_metrics.tmDescent + pad;
        if (bottom <= 0 || top >= h) return;
        const int first = top < 0 ? 0 : (int)top;
        const int last = bottom > h ? h : (int)bottom;
        const int rows = last - first;
        if ((size_t)rows > SIZE_MAX / 4 / (size_t)w) return;

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -rows;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = NULL;
        HBITMAP mask = CreateDIBSection(m_dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (!mask) return;
        HGDIOBJ previous = SelectObject(m_dc, mask);
        if (previous) {
            // GDI does not supply alpha. White on black yields a grayscale
            // coverage mask without any subpixel color fringes in the atlas.
            ZeroMemory(bits, (size_t)w * rows * 4);
            if (TextOutW(m_dc, x, y - first, line.c_str(), (int)line.size()) && GdiFlush()) {
                const u8* src = static_cast<const u8*>(bits);
                for (int row = first; row < last; ++row) {
                    u8* dst = buffer + (size_t)row * stride;
                    for (int col = 0; col < w; ++col, src += 4, dst += bpp) {
                        const u32 alpha = (src[1] * (color >> 24) + 127) / 255;
                        if (alpha) blend(dst, color, alpha, use4444);
                    }
                }
            }
            SelectObject(m_dc, previous);
        }
        DeleteObject(mask);
    }

private:
    CWin32TextureFont(const CWin32TextureFont&) = delete;
    CWin32TextureFont& operator=(const CWin32TextureFont&) = delete;

    static std::wstring toWide(const char* text) {
        if (!text || !*text) return std::wstring();
        const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
        if (n <= 1) return std::wstring();
        std::wstring line(n, L'\0');
        if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, &line[0], n)) return std::wstring();
        line.resize(n - 1);
        return line;
    }

    static void blend(u8* dst, u32 color, u32 alpha, bool use4444) {
        // Straight-alpha source-over. RGBA4444 is a little-endian 16-bit
        // word, whereas RGBA8888 is four consecutive R, G, B, A bytes.
        const u32 old = dst[0] | (dst[1] << 8);
        const u32 oldAlpha = use4444 ? (old & 15) * 17 : dst[3];
        const u32 back = oldAlpha * (255 - alpha);
        const u32 total = alpha * 255 + back;
        const u32 outAlpha = (total + 127) / 255;
        u32 packed = outAlpha >> 4;
        for (int c = 0; c < 3; ++c) {
            const int shift = 12 - 4 * c;
            const u32 a = (color >> (16 - 8 * c)) & 255;
            const u32 b = use4444 ? ((old >> shift) & 15) * 17 : dst[c];
            const u32 out = (a * alpha * 255 + b * back + total / 2) / total;
            if (use4444) packed |= (out >> 4) << shift;
            else dst[c] = (u8)out;
        }
        if (use4444) {
            dst[0] = (u8)packed;
            dst[1] = (u8)(packed >> 8);
        } else {
            dst[3] = (u8)outAlpha;
        }
    }

    HDC m_dc;
    HFONT m_font;
    TEXTMETRICW m_metrics;
};

#endif
