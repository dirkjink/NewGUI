# ADR-139: Indices stay `std::int32_t`, -1 says "none"

**Status:** Accepted  
**Date:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-015 (types in signatures), ADR-138 (indices out of range), ADR-009 (the break with Haiku's API
this decision does not extend)

## Context

The API consistency analysis of 2026-12-16 (decision D4, finding 58) counted 187 parameters `std::int32_t index`,
29 `row` and 29 `column`, against 2 `std::size_t index` and 11 `std::size_t from` (all byte offsets in
`text/text_layout.hpp`), and 22 documented places where -1 means "none". `CONVENTION.md` section 6 asks for
`std::size_t` for indices and `std::optional` for expected absence.

The alternatives were to keep `std::int32_t` and -1 as a documented exception, or to change about 250 parameters
and 22 sentinels, the largest source and ABI break of the analysis.

## Decision

- **Item indices are `std::int32_t`**, as in the ported classes (lists, menus, layouts, tabs, columns). -1 means
  "none" in results and "the end" or "none" in parameters, as each function documents.
- **Byte offsets into text are `std::size_t`**, as `TextLayout` has them.
- **`std::optional` where -1 is a legal value**: `ChannelControl::value_for()` (limits may be negative) and the
  fields of `AccessibleInfo`, which mixed 0, -1 and `std::optional` in one structure.
- `CONVENTION.md` records the exception in section N1.

## Consequences

**Positive:**

- No break for the 250 parameters; ported code keeps Haiku's index arithmetic.

**Negative:**

- Two index types remain (items and byte offsets), and -1 stays a sentinel that a caller has to check.

**Neutral:**

- **source** only for `value_for()` and `AccessibleInfo`.
