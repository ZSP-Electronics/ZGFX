# ZGFX

Small RGB565 drawing library for a framebuffer display. Pure C++11: only `<stdint.h>`,
`<stddef.h>`, `<string.h>` and `<math.h>`. No Arduino, no RTOS, no heap, no globals. All of it is in
`namespace zgfx`; include `zGFX.h`.

## Install (PlatformIO)

```ini
lib_deps =
    https://github.com/ZSP-Electronics/ZGFX.git#v2.1.0
```

Pin a tag so a project keeps the version it was tested with. While editing ZGFX itself,
use `symlink://C:/path/to/ZGFX` instead.

## Pieces

| File (under `src/`) | What |
|---|---|
| `zgfx_types.h` | `color_t` (RGB565), `rgb()`, `Point`, `Rect`, `TouchEvent` |
| `primitives/zgfx_primitives.*` | `Canvas`: a non-owning view of a pixel buffer and every primitive |
| `fonts/gfxfont.h` | `GFXfont` / `GFXglyph`: the Adafruit GFX / TFT_eSPI font format |
| `fonts/zgfx_font5x7.h` | built-in 5x7 font (ASCII 32..126) as a header-only `GFXfont` |
| `zgfx_dirty.*` | `DirtyTracker`: redraw set for a double-buffered display |
| `widgets/zgfx_widgets.*` | `Widget`, `Label`, `Button`, `ProgressBar`, `Compass`, `Horizon`, `LoadingSpinner`, and `Screen` (draw order, touch routing, rendering) |
| `widgets/zgfx_controls.*` | Input controls: `Checkbox`, `Switch` and `Slider` (horizontal or vertical), `Spinner` (number with -/+), `Dropdown`, `Joystick` |

## Canvas

A `Canvas` is `(pixels, width, height, stride)`. It does not own the memory, so it can wrap
the display's back frame buffer, a widget's cached sprite, or a small tile in internal RAM:

```cpp
zgfx::Canvas fb(backBuffer, 480, 480);          // stride defaults to width
fb.clear(zgfx::colors::Black);
fb.fillRoundRect({20, 20, 200, 60}, 8, zgfx::rgb(40, 60, 110));
fb.drawText(30, 40, "Hello", zgfx::colors::White, 2);
zgfx::Canvas tile = fb.sub({0, 0, 64, 64});     // shares the memory, own origin
```

Everything is clipped to the canvas and to `setClip()`, so callers never bounds-check.

| Group | Calls |
|---|---|
| Pixels | `drawPixel`, `getPixel`, `clear` |
| Lines | `drawHLine`, `drawVLine`, `drawLine` |
| Rectangles | `drawRect`, `fillRect`, `drawRoundRect`, `fillRoundRect`, `fillRectHGradient`, `fillRectVGradient` |
| Circles, ellipses | `drawCircle`, `fillCircle`, `drawQuarterCircle`, `fillQuarterCircle` (`quarter::TopLeft \| ...`), `drawEllipse`, `fillEllipse` |
| Triangles, polygons | `drawTriangle`, `fillTriangle`, `drawPolygon`, `fillPolygon` (`Point` array + count; `FillRule::NonZero` or `EvenOdd`) |
| Images | `blit`, `blitKeyed` (transparent colour), `blitPixels`, `drawBitmap` / `drawXBitmap` (1-bit, MSB / LSB first, optional background) |
| Text | `drawText`, `drawTextOpaque`, `drawTextAligned` / `drawTextAlignedOpaque` (`Datum::MiddleCenter`, ...), `textWidth`, `textHeight`, `lineHeight` |
| Clipping | `setClip`, `resetClip`, `sub` |
| Gradients | `Gradient::linear`, `radial`, `horizontal`, `vertical`, `addStop`; pass one in place of the colour to `fillRect`, `fillRoundRect`, `fillTriangle`, `fillPolygon`, `fillCircle`, `fillQuarterCircle`, `fillEllipse` |

### Gradient fills

A `Gradient` takes the place of the colour in any fill call. It covers the same pixels as
the solid fill, and its positions are canvas pixels:

```cpp
using namespace zgfx;

Rect btn{20, 40, 120, 32};
fb.fillRoundRect(btn, 6, Gradient::vertical(btn, rgb(80, 140, 255), rgb(20, 40, 160)));

// linear: any direction, from one point to another; the ends' colours hold beyond them
fb.fillTriangle(10, 90, 60, 10, 110, 90, Gradient::linear({10, 10}, {110, 90}, colors::Cyan, colors::Magenta));

// radial: centre colour out to the radius, the outer colour beyond it
fb.fillCircle(200, 100, 30, Gradient::radial({192, 92}, 38, colors::White, colors::DarkGray));

// up to 6 stops, at 0..255 along the gradient
Gradient heat = Gradient::horizontal({10, 200, 300, 12}, colors::Blue, colors::Red);
heat.addStop(85, colors::Green);
heat.addStop(170, colors::Yellow);
fb.fillRect({10, 200, 300, 12}, heat);
```

