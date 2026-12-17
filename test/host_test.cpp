// Host-side test for zgfx. No framework, no firmware:
//   g++ -std=c++11 -Wall -Wextra -I src src/*.cpp src/*/*.cpp test/host_test.cpp -o zgfx_test && ./zgfx_test
//
// Not part of the PlatformIO build (the library's srcDir is src/).

#include "zGFX.h"
#include <stdio.h>
#include <string.h>
#include <vector>
#include <algorithm>

using namespace zgfx;

static int g_checks = 0;
static int g_failed = 0;

// variadic so braces with commas (Rect{...}) can appear in the condition
#define CHECK(...)                                                       \
    do                                                                   \
    {                                                                    \
        g_checks++;                                                      \
        if (!(__VA_ARGS__))                                              \
        {                                                                \
            g_failed++;                                                  \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        }                                                                \
    } while (0)

// A canvas surrounded by a canary border: any write outside the visible area is caught.
struct Guarded
{
    enum : int { PAD = 4, CANARY = 0xDEAD };
    int w, h;
    std::vector<color_t> mem;
    Guarded(int w_, int h_) : w(w_), h(h_), mem((size_t)(w_ + 2 * PAD) * (h_ + 2 * PAD), (color_t)CANARY)
    {
        Canvas c = canvas();
        c.clear(0);
    }
    Canvas canvas()
    {
        int stride = w + 2 * PAD;
        return Canvas(mem.data() + PAD * stride + PAD, (int16_t)w, (int16_t)h, stride);
    }
    bool borderIntact() const
    {
        int stride = w + 2 * PAD;
        for (int y = 0; y < h + 2 * PAD; y++)
        {
            for (int x = 0; x < stride; x++)
            {
                bool inside = x >= PAD && x < PAD + w && y >= PAD && y < PAD + h;
                if (!inside && mem[(size_t)y * stride + x] != CANARY)
                    return false;
            }
        }
        return true;
    }
};

static int countPixels(const Canvas &c, color_t v)
{
    int n = 0;
    for (int y = 0; y < c.height(); y++)
        for (int x = 0; x < c.width(); x++)
            n += c.getPixel(x, y) == v;
    return n;
}

static void testTypes()
{
    CHECK(rgb(255, 255, 255) == 0xFFFF);
    CHECK(rgb(255, 0, 0) == colors::Red);
    CHECK(rgb(0, 255, 0) == colors::Green);
    CHECK(rgb(0, 0, 255) == colors::Blue);
    CHECK(rgb(64, 64, 64) == colors::DarkGray);
    CHECK(rgb(128, 128, 128) == colors::Gray);
    CHECK(rgb(192, 192, 192) == colors::LightGray);

    Rect a{0, 0, 10, 10}, b{5, 5, 10, 10}, c{20, 20, 5, 5};
    CHECK(a.intersects(b) && !a.intersects(c));
    CHECK((a.intersect(b) == Rect{5, 5, 5, 5}));
    CHECK(a.intersect(c).empty());
    CHECK((a.unite(c) == Rect{0, 0, 25, 25}));
    CHECK((Rect{0, 0, 0, 0}.unite(c) == c));
    CHECK(!(Rect{0, 0, 10, 10}.contains(10, 5)) && Rect{0, 0, 10, 10}.contains(9, 9));
}

static void testPrimitives()
{
    Guarded g(32, 24);
    Canvas c = g.canvas();

    // everything below deliberately pokes outside the canvas
    c.fillRect(Rect{-10, -10, 20, 20}, 1);
    CHECK(c.getPixel(0, 0) == 1 && c.getPixel(9, 9) == 1 && c.getPixel(10, 10) == 0);
    c.drawLine(-20, -20, 60, 50, 2);
    c.drawLine(31, 0, 0, 23, 3);
    c.drawCircle(0, 0, 15, 4);
    c.fillCircle(31, 23, 12, 5);
    c.drawRoundRect(Rect{-5, 3, 50, 40}, 8, 6);
    c.fillRoundRect(Rect{-5, 3, 50, 40}, 8, 7);
    c.drawText(-10, 20, "clipped text", 8, 2);
    c.drawHLine(-5, 5, 100, 9);
    c.drawVLine(5, -5, 100, 9);
    CHECK(g.borderIntact());

    // lines
    Guarded l(16, 16);
    Canvas lc = l.canvas();
    lc.drawLine(0, 0, 10, 10, 1);
    CHECK(countPixels(lc, 1) == 11 && lc.getPixel(0, 0) == 1 && lc.getPixel(10, 10) == 1 && lc.getPixel(5, 5) == 1);
    lc.clear(0);
    lc.drawLine(10, 3, 2, 3, 1); // reversed horizontal
    CHECK(countPixels(lc, 1) == 9);
    lc.clear(0);
    lc.drawLine(4, 12, 4, 2, 1); // reversed vertical
    CHECK(countPixels(lc, 1) == 11);

    // outline rect: 4 sides, interior empty, even for a 1-pixel-tall rect
    lc.clear(0);
    lc.drawRect(Rect{2, 2, 6, 5}, 1);
    CHECK(countPixels(lc, 1) == 2 * 6 + 2 * 3);
    CHECK(lc.getPixel(4, 4) == 0);
    lc.clear(0);
    lc.drawRect(Rect{2, 2, 6, 1}, 1);
    CHECK(countPixels(lc, 1) == 6);

    // circles: symmetric, centre filled, outline hollow
    Guarded k(40, 40);
    Canvas kc = k.canvas();
    kc.fillCircle(20, 20, 10, 1);
    CHECK(kc.getPixel(20, 20) == 1 && kc.getPixel(30, 20) == 1 && kc.getPixel(20, 10) == 1 && kc.getPixel(31, 20) == 0);
    bool sym = true; // mirror about the centre column / row
    for (int y = 0; y < 40; y++)
        for (int d = 0; d <= 20; d++)
            sym = sym && kc.getPixel(20 + d, y) == kc.getPixel(20 - d, y) && kc.getPixel(y, 20 + d) == kc.getPixel(y, 20 - d);
    CHECK(sym);
    kc.clear(0);
    kc.drawCircle(20, 20, 10, 1);
    CHECK(kc.getPixel(30, 20) == 1 && kc.getPixel(20, 20) == 0 && kc.getPixel(10, 20) == 1);

    // round rects: corner pixel cut off, edges and middle present
    Guarded r(30, 20);
    Canvas rc = r.canvas();
    rc.fillRoundRect(Rect{0, 0, 30, 20}, 6, 1);
    CHECK(rc.getPixel(0, 0) == 0 && rc.getPixel(29, 0) == 0 && rc.getPixel(0, 19) == 0 && rc.getPixel(29, 19) == 0);
    CHECK(rc.getPixel(15, 0) == 1 && rc.getPixel(0, 10) == 1 && rc.getPixel(15, 10) == 1);
    rc.clear(0);
    rc.drawRoundRect(Rect{0, 0, 30, 20}, 6, 1);
    CHECK(rc.getPixel(0, 0) == 0 && rc.getPixel(15, 0) == 1 && rc.getPixel(0, 10) == 1 && rc.getPixel(15, 10) == 0);
    // radius 0 and oversize radius degrade gracefully
    rc.clear(0);
    rc.fillRoundRect(Rect{0, 0, 30, 20}, 0, 1);
    CHECK(countPixels(rc, 1) == 600);
    rc.clear(0);
    rc.fillRoundRect(Rect{0, 0, 30, 20}, 999, 1);
    CHECK(rc.getPixel(15, 10) == 1);
    CHECK(r.borderIntact());
}

static void testClipAndSub()
{
    Guarded g(20, 20);
    Canvas c = g.canvas();
    c.setClip(Rect{5, 5, 10, 10});
    c.fillRect(Rect{0, 0, 20, 20}, 1);
    CHECK(countPixels(c, 1) == 100 && c.getPixel(5, 5) == 1 && c.getPixel(4, 5) == 0 && c.getPixel(15, 15) == 0);
    c.clear(2); // clear fills only the clip
    CHECK(countPixels(c, 2) == 100);
    c.resetClip();
    c.fillRect(Rect{0, 0, 20, 20}, 0);

    Canvas s = c.sub(Rect{10, 10, 20, 20}); // hangs off the edge -> trimmed to 10x10
    CHECK(s.width() == 10 && s.height() == 10);
    s.fillRect(Rect{0, 0, 3, 3}, 7);
    CHECK(c.getPixel(10, 10) == 7 && c.getPixel(12, 12) == 7 && c.getPixel(13, 13) == 0 && c.getPixel(9, 9) == 0);
    s.fillRect(Rect{-5, -5, 100, 100}, 8); // sub canvas clips to itself, not to its parent
    CHECK(c.getPixel(9, 9) == 0 && c.getPixel(19, 19) == 8);
    CHECK(!c.sub(Rect{50, 50, 5, 5}).valid());
    CHECK(g.borderIntact());
}

