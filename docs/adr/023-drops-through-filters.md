# ADR-023: Drops pass the message filters

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer  
**Related:** ADR-019 (the looper and its dispatch), ADR-078 (drag and drop between programs)

## Context

A `BMessageFilter` can inspect, change, redirect or reject a message before its handler sees it, and can be
restricted to a delivery (`BMessageDelivery::Dropped`) or a source. Finding 12 of the defect analysis of
2026-11-30: `BWindow` gave dropped messages directly to the view under the drop point, bypassing all filters. A
filter for `Dropped` never ran and could neither reject nor redirect a drop, and `CurrentMessage()` during the
drop was the platform event, not the drop. PR #236 fixed `BMessageFilter::Applies()`; drops still went around
the filters.

In Haiku, drops arrive through the queue. Options:

1. Post the drop to the queue, as Haiku does.
2. Deliver it at once, but through the same filter chain as a queued message.

## Decision

**Dropped messages pass the filters and are delivered at once** (option 2, PR #246):

- The new protected `BLooper::_DispatchNested()` delivers a message that arises while another one is being
  delivered: first through the looper's common filters, then through the target's filters, then to
  `DispatchMessage()`. Meanwhile it is `CurrentMessage()`, and `WasDelivered()` is true.
- `BWindow::_DropEvent()` (drops from other programs) and `_DragTrack()` (the application's own `DragMessage()`)
  deliver through it instead of calling `MessageReceived()` directly.
- `BWindow::DispatchMessage()` passes a dropped message unchanged to its handler, also to the window itself,
  whatever its `what`: "a drop is data … not a special case of the window".

Delivering at once rather than through the queue keeps the drop ahead of events that are already waiting, and
with it the order that `DropTest` fixes.

## Consequences

**Positive:**

- A filter for `BMessageDelivery::Dropped` can now reject or redirect a drop; common filters see every drop with
  the right target view.
- Inside the handler, `CurrentMessage()` is the drop.

**Negative:**

- Deviation from Haiku: a drop is not queued, so it is handled ahead of messages already waiting in the queue.

**Neutral:**

- A drop beside all views goes through the root view to the window.
- Recorded in PR #246, following PR #236 (finding 12 of the defect analysis).
