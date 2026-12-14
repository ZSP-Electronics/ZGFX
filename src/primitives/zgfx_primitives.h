#pragma once

#include "../zgfx_types.h"
#include "../fonts/gfxfont.h"

namespace zgfx
{
    // Which quarters of a circle drawQuarterCircle / fillQuarterCircle draw; OR them
    // together. Same bit values as TFT_eSPI / Adafruit's drawCircleHelper corners.
    namespace quarter
    {
        constexpr uint8_t TopLeft = 0x1;
        constexpr uint8_t TopRight = 0x2;
        constexpr uint8_t BottomRight = 0x4;
        constexpr uint8_t BottomLeft = 0x8;
        constexpr uint8_t All = 0xF;
    }

    // How fillPolygon decides what is inside when edges cross or a shape winds
    // around twice. NonZero fills a pentagram solid; EvenOdd leaves its centre empty.
    enum class FillRule : uint8_t
    {
        NonZero,
        EvenOdd
    };

    // Which point of the text block (x, y) names, for drawTextAligned. Like
    // TFT_eSPI's text datums. Vertical placement uses the block's textHeight();
    // each line is aligned horizontally on its own.
    enum class Datum : uint8_t
    {
        TopLeft,
        TopCenter,
        TopRight,
        MiddleLeft,
        MiddleCenter,
        MiddleRight,
        BottomLeft,
        BottomCenter,
        BottomRight
    };

    // A non-owning view of a pixel buffer. Point it at a frame buffer, a widget's
    // cached sprite, or a small tile in internal RAM -- the drawing code is the same.
    //
    // Coordinates are canvas pixels with (0,0) at the top-left. Every call is clipped
    // to the canvas bounds and to the clip rect, so callers never bounds-check.
    //
    // Writes are cheap, reads are not (the frame buffer lives in PSRAM): nothing here
    // reads the destination except getPixel() and the keyed blit's source.
    class Canvas
    {
    public:
        Canvas() = default;

        // stride is the distance between rows in pixels; 0 means width (tightly packed).
        Canvas(color_t *pixels, int16_t width, int16_t height, int32_t stride = 0)
            : _px(pixels), _w(width), _h(height), _stride(stride ? stride : width), _clip{0, 0, width, height}
        {
        }

        bool valid() const { return _px && _w > 0 && _h > 0; }
        int16_t width() const { return _w; }
        int16_t height() const { return _h; }
        int32_t stride() const { return _stride; }
        color_t *pixels() { return _px; }
        const color_t *pixels() const { return _px; }
        Rect bounds() const { return Rect{0, 0, _w, _h}; }

        // ---- clipping ----------------------------------------------------
        void setClip(const Rect &r) { _clip = r.intersect(bounds()); }
        void resetClip() { _clip = bounds(); }
        const Rect &clip() const { return _clip; }

        // A view of part of this canvas (shares the memory). Its (0,0) is r's top-left.
        Canvas sub(const Rect &r) const;

        // ---- primitives ---------------------------------------------------
        void clear(color_t c) { fillRect(_clip, c); } // fills the clip rect

        void drawPixel(int x, int y, color_t c);
        color_t getPixel(int x, int y) const; // 0 outside the canvas

        void drawHLine(int x, int y, int w, color_t c);
        void drawVLine(int x, int y, int h, color_t c);
        void drawLine(int x0, int y0, int x1, int y1, color_t c);

        void drawRect(const Rect &r, color_t c);
        void fillRect(const Rect &r, color_t c);

        // radius is clamped to half the shorter side
        void drawRoundRect(const Rect &r, int radius, color_t c);
        void fillRoundRect(const Rect &r, int radius, color_t c);