static void testBlit()
{
    Guarded sg(8, 8), dg(16, 16);
    Canvas src = sg.canvas(), dst = dg.canvas();
    src.clear(0x1111);
    src.fillRect(Rect{2, 2, 4, 4}, 0x2222);

    dst.blit(src, Point{4, 4});
    CHECK(dst.getPixel(4, 4) == 0x1111 && dst.getPixel(6, 6) == 0x2222 && dst.getPixel(11, 11) == 0x1111 && dst.getPixel(12, 12) == 0);

    dst.clear(0);
    dst.blitKeyed(src, Rect{0, 0, 8, 8}, Point{4, 4}, 0x1111); // key = the background colour
    CHECK(dst.getPixel(4, 4) == 0 && dst.getPixel(6, 6) == 0x2222 && countPixels(dst, 0x2222) == 16);

    dst.clear(0);
    dst.blit(src, Rect{2, 2, 4, 4}, Point{-1, -1}); // partly off the top-left
    CHECK(dst.getPixel(0, 0) == 0x2222 && dst.getPixel(2, 2) == 0x2222 && dst.getPixel(3, 3) == 0);
    dst.blit(src, Point{12, 12}); // partly off the bottom-right
    dst.blit(src, Point{100, 100});
    dst.blit(src, Point{-100, -100});

    color_t raw[6] = {1, 2, 3, 4, 5, 6};
    dst.clear(0);
    dst.blitPixels(raw, 3, 2, Point{1, 1});
    CHECK(dst.getPixel(1, 1) == 1 && dst.getPixel(3, 1) == 3 && dst.getPixel(1, 2) == 4 && dst.getPixel(3, 2) == 6);

    // overlapping blit inside one canvas
    dst.clear(0);
    dst.fillRect(Rect{0, 0, 4, 4}, 9);
    dst.blit(dst, Rect{0, 0, 4, 4}, Point{2, 2});
    CHECK(dst.getPixel(5, 5) == 9);
    CHECK(sg.borderIntact() && dg.borderIntact());
}

static void testText()
{
    CHECK(Canvas::textWidth("") == 0);
    CHECK(Canvas::textWidth("A") == 5);
    CHECK(Canvas::textWidth("AB") == 11);
    CHECK(Canvas::textWidth("AB", 2) == 22);
    CHECK(Canvas::textWidth("A\nABC") == 17); // widest line
    CHECK(Canvas::textHeight("A") == 8); // 7 above the baseline + 1 descender row
    CHECK(Canvas::textHeight("A\nB") == 16);
    CHECK(Canvas::textHeight("A", 2) == 16);
    CHECK(Canvas::lineHeight() == 8 && Canvas::lineHeight(3) == 24);

    Guarded g(40, 20);
    Canvas c = g.canvas();
    int end = c.drawText(1, 1, "I", 1);
    CHECK(end == 7);
    CHECK(countPixels(c, 1) > 0);
    // 'I' in this font: lit pixels stay inside its 5x7 box
    bool inside = true;
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 40; x++)
            if (c.getPixel(x, y) == 1 && (x < 1 || x > 5 || y < 1 || y > 7))
                inside = false;
    CHECK(inside);

    c.clear(0);
    c.drawText(0, 0, "I", 3, 1); // transparent leaves the cell alone
    CHECK(c.getPixel(5, 0) == 0);
    c.clear(0);
    c.drawTextOpaque(0, 0, "I", 3, 4, 1); // opaque fills the whole 6x8 cell with bg
    CHECK(c.getPixel(5, 7) == 4 && c.getPixel(6, 0) == 0 && countPixels(c, 4) + countPixels(c, 3) == 6 * 8);

    // scale 2 doubles the glyph
    Guarded g1(20, 20), g2(20, 20);
    Canvas a = g1.canvas(), b = g2.canvas();
    a.drawText(0, 0, "A", 1, 1);
    b.drawText(0, 0, "A", 1, 2);
    CHECK(countPixels(b, 1) == 4 * countPixels(a, 1));

    // newline moves down a line and back to x
    c.clear(0);
    c.drawText(2, 0, "I\nI", 1, 1);
    CHECK(c.getPixel(4, 1) == 1 && c.getPixel(4, 9) == 1);

    // unprintable characters draw as '?', not garbage / out of range
    c.clear(0);
    c.drawText(0, 0, "\x01\x7f\xff", 1, 1);
    CHECK(countPixels(c, 1) > 0 && g.borderIntact());

    // descenders: 'g' reaches the 8th row, below the baseline
    c.clear(0);
    c.drawText(0, 0, "g", 1, 1);
    bool desc = false;
    for (int x = 0; x < 5; x++)
        desc = desc || c.getPixel(x, 7) == 1;
    CHECK(desc);
}

// A tiny hand-made proportional font in GFXfont format, two glyphs with different
// advances: '-' is a 3x1 dash, '.' is a 1x4 bar reaching one row below the baseline.
static const uint8_t kTinyBitmap[] = {0xE0, 0xF0};
static const GFXglyph kTinyGlyphs[] = {
    {0, 3, 1, 4, 0, -2}, // '-'  3x1, two rows above the baseline
    {1, 1, 4, 2, 0, -3}, // '.'  1x4, rows -3..0
};
static const GFXfont kTiny = {(uint8_t *)kTinyBitmap, (GFXglyph *)kTinyGlyphs, '-', '-' + 1, 6};

static void testCustomFont()
{
    // metrics come from the glyph boxes: ascent 3, descent 1
    CHECK(Canvas::textHeight("-", 1, &kTiny) == 4);
    CHECK(Canvas::textHeight("-\n-", 1, &kTiny) == 10);
    CHECK(Canvas::lineHeight(2, &kTiny) == 12);
    CHECK(Canvas::textWidth("-", 1, &kTiny) == 3);
    CHECK(Canvas::textWidth("-.", 1, &kTiny) == 5); // advance 4, then 1 px wide
    CHECK(Canvas::textWidth("-.", 2, &kTiny) == 10);

    Guarded g(20, 12);
    Canvas c = g.canvas();
    int end = c.drawText(1, 1, "-.", 1, 1, &kTiny);
    CHECK(end == 1 + 4 + 2);
    // y is the line top; baseline = y + ascent = 4. '-' is on row 4-2 = 2.
    CHECK(c.getPixel(1, 2) == 1 && c.getPixel(3, 2) == 1 && c.getPixel(4, 2) == 0);
    CHECK(c.getPixel(1, 1) == 0 && c.getPixel(1, 3) == 0);
    // '.' (the bar) at x 1+4, rows 1..4
    CHECK(c.getPixel(5, 1) == 1 && c.getPixel(5, 4) == 1 && c.getPixel(5, 0) == 0 && c.getPixel(5, 5) == 0);
    CHECK(countPixels(c, 1) == 3 + 4);

    // characters outside first..last, and no '?' in the font: skipped
    c.clear(0);
    CHECK(c.drawText(0, 0, "A", 1, 1, &kTiny) == 0 && countPixels(c, 1) == 0);

    // opaque fills advance x line height per line
    c.clear(0);
    c.drawTextOpaque(0, 0, "-.", 1, 2, 1, &kTiny);
    CHECK(countPixels(c, 1) + countPixels(c, 2) == 6 * 6 && g.borderIntact());
}

static void testDirty()
{
    DirtyTracker t(100, 100);
    Rect out[DirtyTracker::MAX_RECTS];
    CHECK(!t.pending() && t.redrawRects(out, 8) == 0);

    t.add(Rect{0, 0, 10, 10});
    t.add(Rect{5, 5, 10, 10}); // overlaps -> merged
    CHECK(t.redrawRects(out, 8) == 1 && (out[0] == Rect{0, 0, 15, 15}));

    t.add(Rect{50, 50, 5, 5}); // disjoint -> separate
    CHECK(t.redrawRects(out, 8) == 2);

    t.add(Rect{-20, -20, 500, 500}); // clipped to the bounds, swallows everything
    CHECK(t.redrawRects(out, 8) == 1 && (out[0] == Rect{0, 0, 100, 100}));

    // last frame's changes stay in the redraw set for exactly one more frame
    t.reset();
    t.add(Rect{10, 10, 5, 5});
    t.nextFrame();
    t.add(Rect{60, 60, 5, 5});
    CHECK(t.redrawRects(out, 8) == 2);
    t.nextFrame();
    CHECK(t.redrawRects(out, 8) == 1 && (out[0] == Rect{60, 60, 5, 5}));
    t.nextFrame();
    CHECK(!t.pending());

    // a full list folds into fewer rects instead of overflowing
    t.reset();
    for (int i = 0; i < 20; i++)
        t.add(Rect{(int16_t)(i * 5), (int16_t)(i * 5), 2, 2});
    uint8_t n = t.redrawRects(out, 8);
    CHECK(n >= 1 && n <= DirtyTracker::MAX_RECTS);
    for (int i = 0; i < 20; i++)
    {
        bool covered = false;
        for (uint8_t j = 0; j < n; j++)
            covered = covered || (out[j].contains(i * 5, i * 5) && out[j].contains(i * 5 + 1, i * 5 + 1));
        CHECK(covered);
    }
    // caller buffer smaller than the list: still covers everything
    uint8_t one = t.redrawRects(out, 1);
    CHECK(one == 1 && out[0].contains(95, 95) && out[0].contains(0, 0));
}

// ------------------------------------------------------------------ widgets
struct ClickCounter
{
    int clicks = 0;
    static void cb(void *u) { ++static_cast<ClickCounter *>(u)->clicks; }
};

