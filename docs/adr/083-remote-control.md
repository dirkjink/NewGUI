# ADR-083: Remote control over a local socket

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-082 (the scripting protocol it carries), ADR-008 (the size limits of its frames),
ADR-084 (the same consent pattern for recording), ADR-154 (the library it is in)

## Context

Scripting becomes useful for automation, demonstrations and outside tests when another process can send the
messages. A transport that accepts control messages is an attack surface. Rule T4 of the specification (20.7,
2026-11-22): the transport is **off by default**, active only after explicit enabling, listens only locally, must
never be reachable over the network, and its socket is accessible only to the user running the application.

Alternatives recorded:

1. **Unix-domain sockets plus Named Pipes on Windows** (spec 20.7 names both) — not chosen: with `AF_UNIX` on all
   platforms there is one implementation instead of two (PR #104).
2. **T4 enabling alone** (spec, open point 14) — rejected on 2026-11-28: the application checks the peer's user on
   Linux and macOS but not on Windows, and a directory passed to `EnableRemoteControl(dir)` is checked nowhere.
3. **An additional token per connection** — chosen.

## Decision

### Transport (PR #104)

- `AF_UNIX` sockets everywhere (on Windows through Winsock, from Windows 10 1803). A frame is a uint32 length
  (little endian, at most 16 MiB) followed by a flattened `BMessage`; every request gets one reply frame.
- Enabled only by `BApplication::EnableRemoteControl()` or `NGUI_REMOTE_CONTROL=1`; `DisableRemoteControl()` removes
  the socket.
- Directory `$XDG_RUNTIME_DIR/ngui`, else `/tmp/ngui-<uid>`, mode 0700; a directory owned by another user or open to
  others is refused. Windows: `%LOCALAPPDATA%\ngui\remote`. The socket is created with mode 0600; on Linux and macOS
  the peer's user ID is checked (`SO_PEERCRED`, `getpeereid()`).
- Only scripting commands pass (`kGetProperty` … `kGetSupportedSuites`); others, such as `kQuitRequested`, get
  `NotSupported`. A thread forwards requests to the application with 10 s for the reply.
- **One connection at a time:** remote control is a tool for a person or a test, not a server for many.
- `remote::ListApplications()` derives the applications from the socket names (signature and PID).

### Token (PR #164)

On enabling, the application writes 32 random bytes as 64 hex digits to `remote::TokenPath()` next to the socket:
`getentropy()`, created exclusively, without following links, mode 0600; on Windows `BCryptGenRandom()`,
`CREATE_NEW` and a non-inherited access list with only the user. The first request of a connection must be
`kRemoteHello` with the token (answered by `kRemoteWelcome`), otherwise the connection closes without a reply. The
comparison takes the same time however much of the token matches. `remote::Client::Connect()` reads the token
itself.

### Tool (PR #105)

`ngui-hey` speaks the grammar of Haiku's `hey` (ported from `src/bin/hey.cpp`, public domain), without `quit`,
`save`, `load`, own `'what'` codes, `let … do` and `file()`.

## Consequences

**Positive:**

- Off unless asked for, local only, and authenticated by a secret only the user can read, on every system and in any
  directory.

**Negative:**

- Processes of the same user can read the token and control the application. This is intended: on Haiku every
  process may.
- One connection at a time; Windows needs 10 version 1803 or later; `ngui::remote` links `ws2_32`, `bcrypt` and
  `advapi32` there (until ADR-154 the core did).

**Neutral:**

- Spec 20.7 described the transport as "Unix domain socket or named pipe" until PR #271 (2026-12-02) corrected it to
  `AF_UNIX` on all platforms, as the code does.
- The hello frame is capped at 64 KiB before authentication (ADR-008).
- Recorded in spec 20.7 (T4) and section 24 point 14, PR #104, PR #105, PR #164 and `SECURITY.md`.
