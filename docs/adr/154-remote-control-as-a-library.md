# ADR-154: Remote control and recording are a library of their own

**Status:** Accepted  
**Date:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-016 (replaceable defaults), ADR-083 (remote control), ADR-084 (Record & Replay), ADR-094 (core without
dependencies), ADR-152 (order of the areas)

## Context

Remote control and the recorder were part of the core. Both are off until someone asks for them, but every program
carried them: the socket server, the token, the recorder, and on Windows the libraries `ws2_32`, `bcrypt` and
`advapi32`. A program that must not contain a listening socket could not leave the code out (architecture review of
2026-12-19, finding 2; [concept](../concepts/remote-control-and-core-boundaries.md), section 4).

Since the message loop tells an observer about the platform's events instead of calling the recorder, only
`Application` reached into `remote/`.

Options:

1. **Leave them in the core.** `NGUI_RECORD=<file>` and `NGUI_REMOTE_CONTROL=1` work with every program, without its
   developer having thought of it.
2. **A library of its own**, which a program links and installs.
3. **A build option** of the core. It makes two variants of the core that behave differently.

## Decision

**Remote control and recording are the library `ngui::remote`** (option 2).

- **A program opts in** with two steps: it links `ngui::remote` and calls `ngui::remote::install()`
  (`<libngui/remote/install.hpp>`) before it makes its `Application`. That turns nothing on: the consent of rules T4 and
  T5 stays as it is.
- **The functions stay in `Application`**, and so do the environment variables. Without the library, or before
  `install()`, `enable_remote_control()` and `start_recording()` return `ErrorCode::not_supported`, and a variable that
  is set gives a message on stderr that names the missing call.
- **The core knows an interface only**, `details::RemoteServices`. No file of the core includes anything of `remote/`.
- **Always built.** The library has no third-party code, so it needs no option and no vcpkg feature. The test kit links
  it, because `test::Driver::replay()` plays recordings.
- **Scripting stays in the core** (ADR-082): the messages, the specifiers and `Message::is_source_remote()`.

## Consequences

**Positive:**

- A program without the library contains neither the socket nor the recorder, and links no Windows library for them. A
  program with one empty window has 2,595 KiB instead of 2,854 KiB (GCC 13, Release, static).
- The last includes from the toolkit to `remote` are gone from the list of exceptions of ADR-152.

**Negative:**

- `NGUI_RECORD` and `NGUI_REMOTE_CONTROL` work only in programs whose developer linked and installed the library. A bug
  on a user's machine can be recorded only there.
- Existing programs that use one of the two have to change: link the library and add the call.

**Neutral:**

- `ngui-demo` installs it; `ngui-hey` and `ngui-replay` link it.
- In a shared build the core exports nine internal functions for the library.
