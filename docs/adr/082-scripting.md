# ADR-082: Haiku's scripting protocol in the core

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-083 (the remote transport built on it), ADR-021 (message format), ADR-019 (messengers instead
of pointers), ADR-067 (hidden text is not readable by scripting)

## Context

On Haiku every running application can be queried and controlled through messages: commands such as
`B_GET_PROPERTY` and `B_SET_PROPERTY`, a chain of specifiers that addresses the target ("`Value` of View `volume`
of Window `Settings`"), property tables (`BPropertyInfo`) and `ResolveSpecifier()`, with the `hey` tool on the
command line. The scope estimate counts scripting, with archiving and ABI functions, among the parts not carried
over into the classes, and brings it back bundled as module M25 of the specification. The canvas specification
(20.7) adopts the protocol for the test kit and remote control.

The sources record no alternative to porting the protocol. Overview 20.1 states that NewGUI has no embedded
scripting language such as Lua or Python.

## Decision

Haiku's scripting protocol is **ported into the core** from `Message.cpp`, `PropertyInfo.cpp`, `Handler.cpp` and
`Looper.cpp` (Haiku commit b1d497bb69, PR #102), and the toolkit classes answer Haiku's standard properties
(PR #103).

- **Messages:** `AddSpecifier()` (direct, index, range, name, own forms), `GetCurrentSpecifier()` returning a
  `BSpecifier` instead of four out-parameters, `PopSpecifier()`; commands `kGetProperty` … `kGetSupportedSuites` and
  `kMessageNotUnderstood`; new `ErrorCode::BadScriptSyntax`.
- **`BPropertyInfo`** takes `std::vector` tables; `FindMatch()` follows Haiku's `FindCommand()`/`FindSpecifier()`
  exactly.
- **Resolution:** `ResolveSpecifier()` and `GetSupportedSuites()` are virtual; the looper resolves specifiers before
  dispatch, handler by handler, like Haiku's `resolve_specifier()`.
- **Replies:** the `"error"` field is 0 on success, otherwise error code + 1.
- **Application to window:** `BMessenger::ForwardMessage()` forwards the delivered message with its pending reply;
  the application finds a window by title through the process's window list, without touching the window from its
  own thread.
- **Standard properties** of `BApplication`, `BWindow`, `BView`, `BControl`, `BTextControl` and `BListView`, each
  with its suite. `Enabled` exists only on controls, as in Haiku; `Name` on views is new, as the specification asks.
- **Omitted on purpose:** the properties `Messenger`, `Handlers`, `Loopers`, `Windows` and `Shelf`. A `BMessenger`
  cannot be flattened and is of no use to a remote tool. Hence `kGetProperty` without a specifier is "not
  understood", where Haiku answers with the messenger.
- Flattened messages do not carry the current specifier index; a read message starts at its last specifier.

## Consequences

**Positive:**

- Any NewGUI application is scriptable without code of its own; own classes add properties with `BPropertyInfo`.
- The protocol is the base for remote control and `ngui-hey` (ADR-083).
- Later controls answer properties that Haiku only lists (PRs #171, #173).

**Negative:**

- Deviations from Haiku: no messenger-valued properties, a different `"error"` encoding, `get` without specifier not
  understood. At the time of PR #103, `MenuBar`, `Look`, `Feel`, `Flags`, `Workspaces`, `Minimize`, `TabFrame` and
  the properties of `BTextView` were not yet ported.

**Neutral:**

- Recorded in spec 20.7, overview chapter 20, PR #102 and PR #103.
