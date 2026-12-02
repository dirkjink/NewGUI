# ADR-062: Layout engine with exact bounds

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-030 (sizes as pixel counts), ADR-050 (the look that supplies the spacing), ADR-012 (marked
deviations in ported code), ADR-091 (the fuzz targets that found the defects)

## Context

NewGUI ports Haiku's layout engine: the layouters in `src/kits/interface/layouter/` (`SimpleLayouter`,
`ComplexLayouter` with `LayoutOptimizer`, `CollapsingLayouter`, `OneElementLayouter`) and the group and grid
layouts built on them. Two questions came up while porting:

1. The fuzz target `Layouter` found six defects in Haiku's `ComplexLayouter`, checked against Haiku's current
   master. Among them: an off-by-one in `Constraint::IsSatisfied` that reads before the array, lost prefix-sum
   bounds (a minimum of 111 instead of 285), minima left raised after relaxing contradictory maxima (610 instead
   of 400, elements of −71 pixels), and constraints dropped as "redundant" that the optimizer then violated.
   Defects 2 and 3 sit in Haiku's bound propagation (`_ValidateLayout`, `_ApplyMaxConstraint`,
   `_PropagateChanges…`, about 250 lines).
2. Haiku resolves the spacing constants (`B_USE_DEFAULT_SPACING` …) to pixels when they are set, so later
   changes of look or font do not reach existing layouts.

## Decision

The layouters are ported internally (`src/layout/`, namespace `ngui::layout`), with sizes as pixel counts, and
two parts are replaced:

- **Exact bounds in `ComplexLayouter`** (PR #40): the constraints are difference constraints on prefix sums, so
  their tightest bounds are shortest paths, computed incrementally in O(n²) per constraint. Contradictory maxima
  are relaxed as in Haiku, in the same order and each only as far as needed. "Wo Haikus Propagation stimmt,
  kommen dieselben Grenzen heraus." Each element also gets an explicit 0 ≤ xᵢ ≤ unlimited constraint.
- **Lazy spacing constants** (PR #42): `kUseDefaultSpacing`, `kUseItemSpacing`, `kUseHalfItemSpacing`,
  `kUseWindowInsets`, `kUseSmallSpacing`, `kUseCornerSpacing`, `kUseBigSpacing` and `kUseBorderSpacing` stay
  stored as constants and are resolved by `BLayoutUtils::ComposeSpacing()` when used, with the current look and
  `TextSystem::Default()`. "Ändern sich Look oder Schrift, folgen die Abstände so mit dem nächsten
  InvalidateLayout(true) (Regel L11)." `BSpaceLayoutItem` resolves them as well.

The remaining defects are fixed in place and described in `ComplexLayouter.cpp`; the group and grid layouts carry
further marked corrections (e.g. `BGridLayout::ItemAt()` returned the placeholder pointer `0x1` for the extra
cells of a spanning item; an unset column maximum acted as a minimum).

## Consequences

**Positive:**

- Layouts never produce negative sizes or minima that are too small; the fuzz targets `Layouter` and
  `GridLayout` check this continuously.
- Spacing follows look and font changes without rebuilding layouts.

**Negative:**

- About 250 lines of Haiku's bound propagation are replaced by NewGUI's own algorithm rather than ported.
- Where Haiku's results were wrong, NewGUI lays out differently from Haiku.

**Neutral:**

- `CompoundLayouter` objects are shared through `std::shared_ptr` instead of `BReferenceable`.
- PR #42 announced that windows with a look of their own would resolve the constants with that look. As of
  this writing, `BLayoutUtils::ComposeSpacing(float)` still uses the process-wide `LookRegistry::DefaultLook()`.
- Recorded in PR #40 and PR #42.