Because positions are absolute, one gradient used for several shapes colours them as one
surface. For example, bars in a chart all share one colour scale by height. Each pixel
takes one of 256 steps interpolated per RGB565 channel, and the stops' own colours are
exact. A fill builds a 256-colour table (512 bytes of stack) once per call, and skips
that if the shape is outside the clip. After that, a linear gradient costs a few adds per
pixel and a radial one a few multiplies.

## Fonts

Fonts use the Adafruit GFX `GFXfont` format (the one TFT_eSPI, LovyanGFX and the online
font converters also use), so a font is a single header with no `.cpp`. Drop in any
Adafruit-style font header and pass its address; `nullptr` means the built-in 5x7 font:

```cpp
#include "FreeSans9pt7b.h"                       // from Adafruit_GFX/Fonts, TFT_eSPI, ...
fb.drawText(10, 10, "Hello", zgfx::colors::White, 1, &FreeSans9pt7b);
label.setFont(&FreeSans9pt7b);                   // Label and Button take one too
```

For every font, `(x, y)` is the top-left of the first line (the baseline is placed the
font's ascent below it), so swapping fonts doesn't move text off its box. Fonts are read
directly from memory, so on AVR, where `PROGMEM` data needs `pgm_read_*`, they won't work.
`fonts/gfxfont.h` uses the same include guard as Adafruit_GFX's and TFT_eSPI's
`gfxfont.h`, so ZGFX can be built alongside either.
Writes are cheap, reads are not (the frame buffer is in PSRAM): only `getPixel()` and the
source side of a keyed blit read.

## Double-buffered redraw

The buffer you draw into is two frames old. A partial redraw is only correct if it covers
this frame's changes **and** last frame's. `Screen` does that for you:

```cpp
zgfx::Screen screen(480, 480);
screen.add(&label);                       // widgets you keep alive
...
screen.touch(ev);                         // from the touch queue
label.setText("changed");                 // marks its area dirty
zgfx::Canvas back(display.backBuffer(), 480, 480);
if (screen.render(back))                  // redraws only the dirty areas
    display.present();
screen.endFrame();                        // after presenting
```

## Widgets

`draw(Canvas&)` draws in screen coordinates and is called with the canvas clipped to the
area being redrawn, so a widget just draws itself fully. Anything that changes the result
calls `invalidate()`. Touch goes to the topmost widget under a finger on `Down`; `Move` and
`Up` keep going to that widget (per finger id, up to 5) even if the finger leaves it.

| Widget | Use |
|---|---|
| `Label` | One line of text on a solid background (`setText`, `setFont`) |
| `Button` | Tap to call back; pressed look while held (`setOnClick`) |
| `ProgressBar` | Value between a min and a max (`setValue`) |
| `Compass`, `Horizon` | Heading dial and attitude indicator |
| `LoadingSpinner` | Busy indicator: ring of dots with a fading tail; call `update(millis())` each frame (`start`, `stop`) |
| `Checkbox` | Box + label, tap to toggle (`checked`, `setChecked`) |
| `Switch` | On/off toggle, `Orientation::Horizontal` or `Vertical` (`on`, `setOn`) |
| `Slider` | Drag a thumb over a range, horizontal or vertical (`value`, `setValue`, `setRange`) |
| `Spinner` | Number with -/+ buttons, step and optional wrap (`value`, `setStep`, `setWrap`) |
| `Dropdown` | Pick one of a list; opens down, or up if there is no room (`selected`, `setItems`) |
| `Joystick` | Knob that follows the finger and springs back; `x()`, `y()` in -100..100, +y up |

The input controls call `setOnChange(callback, user)` only when the user changes the value,
never for `set...()` calls from code. Add a `Dropdown` to the `Screen` after anything its
open list may cover, so the list draws on top and receives the touches.

## Test

No firmware needed:

```
g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -I src src/*.cpp src/*/*.cpp test/host_test.cpp -o zgfx_test && ./zgfx_test
```

It draws into canary-guarded buffers (catches out-of-bounds writes), checks primitives and
text, routes touches, and runs a 60-frame double-buffer simulation that compares the visible
buffer against a from-scratch render after every frame.

## Credits

`src/fonts/zgfx_font5x7.h` is the classic 5x7 table from Adafruit_GFX (BSD), converted to `GFXfont`.
