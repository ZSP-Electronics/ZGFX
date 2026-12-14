#include "zgfx_primitives.h"
#include "../fonts/zgfx_font5x7.h"
#include <string.h>

namespace zgfx
{
    // ------------------------------------------------------------------
    // Corner geometry shared by the round-rect routines. A corner of radius r is
    // an r x r square whose circle is centred on (r, r) in pixel-edge coordinates;
    // a pixel (px, py) counts as inside when its centre is within the radius.
    // Doubled coordinates keep it all in integers.
    // ------------------------------------------------------------------
    namespace
    {
        bool cornerInside(int px, int py, int corner, int radius)
        {
            int dx2 = 2 * corner - 2 * px - 1;
            int dy2 = 2 * corner - 2 * py - 1;
            return dx2 * dx2 + dy2 * dy2 <= 4 * radius * radius;
        }

        // How many pixels row `py` of the corner is indented from the rect's edge.
        int cornerInset(int py, int radius)
        {
            int px = 0;
            while (px < radius && !cornerInside(px, py, radius, radius))
                px++;
            return px;
        }

        int clampRadius(int radius, const Rect &r)
        {
            int limit = (int)imin(r.w, r.h) / 2;
            return (int)imax(0, imin(radius, limit));
        }

        // Ellipse half-widths: the largest x with (x/rx)^2 + (dy/ry)^2 <= 1 + a rounding
        // allowance that matches fillCircle's (r^2 + r) when rx == ry. `x` is the
        // previous row's answer (rows go outward from the centre, so it only shrinks).
        struct EllipseRows
        {
            int64_t rx2, ry2, limit;
            int x;
            EllipseRows(int rx, int ry)
                : rx2((int64_t)rx * rx), ry2((int64_t)ry * ry),
                  limit(rx2 * ry2 + (int64_t)rx * ry * ((rx + ry) / 2)), x(rx) {}
            int halfWidth(int dy)
            {
                while (x > 0 && (int64_t)x * x * ry2 + (int64_t)dy * dy * rx2 > limit)
                    x--;
                return x;
            }
        };

        // Divide rounding to nearest, for either sign of v (n > 0).
        int32_t divRound(int32_t v, int32_t n) { return v >= 0 ? (v + n / 2) / n : -((-v + n / 2) / n); }

        // Step i of n between a and b, per RGB565 channel: i = 0 gives a, i = n gives b.
        color_t lerp565(color_t a, color_t b, int32_t i, int32_t n)
        {
            if (n <= 0)
                return a;
            int32_t ar = a >> 11, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
            int32_t br = b >> 11, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
            int32_t r = ar + divRound((br - ar) * i, n);
            int32_t g = ag + divRound((bg - ag) * i, n);
            int32_t bl = ab + divRound((bb - ab) * i, n);
            return (color_t)((r << 11) | (g << 5) | bl);
        }

        // Where edge i (pts[i] -> pts[i+1]) crosses pixel row y, as the exact fraction
        // num / den (den > 0). Rows are half-open, top <= y < bottom, so a vertex
        // shared by two edges is counted once; horizontal edges never cross.
        struct Crossing
        {
            int64_t num;
            int64_t den;
            int dir; // +1 edge runs down, -1 up (for the non-zero rule)
            int idx; // edge index, to order crossings at the same x
        };

        bool crossingAt(const Point *pts, int n, int i, int y, Crossing &out)
        {
            const Point &a = pts[i];
            const Point &b = pts[i + 1 < n ? i + 1 : 0];
            if (a.y == b.y || y < imin(a.y, b.y) || y >= imax(a.y, b.y))
                return false;
            int64_t den = (int64_t)b.y - a.y;
            int64_t num = (int64_t)a.x * den + (int64_t)(b.x - a.x) * (y - a.y);
            out.dir = den > 0 ? 1 : -1;
            if (den < 0)
            {
                den = -den;
                num = -num;
            }
            out.num = num;
            out.den = den;
            out.idx = i;
            return true;
        }

