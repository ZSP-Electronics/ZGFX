// ZGFX on-target demo: generic ESP32 + SPI TFT (ILI9341 / ST7789, 320x240 landscape).
//
// Page 1 shows every Canvas primitive (in two custom widgets) and the display
// widgets (Label, Button, ProgressBar, Compass, Horizon). Page 2 shows the input
// controls (Checkbox, Switch, Slider, Spinner, Dropdown, Joystick) and a
// LoadingSpinner. With no touch panel attached, a script drives the controls
// through Screen::touch() like real fingers.
// The BOOT button taps the on-screen "Next page" button to switch pages.
//
// A plain ESP32 has no PSRAM, so there is no full-screen frame buffer: the panel's
// own GRAM is the frame buffer. Each frame, only the dirty areas are drawn, a strip
// at a time, into a small RAM buffer that is then pushed over SPI.

#include <Arduino.h>
#include <math.h>
#include "zGFX.h"
#include "spi_panel.h"

using namespace zgfx;

// ---------------------------------------------------------------------------
// Display + compositor

static SpiPanel panel(TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST, TFT_BL, TFT_SPI_HZ);

static constexpr int16_t W = SpiPanel::WIDTH;
static constexpr int16_t H = SpiPanel::HEIGHT;
static constexpr color_t BACKGROUND = rgb(8, 8, 12);

static constexpr size_t STRIP_PIXELS = W * 16; // 10 KB
static color_t g_strip[STRIP_PIXELS];

static Screen screen(W, H, BACKGROUND);

// Screen keeps its widget list private, so the demo keeps its own copy (same order)
// for the strip compositor below.
static Widget *g_widgets[Screen::MAX_WIDGETS];
static uint8_t g_widgetCount = 0;

static void addWidget(Widget *w)
{
    if (screen.add(w))
        g_widgets[g_widgetCount++] = w;
}

static uint32_t g_pixelsPushed = 0;

// Draw every dirty area into g_strip a band at a time and push each band to the
// panel. Same layout trick as Screen::render's scratch path: a canvas the size of
// the screen is laid over the strip so screen (x, y) lands at
//   g_strip[(y - top) * area.w + (x - area.x)]
// and its clip keeps every write inside the strip.
static void flush()
{
    Rect areas[DirtyTracker::MAX_RECTS];
    const uint8_t n = screen.dirty().redrawRects(areas, DirtyTracker::MAX_RECTS);

    for (uint8_t a = 0; a < n; a++)
    {
        const Rect area = areas[a].intersect(Rect{0, 0, W, H});
        if (area.empty())
            continue;

        const int rows = (int)imin(area.h, (int32_t)(STRIP_PIXELS / (size_t)area.w));
        for (int top = area.y; top < area.bottom(); top += rows)
        {
            const int h = (int)imin(rows, area.bottom() - top);
            const Rect band{area.x, (int16_t)top, area.w, (int16_t)h};

            const uintptr_t origin = (uintptr_t)g_strip - (uintptr_t)(((int32_t)top * area.w + area.x) * (int32_t)sizeof(color_t));
            Canvas strip((color_t *)origin, W, H, area.w);
            strip.setClip(band);

            strip.clear(BACKGROUND);
            for (uint8_t i = 0; i < g_widgetCount; i++)
            {
                Widget *w = g_widgets[i];
                if (w->visible() && w->bounds().intersects(band))
                    w->draw(strip);
            }

            panel.pushRect(band, g_strip);
            g_pixelsPushed += (uint32_t)band.w * band.h;
        }
    }

    // The panel keeps what it was sent: there is no older buffer that missed last
    // frame's changes, so drop them as well (DirtyTracker assumes double buffering).
    screen.endFrame();
    screen.endFrame();
}

// ---------------------------------------------------------------------------
// A custom widget that exercises every Canvas primitive.

static color_t g_spriteBuf[16 * 16];
static Canvas g_sprite(g_spriteBuf, 16, 16);
static constexpr color_t SPRITE_KEY = colors::Magenta; // transparent colour

static void buildSprite()
{
    g_sprite.clear(SPRITE_KEY);
    g_sprite.fillCircle(7, 7, 7, colors::Yellow);
    g_sprite.fillCircle(5, 5, 1, colors::Black);
    g_sprite.fillCircle(10, 5, 1, colors::Black);
    g_sprite.drawHLine(4, 10, 8, colors::Black);
    g_sprite.drawPixel(3, 9, colors::Black);
    g_sprite.drawPixel(12, 9, colors::Black);
}

