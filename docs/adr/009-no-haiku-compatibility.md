# ADR-009: No source or binary compatibility with Haiku

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-010 (the Haiku names kept until release), ADR-011 (the one place where Haiku semantics are kept),
ADR-015 (the API style that replaces Haiku's), ADR-017 (what of Haiku's API is dropped or kept)

## Context

NewGUI brings Haiku's Interface Kit (loopers, windows, a retained view tree, constraint layout, exchangeable
control looks) to Linux, Windows and macOS. Haiku's API is the BeAPI of the 1990s: inclusive `BRect`, `status_t`
error codes, raw pointers with implicit ownership, `B_` constants, archiving, `_Reserved` slots and `Perform()`
hooks for binary compatibility, and loopers that any thread may lock and change.

The question was how close to stay to that API:

1. **Source compatibility with the BeAPI**, so that Haiku programs compile unchanged.
2. **Conceptual closeness only**: the same class split, hooks, method names and algorithms, with a modern C++ API.

The size estimate (`toolkit-gesamtumfang.md` section 10, 2026-11-22) put the saving of source compatibility at
about 10–20 % of the toolkit's effort, only about 6–12 % of the whole, with a code size "about the same, rather
higher". Conceptual closeness was estimated to get "about half the saving of source compatibility, without its
disadvantages".

## Decision

**Neither source nor binary compatibility with BeAPI or Haiku is a goal** (principle K1 of the specification,
draft 0.6; option 2). The public API is a modern C++23 API under the MIT license in namespace `ngui`:

- half-open rectangles, typed enumerations (`enum class`), `std::expected` instead of `status_t`, ownership
  through smart pointers;
- no archiving, no `_Reserved` slots, no `Perform` hooks;
- across window boundaries only messages, no locking from outside.

**Conceptual closeness** stays: class split, hooks (`AttachedToWindow`, `Draw`, `MouseDown`, `FrameResized` …),
well-chosen method names (`Frame()`, `Bounds()`, `Invalidate()`) and algorithms follow Haiku, so that Haiku code
can be transferred method by method without a compatibility promise.

**Compatibility exists only internally and where it carries the 1:1 ports of Haiku's drawing code**, through the
internal compatibility layer (ADR-011). Code taken over literally (layout engine, region, control looks) keeps
its MIT notices (ADR-013).

**Stability:** from version 1.0, Semantic Versioning applies to the source API. A stable ABI is not promised.

## Consequences

**Positive:**

- The API can use the C++ standard library and make errors and ownership visible in signatures (ADR-015).
- Haiku's algorithms and much of its code remain usable; fixes from Haiku can still be taken over.

**Negative:**

- Haiku programs do not compile unchanged; porting one means changing, among other things, every place where
  loopers and windows are created and ended (ADR-019) and every inclusive rectangle calculation.
- No stable ABI: look plugins must be built with the same compiler, standard library and major toolkit
  version, which the loader checks through a build key (specification 18.6, ADR-052).

**Neutral:**

- Some parts exist only to make porting Haiku programs easier (placeholders, legacy formats); the feature
  overview lists them in section 25.2 (ADR-017).
- Recorded in the specification, section 1 (principle K1, draft 0.6 of 2026-11-22), `toolkit-gesamtumfang.md`
  sections 2 and 10 (removed from the repository on 2026-11-30), and `CONVENTIONS.md` section 3.