        // Left-to-right order: by x, then by edge index so equal x's are distinct.
        bool before(const Crossing &a, const Crossing &b)
        {
            int64_t l = a.num * b.den, r = b.num * a.den;
            return l != r ? l < r : a.idx < b.idx;
        }

        int64_t floorDiv(int64_t num, int64_t den) { return num >= 0 ? num / den : -((-num + den - 1) / den); }
        int64_t ceilDiv(int64_t num, int64_t den) { return -floorDiv(-num, den); }
    }

    Canvas Canvas::sub(const Rect &r) const
    {
        Rect v = r.intersect(bounds());
        if (v.empty() || !_px)
            return Canvas();
        return Canvas(_px + (int32_t)v.y * _stride + v.x, v.w, v.h, _stride);
    }

    // ------------------------------------------------------------------
    // Pixels, lines, rectangles
    // ------------------------------------------------------------------
    void Canvas::drawPixel(int x, int y, color_t c)
    {
        if (_px && _clip.contains(x, y))
            _px[(int32_t)y * _stride + x] = c;
    }

    color_t Canvas::getPixel(int x, int y) const
    {
        if (!_px || !bounds().contains(x, y))
            return 0;
        return _px[(int32_t)y * _stride + x];
    }

    void Canvas::hspan(int x, int y, int w, color_t c)
    {
        int32_t x0 = imax(x, _clip.x);
        int32_t x1 = imin((int32_t)x + w, _clip.right());
        if (x1 <= x0)
            return;
        // A plain loop: the compiler turns it into wide stores. Swap in 32-bit
        // paired stores here if profiling says fills are the bottleneck.
        color_t *p = _px + (int32_t)y * _stride + x0;
        for (int32_t n = x1 - x0; n > 0; n--)
            *p++ = c;
    }

    void Canvas::drawHLine(int x, int y, int w, color_t c)
    {
        if (!_px || w <= 0 || y < _clip.y || y >= _clip.bottom())
            return;
        hspan(x, y, w, c);
    }

    void Canvas::drawVLine(int x, int y, int h, color_t c)
    {
        if (!_px || h <= 0 || x < _clip.x || x >= _clip.right())
            return;
        int32_t y0 = imax(y, _clip.y);
        int32_t y1 = imin((int32_t)y + h, _clip.bottom());
        color_t *p = _px + y0 * _stride + x;
        for (int32_t n = y1 - y0; n > 0; n--, p += _stride)
            *p = c;
    }

    void Canvas::drawLine(int x0, int y0, int x1, int y1, color_t c)
    {
        if (y0 == y1)
        {
            drawHLine(imin(x0, x1), y0, (int)(imax(x0, x1) - imin(x0, x1)) + 1, c);
            return;
        }
        if (x0 == x1)
        {
            drawVLine(x0, imin(y0, y1), (int)(imax(y0, y1) - imin(y0, y1)) + 1, c);
            return;
        }

        int dx = x1 > x0 ? x1 - x0 : x0 - x1;
        int dy = y1 > y0 ? y1 - y0 : y0 - y1;
        int sx = x0 < x1 ? 1 : -1;
        int sy = y0 < y1 ? 1 : -1;
        int err = dx - dy;
        for (;;)
        {
            drawPixel(x0, y0, c);
            if (x0 == x1 && y0 == y1)
                break;
            int e2 = 2 * err;
            if (e2 > -dy)
            {
                err -= dy;
                x0 += sx;
            }
            if (e2 < dx)
            {
                err += dx;
                y0 += sy;
            }
        }
    }

    void Canvas::fillRect(const Rect &r, color_t c)
    {
        Rect v = r.intersect(_clip);
        if (!_px || v.empty())
            return;
        for (int y = v.y; y < v.bottom(); y++)
            hspan(v.x, y, v.w, c);
    }