static void testTouch()
{
    Screen s(100, 60);
    Button b1(Rect{0, 0, 40, 20}, "A"), b2(Rect{50, 0, 40, 20}, "B");
    ClickCounter c1, c2;
    b1.setOnClick(&ClickCounter::cb, &c1);
    b2.setOnClick(&ClickCounter::cb, &c2);
    CHECK(s.add(&b1) && s.add(&b2) && !s.add(&b1));

    // tap inside
    s.touch(TouchEvent{TouchEvent::Down, 10, 10, 0});
    CHECK(b1.pressed());
    s.touch(TouchEvent{TouchEvent::Up, 12, 11, 0});
    CHECK(!b1.pressed() && c1.clicks == 1);

    // press, drag off the button (captured: still the same widget), release outside -> no click
    s.touch(TouchEvent{TouchEvent::Down, 10, 10, 0});
    s.touch(TouchEvent{TouchEvent::Move, 80, 50, 0});
    CHECK(!b1.pressed() && !b2.pressed());
    s.touch(TouchEvent{TouchEvent::Up, 80, 50, 0});
    CHECK(c1.clicks == 1 && c2.clicks == 0);

    // drag off and back on -> still clicks
    s.touch(TouchEvent{TouchEvent::Down, 10, 10, 0});
    s.touch(TouchEvent{TouchEvent::Move, 80, 50, 0});
    s.touch(TouchEvent{TouchEvent::Move, 20, 10, 0});
    CHECK(b1.pressed());
    s.touch(TouchEvent{TouchEvent::Up, 20, 10, 0});
    CHECK(c1.clicks == 2);

    // two fingers, two buttons, independent
    s.touch(TouchEvent{TouchEvent::Down, 10, 10, 3});
    s.touch(TouchEvent{TouchEvent::Down, 60, 10, 4});
    CHECK(b1.pressed() && b2.pressed());
    s.touch(TouchEvent{TouchEvent::Up, 60, 10, 4});
    CHECK(b1.pressed() && !b2.pressed() && c2.clicks == 1);
    s.touch(TouchEvent{TouchEvent::Up, 10, 10, 3});
    CHECK(c1.clicks == 3);

    // touching empty space or hidden widgets does nothing; stray Move/Up are ignored
    s.touch(TouchEvent{TouchEvent::Down, 90, 50, 0});
    s.touch(TouchEvent{TouchEvent::Up, 90, 50, 0});
    b1.setVisible(false);
    s.touch(TouchEvent{TouchEvent::Down, 10, 10, 0});
    s.touch(TouchEvent{TouchEvent::Up, 10, 10, 0});
    s.touch(TouchEvent{TouchEvent::Move, 10, 10, 9});
    CHECK(c1.clicks == 3);

    // topmost wins when widgets overlap
    Screen s2(100, 60);
    Button under(Rect{0, 0, 50, 50}, "u"), over(Rect{10, 10, 20, 20}, "o");
    ClickCounter cu, co;
    under.setOnClick(&ClickCounter::cb, &cu);
    over.setOnClick(&ClickCounter::cb, &co);
    s2.add(&under);
    s2.add(&over);
    s2.touch(TouchEvent{TouchEvent::Down, 15, 15, 0});
    s2.touch(TouchEvent{TouchEvent::Up, 15, 15, 0});
    CHECK(co.clicks == 1 && cu.clicks == 0);

    // removing a widget mid-touch drops the capture instead of dangling
    s2.touch(TouchEvent{TouchEvent::Down, 15, 15, 0});
    CHECK(s2.remove(&over));
    s2.touch(TouchEvent{TouchEvent::Up, 15, 15, 0});
    CHECK(co.clicks == 1);
}

// Reference image: every visible widget drawn over a cleared canvas, no dirty logic.
static void renderFull(Canvas &c, color_t bg, const std::vector<Widget *> &ws)
{
    c.resetClip();
    c.clear(bg);
    for (Widget *w : ws)
        if (w->visible())
            w->draw(c);
}

static bool sameImage(const Canvas &a, const Canvas &b)
{
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.getPixel(x, y) != b.getPixel(x, y))
                return false;
    return true;
}

// Two buffers swapped each frame, partial redraws driven by the tracker. After every
// presented frame the visible buffer must equal a from-scratch render.
// scratchPx > 0 draws through a strip buffer of that many pixels (narrower than some
// areas, so both the strip path and the direct fallback run).
static void testDoubleBuffering(size_t scratchPx)
{
    std::vector<color_t> scratch(scratchPx ? scratchPx : 1);
    color_t *sp = scratchPx ? scratch.data() : nullptr;
    const int W = 120, H = 80;
    Guarded bufA(W, H), bufB(W, H), ref(W, H);
    Canvas canv[2] = {bufA.canvas(), bufB.canvas()};
    Canvas refc = ref.canvas();

    const color_t BG = rgb(10, 10, 30);
    Screen screen(W, H, BG);
    Label label(Rect{4, 4, 60, 8}, "start", colors::White, rgb(0, 0, 60));
    ProgressBar bar(Rect{4, 20, 100, 10});
    Button btn(Rect{10, 40, 50, 24}, "Go");
    Label mover(Rect{80, 50, 30, 8}, "x", colors::Yellow, BG);
    std::vector<Widget *> all = {&label, &bar, &btn, &mover};
    for (Widget *w : all)
        screen.add(w);

    int front = 0; // canv[front] is what's "on screen"
    bool allMatch = true;
    for (int frame = 0; frame < 60; frame++)
    {
        // change a few things; some frames change nothing
        if (frame % 3 == 0)
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "frame %d", frame);
            label.setText(buf);
        }
        if (frame % 2 == 0)
            bar.setValue((frame * 7) % 101);
        if (frame % 11 == 5)
            btn.setLabel(frame % 2 ? "Stop" : "Go");
        if (frame % 4 == 1)
            mover.setBounds(Rect{(int16_t)(10 + (frame * 5) % 80), (int16_t)(50 + (frame % 5) * 4), 30, 8});
        if (frame == 20)
            screen.touch(TouchEvent{TouchEvent::Down, 20, 50, 0});
        if (frame == 25)
            screen.touch(TouchEvent{TouchEvent::Up, 20, 50, 0});
        if (frame == 40)
            btn.setVisible(false);
        if (frame == 50)
            btn.setVisible(true);

        int back = 1 - front;
        if (screen.render(canv[back], sp, scratchPx))
            front = back; // present
        screen.endFrame();

        renderFull(refc, BG, all);
        if (!sameImage(canv[front], refc))
        {
            allMatch = false;
            printf("double-buffer mismatch at frame %d\n", frame);
            break;
        }
    }
    CHECK(allMatch);
    CHECK(bufA.borderIntact() && bufB.borderIntact());

    // once everything is quiet, nothing is redrawn (no needless presents)
    screen.render(canv[1 - front]);
    screen.endFrame();
    screen.render(canv[1 - front]);
    screen.endFrame();
    CHECK(!screen.render(canv[1 - front]));
}

static void testPartialRedraw()
{
    // A change must only touch pixels inside the changed widget's area.
    const int W = 60, H = 40;
    Guarded g(W, H);
    Canvas c = g.canvas();
    Screen screen(W, H, 0);
    Label a(Rect{0, 0, 20, 8}, "a", 1, 2);
    ProgressBar far(Rect{30, 20, 20, 8});
    screen.add(&a);
    screen.add(&far);
    screen.render(c); // first frame draws everything
    screen.endFrame();
    screen.render(c); // catches up the "previous frame" half
    screen.endFrame();

    c.clear(0xABCD); // sentinel everywhere
    a.setText("b");
    CHECK(screen.render(c));
    CHECK(c.getPixel(5, 3) != 0xABCD);        // inside the label: redrawn
    CHECK(c.getPixel(40, 24) == 0xABCD);      // the bar was not touched
    CHECK(c.getPixel(59, 39) == 0xABCD);
}

// A moving compass needle must repaint only around the needle, and the partial
// redraws into two alternating buffers must match a from-scratch render.
static void testCompassPartial()
{
    Guarded a(96, 96), b(96, 96), ref(96, 96);
    Canvas buf[2] = {a.canvas(), b.canvas()};
    Canvas rc = ref.canvas();

    Compass k(Rect{0, 0, 96, 96});
    Screen s(96, 96, colors::Black);
    s.add(&k);
    k.setValid(true);

    bool allMatch = true;
    int32_t worstArea = 0;
    for (int i = 0; i < 80; i++)
    {
        if (i >= 3)
            k.setHeading((float)(i * 7)); // 7 degrees a frame, wraps several times
        Canvas &back = buf[i & 1];
        Rect rects[DirtyTracker::MAX_RECTS];
        uint8_t n = s.dirty().redrawRects(rects, DirtyTracker::MAX_RECTS);
        int32_t area = 0;
        for (uint8_t r = 0; r < n; r++)
            area += rects[r].area();
        if (i >= 5 && area > worstArea)
            worstArea = area;
        s.render(back);
        s.endFrame();

        // From scratch: a fresh widget at the same heading.
        Compass k2(Rect{0, 0, 96, 96});
        Screen s2(96, 96, colors::Black);
        s2.add(&k2);
        k2.setValid(true);
        k2.setHeading(k.heading());
        s2.render(rc);
        for (int y = 0; y < 96 && allMatch; y++)
            for (int x = 0; x < 96; x++)
                if (back.getPixel(x, y) != rc.getPixel(x, y))
                {
                    allMatch = false;
                    break;
                }
    }
    CHECK(allMatch);
    CHECK(worstArea > 0 && worstArea < 96 * 96 / 2); // a needle sweep, not the whole dial, per frame
    CHECK(a.borderIntact() && b.borderIntact() && ref.borderIntact());
}

