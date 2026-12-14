#pragma once

// Input controls: Checkbox, Switch, Slider, Spinner, Dropdown, Joystick.
//
// They follow Button's pattern: a touch counts as a tap when it goes down and
// comes up on the same part of the control (drag off to cancel). Each has an
// optional change callback that fires only when the USER changes the value; the
// set...() calls never fire it, so code can update a control without loops.
// Every control paints its whole box (opaque), with `bg` behind its parts.

#include "zgfx_widgets.h"

namespace zgfx
{
    using ChangeCallback = void (*)(void *user);

    enum class Orientation : uint8_t
    {
        Horizontal,
        Vertical
    };

    // Shared colour defaults, matching Button.
    namespace theme
    {
        constexpr color_t Face = rgb(40, 60, 110);
        constexpr color_t FacePressed = rgb(80, 110, 190);
        constexpr color_t Accent = rgb(0, 170, 255);
        constexpr color_t Track = rgb(60, 60, 70);
        constexpr color_t Border = colors::LightGray;
        constexpr color_t Text = colors::White;
        constexpr color_t Background = colors::Black;
    }

    // ---------------------------------------------------------------------
    // A square box (as tall as the bounds) and a label to its right. Tap anywhere
    // on it to toggle.
    class Checkbox : public Widget
    {
    public:
        static constexpr size_t MAX_TEXT = 32;

        Checkbox(const Rect &r, const char *label, bool checked = false);

