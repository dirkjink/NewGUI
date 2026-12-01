# ADR-021: BMessage: own canonical format, values not references

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-019 (messages between threads), ADR-008 (size limits on flattened messages from peers),
ADR-027 (the DisplayList format with the same stance), ADR-083 (remote control, which sends flattened messages)

## Context

`BMessage` is how all parts of the toolkit talk to each other: between handlers, between threads (ADR-019), to
scripting, and as flattened bytes over the remote-control socket and in recordings. Haiku's message carries
typed fields and has its own flattened format. Two questions needed an answer:

- **Semantics:** when a message is stored in another or sent to another thread, does it share data with its
  original?
- **Bytes:** adopt Haiku's flattened format, or define one that NewGUI controls.

The alternative was Haiku's flattened format, which was not adopted; the sources give no further comparison.

## Decision

**Haiku's method families stay; the semantics are values and the format is NewGUI's own** (PR #28):

- `Add…`, `Find…`, `Get…` (with default), `Replace…`, `Has…` for all built-in types, so ported code stays close.
  Errors are `std::expected` mapped one to one from Haiku's codes. `FourCharCode("LONG")` replaces Haiku's
  multi-character literals (GCC's `-Wmultichar`). `Color` has its own type code `RGBF` (four floats, ADR-010).
- **Values:** nested messages are copies; changing the original afterwards leaves the stored one unchanged,
  "which matters between threads". `AddData` accepts only custom types; built-in types have only their typed
  methods, "otherwise there would be two representations of the same value".
- **Format:** documented in `src/Message.cpp`, version 1, little-endian:

```text
"NGMS" u8 version  u32 what  u32 fieldCount
per field: u32 nameLength, name, u32 type, u32 itemCount (>= 1), items
```

- **Canonical:** fields in insertion order, floats as IEEE bits (−0.0 and NaN survive), so "equal messages give
  equal bytes".
- **Robust reading:** every length and count is checked against the rest of the input before allocating; nesting
  is limited to 64 levels (`OutOfRange`); a bool must be 0 or 1; duplicate names and trailing bytes are
  `BadData`. The fuzz target `Message` checks that an accepted input is its own serialization.
- **What points into the process is not flattened:** pointers and `BMessenger` fields (`'MSNG'`) give
  `NotSupported`; flat data that claims a messenger field is `BadData` (PR #195). A reply's copy of the message it
  answers, `Previous()`, is kept beside the fields instead of Haiku's `"_previous_"` field, so it is not
  flattened with the reply, "important for the answers of remote control, which go over a socket" (PR #203).
  `IsSourceRemote()` marks messages that came through remote control (PR #203).

## Consequences

**Positive:**

- Byte-exact comparisons: equal messages have equal bytes, and an accepted input re-flattens to itself.
- Flattened input from outside cannot make the reader allocate beyond what the input holds or recurse without
  bound.

**Negative:**

- Flattened messages cannot be exchanged with Haiku programs.
- Copies cost more than shared references for large nested messages.
- Messages that carry pointers or messengers cannot be flattened, e.g. for remote control or files.

**Neutral:**

- `BMessenger::HashValue()` hashes a fixed serial number of the port, so it stays the same after the looper
  ends; a hash over the pointer was rejected for that reason (PR #203).
- Recorded in PR #28, PR #195 and PR #203.