static void testDials()
{
    const color_t sky = rgb(40, 120, 200), ground = rgb(140, 90, 40);
    Guarded g(96, 96);
    Canvas c = g.canvas();
    Screen screen(96, 96, colors::Black);
    Horizon h(Rect{0, 0, 96, 96});
    Compass k(Rect{0, 0, 96, 96});
    screen.add(&h);

    // Level: sky on top, ground on the bottom, both present.
    h.setValid(true);
    h.setAttitude(0, 0);
    screen.render(c);
    CHECK(c.getPixel(48, 20) == sky && c.getPixel(48, 75) == ground);
    CHECK(c.getPixel(0, 0) == colors::Black); // corner is outside the dial

    // Nose up: horizon moves down, so more sky.
    int groundLevel = countPixels(c, ground);
    h.setAttitude(20, 0);
    screen.endFrame();
    screen.render(c);
    CHECK(countPixels(c, ground) < groundLevel);

    // Roll right: right side has more ground than the left, at the same height.
    h.setAttitude(0, 30);
    screen.endFrame();
    screen.render(c);
    CHECK(c.getPixel(80, 40) == ground && c.getPixel(16, 40) == sky);
    h.setAttitude(0, -30);
    screen.endFrame();
    screen.render(c);
    CHECK(c.getPixel(16, 40) == ground && c.getPixel(80, 40) == sky);

    // Extremes never write outside the canvas.
    h.setAttitude(90, 180);
    screen.endFrame();
    screen.render(c);
    h.setAttitude(-90, -180);
    screen.endFrame();
    screen.render(c);
    CHECK(g.borderIntact());

    // Jitter below the step doesn't dirty the widget; a real change does.
    screen.endFrame();
    screen.endFrame();
    screen.render(c);
    h.setAttitude(-90.5f, -179.5f);
    CHECK(!screen.render(c));
    h.setAttitude(-80, -179.5f);
    CHECK(screen.render(c));

    // Compass: needle tip colour appears toward the heading.
    Guarded cg(96, 96);
    Canvas cc = cg.canvas();
    Screen s2(96, 96, colors::Black);
    s2.add(&k);
    k.setValid(true);
    k.setHeading(90); // east: tip to the right of centre
    s2.render(cc);
    int right = 0, left = 0;
    for (int y = 0; y < 96; y++)
        for (int x = 0; x < 96; x++)
            if (cc.getPixel(x, y) == colors::Red && y > 30 && y < 66)
                (x > 48 ? right : left)++;
    CHECK(right > 10 && left == 0);
    k.setHeading(-270); // wraps to 90: no change
    s2.endFrame();
    s2.endFrame();
    s2.render(cc);
    k.setHeading(90.5f);
    CHECK(!s2.render(cc)); // half a degree is under the step
    k.setHeading(359);
    k.setHeading(1); // 2 degrees apart across the wrap
    CHECK(k.heading() == 1.0f);
    CHECK(cg.borderIntact());
}

// ---------------------------------------------------------------------------
// Shapes, gradients, bitmaps and aligned text added to match TFT_eSPI

static void testShapesExtra()
{
    // triangle outline: corners lit, inside empty, stays on the canvas
    {
        Guarded g(40, 40);
        Canvas c = g.canvas();
        c.drawTriangle(2, 2, 37, 10, 12, 36, 1);
        CHECK(c.getPixel(2, 2) == 1 && c.getPixel(37, 10) == 1 && c.getPixel(12, 36) == 1);
        CHECK(c.getPixel(17, 16) == 0); // centroid
        c.drawTriangle(-20, -20, 60, 5, 5, 60, 2);
        CHECK(g.borderIntact());
    }

    // quarter::All reproduces the full circle exactly; quarters stay on their side
    for (int r = 0; r <= 12; r++)
    {
        Guarded ga(30, 30), gb(30, 30), gc(30, 30), gd(30, 30);
        Canvas a = ga.canvas(), b = gb.canvas(), q = gc.canvas(), u = gd.canvas();
        a.fillCircle(15, 15, r, 1);
        b.fillQuarterCircle(15, 15, r, quarter::All, 1);
        CHECK(sameImage(a, b));
        for (uint8_t bit = 1; bit <= 8; bit <<= 1)
            u.fillQuarterCircle(15, 15, r, bit, 1); // the four quarters one by one
        CHECK(sameImage(a, u));

        a.clear(0);
        b.clear(0);
        a.drawCircle(15, 15, r, 1);
        b.drawQuarterCircle(15, 15, r, quarter::All, 1);
        CHECK(sameImage(a, b));

        q.fillQuarterCircle(15, 15, r, quarter::TopLeft, 1);
        q.drawQuarterCircle(15, 15, r, quarter::TopLeft, 1);
        bool side = true;
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 30; x++)
                if (q.getPixel(x, y) && (x > 15 || y > 15))
                    side = false;
        CHECK(side);
    }
    {
        Guarded g(10, 10);
        Canvas c = g.canvas();
        c.fillQuarterCircle(5, 5, 4, 0, 1); // no quarters: nothing
        c.drawQuarterCircle(5, 5, 4, 0, 1);
        CHECK(countPixels(c, 1) == 0);
    }

    // ellipses: rx == ry is the filled circle; the outline is exactly the filled
    // shape's boundary (no gaps, nothing outside it)
    for (int r = 0; r <= 12; r++)
    {
        Guarded ga(30, 30), gb(30, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.fillCircle(15, 15, r, 1);
        b.fillEllipse(15, 15, r, r, 1);
        CHECK(sameImage(a, b));
    }
    const int sizes[][2] = {{0, 0}, {0, 6}, {7, 0}, {1, 1}, {3, 9}, {14, 4}, {20, 11}, {11, 20}};
    for (const auto &sz : sizes)
    {
        const int rx = sz[0], ry = sz[1];
        Guarded gf(50, 50), go(50, 50);
        Canvas f = gf.canvas(), o = go.canvas();
        f.fillEllipse(25, 25, rx, ry, 1);
        o.drawEllipse(25, 25, rx, ry, 1);
        bool inside = true, covered = true;
        for (int y = 0; y < 50; y++)
        {
            for (int x = 0; x < 50; x++)
            {
                if (o.getPixel(x, y) && !f.getPixel(x, y))
                    inside = false;
                const bool edge = f.getPixel(x, y) && (!f.getPixel(x - 1, y) || !f.getPixel(x + 1, y) ||
                                                       !f.getPixel(x, y - 1) || !f.getPixel(x, y + 1));
                if (edge && !o.getPixel(x, y))
                    covered = false;
            }
        }
        CHECK(inside && covered);
        CHECK(f.getPixel(25 + rx, 25) && f.getPixel(25 - rx, 25) && f.getPixel(25, 25 + ry) && f.getPixel(25, 25 - ry));
        CHECK(!f.getPixel(26 + rx, 25) && !f.getPixel(25, 26 + ry));
    }
    {
        Guarded g(20, 20);
        Canvas c = g.canvas();
        c.fillEllipse(10, 10, 0, 5, 1); // degenerate: a line
        CHECK(countPixels(c, 1) == 11);
        c.fillEllipse(10, 10, -1, 5, 2); // negative: nothing
        c.drawEllipse(10, 10, 5, -1, 2);
        CHECK(countPixels(c, 2) == 0);
        c.fillEllipse(0, 0, 40, 30, 3); // mostly off the canvas
        c.drawEllipse(19, 19, 30, 40, 4);
        CHECK(g.borderIntact());
    }
}

static void testGradients()
{
    const color_t from = rgb(0, 0, 255), to = rgb(255, 255, 0);
    Guarded g(40, 20);
    Canvas c = g.canvas();

    c.fillRectHGradient(Rect{5, 2, 30, 10}, from, to);
    CHECK(c.getPixel(5, 2) == from && c.getPixel(34, 11) == to);
    CHECK(c.getPixel(4, 5) == 0 && c.getPixel(35, 5) == 0); // only inside the rect
    bool cols = true, mono = true;
    for (int x = 5; x < 35; x++)
    {
        for (int y = 3; y < 12; y++)
            cols = cols && c.getPixel(x, y) == c.getPixel(x, 2); // each column one colour
        if (x > 5)
            mono = mono && (c.getPixel(x, 2) >> 11) >= (c.getPixel(x - 1, 2) >> 11) &&
                   (c.getPixel(x, 2) & 0x1F) <= (c.getPixel(x - 1, 2) & 0x1F);
    }
    CHECK(cols && mono);

    // clipping doesn't restart the gradient
    Guarded g2(40, 20);
    Canvas d = g2.canvas();
    d.setClip(Rect{20, 0, 10, 20});
    d.fillRectHGradient(Rect{5, 2, 30, 10}, from, to);
    bool same = true;
    for (int x = 0; x < 40; x++)
        same = same && d.getPixel(x, 5) == (x >= 20 && x < 30 ? c.getPixel(x, 5) : 0);
    CHECK(same);

    c.clear(0);
    c.fillRectVGradient(Rect{0, 0, 40, 20}, colors::Black, colors::White);
    CHECK(c.getPixel(7, 0) == colors::Black && c.getPixel(7, 19) == colors::White);
    CHECK(c.getPixel(0, 10) == c.getPixel(39, 10) && c.getPixel(0, 10) != c.getPixel(0, 9));

    // one pixel wide/high: the start colour
    c.clear(0);
    c.fillRectHGradient(Rect{0, 0, 1, 3}, from, to);
    c.fillRectVGradient(Rect{5, 0, 3, 1}, to, from);
    CHECK(c.getPixel(0, 2) == from && c.getPixel(7, 0) == to);

    c.fillRectHGradient(Rect{-50, -50, 200, 200}, from, to);
    CHECK(g.borderIntact());
}

// ---- Gradient fills -------------------------------------------------------
static uint32_t g_rng = 99;
static int rndi(int a, int b)
{
    g_rng = g_rng * 1103515245u + 12345u;
    return a + (int)((g_rng >> 8) % (uint32_t)(b - a + 1));
}

// No colour the test gradients produce is 0, so "drawn" means "not 0".
static color_t rndColor() { return (color_t)(rgb((uint8_t)rndi(8, 255), (uint8_t)rndi(4, 255), (uint8_t)rndi(8, 255))); }

static Gradient rndGradient()
{
    Gradient g = rndi(0, 1)
                     ? Gradient::linear(Point{(int16_t)rndi(-50, 250), (int16_t)rndi(-50, 200)},
                                        Point{(int16_t)rndi(-50, 250), (int16_t)rndi(-50, 200)}, rndColor(), rndColor())
                     : Gradient::radial(Point{(int16_t)rndi(-50, 250), (int16_t)rndi(-50, 200)}, rndi(0, 150), rndColor(), rndColor());
    for (int s = rndi(0, 4); s > 0; s--)
        g.addStop((uint8_t)rndi(0, 255), rndColor());
    return g;
}