class PrimitivesPanel : public Widget
{
public:
    explicit PrimitivesPanel(const Rect &r) : Widget(r) {}

    bool opaque() const override { return true; }

    // Only the spinner moves: invalidate just its square, not the whole panel.
    void setSpin(float degrees)
    {
        _spin = degrees;
        invalidate(spinnerRect());
    }

    void draw(Canvas &c) override
    {
        const int x = _bounds.x, y = _bounds.y;

        c.fillRect(_bounds, rgb(20, 22, 34));
        c.drawRect(_bounds, colors::Gray);
        c.drawText(x + 4, y + 4, "Primitives", colors::White);

        // lines: a fan
        static const color_t fan[] = {colors::Red, colors::Yellow, colors::Green, colors::Cyan, colors::Blue, colors::Magenta};
        for (int i = 0; i < 6; i++)
            c.drawLine(x + 6, y + 56, x + 6 + i * 8, y + 16, fan[i]);

        // rects
        c.drawRect(Rect{(int16_t)(x + 52), (int16_t)(y + 16), 20, 16}, colors::Red);
        c.fillRect(Rect{(int16_t)(x + 76), (int16_t)(y + 16), 20, 16}, colors::Green);
        c.drawRoundRect(Rect{(int16_t)(x + 100), (int16_t)(y + 16), 22, 16}, 5, colors::Cyan);
        c.fillRoundRect(Rect{(int16_t)(x + 126), (int16_t)(y + 16), 22, 16}, 5, colors::Yellow);

        // triangle + circles
        c.fillTriangle(x + 52, y + 58, x + 72, y + 36, x + 92, y + 58, colors::Magenta);
        c.drawCircle(x + 108, y + 47, 10, colors::White);
        c.fillCircle(x + 134, y + 47, 10, colors::Blue);

        // h/v lines + pixels: a gradient bar with a dotted underline
        for (int i = 0; i < 64; i++)
            c.drawVLine(x + 6 + i, y + 64, 12, rgb((uint8_t)(i * 4), (uint8_t)(255 - i * 4), 128));
        for (int i = 0; i < 64; i += 2)
            c.drawPixel(x + 6 + i, y + 78, colors::White);
        c.drawHLine(x + 6, y + 80, 64, colors::LightGray);

        // keyed blit: the magenta background of the sprite stays transparent
        c.blitKeyed(g_sprite, g_sprite.bounds(), Point{(int16_t)(x + 76), (int16_t)(y + 62)}, SPRITE_KEY);
        c.blitKeyed(g_sprite, g_sprite.bounds(), Point{(int16_t)(x + 94), (int16_t)(y + 62)}, SPRITE_KEY);

        // text: opaque cell fill and scaled
        c.drawTextOpaque(x + 6, y + 86, "opaque", colors::Black, colors::Yellow);
        c.drawText(x + 6, y + 98, "x2", colors::Cyan, 2);

        // spinner (the only animated part)
        const int cx = x + SPIN_CX, cy = y + SPIN_CY;
        c.drawCircle(cx, cy, SPIN_R, colors::LightGray);
        const float a = _spin * (float)M_PI / 180.0f;
        c.drawLine(cx, cy, cx + (int)lroundf(sinf(a) * (SPIN_R - 2)), cy - (int)lroundf(cosf(a) * (SPIN_R - 2)), colors::Red);
        c.fillCircle(cx, cy, 2, colors::White);
    }

private:
    static constexpr int SPIN_CX = 128, SPIN_CY = 96, SPIN_R = 18;

    Rect spinnerRect() const
    {
        return Rect{(int16_t)(_bounds.x + SPIN_CX - SPIN_R), (int16_t)(_bounds.y + SPIN_CY - SPIN_R),
                    (int16_t)(SPIN_R * 2 + 1), (int16_t)(SPIN_R * 2 + 1)};
    }

    float _spin = 0;
};

// A strip of the shapes that mirror TFT_eSPI's extras: gradients, ellipses,
// quarter circles, a triangle outline, a 1-bit bitmap, a polygon and aligned text,
// with gradient fills on the bar, the ellipse and the star.

// 8x8 heart, MSB = leftmost pixel (drawBitmap format)
static const uint8_t HEART[] = {0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00};

class ExtrasPanel : public Widget
{
public:
    explicit ExtrasPanel(const Rect &r) : Widget(r) {}

    bool opaque() const override { return true; }

