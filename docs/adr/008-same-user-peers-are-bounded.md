# ADR-008: Bounded allocations for same-user peers

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer  
**Related:** ADR-001 (the same stance on untrusted icon content)

## Context

Two of NewGUI's interfaces take data from other processes of the same user:

- **Remote control** listens on a local socket. A client must send `kRemoteHello` with the token before anything
  else; until then it is unauthenticated. The hello frame was read with the general frame limit of 16 MiB.
- **X11 drag and drop** receives the dropped data from the source client, either in one property (capped at
  64 MiB, though data over the cap was delivered silently cut short) or incrementally (INCR), without any limit.

Open question Q21 of the defect analysis: are same-user peers in the protection scope? A hello announcing 1 MiB
made the server allocate it and wait 5 s for a body that never came, blocking the single-connection server for
everyone; an INCR source could make the application allocate without bound.

Options:

1. **Yes, cap them:** same-user peers do not get to make NewGUI allocate what they like.
2. **No, trusted:** a process of the same user could do worse anyway; state it in `SECURITY.md`.

## Decision

Same-user peers **are in scope, and their allocations are capped** (option 1):

| Interface | Limit | Beyond it |
|---|---|---|
| Remote hello (before authentication) | 64 KiB (`kMaxHelloSize`) | refused before allocating; the connection closes without an answer |
| Remote frames after authentication | 16 MiB (unchanged) | refused as before |
| X11 drop data, per type, in one piece or INCR | 64 MiB (`kMaxDropData`) | the type is left out of the drop |

For INCR beyond the cap, NewGUI frees what it received and keeps taking and discarding pieces until the source
sends its empty one, so the source ends its transfer properly. Where a read does not take a whole property,
NewGUI deletes it explicitly, since `XGetWindowProperty` deletes only what it read completely.

`SECURITY.md` states the limits.

## Consequences

**Positive:**

- A peer can no longer make the application allocate without bound, nor hold the remote server for 5 s with an
  oversize hello.
- One limit per interface, documented where security reports look.

**Negative:**

- **Behaviour change:** X11 drop data over 64 MiB of one type is now left out; the direct path used to deliver it
  cut short.

**Neutral:**

- Remaining, outside this decision: a small, incomplete hello can still occupy the remote server for up to 5 s;
  an X source that never ends INCR keeps the target discarding (bounded memory, no timeout).
- Implemented in PR #263.