// Draws one random shape twice -- solid, then with g -- and checks the gradient
// covers exactly the solid pixels, each coloured g.at(x, y).
static bool shadedMatchesSolid(int kind, const Gradient &g, bool clip)
{
    const int W = 200, H = 150;
    Guarded gs(W, H), gg(W, H);
    Canvas s = gs.canvas(), c = gg.canvas();
    if (clip)
    {
        Rect r{(int16_t)rndi(-20, 150), (int16_t)rndi(-20, 100), (int16_t)rndi(0, 120), (int16_t)rndi(0, 120)};
        s.setClip(r);
        c.setClip(r);
    }
    int a = rndi(-60, 260), b = rndi(-60, 210), r = rndi(-2, 90);
    switch (kind)
    {
    case 0:
    {
        Rect rr{(int16_t)a, (int16_t)b, (int16_t)rndi(-3, 150), (int16_t)rndi(-3, 150)};
        s.fillRect(rr, colors::White);
        c.fillRect(rr, g);
        break;
    }
    case 1:
    {
        Rect rr{(int16_t)a, (int16_t)b, (int16_t)rndi(-3, 150), (int16_t)rndi(-3, 150)};
        int rad = rndi(-2, 40);
        s.fillRoundRect(rr, rad, colors::White);
        c.fillRoundRect(rr, rad, g);
        break;
    }
    case 2:
    {
        int x1 = rndi(-60, 260), y1 = rndi(-60, 210), x2 = rndi(-60, 260), y2 = rndi(-60, 210);
        s.fillTriangle(a, b, x1, y1, x2, y2, colors::White);
        c.fillTriangle(a, b, x1, y1, x2, y2, g);
        break;
    }
    case 3:
        s.fillCircle(a, b, r, colors::White);
        c.fillCircle(a, b, r, g);
        break;
    case 4:
    {
        uint8_t q = (uint8_t)rndi(0, 15);
        s.fillQuarterCircle(a, b, r, q, colors::White);
        c.fillQuarterCircle(a, b, r, q, g);
        break;
    }
    case 5:
    {
        int ry = rndi(-2, 90);
        s.fillEllipse(a, b, r, ry, colors::White);
        c.fillEllipse(a, b, r, ry, g);
        break;
    }
    default:
    {
        Point p[9];
        int n = rndi(1, 9);
        for (int i = 0; i < n; i++)
            p[i] = Point{(int16_t)rndi(-40, 240), (int16_t)rndi(-40, 190)};
        FillRule rule = rndi(0, 1) ? FillRule::NonZero : FillRule::EvenOdd;
        s.fillPolygon(p, n, colors::White, rule);
        c.fillPolygon(p, n, g, rule);
        break;
    }
    }
    if (!gs.borderIntact() || !gg.borderIntact())
        return false;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (c.getPixel(x, y) != (s.getPixel(x, y) ? g.at(x, y) : 0))
                return false;
    return true;
}

static void testGradientFills()
{
    const color_t A = rgb(255, 0, 0), B = rgb(0, 0, 255);

    // linear: exact colours at and beyond the ends, constant across the direction
    Gradient d = Gradient::linear(Point{10, 10}, Point{50, 50}, A, B);
    CHECK(d.at(10, 10) == A && d.at(50, 50) == B);
    CHECK(d.at(0, 0) == A && d.at(-500, 3) == A && d.at(90, 90) == B && d.at(1000, 1000) == B);
    CHECK(d.at(30, 30) == d.at(40, 20) && d.at(30, 30) == d.at(20, 40)); // same perpendicular
    CHECK(d.at(30, 30) != A && d.at(30, 30) != B);
    bool mono = true;
    for (int t = 11; t <= 50; t++)
        mono = mono && (d.at(t, t) >> 11) <= (d.at(t - 1, t - 1) >> 11) && (d.at(t, t) & 0x1F) >= (d.at(t - 1, t - 1) & 0x1F);
    CHECK(mono);

    // the rect helpers fit the gradient to the rect
    Rect box{5, 7, 30, 12};
    Gradient h = Gradient::horizontal(box, A, B), v = Gradient::vertical(box, A, B);
    CHECK(h.at(5, 7) == A && h.at(34, 18) == B && h.at(20, 7) == h.at(20, 18));
    CHECK(v.at(5, 7) == A && v.at(34, 18) == B && v.at(5, 12) == v.at(34, 12));

    // radial: inner at the centre, outer at and past the radius, round
    Gradient rg = Gradient::radial(Point{40, 30}, 20, A, B);
    CHECK(rg.at(40, 30) == A && rg.at(60, 30) == B && rg.at(40, 10) == B && rg.at(100, 100) == B);
    CHECK(rg.at(50, 30) == rg.at(30, 30) && rg.at(50, 30) == rg.at(40, 40) && rg.at(50, 30) == rg.at(40, 20));
    CHECK(rg.at(47, 37) == rg.at(33, 23)); // diagonal symmetry
    CHECK(rg.at(50, 30) != A && rg.at(50, 30) != B && rg.at(59, 30) != B);

    // stops: a middle stop's colour comes out exactly; extra stops are refused
    Gradient st = Gradient::linear(Point{0, 0}, Point{255, 0}, A, B);
    CHECK(st.addStop(128, colors::Green));
    CHECK(st.at(128, 0) == colors::Green && st.at(0, 0) == A && st.at(255, 0) == B);
    CHECK(st.at(64, 0) == (color_t)((15 << 11) | (32 << 5))); // halfway red -> green, per channel
    CHECK(st.addStop(40, colors::White) && st.pos[1] == 40 && st.pos[2] == 128); // kept sorted
    CHECK(st.addStop(200, colors::Black) && st.addStop(200, colors::White));    // equal pos: hard edge
    CHECK(st.at(200, 0) == colors::White && st.at(199, 0) != colors::White);
    CHECK(!st.addStop(10, colors::Black) && st.count == Gradient::MAX_STOPS);

    // degenerate geometry
    Gradient pt = Gradient::linear(Point{5, 5}, Point{5, 5}, A, B);
    CHECK(pt.at(0, 0) == A && pt.at(99, 99) == A);
    Gradient r0 = Gradient::radial(Point{5, 5}, 0, A, B);
    CHECK(r0.at(5, 5) == B && r0.at(9, 9) == B);
    Gradient one = Gradient::linear(Point{0, 0}, Point{9, 0}, A, B);
    one.count = 1;
    CHECK(one.at(5, 0) == A);

    // far-off coordinates don't overflow the arithmetic
    Gradient far = Gradient::linear(Point{-32000, -32000}, Point{32000, 32000}, A, B);
    CHECK(far.at(-32000, -32000) == A && far.at(32000, 32000) == B && far.at(0, 0) != A && far.at(0, 0) != B);
    Gradient farR = Gradient::radial(Point{-32000, 32000}, 32767, A, B);
    CHECK(farR.at(-32000, 32000) == A && farR.at(767, 32000) == B && farR.at(32000, -32000) == B);

    // a whole-canvas fill draws exactly g.at() everywhere, clipped or not
    for (int i = 0; i < 40; i++)
    {
        Gradient g = rndGradient();
        Guarded gc(200, 150);
        Canvas c = gc.canvas();
        Rect cl{(int16_t)rndi(0, 150), (int16_t)rndi(0, 100), (int16_t)rndi(1, 100), (int16_t)rndi(1, 100)};
        if (i & 1)
            c.setClip(cl);
        c.fillRect(Rect{-10, -10, 220, 170}, g);
        bool ok = gc.borderIntact();
        for (int y = 0; y < 150; y++)
            for (int x = 0; x < 200; x++)
                ok = ok && c.getPixel(x, y) == ((i & 1) && !c.clip().contains(x, y) ? 0 : g.at(x, y));
        CHECK(ok);
    }

    // every shape: the same pixels as its solid fill, each coloured g.at()
    for (int kind = 0; kind <= 6; kind++)
    {
        int bad = 0;
        for (int i = 0; i < 150; i++)
            if (!shadedMatchesSolid(kind, rndGradient(), i & 1))
                bad++;
        if (bad)
            printf("  shape kind %d: %d mismatches\n", kind, bad);
        CHECK(bad == 0);
    }

    // a null canvas ignores gradient fills
    Canvas none;
    none.fillCircle(5, 5, 5, rg);
    none.fillPolygon(nullptr, 3, rg);
    CHECK(!none.valid());
}

static void testBitmaps()
{
    Guarded g(20, 10);
    Canvas c = g.canvas();

    // bit order: MSB-first puts 0x80 at the left, XBM (LSB-first) at the right
    const uint8_t one[] = {0x80};
    c.drawBitmap(0, 0, one, 8, 1, 1);
    c.drawXBitmap(0, 1, one, 8, 1, 1);
    CHECK(c.getPixel(0, 0) == 1 && countPixels(c, 1) == 2 && c.getPixel(7, 1) == 1);

    // rows are padded to a byte; transparent leaves the rest, opaque fills it
    const uint8_t msb[] = {0xA0, 0x40}; // 101 / 010
    const uint8_t lsb[] = {0x05, 0x02}; // same picture, LSB first
    c.clear(0);
    c.drawBitmap(2, 2, msb, 3, 2, 1);
    CHECK(c.getPixel(2, 2) == 1 && c.getPixel(3, 2) == 0 && c.getPixel(4, 2) == 1 && c.getPixel(3, 3) == 1);
    CHECK(countPixels(c, 1) == 3);
    c.drawBitmap(2, 2, msb, 3, 2, 1, 2);
    CHECK(countPixels(c, 1) == 3 && countPixels(c, 2) == 3 && c.getPixel(5, 2) == 0);

    Guarded g2(20, 10);
    Canvas d = g2.canvas();
    d.drawXBitmap(2, 2, lsb, 3, 2, 1, 2);
    CHECK(sameImage(c, d));

    // wider than a byte, clipped on every side
    const uint8_t wide[] = {0xFF, 0xC0, 0x80, 0x40, 0xFF, 0xC0}; // 10x3 frame
    c.clear(0);
    c.drawBitmap(0, 0, wide, 10, 3, 1);
    CHECK(countPixels(c, 1) == 10 + 2 + 10);
    c.drawBitmap(-5, -1, wide, 10, 3, 1, 2);
    c.drawBitmap(15, 8, wide, 10, 3, 1, 2);
    c.drawBitmap(0, 0, nullptr, 10, 3, 1);
    CHECK(g.borderIntact());
}