    void draw(Canvas &c) override
    {
        const int x = _bounds.x, y = _bounds.y, h = _bounds.h;

        c.fillRectVGradient(_bounds, rgb(30, 30, 60), rgb(5, 5, 10));
        c.drawRect(_bounds, colors::Gray);

        // a rounded bar with a four-colour Gradient fitted to it
        const Rect bar{(int16_t)(x + 4), (int16_t)(y + 4), 60, 10};
        Gradient rainbow = Gradient::horizontal(bar, colors::Red, colors::Blue);
        rainbow.addStop(85, colors::Yellow);
        rainbow.addStop(170, colors::Green);
        c.fillRoundRect(bar, 4, rainbow);
        c.drawTextAligned(x + 34, y + h - 4, Datum::BottomCenter, "gradient", colors::White);

        // radial gradient, lit from up and to the left of centre
        c.fillEllipse(x + 90, y + h / 2, 20, 9,
                      Gradient::radial(Point{(int16_t)(x + 84), (int16_t)(y + h / 2 - 4)}, 24, rgb(160, 255, 190), rgb(0, 60, 30)));
        c.drawEllipse(x + 90, y + h / 2, 20, 9, colors::Green);

        c.fillQuarterCircle(x + 130, y + h / 2, 12, quarter::TopLeft | quarter::BottomRight, colors::Yellow);
        c.drawQuarterCircle(x + 130, y + h / 2, 12, quarter::All, colors::LightGray);

        c.drawTriangle(x + 152, y + h - 5, x + 166, y + 5, x + 180, y + h - 5, colors::Cyan);

        c.drawBitmap(x + 190, y + 6, HEART, 8, 8, colors::Red);
        c.drawBitmap(x + 202, y + 6, HEART, 8, 8, colors::Magenta, colors::Black);

        // pentagram: points in drawing order, filled then outlined
        const int sx = x + 236, sy = y + h / 2;
        const Point star[] = {
            {(int16_t)sx, (int16_t)(sy - 15)},
            {(int16_t)(sx + 9), (int16_t)(sy + 12)},
            {(int16_t)(sx - 14), (int16_t)(sy - 5)},
            {(int16_t)(sx + 14), (int16_t)(sy - 5)},
            {(int16_t)(sx - 9), (int16_t)(sy + 12)},
        };
        c.fillPolygon(star, 5, Gradient::linear(Point{(int16_t)sx, (int16_t)(sy - 15)}, Point{(int16_t)sx, (int16_t)(sy + 12)},
                                                colors::Yellow, rgb(255, 80, 0)));
        c.drawPolygon(star, 5, colors::White);

        c.drawTextAligned(x + _bounds.w - 6, y + h / 2, Datum::MiddleRight, "right\naligned", colors::LightGray);
    }
};

// ---------------------------------------------------------------------------
// Layout (320x240). Two pages; the title, button and stats line are on both.

// shared
static Label title(Rect{0, 0, W, 18}, "ZGFX ESP32 demo", colors::White, rgb(40, 60, 110), 2);
static Button button(Rect{164, 128, 152, 34}, "Next page");
static Label stats(Rect{4, 228, 312, 8}, "", colors::Green, BACKGROUND);

// page 1: primitives and display widgets
static PrimitivesPanel prims(Rect{4, 22, 152, 120});
static Compass compass(Rect{164, 22, 72, 72});
static Horizon horizon(Rect{244, 22, 72, 72});
static Label attitude(Rect{164, 98, 152, 8}, "", colors::LightGray, BACKGROUND);
static ProgressBar progress(Rect{164, 110, 152, 12});
static Label clicks(Rect{4, 150, 152, 8}, "BOOT = tap the button", colors::White, BACKGROUND);
static Label blinker(Rect{4, 164, 152, 8}, "setVisible() blink", colors::Yellow, BACKGROUND);
static Label heap(Rect{4, 178, 312, 8}, "", colors::Gray, BACKGROUND);
static ExtrasPanel extras(Rect{4, 190, 312, 34});

