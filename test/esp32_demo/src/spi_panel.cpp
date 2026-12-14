#include "spi_panel.h"

namespace
{
    // Shared by ILI9341 and ST7789
    constexpr uint8_t SWRESET = 0x01;
    constexpr uint8_t SLPOUT = 0x11;
    constexpr uint8_t NORON = 0x13;
    constexpr uint8_t INVON = 0x21;
    constexpr uint8_t DISPON = 0x29;
    constexpr uint8_t CASET = 0x2A;
    constexpr uint8_t RASET = 0x2B;
    constexpr uint8_t RAMWR = 0x2C;
    constexpr uint8_t MADCTL = 0x36;
    constexpr uint8_t COLMOD = 0x3A;

    constexpr uint8_t MADCTL_MX = 0x40;
    constexpr uint8_t MADCTL_MV = 0x20;
    constexpr uint8_t MADCTL_BGR = 0x08;

    // One init step: command, up to 4 data bytes, then an optional pause.
    struct InitCmd
    {
        uint8_t cmd;
        uint8_t len;
        uint8_t d[4];
        uint16_t delayMs;
    };

#ifdef PANEL_ST7789
    // 240x320 ST7789 turned to landscape: swap axes + mirror X, RGB order.
    const InitCmd INIT[] = {
        {SWRESET, 0, {}, 150},
        {SLPOUT, 0, {}, 120},
        {COLMOD, 1, {0x55}, 10}, // 16 bpp
        {MADCTL, 1, {MADCTL_MX | MADCTL_MV}, 0},
        {INVON, 0, {}, 10}, // most ST7789 modules are wired inverted
        {NORON, 0, {}, 10},
        {DISPON, 0, {}, 20},
    };
#else
    // ILI9341 in landscape: swap axes, BGR panel.
    const InitCmd INIT[] = {
        {SWRESET, 0, {}, 150},
        {0xC0, 1, {0x23}, 0},             // power control 1
        {0xC1, 1, {0x10}, 0},             // power control 2
        {0xC5, 2, {0x3E, 0x28}, 0},       // VCOM control 1
        {0xC7, 1, {0x86}, 0},             // VCOM control 2
        {0xB1, 2, {0x00, 0x18}, 0},       // frame rate 79 Hz
        {0xB6, 3, {0x08, 0x82, 0x27}, 0}, // display function control
        {COLMOD, 1, {0x55}, 0},           // 16 bpp
        {MADCTL, 1, {MADCTL_MV | MADCTL_BGR}, 0},
        {SLPOUT, 0, {}, 120},
        {DISPON, 0, {}, 20},
    };
#endif
}

void SpiPanel::begin()
{
    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);
    pinMode(_dc, OUTPUT);
    digitalWrite(_dc, HIGH);

    if (_bl >= 0)
    {
        pinMode(_bl, OUTPUT);
        digitalWrite(_bl, HIGH);
    }

    if (_rst >= 0)
    {
        pinMode(_rst, OUTPUT);
        digitalWrite(_rst, HIGH);
        delay(5);
        digitalWrite(_rst, LOW);
        delay(20);
        digitalWrite(_rst, HIGH);
        delay(150);
    }

    SPI.begin(_sck, -1, _mosi, -1);

    for (const InitCmd &c : INIT)
    {
        begin_tx();
        command(c.cmd);
        if (c.len)
            data(c.d, c.len);
        end_tx();
        if (c.delayMs)
            delay(c.delayMs);
    }
}

void SpiPanel::begin_tx()
{
    SPI.beginTransaction(SPISettings(_hz, MSBFIRST, SPI_MODE0));
    digitalWrite(_cs, LOW);
}

void SpiPanel::end_tx()
{
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
}

void SpiPanel::command(uint8_t cmd)
{
    digitalWrite(_dc, LOW);
    SPI.write(cmd);
    digitalWrite(_dc, HIGH);
}

void SpiPanel::data(const uint8_t *d, size_t n)
{
    SPI.writeBytes(d, n);
}

void SpiPanel::window(int16_t x, int16_t y, int16_t w, int16_t h)
{
    const uint16_t x1 = x + w - 1, y1 = y + h - 1;
    const uint8_t cols[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
    const uint8_t rows[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
    command(CASET);
    data(cols, 4);
    command(RASET);
    data(rows, 4);
    command(RAMWR);
}

void SpiPanel::pushRect(const zgfx::Rect &r, zgfx::color_t *pixels)
{
    if (r.empty())
        return;
    const size_t n = (size_t)r.w * r.h;
    for (size_t i = 0; i < n; i++)
        pixels[i] = (zgfx::color_t)((pixels[i] >> 8) | (pixels[i] << 8));

    begin_tx();
    window(r.x, r.y, r.w, r.h);
    SPI.writeBytes((const uint8_t *)pixels, n * sizeof(zgfx::color_t));
    end_tx();
}

void SpiPanel::fill(zgfx::color_t c)
{
    // One row at a time from a small stack buffer.
    zgfx::color_t row[WIDTH];
    const zgfx::color_t be = (zgfx::color_t)((c >> 8) | (c << 8));
    for (int i = 0; i < WIDTH; i++)
        row[i] = be;

    begin_tx();
    window(0, 0, WIDTH, HEIGHT);
    for (int y = 0; y < HEIGHT; y++)
        SPI.writeBytes((const uint8_t *)row, sizeof(row));
    end_tx();
}