        bool checked() const { return _checked; }
        void setChecked(bool on);
        void setLabel(const char *s);
        void setColors(color_t text, color_t box, color_t check, color_t bg);
        void setFont(const GFXfont *font, int scale = 1);
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }
        bool pressed() const { return _pressed; }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        char _text[MAX_TEXT];
        bool _checked;
        bool _pressed = false;
        color_t _textColor = theme::Text;
        color_t _box = theme::Border;
        color_t _check = theme::Accent;
        color_t _bg = theme::Background;
        const GFXfont *_font = nullptr;
        int _scale = 1;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };

    // ---------------------------------------------------------------------
    // An on/off toggle: a rounded track with a round knob. Horizontal: off = knob
    // left, on = right. Vertical: off = knob at the bottom, on = top. Tap to toggle.
    class Switch : public Widget
    {
    public:
        Switch(const Rect &r, Orientation o = Orientation::Horizontal, bool on = false);

        bool on() const { return _on; }
        void setOn(bool on);
        Orientation orientation() const { return _orient; }
        void setColors(color_t trackOff, color_t trackOn, color_t knob, color_t bg);
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }
        bool pressed() const { return _pressed; }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        Orientation _orient;
        bool _on;
        bool _pressed = false;
        color_t _trackOff = theme::Track;
        color_t _trackOn = theme::Accent;
        color_t _knob = colors::White;
        color_t _bg = theme::Background;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };

    // ---------------------------------------------------------------------
    // A value in [min, max] set by dragging a round thumb along a track. Touching
    // the track jumps the thumb there. Horizontal: min at the left. Vertical: min
    // at the bottom. The thumb is as wide as the bounds are thick.
    class Slider : public Widget
    {
    public:
        Slider(const Rect &r, Orientation o = Orientation::Horizontal, int32_t minValue = 0, int32_t maxValue = 100);

        int32_t value() const { return _value; }
        void setValue(int32_t v); // clamped to the range
        void setRange(int32_t minValue, int32_t maxValue); // value is re-clamped
        int32_t minValue() const { return _min; }
        int32_t maxValue() const { return _max; }
        Orientation orientation() const { return _orient; }
        void setColors(color_t track, color_t fill, color_t thumb, color_t bg);
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }
        bool dragging() const { return _dragging; }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        int thumbRadius() const;
        int32_t valueAt(int x, int y) const; // touch position -> value
        Point thumbCentre() const;

        Orientation _orient;
        int32_t _min;
        int32_t _max;
        int32_t _value;
        bool _dragging = false;
        color_t _track = theme::Track;
        color_t _fill = theme::Accent;
        color_t _thumb = colors::White;
        color_t _bg = theme::Background;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };

    // ---------------------------------------------------------------------
    // A number with [-] and [+] buttons at the ends (a spin box). Each tap moves the
    // value one step; at the ends of the range it stops, or wraps if setWrap(true).
    // The buttons are squares as tall as the bounds.
    class Spinner : public Widget
    {
    public:
        Spinner(const Rect &r, int32_t minValue = 0, int32_t maxValue = 100, int32_t step = 1);

        int32_t value() const { return _value; }
        void setValue(int32_t v); // clamped to the range
        void setRange(int32_t minValue, int32_t maxValue);
        void setStep(int32_t step) { _step = step > 0 ? step : 1; }
        void setWrap(bool wrap) { _wrap = wrap; }
        void setColors(color_t text, color_t button, color_t buttonPressed, color_t border, color_t bg);
        void setFont(const GFXfont *font, int scale = 2);
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }
        // 0 = none, -1 = the minus button is held, +1 = the plus button
        int pressedButton() const { return _pressed; }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        Rect minusRect() const;
        Rect plusRect() const;
        int buttonAt(int x, int y) const;

        int32_t _min;
        int32_t _max;
        int32_t _step;
        int32_t _value;
        bool _wrap = false;
        int _down = 0;    // button the finger went down on
        int _pressed = 0; // _down while the finger is still over it, else 0
        color_t _text = theme::Text;
        color_t _button = theme::Face;
        color_t _buttonPressed = theme::FacePressed;
        color_t _border = theme::Border;
        color_t _bg = theme::Background;
        const GFXfont *_font = nullptr;
        int _scale = 2;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };

    // ---------------------------------------------------------------------
    // A box showing the selected item; tap it to open a list of all items, tap an
    // item to pick it. While open the widget's bounds grow to cover the list (down,
    // or up if it doesn't fit below the screen), so:
    //   - add it to the Screen AFTER anything the list may cover, so it draws on top
    //     and gets the touches;
    //   - each item row is as tall as the closed box; there is no scrolling.
    // The item strings are not copied: keep the array alive while the widget is.
    class Dropdown : public Widget
    {
    public:
        Dropdown(const Rect &r, const char *const *items, uint8_t count, uint8_t selected = 0);

        uint8_t selected() const { return _selected; }
        const char *selectedText() const { return _count ? _items[_selected] : ""; }
        void setSelected(uint8_t index); // ignored if out of range
        void setItems(const char *const *items, uint8_t count, uint8_t selected = 0);
        uint8_t count() const { return _count; }

        bool isOpen() const { return _open; }
        void open();
        void close(); // e.g. when the user touches elsewhere

        void setColors(color_t text, color_t face, color_t highlight, color_t border);
        void setFont(const GFXfont *font, int scale = 1);
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        Rect headerRect() const;   // the closed box
        Rect itemRect(int i) const; // row i of the open list
        int itemAt(int x, int y) const; // -1 none, -2 header, else row index

        const char *const *_items;
        uint8_t _count;
        uint8_t _selected;
        bool _open = false;
        bool _up = false;   // list opened above the box
        int16_t _rowH;      // closed height, = row height
        int _pressed = -1;  // what the finger is on (itemAt), -1 = nothing
        color_t _text = theme::Text;
        color_t _face = theme::Face;
        color_t _highlight = theme::FacePressed;
        color_t _border = theme::Border;
        const GFXfont *_font = nullptr;
        int _scale = 1;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };

    // ---------------------------------------------------------------------
    // A round pad with a knob that follows the finger, limited to the pad, and
    // springs back to the centre on release. x() and y() are -100..100, with +x to
    // the right and +y UP. The pad is the largest circle that fits in the bounds.
    class Joystick : public Widget
    {
    public:
        explicit Joystick(const Rect &r);

        int8_t x() const { return _x; }
        int8_t y() const { return _y; }
        bool active() const { return _active; }
        void setColors(color_t pad, color_t ring, color_t knob, color_t bg);
        // Fires whenever x or y changes, including the return to 0,0 on release.
        void setOnChange(ChangeCallback cb, void *user)
        {
            _cb = cb;
            _user = user;
        }

        void draw(Canvas &c) override;
        bool opaque() const override { return true; }
        bool onTouch(const TouchEvent &e) override;

    private:
        int padRadius() const;
        int knobRadius() const;
        int travel() const; // how far the knob centre can move from the pad centre
        void moveTo(int px, int py);

        int8_t _x = 0;
        int8_t _y = 0;
        int16_t _kx = 0; // knob offset from the centre, pixels
        int16_t _ky = 0;
        bool _active = false;
        color_t _pad = theme::Track;
        color_t _ring = theme::Border;
        color_t _knob = theme::Accent;
        color_t _bg = theme::Background;
        ChangeCallback _cb = nullptr;
        void *_user = nullptr;
    };
}