static void testAlignedText()
{
    // MiddleCenter at (x, y) == plain text at (x - w/2, y - h/2)
    {
        Guarded ga(60, 30), gb(60, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        const char *s = "Hi!";
        a.drawTextAligned(30, 15, Datum::MiddleCenter, s, 1, 2);
        b.drawText(30 - Canvas::textWidth(s, 2) / 2, 15 - Canvas::textHeight(s, 2) / 2, s, 1, 2);
        CHECK(sameImage(a, b) && countPixels(a, 1) > 0);
    }
    // every datum against its hand-placed equivalent, transparent and opaque
    const Datum all[] = {Datum::TopLeft, Datum::TopCenter, Datum::TopRight,
                         Datum::MiddleLeft, Datum::MiddleCenter, Datum::MiddleRight,
                         Datum::BottomLeft, Datum::BottomCenter, Datum::BottomRight};
    for (int i = 0; i < 9; i++)
    {
        const char *s = "Ag";
        const int w = Canvas::textWidth(s), h = Canvas::textHeight(s);
        const int x = 30 - ((i % 3) == 1 ? w / 2 : (i % 3) == 2 ? w : 0);
        const int y = 15 - ((i / 3) == 1 ? h / 2 : (i / 3) == 2 ? h : 0);
        Guarded ga(60, 30), gb(60, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        const int ea = a.drawTextAlignedOpaque(30, 15, all[i], s, 1, 2);
        const int eb = b.drawTextOpaque(x, y, s, 1, 2);
        CHECK(sameImage(a, b) && ea == eb);
    }
    // TopRight: the text's box ends at x (last column x - 1)
    {
        Guarded g(40, 10);
        Canvas c = g.canvas();
        c.drawTextAligned(30, 0, Datum::TopRight, "AB", 1);
        CHECK(Canvas::textWidth("AB") == 11);
        CHECK(c.drawTextAlignedOpaque(30, 0, Datum::TopRight, "AB", 1, 2) == 31); // box starts at 19
        CHECK(c.getPixel(18, 0) == 0 && c.getPixel(19, 0) != 0 && c.getPixel(29, 0) != 0);
    }
    // multi-line: each line centred on its own
    {
        Guarded ga(60, 30), gb(60, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.drawTextAligned(30, 0, Datum::TopCenter, "I\nWWW", 1);
        b.drawText(30 - Canvas::textWidth("I") / 2, 0, "I", 1);
        b.drawText(30 - Canvas::textWidth("WWW") / 2, Canvas::lineHeight(), "WWW", 1);
        CHECK(sameImage(a, b));
    }
    // works with a custom font, and stays clipped
    {
        Guarded g(20, 12);
        Canvas c = g.canvas();
        c.drawTextAligned(10, 6, Datum::MiddleCenter, "-.", 1, 1, &kTiny);
        CHECK(countPixels(c, 1) == 7);
        c.drawTextAlignedOpaque(0, 0, Datum::BottomRight, "WWWW\nWW", 1, 2, 3);
        c.drawTextAligned(20, 12, Datum::TopLeft, "WWW", 1, 3);
        CHECK(g.borderIntact());
    }
}

// ---------------------------------------------------------------------------
// Polygons

// Independent inside test for pixel (px, py): count the edges crossing row py
// (half-open in y) to the left of px. onEdge: a crossing lands exactly on px.
static bool refInside(const Point *p, int n, int px, int py, FillRule rule, bool &onEdge)
{
    int wind = 0, count = 0;
    onEdge = false;
    for (int i = 0; i < n; i++)
    {
        const Point a = p[i], b = p[(i + 1) % n];
        if (a.y == b.y || py < std::min(a.y, b.y) || py >= std::max(a.y, b.y))
            continue;
        // crossing x = a.x + (b.x - a.x) * (py - a.y) / (b.y - a.y); compare with px exactly
        long long den = b.y - a.y, num = (long long)a.x * den + (long long)(b.x - a.x) * (py - a.y);
        if (den < 0)
        {
            den = -den;
            num = -num;
        }
        if (num == (long long)px * den)
            onEdge = true;
        if (num < (long long)px * den)
        {
            wind += b.y > a.y ? 1 : -1;
            count++;
        }
    }
    return rule == FillRule::NonZero ? wind != 0 : (count & 1);
}

// The fill must contain every pixel strictly inside, and nothing but inside pixels,
// boundary pixels and its own outline.
static bool fillMatchesReference(const Point *p, int n, FillRule rule, int W, int H)
{
    Guarded gf(W, H), go(W, H);
    Canvas f = gf.canvas(), o = go.canvas();
    f.fillPolygon(p, n, 1, rule);
    o.drawPolygon(p, n, 1);
    for (int y = 0; y < H; y++)
    {
        for (int x = 0; x < W; x++)
        {
            bool onEdge;
            const bool in = refInside(p, n, x, y, rule, onEdge);
            const bool filled = f.getPixel(x, y) == 1;
            if (in && !onEdge && !filled)
                return false;
            if (filled && !in && !onEdge && o.getPixel(x, y) != 1)
                return false;
            if (o.getPixel(x, y) == 1 && !filled) // fill covers its outline
                return false;
        }
    }
    return gf.borderIntact();
}

static void testPolygons()
{
    // square: exactly the rect, outline and fill
    {
        const Point sq[] = {{2, 3}, {11, 3}, {11, 12}, {2, 12}};
        Guarded ga(20, 20), gb(20, 20);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.fillPolygon(sq, 4, 1);
        b.fillRect(Rect{2, 3, 10, 10}, 1);
        CHECK(sameImage(a, b));
        a.clear(0);
        b.clear(0);
        a.drawPolygon(sq, 4, 1);
        b.drawRect(Rect{2, 3, 10, 10}, 1);
        CHECK(sameImage(a, b));
    }

    // three points: same outline as drawTriangle
    {
        const Point tri[] = {{3, 2}, {27, 9}, {10, 25}};
        Guarded ga(30, 30), gb(30, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.drawPolygon(tri, 3, 1);
        b.drawTriangle(3, 2, 27, 9, 10, 25, 1);
        CHECK(sameImage(a, b));
        CHECK(fillMatchesReference(tri, 3, FillRule::NonZero, 30, 30));
    }

    // concave arrow, collinear points and horizontal edges
    {
        const Point arrow[] = {{2, 10}, {15, 2}, {15, 7}, {28, 7}, {28, 13}, {15, 13}, {15, 18}};
        CHECK(fillMatchesReference(arrow, 7, FillRule::NonZero, 30, 20));
        Guarded g(30, 20);
        Canvas c = g.canvas();
        c.fillPolygon(arrow, 7, 1);
        CHECK(c.getPixel(20, 10) == 1 && c.getPixel(20, 4) == 0 && c.getPixel(20, 16) == 0); // shaft only

        const Point comb[] = {{0, 0}, {4, 0}, {4, 8}, {8, 8}, {8, 0}, {12, 0}, {12, 8}, {16, 8}, {16, 0}, {20, 0}, {20, 12}, {0, 12}, {0, 6}};
        CHECK(fillMatchesReference(comb, 13, FillRule::NonZero, 24, 16));
        CHECK(fillMatchesReference(comb, 13, FillRule::EvenOdd, 24, 16));
    }

    // pentagram: the rules differ only in the centre pentagon
    {
        const Point star[] = {{20, 2}, {31, 36}, {2, 15}, {38, 15}, {9, 36}};
        Guarded ga(40, 40), gb(40, 40);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.fillPolygon(star, 5, 1, FillRule::NonZero);
        b.fillPolygon(star, 5, 1, FillRule::EvenOdd);
        CHECK(a.getPixel(20, 22) == 1 && b.getPixel(20, 22) == 0);
        CHECK(a.getPixel(20, 8) == 1 && b.getPixel(20, 8) == 1); // a point of the star
        CHECK(countPixels(a, 1) > countPixels(b, 1));
        CHECK(fillMatchesReference(star, 5, FillRule::NonZero, 40, 40));
        CHECK(fillMatchesReference(star, 5, FillRule::EvenOdd, 40, 40));
    }

    // random polygons, self-crossing ones included, with points off the canvas
    {
        uint32_t seed = 12345;
        auto rnd = [&seed](int lo, int hi) {
            seed = seed * 1103515245u + 12345u;
            return lo + (int)((seed >> 16) % (uint32_t)(hi - lo + 1));
        };
        bool ok = true;
        for (int t = 0; t < 300; t++)
        {
            Point p[14];
            const int n = rnd(3, 14);
            for (int i = 0; i < n; i++)
                p[i] = Point{(int16_t)rnd(-8, 48), (int16_t)rnd(-8, 38)};
            const FillRule rule = (t & 1) ? FillRule::EvenOdd : FillRule::NonZero;
            ok = ok && fillMatchesReference(p, n, rule, 40, 30);
        }
        CHECK(ok);
    }

    // clipping: a clipped fill is the unclipped fill cut to the clip
    {
        const Point big[] = {{-30, 5}, {25, -40}, {70, 20}, {20, 70}};
        Guarded ga(40, 30), gb(40, 30);
        Canvas a = ga.canvas(), b = gb.canvas();
        a.fillPolygon(big, 4, 1);
        b.setClip(Rect{5, 6, 20, 10});
        b.fillPolygon(big, 4, 1);
        bool same = true;
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
                same = same && b.getPixel(x, y) == (Rect{5, 6, 20, 10}.contains(x, y) ? a.getPixel(x, y) : 0);
        CHECK(same && ga.borderIntact() && gb.borderIntact());

        const Point far[] = {{-30000, -30000}, {30000, -29000}, {29000, 30000}};
        a.fillPolygon(far, 3, 2);
        a.drawPolygon(far, 3, 3);
        CHECK(ga.borderIntact());
    }

    // degenerate input
    {
        Guarded g(20, 20);
        Canvas c = g.canvas();
        const Point one[] = {{5, 6}}, two[] = {{1, 1}, {15, 9}}, flat[] = {{2, 4}, {9, 4}, {16, 4}};
        c.fillPolygon(nullptr, 3, 1);
        c.drawPolygon(nullptr, 3, 1);
        c.fillPolygon(one, 0, 1);
        CHECK(countPixels(c, 1) == 0);
        c.fillPolygon(one, 1, 1);
        CHECK(countPixels(c, 1) == 1 && c.getPixel(5, 6) == 1);

        Guarded g2(20, 20);
        Canvas d = g2.canvas();
        c.clear(0);
        c.fillPolygon(two, 2, 1);
        d.drawLine(1, 1, 15, 9, 1);
        CHECK(sameImage(c, d));

        c.clear(0);
        c.fillPolygon(flat, 3, 1); // zero area: just the line
        CHECK(countPixels(c, 1) == 15);
    }
}

// ---------------------------------------------------------------------------
// Input controls

static void tap(Screen &s, int x, int y, uint8_t id = 0)
{
    s.touch(TouchEvent{TouchEvent::Down, (int16_t)x, (int16_t)y, id});
    s.touch(TouchEvent{TouchEvent::Up, (int16_t)x, (int16_t)y, id});
}

// draw() paints every pixel of the bounds (they all claim opaque()) and nothing outside.
static bool drawsExactlyBounds(Widget &w, int W, int H)
{
    const color_t SENTINEL = 0xBEEF;
    Guarded g(W, H);
    Canvas c = g.canvas();
    c.clear(SENTINEL);
    w.draw(c);
    if (!g.borderIntact() || !w.opaque())
        return false;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if ((c.getPixel(x, y) == SENTINEL) == w.bounds().contains(x, y))
                return false;
    return true;
}

static void testCheckboxAndSwitch()
{
    Screen s(200, 100);
    Checkbox cb(Rect{10, 10, 80, 16}, "Wi-Fi");
    Switch hs(Rect{10, 40, 40, 20}), vs(Rect{100, 10, 20, 40}, Orientation::Vertical, true);
    ClickCounter n1, n2, n3;
    cb.setOnChange(&ClickCounter::cb, &n1);
    hs.setOnChange(&ClickCounter::cb, &n2);
    vs.setOnChange(&ClickCounter::cb, &n3);
    s.add(&cb);
    s.add(&hs);
    s.add(&vs);

    // tap anywhere on it (box or label) toggles and reports
    tap(s, 12, 15);
    CHECK(cb.checked() && n1.clicks == 1);
    tap(s, 70, 15);
    CHECK(!cb.checked() && n1.clicks == 2);
    // pressed while down; drag off then release cancels
    s.touch(TouchEvent{TouchEvent::Down, 12, 15, 0});
    CHECK(cb.pressed());
    s.touch(TouchEvent{TouchEvent::Move, 150, 90, 0});
    CHECK(!cb.pressed());
    s.touch(TouchEvent{TouchEvent::Up, 150, 90, 0});
    CHECK(!cb.checked() && n1.clicks == 2);
    // code changes don't call back
    cb.setChecked(true);
    CHECK(cb.checked() && n1.clicks == 2);

    tap(s, 20, 50);
    CHECK(hs.on() && n2.clicks == 1);
    tap(s, 110, 20);
    CHECK(!vs.on() && n3.clicks == 1);
    hs.setOn(false);
    CHECK(!hs.on() && n2.clicks == 1);

    // every state paints exactly its box
    CHECK(drawsExactlyBounds(cb, 200, 100));
    cb.setChecked(false);
    CHECK(drawsExactlyBounds(cb, 200, 100));
    for (int i = 0; i < 2; i++)
    {
        hs.setOn(i);
        vs.setOn(i);
        CHECK(drawsExactlyBounds(hs, 200, 100) && drawsExactlyBounds(vs, 200, 100));
    }

    // the knob sits at the "on" end: right for horizontal, top for vertical
    {
        Guarded g(200, 100);
        Canvas c = g.canvas();
        hs.setOn(true);
        vs.setOn(true);
        hs.draw(c);
        vs.draw(c);
        CHECK(c.getPixel(40, 50) == colors::White && c.getPixel(20, 50) != colors::White);
        CHECK(c.getPixel(110, 20) == colors::White && c.getPixel(110, 40) != colors::White);
        hs.setOn(false);
        vs.setOn(false);
        hs.draw(c);
        vs.draw(c);
        CHECK(c.getPixel(20, 50) == colors::White && c.getPixel(40, 50) != colors::White);
        CHECK(c.getPixel(110, 40) == colors::White && c.getPixel(110, 20) != colors::White);
    }
}

static void testSlider()
{
    Screen s(200, 200);
    Slider h(Rect{10, 10, 121, 20}, Orientation::Horizontal, 0, 100);
    Slider v(Rect{150, 10, 20, 121}, Orientation::Vertical, -50, 50);
    ClickCounter nh, nv;
    h.setOnChange(&ClickCounter::cb, &nh);
    v.setOnChange(&ClickCounter::cb, &nv);
    s.add(&h);
    s.add(&v);

    // horizontal: min at the left, max at the right, jump on touch, drag to follow
    tap(s, 10, 20);
    CHECK(h.value() == 0 && nh.clicks == 0); // already 0: no change, no callback
    tap(s, 130, 20);
    CHECK(h.value() == 100 && nh.clicks == 1);
    s.touch(TouchEvent{TouchEvent::Down, 70, 20, 0});
    CHECK(h.dragging() && h.value() > 40 && h.value() < 60);
    int last = h.value();
    bool monotonic = true;
    for (int x = 70; x < 140; x += 3)
    {
        s.touch(TouchEvent{TouchEvent::Move, (int16_t)x, 90, 0}); // y doesn't matter
        monotonic = monotonic && h.value() >= last;
        last = h.value();
    }
    s.touch(TouchEvent{TouchEvent::Up, 300, 20, 0});
    CHECK(monotonic && !h.dragging() && h.value() == 100);
    s.touch(TouchEvent{TouchEvent::Down, 70, 20, 0});
    s.touch(TouchEvent{TouchEvent::Move, -40, 20, 0}); // past the end: clamped
    s.touch(TouchEvent{TouchEvent::Up, -40, 20, 0});
    CHECK(h.value() == 0);

    // vertical: min at the bottom, max at the top
    tap(s, 160, 130);
    CHECK(v.value() == -50);
    tap(s, 160, 10);
    CHECK(v.value() == 50 && nv.clicks == 1); // the first tap left it at -50: no change
    tap(s, 160, 70);
    CHECK(v.value() > -10 && v.value() < 10);

    // every value is reachable by touch: 121 px track, 101 values
    bool all = true;
    for (int x = 10; x < 131; x++)
    {
        tap(s, x, 20);
        all = all && h.value() >= 0 && h.value() <= 100;
    }
    int hits[101] = {};
    for (int x = 0; x < 200; x++)
    {
        tap(s, x, 20);
        hits[h.value()]++;
    }
    for (int i = 0; i <= 100; i += 10)
        all = all && hits[i] > 0;
    CHECK(all);

    // code changes clamp and don't call back
    const int before = nh.clicks;
    h.setValue(500);
    CHECK(h.value() == 100);
    h.setRange(0, 10);
    CHECK(h.value() == 10 && h.minValue() == 0 && h.maxValue() == 10 && nh.clicks == before);
    h.setRange(5, 5); // empty range: max becomes min + 1
    CHECK(h.maxValue() == 6);

    for (int32_t val : {-50, 0, 50})
    {
        v.setValue(val);
        CHECK(drawsExactlyBounds(v, 200, 200));
    }
    h.setValue(6);
    CHECK(drawsExactlyBounds(h, 200, 200));
}

static void testSpinner()
{
    Screen s(200, 100);
    Spinner sp(Rect{10, 10, 100, 24}, 0, 10, 3);
    ClickCounter n;
    sp.setOnChange(&ClickCounter::cb, &n);
    s.add(&sp);

    tap(s, 100, 20); // +
    CHECK(sp.value() == 3 && n.clicks == 1);
    tap(s, 100, 20);
    tap(s, 100, 20);
    CHECK(sp.value() == 9);
    tap(s, 100, 20); // stops at max
    CHECK(sp.value() == 10 && n.clicks == 4);
    tap(s, 100, 20); // already there: nothing
    CHECK(sp.value() == 10 && n.clicks == 4);
    tap(s, 15, 20); // -
    CHECK(sp.value() == 7 && n.clicks == 5);
    tap(s, 60, 20); // the number itself: nothing
    CHECK(sp.value() == 7 && n.clicks == 5);

    // press highlights; sliding off, or onto the other button, cancels
    s.touch(TouchEvent{TouchEvent::Down, 15, 20, 0});
    CHECK(sp.pressedButton() == -1);
    s.touch(TouchEvent{TouchEvent::Move, 100, 20, 0});
    CHECK(sp.pressedButton() == 0);
    s.touch(TouchEvent{TouchEvent::Up, 100, 20, 0});
    CHECK(sp.value() == 7 && sp.pressedButton() == 0);

    // wrap
    sp.setWrap(true);
    sp.setValue(10);
    tap(s, 100, 20);
    CHECK(sp.value() == 0);
    tap(s, 15, 20);
    CHECK(sp.value() == 10);

    sp.setValue(-5);
    CHECK(sp.value() == 0);
    sp.setStep(0); // ignored: step stays at least 1
    sp.setWrap(false);
    tap(s, 100, 20);
    CHECK(sp.value() == 1);
    CHECK(drawsExactlyBounds(sp, 200, 100));
    s.touch(TouchEvent{TouchEvent::Down, 100, 20, 0});
    CHECK(drawsExactlyBounds(sp, 200, 100));
    s.touch(TouchEvent{TouchEvent::Up, 100, 20, 0});
}

static void testDropdown()
{
    static const char *const items[] = {"Red", "Green", "Blue", "White"};
    Screen s(120, 100);
    Dropdown dd(Rect{10, 10, 80, 12}, items, 4, 1);
    ClickCounter n;
    dd.setOnChange(&ClickCounter::cb, &n);
    s.add(&dd);
    CHECK(dd.selected() == 1 && strcmp(dd.selectedText(), "Green") == 0);

    // tap opens: the list hangs below, one row per item
    tap(s, 20, 15);
    CHECK(dd.isOpen() && dd.bounds() == (Rect{10, 10, 80, 60}));
    CHECK(drawsExactlyBounds(dd, 120, 100));
    // tap an item: picked, closed, reported
    tap(s, 20, 10 + 12 * 3 + 5); // row 2 = "Blue"
    CHECK(!dd.isOpen() && dd.selected() == 2 && n.clicks == 1 && dd.bounds() == (Rect{10, 10, 80, 12}));
    // re-picking the same item closes without a callback
    tap(s, 20, 15);
    tap(s, 20, 10 + 12 * 3 + 5);
    CHECK(!dd.isOpen() && n.clicks == 1);
    // tap the header again to close
    tap(s, 20, 15);
    tap(s, 20, 15);
    CHECK(!dd.isOpen() && dd.selected() == 2);
    // press on the header, drag down the list, release on an item: picks it
    s.touch(TouchEvent{TouchEvent::Down, 20, 15, 0});
    s.touch(TouchEvent{TouchEvent::Up, 20, 15, 0});
    s.touch(TouchEvent{TouchEvent::Down, 20, 15, 0});
    s.touch(TouchEvent{TouchEvent::Move, 20, 30, 0});
    s.touch(TouchEvent{TouchEvent::Move, 20, 62, 0});
    s.touch(TouchEvent{TouchEvent::Up, 20, 62, 0}); // row 3: y 58..69
    CHECK(dd.selected() == 3 && n.clicks == 2 && !dd.isOpen());
    // releasing outside does nothing, list stays open
    tap(s, 20, 15);
    s.touch(TouchEvent{TouchEvent::Down, 20, 30, 0});
    s.touch(TouchEvent{TouchEvent::Move, 110, 95, 0});
    s.touch(TouchEvent{TouchEvent::Up, 110, 95, 0});
    CHECK(dd.isOpen() && dd.selected() == 3);
    dd.close();
    CHECK(!dd.isOpen() && dd.bounds() == (Rect{10, 10, 80, 12}));

    // near the bottom of the screen the list opens upward
    Dropdown low(Rect{10, 80, 80, 12}, items, 4);
    s.add(&low);
    tap(s, 20, 85);
    CHECK(low.isOpen() && low.bounds() == (Rect{10, 32, 80, 60}));
    CHECK(drawsExactlyBounds(low, 120, 100));
    tap(s, 20, 32 + 5); // the top row is item 0
    CHECK(low.selected() == 0 && !low.isOpen() && low.bounds() == (Rect{10, 80, 80, 12}));
    low.open();
    tap(s, 20, 32 + 12 * 3 + 5); // item 3, just above the header
    CHECK(low.selected() == 3);

    // code changes: no callback; bad index ignored; empty list never opens
    dd.setSelected(0);
    dd.setSelected(9);
    CHECK(dd.selected() == 0 && n.clicks == 2);
    dd.setItems(nullptr, 3);
    tap(s, 20, 15);
    CHECK(!dd.isOpen() && dd.count() == 0 && strcmp(dd.selectedText(), "") == 0);
    CHECK(drawsExactlyBounds(dd, 120, 100));
}

static void testJoystick()
{
    Screen s(200, 200);
    Joystick js(Rect{50, 50, 81, 81}); // centre (90, 90)
    ClickCounter n;
    js.setOnChange(&ClickCounter::cb, &n);
    s.add(&js);

    s.touch(TouchEvent{TouchEvent::Down, 90, 90, 0});
    CHECK(js.active() && js.x() == 0 && js.y() == 0 && n.clicks == 0);
    s.touch(TouchEvent{TouchEvent::Move, 199, 90, 0}); // far right: clamped
    CHECK(js.x() == 100 && js.y() == 0 && n.clicks == 1);
    s.touch(TouchEvent{TouchEvent::Move, 90, 0, 0}); // up is +y
    CHECK(js.x() == 0 && js.y() == 100);
    s.touch(TouchEvent{TouchEvent::Move, 0, 199, 0}); // down-left, limited to the circle
    CHECK(js.x() < -55 && js.y() < -70 && js.x() * js.x() + js.y() * js.y() <= 101 * 101);
    CHECK(drawsExactlyBounds(js, 200, 200));
    s.touch(TouchEvent{TouchEvent::Move, 95, 88, 0}); // small offsets are proportional
    CHECK(js.x() > 0 && js.x() < 50 && js.y() > 0 && js.y() < 30);
    const int before = n.clicks;
    s.touch(TouchEvent{TouchEvent::Up, 95, 88, 0}); // springs back
    CHECK(!js.active() && js.x() == 0 && js.y() == 0 && n.clicks == before + 1);
    CHECK(drawsExactlyBounds(js, 200, 200));

    // tiny joystick still works
    Joystick tiny(Rect{0, 0, 6, 6});
    s.add(&tiny);
    s.touch(TouchEvent{TouchEvent::Down, 5, 3, 1});
    s.touch(TouchEvent{TouchEvent::Up, 5, 3, 1});
    CHECK(tiny.x() == 0 && drawsExactlyBounds(tiny, 200, 200));
}

static void testLoadingSpinner()
{
    Screen s(100, 100);
    LoadingSpinner sp(Rect{10, 10, 41, 41}, 8, 800); // 100 ms per dot
    s.add(&sp);
    s.endFrame();
    s.endFrame();
    CHECK(!s.dirty().pending());

    // first update anchors the clock: no jump, no redraw
    sp.update(5000);
    CHECK(sp.head() == 0 && !s.dirty().pending());
    sp.update(5099);
    CHECK(sp.head() == 0 && !s.dirty().pending()); // same dot: nothing to redraw
    sp.update(5100);
    CHECK(sp.head() == 1 && s.dirty().pending());
    sp.update(5000 + 800 * 3 + 350); // whole turns don't matter
    CHECK(sp.head() == 3);

    // stop freezes; start carries on from the same dot
    sp.stop();
    sp.update(9999);
    CHECK(!sp.running() && sp.head() == 3);
    sp.start();
    sp.update(20000);
    CHECK(sp.running() && sp.head() == 3);
    sp.update(20100);
    CHECK(sp.head() == 4);

    // millis() wrapping round
    LoadingSpinner w(Rect{0, 0, 20, 20}, 4, 400);
    w.update(0xFFFFFF00u);
    w.update(0xFFFFFF00u + 250u); // past the wrap
    CHECK(w.head() == 2);

    // the head is the bright dot: top at 0, right side at 2 of 8
    {
        LoadingSpinner d(Rect{0, 0, 41, 41}, 8, 800);
        d.setColors(colors::Red, colors::Blue, colors::Black);
        Guarded g(41, 41);
        Canvas c = g.canvas();
        d.draw(c);
        CHECK(c.getPixel(20, 4) == colors::Red && c.getPixel(36, 20) != colors::Red);
        d.update(0);
        d.update(250);
        d.draw(c);
        CHECK(d.head() == 2 && c.getPixel(36, 20) == colors::Red && c.getPixel(20, 4) != colors::Red);
        // the dot just behind the head is between the two colours
        const color_t behind = c.getPixel(32, 8);
        CHECK(behind != colors::Red && behind != colors::Blue && behind != colors::Black);
        CHECK(drawsExactlyBounds(d, 60, 60));
    }

    // limits
    LoadingSpinner few(Rect{0, 0, 30, 30}, 1, 0), many(Rect{0, 0, 30, 30}, 200);
    CHECK(few.dots() == LoadingSpinner::MIN_DOTS && many.dots() == LoadingSpinner::MAX_DOTS);
    few.update(1);
    few.update(2); // period 0 was raised to 1 ms: no divide by zero
    CHECK(drawsExactlyBounds(few, 40, 40) && drawsExactlyBounds(many, 40, 40));
    LoadingSpinner tiny(Rect{5, 5, 3, 3});
    CHECK(drawsExactlyBounds(tiny, 20, 20));
}

int main()
{
    testTypes();
    testPrimitives();
    testClipAndSub();
    testBlit();
    testText();
    testCustomFont();
    testDirty();
    testTouch();
    testDoubleBuffering(0);
    testDoubleBuffering(37);
    testDoubleBuffering(300);
    testPartialRedraw();
    testDials();
    testCompassPartial();
    testShapesExtra();
    testGradients();
    testGradientFills();
    testBitmaps();
    testAlignedText();
    testPolygons();
    testCheckboxAndSwitch();
    testSlider();
    testSpinner();
    testDropdown();
    testJoystick();
    testLoadingSpinner();

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