// page 2: input controls, driven by simulated touches (the demo has no touch panel)
static const char *const COLOURS[] = {"Red", "Green", "Blue", "White"};
static Checkbox checkbox(Rect{8, 24, 140, 14}, "Checkbox");
static Switch switchH(Rect{8, 46, 44, 20});
static Switch switchV(Rect{60, 46, 20, 44}, Orientation::Vertical);
static Label switchLabel(Rect{88, 62, 60, 8}, "switches", colors::LightGray, BACKGROUND);
static Spinner spinner(Rect{8, 98, 140, 26}, 0, 20, 1);
static Slider sliderH(Rect{8, 132, 140, 20});
static Slider sliderV(Rect{164, 24, 20, 98}, Orientation::Vertical);
static Joystick joystick(Rect{204, 24, 98, 98});
static Label values(Rect{164, 172, 152, 8}, "", colors::LightGray, BACKGROUND);
static Label values2(Rect{164, 184, 152, 8}, "", colors::LightGray, BACKGROUND);
static LoadingSpinner loading(Rect{164, 196, 28, 28}, 10, 900);
static Label loadingLabel(Rect{198, 206, 110, 8}, "loading...", colors::LightGray, BACKGROUND);
static Dropdown dropdown(Rect{8, 160, 140, 16}, COLOURS, 4); // added last: its list draws on top

static Widget *const PAGE1[] = {&prims, &compass, &horizon, &attitude, &progress, &clicks, &blinker, &heap, &extras};
static Widget *const PAGE2[] = {&checkbox, &switchH, &switchV, &switchLabel, &spinner, &sliderH, &sliderV,
                                &joystick, &values, &values2, &loading, &loadingLabel, &dropdown};

static int g_page = 0;
static uint32_t g_pageStart = 0;

// ids for the simulated fingers (0 is the BOOT button)
enum : uint8_t
{
    FINGER_JOYSTICK = 1,
    FINGER_SLIDER = 2,
    FINGER_TAP = 3
};
static bool g_joyHeld = false, g_sliderHeld = false;

static void touchAt(TouchEvent::Type type, int x, int y, uint8_t id)
{
    TouchEvent e;
    e.type = type;
    e.x = (int16_t)x;
    e.y = (int16_t)y;
    e.id = id;
    screen.touch(e);
}

static void tapCentre(const Widget &w)
{
    const Rect &r = w.bounds();
    touchAt(TouchEvent::Down, r.x + r.w / 2, r.y + r.h / 2, FINGER_TAP);
    touchAt(TouchEvent::Up, r.x + r.w / 2, r.y + r.h / 2, FINGER_TAP);
}

static void releaseFingers()
{
    if (g_joyHeld)
        touchAt(TouchEvent::Up, joystick.bounds().x, joystick.bounds().y, FINGER_JOYSTICK);
    if (g_sliderHeld)
        touchAt(TouchEvent::Up, sliderH.bounds().x, sliderH.bounds().y, FINGER_SLIDER);
    g_joyHeld = g_sliderHeld = false;
    dropdown.close();
}

static void showPage(int page)
{
    releaseFingers();
    g_page = page;
    g_pageStart = millis();
    for (Widget *w : PAGE1)
        w->setVisible(page == 0);
    for (Widget *w : PAGE2)
        w->setVisible(page == 1);
    title.setText(page == 0 ? "ZGFX demo: drawing" : "ZGFX demo: controls");
}

static void onClick(void *) { showPage(1 - g_page); }

// Page 2's script: a finger circles the joystick, another drags the slider back
// and forth, and taps flip the other controls now and then.
static void animateControls(float t)
{
    const uint32_t ms = millis() - g_pageStart;

    const Rect &j = joystick.bounds();
    const int jx = j.x + j.w / 2 + (int)(40 * cosf(t * 1.5f)), jy = j.y + j.h / 2 + (int)(40 * sinf(t * 1.5f) * cosf(t * 0.4f));
    touchAt(g_joyHeld ? TouchEvent::Move : TouchEvent::Down, jx, jy, FINGER_JOYSTICK);
    g_joyHeld = true;

    const Rect &sl = sliderH.bounds();
    const int sx = sl.x + (int)((sl.w - 1) * (0.5f + 0.5f * sinf(t * 0.8f)));
    touchAt(g_sliderHeld ? TouchEvent::Move : TouchEvent::Down, sx, sl.y + sl.h / 2, FINGER_SLIDER);
    g_sliderHeld = true;

    sliderV.setValue((int32_t)(50 + 50 * sinf(t * 0.5f))); // set from code: no callback

    // one scripted tap per 700 ms step
    static uint32_t lastStep = 0;
    const uint32_t step = ms / 700;
    if (step == lastStep)
        return;
    lastStep = step;
    switch (step % 8)
    {
    case 0:
        tapCentre(checkbox);
        break;
    case 1:
        tapCentre(switchH);
        break;
    case 2: // open the dropdown...
        touchAt(TouchEvent::Down, dropdown.bounds().x + 10, dropdown.bounds().y + 8, FINGER_TAP);
        touchAt(TouchEvent::Up, dropdown.bounds().x + 10, dropdown.bounds().y + 8, FINGER_TAP);
        break;
    case 3: // ...and pick the next item
    {
        const Rect &d = dropdown.bounds();
        const int row = (dropdown.selected() + 1) % dropdown.count();
        touchAt(TouchEvent::Down, d.x + 10, d.y + 16 * (row + 1) + 8, FINGER_TAP);
        touchAt(TouchEvent::Up, d.x + 10, d.y + 16 * (row + 1) + 8, FINGER_TAP);
        break;
    }
    case 4:
        tapCentre(switchV);
        break;
    case 5:
    case 6:
    case 7:
    {
        const Rect &sp = spinner.bounds(); // tap "+" (wraps at the top)
        touchAt(TouchEvent::Down, sp.right() - 5, sp.y + sp.h / 2, FINGER_TAP);
        touchAt(TouchEvent::Up, sp.right() - 5, sp.y + sp.h / 2, FINGER_TAP);
        break;
    }
    }
}