    void Canvas::drawRect(const Rect &r, color_t c)
    {
        if (r.empty())
            return;
        drawHLine(r.x, r.y, r.w, c);
        drawHLine(r.x, r.bottom() - 1, r.w, c);
        if (r.h > 2)
        {
            drawVLine(r.x, r.y + 1, r.h - 2, c);
            drawVLine((int)r.right() - 1, r.y + 1, r.h - 2, c);
        }
    }

    // ------------------------------------------------------------------
    // Round rectangles and circles
    // ------------------------------------------------------------------
    void Canvas::fillRoundRect(const Rect &r, int radius, color_t c)
    {
        int rad = clampRadius(radius, r);
        if (rad <= 0)
        {
            fillRect(r, c);
            return;
        }
        for (int i = 0; i < rad; i++)
        {
            int inset = cornerInset(i, rad);
            drawHLine(r.x + inset, r.y + i, r.w - 2 * inset, c);
            drawHLine(r.x + inset, (int)r.bottom() - 1 - i, r.w - 2 * inset, c);
        }
        fillRect(Rect{r.x, (int16_t)(r.y + rad), r.w, (int16_t)(r.h - 2 * rad)}, c);
    }

    void Canvas::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, color_t c)
    {
        if (!_px)
            return;
        // Sort the vertices by y: (x0,y0) top, (x2,y2) bottom.
        if (y0 > y1)
        {
            int t = y0; y0 = y1; y1 = t;
            t = x0; x0 = x1; x1 = t;
        }
        if (y1 > y2)
        {
            int t = y1; y1 = y2; y2 = t;
            t = x1; x1 = x2; x2 = t;
        }
        if (y0 > y1)
        {
            int t = y0; y0 = y1; y1 = t;
            t = x0; x0 = x1; x1 = t;
        }
        if (y0 == y2) // flat: a single line
        {
            int a = (int)imin(x0, imin(x1, x2));
            int b = (int)imax(x0, imax(x1, x2));
            drawHLine(a, y0, b - a + 1, c);
            return;
        }
        int ys = (int)imax(y0, _clip.y);
        int ye = (int)imin(y2, _clip.bottom() - 1);
        for (int y = ys; y <= ye; y++)
        {
            int xa = x0 + (int)((int32_t)(x2 - x0) * (y - y0) / (y2 - y0)); // long edge
            int xb;                                                            // short edges
            if (y < y1)
                xb = x0 + (int)((int32_t)(x1 - x0) * (y - y0) / (y1 - y0));
            else if (y2 > y1)
                xb = x1 + (int)((int32_t)(x2 - x1) * (y - y1) / (y2 - y1));
            else
                xb = x1;
            if (xa > xb)
            {
                int t = xa; xa = xb; xb = t;
            }
            drawHLine(xa, y, xb - xa + 1, c);
        }
    }

    void Canvas::drawRoundRect(const Rect &r, int radius, color_t c)
    {
        int rad = clampRadius(radius, r);
        if (rad <= 0)
        {
            drawRect(r, c);
            return;
        }

        // straight edges between the corners
        drawHLine(r.x + rad, r.y, r.w - 2 * rad, c);
        drawHLine(r.x + rad, (int)r.bottom() - 1, r.w - 2 * rad, c);
        drawVLine(r.x, r.y + rad, r.h - 2 * rad, c);
        drawVLine((int)r.right() - 1, r.y + rad, r.h - 2 * rad, c);

        // corner ring: inside the outer circle but not the one a pixel smaller
        for (int py = 0; py < rad; py++)
        {
            for (int px = 0; px < rad; px++)
            {
                if (cornerInside(px, py, rad, rad) && !cornerInside(px, py, rad, rad - 1))
                {
                    drawPixel(r.x + px, r.y + py, c);
                    drawPixel((int)r.right() - 1 - px, r.y + py, c);
                    drawPixel(r.x + px, (int)r.bottom() - 1 - py, c);
                    drawPixel((int)r.right() - 1 - px, (int)r.bottom() - 1 - py, c);
                }
            }
        }
    }

    void Canvas::fillCircle(int cx, int cy, int radius, color_t c)
    {
        if (radius < 0)
            return;
        int r2 = radius * radius + radius; // + r rounds the edge so small circles look round
        int x = radius;
        for (int dy = 0; dy <= radius; dy++)
        {
            while (x > 0 && x * x + dy * dy > r2)
                x--;
            drawHLine(cx - x, cy + dy, 2 * x + 1, c);
            if (dy)
                drawHLine(cx - x, cy - dy, 2 * x + 1, c);
        }
    }

    void Canvas::drawCircle(int cx, int cy, int radius, color_t c)
    {
        if (radius < 0)
            return;
        int x = radius, y = 0, err = 1 - radius;
        while (x >= y)
        {
            drawPixel(cx + x, cy + y, c);
            drawPixel(cx - x, cy + y, c);
            drawPixel(cx + x, cy - y, c);
            drawPixel(cx - x, cy - y, c);
            drawPixel(cx + y, cy + x, c);
            drawPixel(cx - y, cy + x, c);
            drawPixel(cx + y, cy - x, c);
            drawPixel(cx - y, cy - x, c);
            y++;
            if (err < 0)
            {
                err += 2 * y + 1;
            }
            else
            {
                x--;
                err += 2 * (y - x) + 1;
            }
        }
    }

    void Canvas::drawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, color_t c)
    {
        drawLine(x0, y0, x1, y1, c);
        drawLine(x1, y1, x2, y2, c);
        drawLine(x2, y2, x0, y0, c);
    }

    void Canvas::drawPolygon(const Point *pts, int n, color_t c)
    {
        if (!pts || n <= 0)
            return;
        if (n == 1)
        {
            drawPixel(pts[0].x, pts[0].y, c);
            return;
        }
        const int edges = n == 2 ? 1 : n; // two points: one line, not there and back
        for (int i = 0; i < edges; i++)
        {
            const Point &a = pts[i];
            const Point &b = pts[i + 1 < n ? i + 1 : 0];
            drawLine(a.x, a.y, b.x, b.y, c);
        }
    }

    void Canvas::fillPolygon(const Point *pts, int n, color_t c, FillRule rule)
    {
        if (!_px || !pts || n <= 0)
            return;
        if (n >= 3)
        {
            int top = pts[0].y, bottom = pts[0].y;
            for (int i = 1; i < n; i++)
            {
                top = (int)imin(top, pts[i].y);
                bottom = (int)imax(bottom, pts[i].y);
            }
            const int y0 = (int)imax(top, _clip.y);
            const int y1 = (int)imin(bottom, _clip.bottom() - 1);
            const bool nonZero = rule == FillRule::NonZero;

            for (int y = y0; y <= y1; y++)
            {
                // Walk this row's crossings left to right without storing them: each
                // pass picks the next one after `prev`. Spans run between the
                // crossing that enters the shape and the one that leaves it.
                Crossing prev{0, 1, 0, 0}, start{0, 1, 0, 0};
                bool havePrev = false;
                int wind = 0;
                for (;;)
                {
                    Crossing best{0, 1, 0, 0}, cr;
                    bool found = false;
                    for (int i = 0; i < n; i++)
                    {
                        if (!crossingAt(pts, n, i, y, cr) || (havePrev && !before(prev, cr)))
                            continue;
                        if (!found || before(cr, best))
                        {
                            best = cr;
                            found = true;
                        }
                    }
                    if (!found)
                        break;

                    const bool wasIn = nonZero ? wind != 0 : (wind & 1);
                    wind += nonZero ? best.dir : 1;
                    const bool isIn = nonZero ? wind != 0 : (wind & 1);
                    if (!wasIn && isIn)
                    {
                        start = best;
                    }
                    else if (wasIn && !isIn)
                    {
                        // pixels whose centre lies between the two crossings; the
                        // outline drawn below covers the edge pixels themselves.
                        // Crossings lie between int16 vertices, so these fit an int;
                        // hspan clips x.
                        const int xl = (int)ceilDiv(start.num, start.den);
                        const int xr = (int)floorDiv(best.num, best.den);
                        if (xr >= xl)
                            hspan(xl, y, xr - xl + 1, c);
                    }
                    prev = best;
                    havePrev = true;
                }
            }
        }
        drawPolygon(pts, n, c);
    }

    void Canvas::drawQuarterCircle(int cx, int cy, int radius, uint8_t quarters, color_t c)
    {
        if (radius < 0 || !(quarters & quarter::All))
            return;
        // drawCircle's walk, keeping only the octant points in the chosen quarters
        int x = radius, y = 0, err = 1 - radius;
        while (x >= y)
        {
            if (quarters & quarter::TopRight)
            {
                drawPixel(cx + x, cy - y, c);
                drawPixel(cx + y, cy - x, c);
            }
            if (quarters & quarter::BottomRight)
            {
                drawPixel(cx + x, cy + y, c);
                drawPixel(cx + y, cy + x, c);
            }
            if (quarters & quarter::BottomLeft)
            {
                drawPixel(cx - x, cy + y, c);
                drawPixel(cx - y, cy + x, c);
            }
            if (quarters & quarter::TopLeft)
            {
                drawPixel(cx - x, cy - y, c);
                drawPixel(cx - y, cy - x, c);
            }
            y++;
            if (err < 0)
            {
                err += 2 * y + 1;
            }
            else
            {
                x--;
                err += 2 * (y - x) + 1;
            }
        }
    }

    void Canvas::fillQuarterCircle(int cx, int cy, int radius, uint8_t quarters, color_t c)
    {
        if (radius < 0 || !(quarters & quarter::All))
            return;
        // fillCircle's rows, each split at the centre column
        int r2 = radius * radius + radius;
        int x = radius;
        for (int dy = 0; dy <= radius; dy++)
        {
            while (x > 0 && x * x + dy * dy > r2)
                x--;
            if (quarters & quarter::TopLeft)
                drawHLine(cx - x, cy - dy, x + 1, c);
            if (quarters & quarter::TopRight)
                drawHLine(cx, cy - dy, x + 1, c);
            if (quarters & quarter::BottomLeft)
                drawHLine(cx - x, cy + dy, x + 1, c);
            if (quarters & quarter::BottomRight)
                drawHLine(cx, cy + dy, x + 1, c);
        }
    }

    void Canvas::fillEllipse(int cx, int cy, int rx, int ry, color_t c)
    {
        if (rx < 0 || ry < 0)
            return;
        EllipseRows rows(rx, ry);
        for (int dy = 0; dy <= ry; dy++)
        {
            int x = rows.halfWidth(dy);
            drawHLine(cx - x, cy + dy, 2 * x + 1, c);
            if (dy)
                drawHLine(cx - x, cy - dy, 2 * x + 1, c);
        }
    }

    void Canvas::drawEllipse(int cx, int cy, int rx, int ry, color_t c)
    {
        if (rx < 0 || ry < 0)
            return;
        // The outline of fillEllipse: on each row, from that row's half-width in to
        // just past the next row's, so steep sides have no gaps.
        EllipseRows rows(rx, ry);
        int x = rows.halfWidth(0);
        for (int dy = 0; dy <= ry; dy++)
        {
            int next = dy < ry ? rows.halfWidth(dy + 1) : -1;
            int inner = (int)imin(next + 1, x); // at least the edge pixel itself
            int w = x - inner + 1;
            drawHLine(cx + inner, cy + dy, w, c);
            drawHLine(cx - x, cy + dy, w, c);
            if (dy)
            {
                drawHLine(cx + inner, cy - dy, w, c);
                drawHLine(cx - x, cy - dy, w, c);
            }
            x = next;
        }
    }

    void Canvas::fillRectHGradient(const Rect &r, color_t left, color_t right)
    {
        Rect v = r.intersect(_clip);
        if (!_px || v.empty())
            return;
        for (int x = v.x; x < v.right(); x++)
            drawVLine(x, v.y, v.h, lerp565(left, right, x - r.x, r.w - 1));
    }

    void Canvas::fillRectVGradient(const Rect &r, color_t top, color_t bottom)
    {
        Rect v = r.intersect(_clip);
        if (!_px || v.empty())
            return;
        for (int y = v.y; y < v.bottom(); y++)
            hspan(v.x, y, v.w, lerp565(top, bottom, y - r.y, r.h - 1));
    }

    // ------------------------------------------------------------------
    // 1-bit bitmaps
    // ------------------------------------------------------------------
    void Canvas::bitmap1(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg, bool opaque, bool lsbFirst)
    {
        if (!_px || !bits || w <= 0 || h <= 0)
            return;
        const int rowBytes = (w + 7) / 8;
        const int r0 = (int)imax(0, _clip.y - y);
        const int r1 = (int)imin(h, _clip.bottom() - y);
        for (int row = r0; row < r1; row++)
        {
            const uint8_t *p = bits + (int32_t)row * rowBytes;
            int col = 0;
            while (col < w)
            {
                // runs of equal bits become one span
                const bool on = lsbFirst ? (p[col >> 3] >> (col & 7)) & 1 : (p[col >> 3] << (col & 7)) & 0x80;
                int run = 1;
                while (col + run < w)
                {
                    const int k = col + run;
                    const bool b = lsbFirst ? (p[k >> 3] >> (k & 7)) & 1 : (p[k >> 3] << (k & 7)) & 0x80;
                    if (b != on)
                        break;
                    run++;
                }
                if (on)
                    drawHLine(x + col, y + row, run, fg);
                else if (opaque)
                    drawHLine(x + col, y + row, run, bg);
                col += run;
            }
        }
    }

    void Canvas::drawBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg)
    {
        bitmap1(x, y, bits, w, h, fg, 0, false, false);
    }

    void Canvas::drawBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg)
    {
        bitmap1(x, y, bits, w, h, fg, bg, true, false);
    }

    void Canvas::drawXBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg)
    {
        bitmap1(x, y, bits, w, h, fg, 0, false, true);
    }

    void Canvas::drawXBitmap(int x, int y, const uint8_t *bits, int w, int h, color_t fg, color_t bg)
    {
        bitmap1(x, y, bits, w, h, fg, bg, true, true);
    }

    // ------------------------------------------------------------------
    // Blits
    // ------------------------------------------------------------------
    void Canvas::blitRaw(const color_t *src, int32_t srcStride, int16_t srcW, int16_t srcH,
                         const Rect &srcRect, Point dst, bool keyed, color_t key)
    {
        if (!_px || !src)
            return;

        Rect s = srcRect.intersect(Rect{0, 0, srcW, srcH});
        if (s.empty())
            return;

        // Where the (clipped) source lands, then trim to our clip and move the
        // source origin by the same amount.
        Rect d = Rect{(int16_t)(dst.x + (s.x - srcRect.x)), (int16_t)(dst.y + (s.y - srcRect.y)), s.w, s.h};
        Rect v = d.intersect(_clip);
        if (v.empty())
            return;

        int32_t sx = s.x + (v.x - d.x);
        int32_t sy = s.y + (v.y - d.y);
        for (int row = 0; row < v.h; row++)
        {
            const color_t *sp = src + (sy + row) * srcStride + sx;
            color_t *dp = _px + (int32_t)(v.y + row) * _stride + v.x;
            if (!keyed)
            {
                memmove(dp, sp, (size_t)v.w * sizeof(color_t));
            }
            else
            {
                for (int i = 0; i < v.w; i++)
                {
                    if (sp[i] != key)
                        dp[i] = sp[i];
                }
            }
        }
    }

    void Canvas::blit(const Canvas &src, Point dst)
    {
        blitRaw(src._px, src._stride, src._w, src._h, src.bounds(), dst, false, 0);
    }

    void Canvas::blit(const Canvas &src, const Rect &srcRect, Point dst)
    {
        blitRaw(src._px, src._stride, src._w, src._h, srcRect, dst, false, 0);
    }

    void Canvas::blitKeyed(const Canvas &src, const Rect &srcRect, Point dst, color_t key)
    {
        blitRaw(src._px, src._stride, src._w, src._h, srcRect, dst, true, key);
    }

    void Canvas::blitPixels(const color_t *src, int16_t srcW, int16_t srcH, Point dst, int32_t srcStride)
    {
        blitRaw(src, srcStride ? srcStride : srcW, srcW, srcH, Rect{0, 0, srcW, srcH}, dst, false, 0);
    }

    // ------------------------------------------------------------------
    // Text
    // ------------------------------------------------------------------
    namespace
    {
        const GFXfont *pickFont(const GFXfont *f) { return f ? f : &zgfx_Font5x7; }

        // Glyph for ch, '?' if the font lacks ch, nullptr if it lacks that too.
        const GFXglyph *glyphFor(const GFXfont *f, char ch)
        {
            unsigned c = (unsigned char)ch;
            if (c < f->first || c > f->last)
            {
                c = '?';
                if (c < f->first || c > f->last)
                    return nullptr;
            }
            return &f->glyph[c - f->first];
        }

        // GFXfont has no ascent/descent fields: take them from the glyph boxes.
        struct FontMetrics
        {
            int ascent;  // pixels above the baseline
            int descent; // pixels below it
        };

        FontMetrics metrics(const GFXfont *f)
        {
            FontMetrics m{0, 0};
            for (unsigned i = 0; i <= (unsigned)(f->last - f->first); i++)
            {
                const GFXglyph &g = f->glyph[i];
                if (!g.width || !g.height)
                    continue;
                m.ascent = (int)imax(m.ascent, -g.yOffset);
                m.descent = (int)imax(m.descent, g.yOffset + g.height);
            }
            return m;
        }

        inline bool bitAt(const uint8_t *bm, uint32_t i) { return bm[i >> 3] & (0x80 >> (i & 7)); }

        // From the line's start to the end of its last glyph (unscaled).
        int lineInk(const GFXfont *f, const char *s)
        {
            int cx = 0, ink = 0;
            for (; *s && *s != '\n'; s++)
            {
                const GFXglyph *g = glyphFor(f, *s);
                if (!g)
                    continue;
                ink = cx + g->xOffset + g->width;
                cx += g->xAdvance;
            }
            return ink;
        }

        // Sum of advances up to the end of the line (for the opaque background).
        int lineAdvance(const GFXfont *f, const char *s)
        {
            int w = 0;
            for (; *s && *s != '\n'; s++)
            {
                const GFXglyph *g = glyphFor(f, *s);
                if (g)
                    w += g->xAdvance;
            }
            return w;
        }
    }

    void Canvas::drawGlyph(int x, int baseline, const GFXfont *font, const GFXglyph *g, color_t fg, int scale)
    {
        const uint8_t *bm = font->bitmap + g->bitmapOffset;
        const int x0 = x + g->xOffset * scale;
        const int y0 = baseline + g->yOffset * scale;
        uint32_t bit = 0;
        for (int row = 0; row < g->height; row++, bit += g->width)
        {
            // merge horizontal runs of lit pixels into one rectangle
            int col = 0;
            while (col < g->width)
            {
                if (!bitAt(bm, bit + col))
                {
                    col++;
                    continue;
                }
                int run = 1;
                while (col + run < g->width && bitAt(bm, bit + col + run))
                    run++;
                fillRect(Rect{(int16_t)(x0 + col * scale), (int16_t)(y0 + row * scale), (int16_t)(run * scale), (int16_t)scale}, fg);
                col += run;
            }
        }
    }

    int Canvas::drawTextImpl(int x, int y, const char *s, color_t fg, color_t bg, bool opaque, int scale, const GFXfont *font, int hAlign)
    {
        if (!s || scale < 1)
            return x;
        const GFXfont *f = pickFont(font);
        const int ascent = metrics(f).ascent * scale;
        const int lineH = f->yAdvance * scale;

        int cx = x;
        bool lineStart = true;
        for (; *s; s++)
        {
            if (*s == '\n')
            {
                cx = x;
                y += lineH;
                lineStart = true;
                continue;
            }
            if (lineStart)
            {
                if (hAlign)
                {
                    const int w = lineInk(f, s) * scale;
                    cx = x - (hAlign == 1 ? w / 2 : w);
                }
                if (opaque)
                    fillRect(Rect{(int16_t)cx, (int16_t)y, (int16_t)(lineAdvance(f, s) * scale), (int16_t)lineH}, bg);
                lineStart = false;
            }

            const GFXglyph *g = glyphFor(f, *s);
            if (!g)
                continue;
            drawGlyph(cx, y + ascent, f, g, fg, scale);
            cx += g->xAdvance * scale;
        }
        return cx;
    }

    int Canvas::drawText(int x, int y, const char *s, color_t fg, int scale, const GFXfont *font)
    {
        return drawTextImpl(x, y, s, fg, 0, false, scale, font);
    }

    int Canvas::drawTextOpaque(int x, int y, const char *s, color_t fg, color_t bg, int scale, const GFXfont *font)
    {
        return drawTextImpl(x, y, s, fg, bg, true, scale, font);
    }

    int Canvas::drawTextAlignedImpl(int x, int y, Datum d, const char *s, color_t fg, color_t bg, bool opaque, int scale, const GFXfont *font)
    {
        const int row = (int)d / 3, col = (int)d % 3; // Datum is laid out row by row
        const int h = textHeight(s, scale, font);
        const int top = y - (row == 1 ? h / 2 : row == 2 ? h : 0);
        return drawTextImpl(x, top, s, fg, bg, opaque, scale, font, col);
    }

    int Canvas::drawTextAligned(int x, int y, Datum datum, const char *s, color_t fg, int scale, const GFXfont *font)
    {
        return drawTextAlignedImpl(x, y, datum, s, fg, 0, false, scale, font);
    }

    int Canvas::drawTextAlignedOpaque(int x, int y, Datum datum, const char *s, color_t fg, color_t bg, int scale, const GFXfont *font)
    {
        return drawTextAlignedImpl(x, y, datum, s, fg, bg, true, scale, font);
    }

    int Canvas::textWidth(const char *s, int scale, const GFXfont *font)
    {
        if (!s || scale < 1)
            return 0;
        const GFXfont *f = pickFont(font);
        int best = 0;
        for (;;)
        {
            best = (int)imax(best, lineInk(f, s));
            while (*s && *s != '\n')
                s++;
            if (!*s)
                break;
            s++; // past the '\n'
        }
        return best * scale;
    }

    int Canvas::textHeight(const char *s, int scale, const GFXfont *font)
    {
        if (!s || !*s || scale < 1)
            return 0;
        const GFXfont *f = pickFont(font);
        int lines = 1;
        for (; *s; s++)
        {
            if (*s == '\n')
                lines++;
        }
        const FontMetrics m = metrics(f);
        return ((lines - 1) * f->yAdvance + m.ascent + m.descent) * scale;
    }

    int Canvas::lineHeight(int scale, const GFXfont *font)
    {
        return scale < 1 ? 0 : pickFont(font)->yAdvance * scale;
    }
}
