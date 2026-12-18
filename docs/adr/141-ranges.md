# ADR-141: One name and one rule for ranges

**Status:** Accepted  
**Date:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-138 (the failure contract), ADR-140 (setters send no message)

## Context

The API consistency analysis of 2026-12-16 (decision D6; findings 3, 23, 27, 46, 78) found two names and four
rules: `Slider` and `ChannelControl` have `set_limits()`/`get_limits()`, `Spinner`, `DecimalSpinner` and
`ScrollBar` have `set_range()` with the getters `range()` and `get_range()`. A reversed pair (`min > max`) was
ignored (`Slider::set_limits()`), refused with `invalid_argument` (`ChannelControl`), turned into 0..0
(`ScrollBar`) or accepted, which left the value outside its range (the spinners). On 2026-12-16 (PR #425) the
`Slider` constructors were made to swap a reversed pair, while `set_limits()` kept refusing it.

## Decision

- **One name:** `set_range(min, max)` and `range()`, which returns the pair; `ChannelControl` keeps its
  per-channel variants under the same name (`set_range_for()`, `range_for()`).
- **One rule for `min > max`:** a constructor, which cannot fail, swaps the pair; a setter refuses it and keeps the
  old range (a programming error under ADR-138 for the `void` setters; `invalid_argument` where the setter already
  returns `std::expected`). NaN is refused the same way.
- After a range changes, the value is clamped into it and the control drawn anew, without a message (ADR-140).
- **Exception, `ScrollBar`:** its range is "how far the content reaches past the visible part", and callers compute
  the maximum as content size minus visible size, which is negative whenever everything fits. As in Haiku,
  `set_range()` and the constructors take `min > max` as "nothing to scroll" and make the range 0 .. 0, documented
  as a value normalized to its domain (ADR-138); refusing it would keep a stale range (API consistency finding 46,
  2026-12-17).

## Consequences

**Positive:**

- One spelling, one result type and one behavior for every control with a range.

**Negative:**

- **source** for the renamed functions; **behavior** for the spinners and `ScrollBar`, which accepted or changed a
  reversed pair.
