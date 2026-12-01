# Architecture Decision Records — NewGUI

This directory holds the Architecture Decision Records of **NewGUI**. Every record follows the shape in
[ADR-FORMAT.md](ADR-FORMAT.md). ADRs are numbered `NNN-short-kebab-slug.md`; the number is never reused. The
**code is authoritative** — where an ADR and the code disagree, the code wins and the ADR is corrected.

The first records come from the defect analysis of 2026-11-30 (`docs/assessment/`): the decisions taken while
fixing its findings and answering its open questions. Read the cluster you are touching.

## Index by topic

### Threads and the end of the application

- [ADR-002](002-locker-waits-serve-main-thread-work.md) — Waits on the main thread serve the platform's work
  (Accepted)
- [ADR-003](003-platform-calls-safe-at-any-time.md) — Platform calls from any thread are safe at any time
  (Accepted)
- [ADR-004](004-application-ends-all-looper-threads.md) — BApplication ends all looper threads before Run()
  returns (Accepted)

### Input from outside the application

- [ADR-001](001-plutovg-overlay-port.md) — Overlay port for plutovg (Accepted)
- [ADR-008](008-same-user-peers-are-bounded.md) — Bounded allocations for same-user peers (Accepted)

### Views, menus and windows

- [ADR-005](005-popup-go-with-supermenu.md) — Go() on a pop-up menu that has a supermenu (Accepted)
- [ADR-006](006-assistive-technology-text-counts-as-typing.md) — Text from assistive technology counts as typing
  (Accepted)
- [ADR-007](007-window-content-size-never-negative.md) — A window's content size is never negative (Accepted)

## Obsolete (superseded)

None yet.

## Notes

ADRs are written in English, as the format guide asks; the other project documents are in German
(`CONVENTIONS.md`).
