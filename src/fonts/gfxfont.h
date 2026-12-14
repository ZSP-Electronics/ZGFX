#pragma once

// Font structures in the Adafruit GFX format, also used by TFT_eSPI, LovyanGFX,
// U8g2's GFX fonts, and the online font converters. A font is just a header:
// drop in any Adafruit-style font (e.g. FreeSans9pt7b.h) and pass its address to
// Canvas::drawText / Label / Button.
//
// The include guard matches Adafruit_GFX's and TFT_eSPI's gfxfont.h, so they can be
// used in the same build: whichever is included first defines the (identical) types.
//
// Fonts are read straight from memory (no pgm_read_*), which is right for ESP32,
// RP2040, ARM and host builds. PROGMEM is defined empty where it doesn't exist.

#ifndef _GFXFONT_H_
#define _GFXFONT_H_

#include <stdint.h>

#ifndef PROGMEM
#define PROGMEM
#endif

// One character. The bitmap is row-major, MSB first, packed with no padding
// between rows; each glyph starts on a byte boundary.
typedef struct
{
    uint16_t bitmapOffset; // into GFXfont::bitmap
    uint8_t width;         // bitmap size in pixels
    uint8_t height;
    uint8_t xAdvance;      // cursor step to the next character
    int8_t xOffset;        // from the cursor to the bitmap's top-left
    int8_t yOffset;        // from the baseline to the bitmap's top (negative = above)
} GFXglyph;

typedef struct
{
    uint8_t *bitmap;  // all glyph bitmaps, concatenated
    GFXglyph *glyph;  // glyphs for first..last
    uint16_t first;   // first character code
    uint16_t last;    // last character code
    uint8_t yAdvance; // line height
} GFXfont;

#endif // _GFXFONT_H_
