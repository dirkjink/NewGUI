# ADR-012: Ported code fixes Haiku's bugs and marks every deviation

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-010 (why ported code stays close to Haiku), ADR-011 (the layer the looks are ported over),
ADR-051 (the looks ported 1:1)

## Context

NewGUI ports Haiku code with as few changes as possible, so that diffs stay readable (ADR-010). While porting,
fuzz targets and sanitizers found real bugs in that code, many of which are still in Haiku's current master:

- `Region`: a leak in `MoveFrom()` and undefined behaviour in `operator==`/`operator=` (PR #11);
- `ComplexLayouter`: six bugs, among them a read before the array and negative element sizes (PR #40);
- `BToolTip`'s `ResetWindowFrame()`: a sign error that grew a tooltip instead of shrinking it (PR #76);
- bitmap conversions reading and writing past the buffer end (PR #77).

Two approaches were tried. PR #116 copied Haiku's Flat look faithfully, including `DrawSliderBar()`'s swapped fill
colours, and asked whether that should count as a Haiku bug; PR #117 corrected it. Elsewhere, Haiku behaviour
is reproduced on purpose where it is Haiku's design rather than an error: the BeOS look draws "partially on" as
off because BeOS had no third state (PR #45); some frames do not shrink by their reported insets (PR #23).

## Decision

**Ported code fixes evident Haiku bugs and marks every deviation from the original.**

- A bug found in Haiku code is fixed in the port, explained in a comment at the spot and checked against Haiku's
  current master (PR #11, PR #40). The input that found it stays in `tests/fuzz/corpus/<Target>/` as a
  permanent regression input.
- Every deviation in a 1:1 port is marked in the code with **`NewGUI:`** (PR #22, PR #23, PR #98, PR #116). For
  controls, the class documentation also lists the differences to Haiku (PR #170 to PR #176, PR #180); a ported
  file's header names them or points to the header that does.
- **Where Haiku's code and its comments disagree, the code wins**: `tint_color()` gives 239 and 231 where
  `InterfaceDefs.h` says 240 and 232 (PR #17); `_DrawButtonFrame`'s comment says 158 where the code gives 152
  (PR #23).
- Haiku behaviour that is design, not error, stays as in Haiku and is noted where it surprises (PR #23, PR #45,
  PR #171, PR #172).

Examples of fixed or changed behaviour in ported controls: Space and Enter no longer set a `BColorControl` or
`BChannelSlider` to 0 or 1, "almost black" (PR #172, PR #173); the channel slider's mouse mapping (Haiku's "TODO:
Fix this") and `SetChannelCount()`/`GetLimits()` are fixed (PR #173); `BPictureButton` keeps its value when a
press ends outside (PR #176); `SetIcon()` relayouts itself (PR #180).

## Consequences

**Positive:**

- Users of NewGUI do not inherit known crashes, leaks and layout errors from Haiku.
- A reader can find every deviation by searching for `NewGUI:` (about 520 comments in about 110 files of `src/`
  and `include/` at the time of writing) and judge it against the original.

**Negative:**

- Each fix enlarges the diff against Haiku and must be carried when Haiku's version changes.
- Behaviour differs from Haiku in the listed places, which can surprise code ported from Haiku.

**Neutral:**

- The specification marks this AI-assisted work as not suitable as a contribution to the Haiku project
  (`AGENTS.md` in Haiku's repository).
- Recorded in PR #11, PR #17, PR #23, PR #40, PR #45, PR #76, PR #77, PR #98, PR #116, PR #117, PR #170 to PR #173,
  PR #176 and PR #180.
