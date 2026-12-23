# ADR-127: Color well

**Status:** Accepted  
**Date:** 2026-12-05  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-111 (switch and stepper), specification 18.19

## Context

macOS shows a color as a color well (`NSColorWell`), in three styles: in a frame, only the color, and with a button
beside it; a click opens a picker. The macOS look measured all three (`colorwell-*` in its reference images). Haiku
has no such control: `BColorControl` is a whole picker (ramps or the 256-color palette and fields), far too large to
stand where a color is only shown. NewGUI has no system color panel to open either.

## Decision

**NewGUI gets `BColorWell`; its picker is Haiku's `BColorControl` in a popup.**

```cpp
enum class ColorWellStyle { Default, Minimal, Expanded };

class BColorWell : public BControl {                       // NewGUI
    void SetColor(const gfx::Color&);  gfx::Color Color() const;   // the value as BColorControl's
    void SetStyle(ColorWellStyle);     ColorWellStyle Style() const;
    void OpenPicker();  void ClosePicker();  bool IsPickerOpen() const;  BColorControl* Picker() const;
};

class ControlLook {                                                                        // interface version 21
    virtual gfx::Size ColorWellSize(const TextSystem&, ColorWellStyle) const;
    virtual void      DrawColorWell(DrawContext&, gfx::Rect, const gfx::Color& base, const gfx::Color& color,
                                    ColorWellStyle, ControlStateFlags) const;
};
```

- **Picker:** a popup of the window (`BWindow::OpenPopup()`) below the well, with a `BColorControl` that sends each
  color to the well; the well takes it and sends its modification message, so the application can follow the choice
  as it is made. The well's own message goes out once, when the picker closes with another color than it opened with
  (ADR-140; until 2026-12-17 the well invoked it on every change).
  Keys reach the popup's focused view through the window, so the control's fields take numbers. Enter goes to that
  view too, not to the window's default button: in Haiku the popup would be a window of its own, without one.
- **Closing:** a popup has no closing of its own. While its picker is open the well hears every press of the window
  and its popups (`SetEventMask(Pointer)`): outside the picker one closes it, on the well one closes it without
  reopening. Escape, the window's deactivation, disabling and detaching close it too. The picker tells the well when
  it goes, however the popup closes.
- **Value:** as `BColorControl`'s, so that the two exchange it unchanged.
- **Look:** a size and a drawing per style; the defaults draw Haiku's buttons with the color, so every look shows a
  well.

## Consequences

**Positive:**

- Applications can show and choose a color in the space of a button; the macOS look can draw macOS's well.
- Haiku's looks draw it as a button, without changes to them.

**Negative:**

- Plugins built for interface version 20 are refused (L12) and must be rebuilt.
- The picker is Haiku's, not macOS's color panel; there is no shared panel for several wells.

**Neutral:**

- Alpha is not chosen: `BColorControl` has none; the well shows its color opaque.