        // Any vertex order. Vertices may lie outside the canvas.
        void drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, color_t c);
        void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, color_t c);

        // Polygons: pts[0] -> pts[1] -> ... -> pts[n-1] -> back to pts[0]. Any shape:
        // convex, concave or self-crossing. Points may lie outside the canvas.
        // n = 1 draws a pixel, n = 2 a line. The fill covers the outline too, so
        // fillPolygon then drawPolygon in another colour gives a bordered shape.
        // No size limit and no heap: the fill costs O(n^2) per row, fine for the
        // dozens of points a UI shape has.
        void drawPolygon(const Point *pts, int n, color_t c);
        void fillPolygon(const Point *pts, int n, color_t c, FillRule rule = FillRule::NonZero);

        void drawCircle(int cx, int cy, int radius, color_t c);
        void fillCircle(int cx, int cy, int radius, color_t c);

        // Only the quarters named in `quarters` (quarter::TopLeft | ...). Each quarter
        // includes its share of the centre row and column, so quarter::All matches
        // the full circle.
        void drawQuarterCircle(int cx, int cy, int radius, uint8_t quarters, color_t c);
        void fillQuarterCircle(int cx, int cy, int radius, uint8_t quarters, color_t c);

        // Axis-aligned ellipse, rx/ry are the half-widths (0 gives a line).
        void drawEllipse(int cx, int cy, int rx, int ry, color_t c);
        void fillEllipse(int cx, int cy, int rx, int ry, color_t c);

        // Linear gradients, interpolated per RGB565 channel; the first and last
        // column (row) get exactly `from` and `to`. The gradient spans the whole
        // rect even when it is clipped.
        void fillRectHGradient(const Rect &r, color_t left, color_t right);
        void fillRectVGradient(const Rect &r, color_t top, color_t bottom);

        // ---- 1-bit bitmaps ------------------------------------------------
        // w x h pixels, each row padded to a whole byte. Set bits draw fg; clear bits
        // are left alone, or drawn bg in the overloads that take one.
        // drawBitmap: MSB = leftmost pixel (Adafruit / TFT_eSPI drawBitmap, most
        // image-to-C converters). drawXBitmap: LSB = leftmost (.xbm files, U8g2).
        void drawBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg);
        void drawBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg);
        void drawXBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg);
        void drawXBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg);

        // ---- images -------------------------------------------------------
        // Copies `src` (or the srcRect part of it) to `dst`. src's own clip is ignored.
        void blit(const Canvas &src, Point dst);
        void blit(const Canvas &src, const Rect &srcRect, Point dst);
        // Same, but source pixels equal to `key` are skipped (a transparent colour).
        void blitKeyed(const Canvas &src, const Rect &srcRect, Point dst, color_t key);
        // Raw RGB565 pixels, srcStride in pixels (0 = srcW).
        void blitPixels(const color_t *src, int16_t srcW, int16_t srcH, Point dst, int32_t srcStride = 0);

        // ---- text ---------------------------------------------------------
        // Fonts are Adafruit GFX / TFT_eSPI style GFXfont headers (see fonts/gfxfont.h);
        // nullptr means the built-in 5x7 font. `scale` is an integer zoom, no anti-aliasing.
        //
        // (x, y) is the top-left of the first line, for every font: the baseline sits
        // the font's ascent below y. '\n' starts a new line at x, one yAdvance down.
        // Characters the font lacks draw as '?' (or are skipped if it lacks that too).
        //
        // Returns the x just past the last character drawn.
        // Transparent: only the glyph's lit pixels are written.
        int drawText(int x, int y, const char *s, color_t fg, int scale = 1, const GFXfont *font = nullptr);
        // Opaque: first fills each line's box (its advance width x the line height) with
        // bg. Faster and flicker-free for text that changes, because nothing is drawn twice.
        int drawTextOpaque(int x, int y, const char *s, color_t fg, color_t bg, int scale = 1, const GFXfont *font = nullptr);

        // Same, with (x, y) at the block's `datum` point instead of its top-left,
        // e.g. Datum::MiddleCenter centres the text on (x, y). Returns the x just
        // past the last character drawn.
        int drawTextAligned(int x, int y, Datum datum, const char *s, color_t fg, int scale = 1, const GFXfont *font = nullptr);
        int drawTextAlignedOpaque(int x, int y, Datum datum, const char *s, color_t fg, color_t bg, int scale = 1, const GFXfont *font = nullptr);

        static int textWidth(const char *s, int scale = 1, const GFXfont *font = nullptr);  // widest line: from x to the end of its last glyph
        static int textHeight(const char *s, int scale = 1, const GFXfont *font = nullptr); // top of line 1 to lowest descender
        static int lineHeight(int scale = 1, const GFXfont *font = nullptr);                // the font's yAdvance

    private:
        color_t *_px = nullptr;
        int16_t _w = 0;
        int16_t _h = 0;
        int32_t _stride = 0;
        Rect _clip = {0, 0, 0, 0};

        void hspan(int x, int y, int w, color_t c); // already-valid y, clips x
        void blitRaw(const color_t *src, int32_t srcStride, int16_t srcW, int16_t srcH,
                     const Rect &srcRect, Point dst, bool keyed, color_t key);
        // hAlign: 0 = lines start at x, 1 = centred on x, 2 = end at x
        int drawTextImpl(int x, int y, const char *s, color_t fg, color_t bg, bool opaque, int scale, const GFXfont *font, int hAlign = 0);
        int drawTextAlignedImpl(int x, int y, Datum d, const char *s, color_t fg, color_t bg, bool opaque, int scale, const GFXfont *font);
        void bitmap1(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg, bool opaque, bool lsbFirst);
        void drawGlyph(int x, int baseline, const GFXfont *font, const GFXglyph *g, color_t fg, int scale);
    };
}
