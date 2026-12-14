#pragma once

// Minimal write-only driver for a generic SPI TFT (ILI9341 or ST7789), landscape
// 320x240, RGB565. Just enough to get ZGFX pixels onto glass: init + push a rect.

#include <Arduino.h>
#include <SPI.h>
#include "zGFX.h"

class SpiPanel
{
public:
    static constexpr int16_t WIDTH = 320;
    static constexpr int16_t HEIGHT = 240;

    SpiPanel(int8_t sck, int8_t mosi, int8_t cs, int8_t dc, int8_t rst, int8_t bl, uint32_t hz)
        : _sck(sck), _mosi(mosi), _cs(cs), _dc(dc), _rst(rst), _bl(bl), _hz(hz)
    {
    }

    void begin();

    // Send r.w * r.h pixels (row-major, tightly packed) to rect r.
    // The buffer is byte-swapped IN PLACE: ZGFX stores native little-endian RGB565,
    // the panel wants big-endian. Don't reuse its contents afterwards.
    void pushRect(const zgfx::Rect &r, zgfx::color_t *pixels);

    // Fill the whole panel with one colour (used once at start-up).
    void fill(zgfx::color_t c);

private:
    void command(uint8_t cmd);
    void data(const uint8_t *d, size_t n);
    void data8(uint8_t d) { data(&d, 1); }
    void window(int16_t x, int16_t y, int16_t w, int16_t h);
    void begin_tx();
    void end_tx();

    int8_t _sck, _mosi, _cs, _dc, _rst, _bl;
    uint32_t _hz;
};
