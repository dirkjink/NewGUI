# ADR-137: `[[nodiscard]]` on results that report failure or hand over ownership

**Status:** Accepted  
**Date:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-015 (`std::expected` as the error type), ADR-097 (the warning-free build that turns the
attribute's warnings into errors), ADR-138 (which failures are reported at all)

## Context

The API consistency analysis of 2026-12-16 (`docs/assessment/API_CONSISTENCY-2026-12-16T15-02-14.md`, finding 77,
decision D1) found the attribute applied at random: 56 of 405 `std::expected` results carried it, two of four
`Messenger::send_message()` overloads, the base `TextSystem::add_font()` but not its override, none in
`window.hpp` against 54 in `view.hpp`. The pattern followed clang-tidy's `modernize-use-nodiscard` heuristic, not
the meaning of the result. Three places disagreed:

- `.clang-tidy` said the API deliberately declares no `[[nodiscard]]` on `std::expected`, "as Haiku discards a
  `status_t`";
- `CONVENTION.md` section 6 asked for it on "functions whose result must not be ignored (error codes, factory
  functions)";
- MSVC already warns for every discarded `std::expected` (C4834), GCC and Clang only for the 56 marked ones,
  because libstdc++ does not mark `std::expected` itself.

The alternatives were the attribute on every such result, or on none (removing the 56 and changing the
convention).

## Decision

**Every function of the public API declares `[[nodiscard]]` when its result reports failure or hands over
ownership.** That is a result of type:

- `std::expected<T, ngui::Error>`, `void` included;
- `std::unique_ptr<T>` (a factory, a `remove_*()` or `take_*()`, a setter that gives the old object back);
- `std::optional<T>` and plain values of lookups and getters (as `modernize-use-nodiscard` already asks).

A caller that ignores a result on purpose writes `(void)`. The `.clang-tidy` comment against the attribute goes;
`bugprone-unused-return-value` keeps checking the standard library's results. Virtual functions carry the
attribute on the base and on every override. Overrides in test doubles (stub looks, fake platforms) are not part of
the public API and need no attribute (2026-12-23); tests call them through the base, which has it.

## Consequences

**Positive:**

- GCC and Clang warn where MSVC already did: a lost error or a leaked object shows on every compiler.
- The convention, `.clang-tidy` and the headers say the same.

**Negative:**

- **warnings** class: every caller that ignores such a result gets a warning, and with `-Werror` an error,
  NewGUI's own demo, tests and programs included. Haiku-style code that discarded a `status_t`
  (`message.add_string(...)`) needs `(void)`.

**Neutral:**

- Results of type `bool` that only answer a question keep the attribute through `modernize-use-nodiscard`;
  `bool` results that report failure follow ADR-138.
