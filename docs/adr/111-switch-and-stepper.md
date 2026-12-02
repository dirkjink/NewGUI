# ADR-111: A switch control and the stepper

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-110 (sizes and parts of controls from the look), ADR-050 (the ControlLook interface the methods
join)

## Context

A macOS look needs controls and sizes Haiku's toolkit does not have:

- **An on/off switch** (NSSwitch): a capsule with a knob. Haiku has check boxes only.
- **A stepper** (NSStepper): two halves stacked, beside a number field. Haiku's spinner (`BSpinner`,
  `BDecimalSpinner`) puts two small buttons side by side inside the field's row.
- **Sizes:** check boxes and radio buttons 16 points, the slider's thumb 20 × 16, at macOS's font of 13 points; Haiku
  derives the boxes from the font's ascent and fixes the thumb at 18 × (bar + 8).

The options for the switch were a new control, or an option of `BCheckBox` a look could draw as a switch; for the
stepper, the spinner's buttons stacked when the look asks for it, a new `BStepper` control, or only other drawing of
the two buttons.

## Decision

**A new control `BSwitch`, the spinner's buttons as a stepper on the look's request, and the sizes from the look.**

```cpp
class ControlLook {                   // interface version 8
    virtual std::optional<gfx::Size> SliderThumbSize(const TextSystem&, BOrientation) const;  // nullopt
    virtual gfx::Size SwitchSize(const TextSystem&) const;              // line + 2 high, twice as wide
    virtual void DrawSwitch(DrawContext&, gfx::Rect&, const gfx::Color&, ControlStateFlags) const;
    virtual bool HasStepper() const;                                     // false
    virtual void DrawStepperButton(DrawContext&, gfx::Rect&, const gfx::Color&, ControlStateFlags,
                                   ArrowDirection) const;
};
enum class ControlKind { …, CheckBox, RadioButton };                     // the side of the box
```

- `BSwitch` (NewGUI only) is a `BControl` on or off, switched by a click, Enter or space as `BCheckBox`, its label
  beside it; accessible role `Switch`. Without a switch of its own a look draws a slider's bar with its thumb at the
  end (`DrawSwitch()`'s default), so Haiku's looks show a fitting switch.
- With `HasStepper()` the spinner's buttons are one button wide, the increment above the decrement, and drawn by
  `DrawStepperButton()`; the field leaves room for one button instead of two.
- The box of a check box or radio button is the look's side when it gives one; the slider's block thumb its size,
  centered on the bar, the bar inset by half its width at the ends.

Recorded in specification 18.14 and 18.2.

## Consequences

**Positive:**

- A macOS look gets switches, steppers and macOS's sizes; applications use `BSwitch` where macOS has a switch.
- Haiku's looks and every existing control are unchanged.

**Negative:**

- `BSwitch` is not Haiku API; an application written for Haiku does not use it.
- Plugins built for interface version 7 are refused (L12) and must be rebuilt.

**Neutral:**

- A check-box option would have kept the API smaller but made a control that is a check box in its API and a switch
  on screen; a separate `BStepper` would duplicate the spinner's behaviour.
