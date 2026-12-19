# ADR-027: DisplayList binary format as trust boundary

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-025 (the list this format serialises), ADR-036 (the image handles a deserialised list holds),
ADR-038 (the Extended opcodes and glyph-run flags), ADR-091 (fuzzing that guards the boundary), ADR-113 (the
rounded rectangles of a clip, format version 2)

## Context

A DisplayList is serialised for snapshots in tests and is meant to be usable for remote rendering (specification
11.3). Bytes that come back through `Deserialize` may be foreign data. The binary form therefore has to be
deterministic across compilers, and the reader has to reject anything a backend could not draw safely.

The sources record no alternatives.

## Decision

The binary form follows specification 11.2 and is **canonical, padding-free and validated on reading** (PR #13):

- **Layout:** a header (`magic`, `version`, bounds, op and clip counts), a deduplicated clip table of canonical
  rectangle lists from `Region` (consecutive operations with the same clip share an entry), an op stream and the
  resources. Each op has a 12-byte header and a payload:

  ```cpp
  struct OpHeader { uint16_t opcode; uint16_t flags; uint32_t size; uint32_t clipIndex; };
  ```

- **No padding:** records contain only 4-byte fields or groups of four bytes, with sizes fixed by `static_assert`, so
  the layout is the same on GCC, Clang and MSVC. `Paint` is stored as `PaintRecord`, because `std::optional` has no
  fixed layout.
- **No field wider than 4 bytes, no type with a constructor of its own:** the list reads a record and the arrays
  behind it in place, in a byte buffer where every operation starts at a multiple of 4. So a record and an array
  element must not need an alignment above 4 and must be trivially copyable with a trivial copy constructor (the
  bytes written with `memcpy` are the object). A `static_assert` per record and element type checks both; a 64-bit field would have to be stored
  as two 32-bit halves.
- **Canonical:** little endian, versioned (`DisplayList::version`, at first `kVersion = 1`, since ADR-113 2: each
  clip table entry has its rounded rectangles after the rectangles; version 1 is no longer read), reserved fields
  0, resources in order of first use; `Serialize(Deserialize(x)) == x`.
- **`Deserialize` is the boundary for foreign data:** it checks magic, version, lengths without overflow, clip
  indices, canonical clips, finite coordinates, valid paints and enum values, reserved fields and reserved `flags`
  of 0, glyph-run lengths and cluster order, resource lists, child order, a depth limit of 64
  (`DisplayList::max_depth`, at first `kMaxDepth`) and the number of operations the list draws
  (`DisplayList::max_drawn_op_count`).
  Unknown opcodes are kept and skipped by `size`, with whatever `flags` and payload they have: the rules for a
  payload and for `flags` belong to the opcode, and a reader that does not know the opcode cannot apply them.
- **The Canvas rejects what `Deserialize` would reject** (PR #14), with two differences that are part of the
  rule: the Canvas records no unknown opcode, and it does not count what a list draws
  (`max_drawn_op_count` bounds foreign data, not a program's own drawing). The fuzz target `Canvas` checks that
  every recorded list is accepted by `Deserialize` and serialised back byte-identically; the fuzz target
  `DisplayList` feeds arbitrary bytes to `Deserialize`.
- **One nesting limit, kept by the two producers:** `DisplayList::max_depth` (64) is how many levels of `DrawList`
  lie below a list at most. A list is made only by the Canvas or by `Deserialize`; `Canvas::DrawList()` drops a
  child that would exceed the limit and counts it as a discarded operation, `Deserialize` rejects such data. So
  no list nests deeper, and whatever walks a list and recurses per level (the Skia and Blend2D backends, the text
  and JSON dumps, the SVG export) uses this one constant and none of its own. The limit bounds the stack: every
  level is a recursion in each of them, and `Deserialize` meets foreign data on whatever thread calls it.
- **Where the rules live:** the format (opcodes, record layouts and their `static_assert`s) and its limits
  (`version`, `max_depth`, `max_drawn_op_count`) in `libngui/gfx/display_list.hpp`; the checks on foreign bytes in
  `DisplayList::deserialize()` (`display_list.cpp`); the checks on recorded calls in the Canvas (`canvas.cpp`).
  Consumers of a list hold no rules.
- **Extensions without a format change:** `FillPath` (14) and `StrokePath` (15) are Extended opcodes (PR #79);
  `flags` of `DrawGlyphRun` carry the quarter turn in bits 0–1 and the false-bold width in 1/16 pixel in bits 2–15
  (PR #177, PR #193). All other opcodes keep `flags` at 0, and `Deserialize` rejects any other value for the
  opcodes it knows: the bits stay free for a later use, and the form stays canonical.

## Consequences

**Positive:**

- The same list gives the same bytes on every compiler; snapshots and fuzz corpora are portable.
- Canvas and reader share one set of rules, enforced by fuzzing. The first fuzz run found `Deserialize` sizing a
  vector from an unchecked `childCount` (16 GB for a value near 2^32), now checked without allocating.

**Negative:**

- Validation is linear in the size of the list and runs on every `Deserialize`.
- The rules exist twice (Canvas and reader) and must change together. The nesting limit had drifted into five
  places with two values before it became one constant (History).

**Neutral:**

- Recorded in specification sections 11.2 and 11.3, PR #13, PR #14, PR #79, PR #177 and PR #193.

## History

- PR #177 (2026-11-29) put the quarter turn into the reserved `flags`, and `Deserialize` rejected values above 3.
  PR #193 (2026-11-29) added the false-bold width to the same field, and `Deserialize` no longer rejects flags
  above 3.
- 2026-12-19: one nesting limit. `Deserialize` and the SVG export stopped at 64 levels, the two backends and the
  dumps at 256, and the Canvas recorded any depth: a list could be drawn but neither read back nor exported,
  against "the Canvas rejects what `Deserialize` would reject". `DisplayList::max_depth`, 64 as decided here, now
  holds for all of them, the Canvas refuses a deeper child, and the per-file constants are gone. A view tree
  nested deeper than about 60 views, which the backends drew down to level 256, loses its innermost views; the
  Canvas counts them as discarded operations. This document had also still named format version 1.
- 2026-12-19: `Deserialize` rejects `flags` other than 0 on every opcode it knows except `DrawGlyphRun`. The rule
  "all other opcodes keep `flags` at 0" had been written here and in specification 11.2 but was checked nowhere;
  the Canvas has always written 0.
