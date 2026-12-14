#include "zgfx_controls.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace zgfx
{
    namespace
    {
        // strncpy that always terminates; returns true if the text changed.
        bool copyText(char *dst, size_t cap, const char *src)
        {
            if (!src)
                src = "";
            size_t n = strlen(src);
            if (n >= cap)
                n = cap - 1;
            if (strncmp(dst, src, n) == 0 && dst[n] == '\0')
                return false;
            memcpy(dst, src, n);
            dst[n] = '\0';
            return true;
        }

        int32_t clampI(int32_t v, int32_t lo, int32_t hi) { return imax(lo, imin(v, hi)); }

        // a * b / c rounded to nearest, c > 0, a * b >= 0
        int32_t mulDivRound(int64_t a, int64_t b, int64_t c) { return (int32_t)((a * b + c / 2) / c); }

        // Button-style tap on `area`: pressed while the finger is over it; true when
        // the finger lifts there.
        bool trackTap(Widget &w, bool &pressed, const Rect &area, const TouchEvent &e)
        {
            const bool over = area.contains(e.x, e.y);
            switch (e.type)
            {
            case TouchEvent::Down:
            case TouchEvent::Move:
                if (over != pressed)
                {
                    pressed = over;
                    w.invalidate();
                }
                return false;
            case TouchEvent::Up:
            {
                const bool fire = pressed && over;
                if (pressed)
                {
                    pressed = false;
                    w.invalidate();
                }
                return fire;
            }
            }
            return false;
        }

        Rect inset(const Rect &r, int d)
        {
            return Rect{(int16_t)(r.x + d), (int16_t)(r.y + d), (int16_t)(r.w - 2 * d), (int16_t)(r.h - 2 * d)};
        }

        int centreX(const Rect &r) { return r.x + r.w / 2; }
        int centreY(const Rect &r) { return r.y + r.h / 2; }

        // A line two pixels thick (for ticks, plus and minus signs).
        void thickLine(Canvas &c, int x0, int y0, int x1, int y1, color_t col)
        {
            c.drawLine(x0, y0, x1, y1, col);
            c.drawLine(x0 + 1, y0, x1 + 1, y1, col);
            c.drawLine(x0, y0 + 1, x1, y1 + 1, col);
        }
    }

    // ---------------------------------------------------------------- Checkbox
    Checkbox::Checkbox(const Rect &r, const char *label, bool checked) : Widget(r), _checked(checked)
    {
        _text[0] = '\0';
        copyText(_text, MAX_TEXT, label);
    }

    void Checkbox::setChecked(bool on)
    {
        if (on == _checked)
            return;
        _checked = on;
        invalidate();
    }

    void Checkbox::setLabel(const char *s)
    {
        if (copyText(_text, MAX_TEXT, s))
            invalidate();
    }

    void Checkbox::setColors(color_t text, color_t box, color_t check, color_t bg)
    {
        _textColor = text;
        _box = box;
        _check = check;
        _bg = bg;
        invalidate();
    }

    void Checkbox::setFont(const GFXfont *font, int scale)
    {
        _font = font;
        _scale = scale < 1 ? 1 : scale;
        invalidate();
    }

    void Checkbox::draw(Canvas &c)
    {
        c.fillRect(_bounds, _bg);

        const int side = (int)imin(_bounds.w, _bounds.h);
        const Rect box{_bounds.x, (int16_t)(_bounds.y + (_bounds.h - side) / 2), (int16_t)side, (int16_t)side};
        c.drawRect(box, _pressed ? _check : _box);
        if (_pressed)
            c.drawRect(inset(box, 1), _check);
        if (_checked && side > 6)
        {
            const Rect in = inset(box, 2);
            c.fillRect(in, _check);
            // tick, cut out of the fill in the background colour
            thickLine(c, in.x + in.w * 2 / 10, in.y + in.h * 5 / 10, in.x + in.w * 4 / 10, in.y + in.h * 7 / 10, _bg);
            thickLine(c, in.x + in.w * 4 / 10, in.y + in.h * 7 / 10, in.x + in.w * 8 / 10, in.y + in.h * 2 / 10, _bg);
        }

        if (_text[0])
            c.drawTextAligned(box.right() + side / 3 + 2, centreY(box), Datum::MiddleLeft, _text, _textColor, _scale, _font);
    }

    bool Checkbox::onTouch(const TouchEvent &e)
    {
        if (trackTap(*this, _pressed, _bounds, e))
        {
            _checked = !_checked;
            invalidate();
            if (_cb)
                _cb(_user);
        }
        return true;
    }

    // ------------------------------------------------------------------ Switch
    Switch::Switch(const Rect &r, Orientation o, bool on) : Widget(r), _orient(o), _on(on) {}

    void Switch::setOn(bool on)
    {
        if (on == _on)
            return;
        _on = on;
        invalidate();
    }

    void Switch::setColors(color_t trackOff, color_t trackOn, color_t knob, color_t bg)
    {
        _trackOff = trackOff;
        _trackOn = trackOn;
        _knob = knob;
        _bg = bg;
        invalidate();
    }

    void Switch::draw(Canvas &c)
    {
        c.fillRect(_bounds, _bg);
        const int thick = (int)imin(_bounds.w, _bounds.h);
        const int half = thick / 2;
        c.fillRoundRect(_bounds, half, _on ? _trackOn : _trackOff);

        int kx, ky;
        if (_orient == Orientation::Horizontal)
        {
            kx = _on ? (int)_bounds.right() - 1 - half : _bounds.x + half;
            ky = centreY(_bounds);
        }
        else
        {
            kx = centreX(_bounds);
            ky = _on ? _bounds.y + half : (int)_bounds.bottom() - 1 - half;
        }
        const int kr = (int)imax(1, half - 3);
        c.fillCircle(kx, ky, kr, _knob);
        if (_pressed)
            c.drawCircle(kx, ky, kr + 1, theme::Border);
    }

    bool Switch::onTouch(const TouchEvent &e)
    {
        if (trackTap(*this, _pressed, _bounds, e))
        {
            _on = !_on;
            invalidate();
            if (_cb)
                _cb(_user);
        }
        return true;
    }

    // ------------------------------------------------------------------ Slider
    Slider::Slider(const Rect &r, Orientation o, int32_t minValue, int32_t maxValue)
        : Widget(r), _orient(o), _min(minValue), _max(maxValue > minValue ? maxValue : minValue + 1), _value(minValue)
    {
    }

    void Slider::setValue(int32_t v)
    {
        v = clampI(v, _min, _max);
        if (v == _value)
            return;
        _value = v;
        invalidate();
    }

    void Slider::setRange(int32_t minValue, int32_t maxValue)
    {
        _min = minValue;
        _max = maxValue > minValue ? maxValue : minValue + 1;
        _value = clampI(_value, _min, _max);
        invalidate();
    }

    void Slider::setColors(color_t track, color_t fill, color_t thumb, color_t bg)
    {
        _track = track;
        _fill = fill;
        _thumb = thumb;
        _bg = bg;
        invalidate();
    }

    int Slider::thumbRadius() const
    {
        const int thick = _orient == Orientation::Horizontal ? _bounds.h : _bounds.w;
        return (int)imax(1, thick / 2 - 1);
    }

    // The thumb centre runs from `thumbRadius` in from one end to the same distance
    // from the other; `span` is the distance between those two positions.
    Point Slider::thumbCentre() const
    {
        const int r = thumbRadius();
        const bool horiz = _orient == Orientation::Horizontal;
        const int span = (int)imax(0, (horiz ? _bounds.w : _bounds.h) - 2 * r - 1);
        const int along = mulDivRound(_value - _min, span, _max - _min);
        if (horiz)
            return Point{(int16_t)(_bounds.x + r + along), (int16_t)centreY(_bounds)};
        return Point{(int16_t)centreX(_bounds), (int16_t)(_bounds.bottom() - 1 - r - along)};
    }

    int32_t Slider::valueAt(int x, int y) const
    {
        const int r = thumbRadius();
        const bool horiz = _orient == Orientation::Horizontal;
        const int span = (int)imax(0, (horiz ? _bounds.w : _bounds.h) - 2 * r - 1);
        if (span == 0)
            return _min;
        const int t = (int)clampI(horiz ? x - (_bounds.x + r) : (int)(_bounds.bottom() - 1 - r) - y, 0, span);
        return _min + mulDivRound(t, (int64_t)_max - _min, span);
    }

    void Slider::draw(Canvas &c)
    {
        c.fillRect(_bounds, _bg);
        const int r = thumbRadius();
        const Point t = thumbCentre();
        const int tt = (int)imax(2, r / 2); // track thickness
        if (_orient == Orientation::Horizontal)
        {
            const int x0 = _bounds.x + r, x1 = (int)_bounds.right() - 1 - r;
            const int y0 = centreY(_bounds) - tt / 2;
            c.fillRoundRect(Rect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + 1), (int16_t)tt}, tt / 2, _track);
            c.fillRoundRect(Rect{(int16_t)x0, (int16_t)y0, (int16_t)(t.x - x0 + 1), (int16_t)tt}, tt / 2, _fill);
        }
        else
        {
            const int y0 = _bounds.y + r, y1 = (int)_bounds.bottom() - 1 - r;
            const int x0 = centreX(_bounds) - tt / 2;
            c.fillRoundRect(Rect{(int16_t)x0, (int16_t)y0, (int16_t)tt, (int16_t)(y1 - y0 + 1)}, tt / 2, _track);
            c.fillRoundRect(Rect{(int16_t)x0, (int16_t)t.y, (int16_t)tt, (int16_t)(y1 - t.y + 1)}, tt / 2, _fill);
        }
        c.fillCircle(t.x, t.y, r, _thumb);
        if (_dragging)
            c.drawCircle(t.x, t.y, r, _fill);
    }

    bool Slider::onTouch(const TouchEvent &e)
    {
        if (e.type == TouchEvent::Up)
        {
            _dragging = false;
            invalidate();
            return true;
        }
        if (e.type == TouchEvent::Down)
        {
            _dragging = true;
            invalidate();
        }
        const int32_t v = valueAt(e.x, e.y);
        if (v != _value)
        {
            _value = v;
            invalidate();
            if (_cb)
                _cb(_user);
        }
        return true;
    }

    // ----------------------------------------------------------------- Spinner
    Spinner::Spinner(const Rect &r, int32_t minValue, int32_t maxValue, int32_t step)
        : Widget(r), _min(minValue), _max(maxValue > minValue ? maxValue : minValue + 1), _step(step > 0 ? step : 1), _value(minValue)
    {
    }

    void Spinner::setValue(int32_t v)
    {
        v = clampI(v, _min, _max);
        if (v == _value)
            return;
        _value = v;
        invalidate();
    }

    void Spinner::setRange(int32_t minValue, int32_t maxValue)
    {
        _min = minValue;
        _max = maxValue > minValue ? maxValue : minValue + 1;
        _value = clampI(_value, _min, _max);
        invalidate();
    }

    void Spinner::setColors(color_t text, color_t button, color_t buttonPressed, color_t border, color_t bg)
    {
        _text = text;
        _button = button;
        _buttonPressed = buttonPressed;
        _border = border;
        _bg = bg;
        invalidate();
    }

    void Spinner::setFont(const GFXfont *font, int scale)
    {
        _font = font;
        _scale = scale < 1 ? 1 : scale;
        invalidate();
    }

    Rect Spinner::minusRect() const
    {
        const int s = (int)imin(_bounds.h, _bounds.w / 3);
        return Rect{_bounds.x, _bounds.y, (int16_t)s, _bounds.h};
    }

    Rect Spinner::plusRect() const
    {
        const int s = (int)imin(_bounds.h, _bounds.w / 3);
        return Rect{(int16_t)(_bounds.right() - s), _bounds.y, (int16_t)s, _bounds.h};
    }

    int Spinner::buttonAt(int x, int y) const
    {
        if (minusRect().contains(x, y))
            return -1;
        if (plusRect().contains(x, y))
            return 1;
        return 0;
    }

    void Spinner::draw(Canvas &c)
    {
        c.fillRect(_bounds, _bg);
        c.drawRect(_bounds, _border);

        const Rect m = minusRect(), p = plusRect();
        for (int dir = -1; dir <= 1; dir += 2)
        {
            const Rect &b = dir < 0 ? m : p;
            c.fillRoundRect(b, 4, _pressed == dir ? _buttonPressed : _button);
            c.drawRoundRect(b, 4, _border);
            // the sign, greyed when that way is blocked by the range
            const bool can = _wrap || (dir < 0 ? _value > _min : _value < _max);
            const color_t sc = can ? _text : colors::Gray;
            const int cx = centreX(b) - 1, cy = centreY(b) - 1, arm = (int)imin(b.w, b.h) / 4;
            thickLine(c, cx - arm, cy, cx + arm, cy, sc);
            if (dir > 0)
                thickLine(c, cx, cy - arm, cx, cy + arm, sc);
        }

        char s[16];
        snprintf(s, sizeof(s), "%ld", (long)_value);
        const int mid = (m.right() + p.x) / 2;
        c.drawTextAligned(mid, centreY(_bounds), Datum::MiddleCenter, s, _text, _scale, _font);
    }

    bool Spinner::onTouch(const TouchEvent &e)
    {
        const int at = buttonAt(e.x, e.y);
        if (e.type == TouchEvent::Down)
            _down = at;
        const int pressed = (e.type != TouchEvent::Up && at == _down) ? _down : 0;
        if (pressed != _pressed)
        {
            _pressed = pressed;
            invalidate();
        }
        if (e.type != TouchEvent::Up || _down == 0 || at != _down)
            return true;

        // a completed tap on a button: one step
        const int dir = _down;
        _down = 0;
        int64_t v = (int64_t)_value + (int64_t)dir * _step;
        if (v > _max)
            v = _wrap ? _min : _max;
        else if (v < _min)
            v = _wrap ? _max : _min;
        if (v != _value)
        {
            _value = (int32_t)v;
            invalidate();
            if (_cb)
                _cb(_user);
        }
        return true;
    }

    // ---------------------------------------------------------------- Dropdown
    Dropdown::Dropdown(const Rect &r, const char *const *items, uint8_t count, uint8_t selected)
        : Widget(r), _items(items), _count(items ? count : 0), _selected(selected < count ? selected : 0), _rowH(r.h)
    {
    }

    void Dropdown::setSelected(uint8_t index)
    {
        if (index >= _count || index == _selected)
            return;
        _selected = index;
        invalidate();
    }

    void Dropdown::setItems(const char *const *items, uint8_t count, uint8_t selected)
    {
        close();
        _items = items;
        _count = items ? count : 0;
        _selected = selected < _count ? selected : 0;
        invalidate();
    }

    void Dropdown::setColors(color_t text, color_t face, color_t highlight, color_t border)
    {
        _text = text;
        _face = face;
        _highlight = highlight;
        _border = border;
        invalidate();
    }

    void Dropdown::setFont(const GFXfont *font, int scale)
    {
        _font = font;
        _scale = scale < 1 ? 1 : scale;
        invalidate();
    }

    void Dropdown::open()
    {
        if (_open || _count == 0)
            return;
        _rowH = _bounds.h;
        const int32_t listH = (int32_t)_rowH * _count;
        const int32_t screenH = screen() ? screen()->height() : 0x7FFF;
        _up = _bounds.bottom() + listH > screenH && _bounds.y - listH >= 0;
        _open = true;
        _pressed = -1;
        setBounds(Rect{_bounds.x, (int16_t)(_up ? _bounds.y - listH : _bounds.y), _bounds.w, (int16_t)(_rowH + listH)});
    }

    void Dropdown::close()
    {
        if (!_open)
            return;
        const Rect header = headerRect();
        _open = false;
        _pressed = -1;
        setBounds(header);
    }

    Rect Dropdown::headerRect() const
    {
        if (!_open)
            return _bounds;
        return Rect{_bounds.x, (int16_t)(_up ? _bounds.bottom() - _rowH : _bounds.y), _bounds.w, _rowH};
    }

    Rect Dropdown::itemRect(int i) const
    {
        const int y = _up ? _bounds.y + _rowH * i : _bounds.y + _rowH * (i + 1);
        return Rect{_bounds.x, (int16_t)y, _bounds.w, _rowH};
    }

    int Dropdown::itemAt(int x, int y) const
    {
        if (headerRect().contains(x, y))
            return -2;
        if (_open)
        {
            for (int i = 0; i < _count; i++)
                if (itemRect(i).contains(x, y))
                    return i;
        }
        return -1;
    }

    void Dropdown::draw(Canvas &c)
    {
        const Rect h = headerRect();
        c.fillRect(h, _pressed == -2 ? _highlight : _face);
        c.drawRect(h, _border);
        const int pad = (int)imax(4, _rowH / 4);
        c.drawTextAligned(h.x + pad, centreY(h), Datum::MiddleLeft, selectedText(), _text, _scale, _font);

        // arrow: down while closed, up while open
        const int ax = (int)h.right() - pad - _rowH / 4, ay = centreY(h), a = (int)imax(2, _rowH / 6);
        if (_open)
            c.fillTriangle(ax - a, ay + a / 2, ax + a, ay + a / 2, ax, ay - a / 2 - 1, _text);
        else
            c.fillTriangle(ax - a, ay - a / 2, ax + a, ay - a / 2, ax, ay + a / 2 + 1, _text);

        if (!_open)
            return;
        for (int i = 0; i < _count; i++)
        {
            const Rect r = itemRect(i);
            c.fillRect(r, i == _pressed ? _highlight : _face);
            c.drawRect(r, _border);
            c.drawTextAligned(r.x + pad, centreY(r), Datum::MiddleLeft, _items[i] ? _items[i] : "",
                              i == _selected ? theme::Accent : _text, _scale, _font);
        }
    }

    bool Dropdown::onTouch(const TouchEvent &e)
    {
        const int at = itemAt(e.x, e.y);
        if (e.type != TouchEvent::Up)
        {
            // the highlight follows the finger, so a drag down the list picks too
            if (at != _pressed)
            {
                _pressed = at;
                invalidate();
            }
            return true;
        }

        const int was = _pressed;
        _pressed = -1;
        invalidate();
        if (at != was || at == -1)
            return true;
        if (at == -2)
        {
            if (_open)
                close();
            else
                open();
            return true;
        }
        // an item
        const bool changed = at != _selected;
        _selected = (uint8_t)at;
        close();
        if (changed && _cb)
            _cb(_user);
        return true;
    }

    // ---------------------------------------------------------------- Joystick
    Joystick::Joystick(const Rect &r) : Widget(r) {}

    void Joystick::setColors(color_t pad, color_t ring, color_t knob, color_t bg)
    {
        _pad = pad;
        _ring = ring;
        _knob = knob;
        _bg = bg;
        invalidate();
    }

    int Joystick::padRadius() const { return (int)imax(1, imin(_bounds.w, _bounds.h) / 2 - 1); }
    int Joystick::knobRadius() const { return (int)imax(2, padRadius() * 2 / 5); }
    int Joystick::travel() const { return (int)imax(1, padRadius() - knobRadius()); }

    void Joystick::moveTo(int px, int py)
    {
        const int t = travel();
        float fx = (float)(px - centreX(_bounds)), fy = (float)(py - centreY(_bounds));
        const float d2 = fx * fx + fy * fy;
        if (d2 > (float)t * t)
        {
            // keep the direction, limit the distance to the pad
            const float k = (float)t / sqrtf(d2);
            fx *= k;
            fy *= k;
        }
        const int kx = (int)lroundf(fx), ky = (int)lroundf(fy);
        if (kx != _kx || ky != _ky)
        {
            _kx = (int16_t)kx;
            _ky = (int16_t)ky;
            invalidate();
        }
        // from the exact position, not the rounded knob pixel, so diagonals stay <= 100
        const int8_t nx = (int8_t)clampI((int32_t)lroundf(fx * 100.0f / t), -100, 100);
        const int8_t ny = (int8_t)clampI((int32_t)lroundf(-fy * 100.0f / t), -100, 100);
        if (nx != _x || ny != _y)
        {
            _x = nx;
            _y = ny;
            if (_cb)
                _cb(_user);
        }
    }

    void Joystick::draw(Canvas &c)
    {
        c.fillRect(_bounds, _bg);
        const int cx = centreX(_bounds), cy = centreY(_bounds), pr = padRadius(), kr = knobRadius();
        c.fillCircle(cx, cy, pr, _pad);
        c.drawCircle(cx, cy, pr, _ring);
        // centre cross
        const int tick = (int)imax(2, kr / 2);
        c.drawHLine(cx - pr + 2, cy, tick, _ring);
        c.drawHLine(cx + pr - 1 - tick, cy, tick, _ring);
        c.drawVLine(cx, cy - pr + 2, tick, _ring);
        c.drawVLine(cx, cy + pr - 1 - tick, tick, _ring);

        c.fillCircle(cx + _kx, cy + _ky, kr, _knob);
        if (_active)
            c.drawCircle(cx + _kx, cy + _ky, kr, colors::White);
    }

    bool Joystick::onTouch(const TouchEvent &e)
    {
        if (e.type == TouchEvent::Up)
        {
            _active = false;
            invalidate();
            moveTo(centreX(_bounds), centreY(_bounds)); // spring back
            return true;
        }
        if (e.type == TouchEvent::Down)
        {
            _active = true;
            invalidate();
        }
        moveTo(e.x, e.y);
        return true;
    }
}