// ---------------------------------------------------------------------------
// BOOT button -> touch events at the Button's centre

static bool g_btnDown = false;

static void pollButton()
{
    const bool down = digitalRead(BUTTON_PIN) == LOW;
    if (down == g_btnDown)
        return;
    g_btnDown = down;

    const Rect &b = button.bounds();
    touchAt(down ? TouchEvent::Down : TouchEvent::Up, b.x + b.w / 2, b.y + b.h / 2, 0);
}

// ---------------------------------------------------------------------------

void setup()
{
    Serial.begin(115200);
    pinMode(BUTTON_PIN, INPUT_PULLUP);

    panel.begin();
    panel.fill(BACKGROUND);

    buildSprite();

    progress.setColors(colors::Cyan, colors::Black, colors::LightGray);
    button.setOnClick(onClick, nullptr);
    compass.setValid(true);
    horizon.setValid(true);
    spinner.setWrap(true);

    // draw order = add order; the dropdown (last in PAGE2) ends up on top, so its
    // open list covers the widgets below it and gets their touches
    addWidget(&title);
    addWidget(&button);
    addWidget(&stats);
    for (Widget *w : PAGE1)
        addWidget(w);
    for (Widget *w : PAGE2)
        addWidget(w);

    showPage(0);
    screen.invalidateAll();
    flush();

    Serial.printf("ZGFX demo: %dx%d, strip %u px, free heap %u\n", W, H, (unsigned)STRIP_PIXELS, (unsigned)ESP.getFreeHeap());
}

void loop()
{
    static uint32_t frames = 0;
    static uint32_t lastStats = millis();
    static uint32_t lastBlink = millis();

    const float t = millis() / 1000.0f;

    pollButton();

    // animate whichever page is showing
    const float heading = fmodf(t * 30.0f, 360.0f);
    const float pitch = 15.0f * sinf(t * 0.9f);
    const float roll = 30.0f * sinf(t * 0.6f);
    char s[48];
    if (g_page == 0)
    {
        compass.setHeading(heading);
        horizon.setAttitude(pitch, roll);
        prims.setSpin(fmodf(t * 180.0f, 360.0f));
        progress.setValue((int32_t)(millis() / 40) % 101);
        snprintf(s, sizeof(s), "HDG %03d  P %+03d  R %+03d", (int)heading, (int)pitch, (int)roll);
        attitude.setText(s); // only redraws when the text changes

        if (millis() - lastBlink >= 1000)
        {
            lastBlink = millis();
            blinker.setVisible(!blinker.visible());
        }
    }
    else
    {
        animateControls(t);
        loading.update(millis()); // redraws only when the head moves to the next dot
        snprintf(s, sizeof(s), "slider %3ld/%3ld  spin %2ld", (long)sliderH.value(), (long)sliderV.value(), (long)spinner.value());
        values.setText(s);
        snprintf(s, sizeof(s), "joy %+4d,%+4d  %s", joystick.x(), joystick.y(), dropdown.selectedText());
        values2.setText(s);
    }

    flush();
    frames++;

    const uint32_t now = millis();
    if (now - lastStats >= 1000)
    {
        const float secs = (now - lastStats) / 1000.0f;
        snprintf(s, sizeof(s), "%.1f fps  %lu kpx/s pushed", frames / secs, (unsigned long)(g_pixelsPushed / secs / 1000));
        stats.setText(s);
        snprintf(s, sizeof(s), "free heap %u  largest block %u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
        heap.setText(s);
        frames = 0;
        g_pixelsPushed = 0;
        lastStats = now;
    }
}
