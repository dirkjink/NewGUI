# ADR-160: Errors that no function can return are reported

**Status:** Accepted  
**Date:** 2026-12-25  
**Deciders:** Maintainer  
**Related:** ADR-015 (`std::expected` errors), ADR-016 (process-wide replaceable defaults), ADR-034 (GPU rendering),
ADR-138 (failure contract), ADR-151 (callbacks do not throw)

## Context

A runtime condition returns `std::expected` (ADR-138). Some errors arise where nobody called: a window draws because
its loop runs, the constructor of `Application` reads the environment. About a dozen places wrote such errors to
stderr, each on its own. Others dropped them:

- a window without a drawing backend, for example after a typing error in `NGUI_BACKEND`, or without a surface stayed
  empty, and nothing said why;
- the results of `PlatformWindow::present()`, `present_list()` and `Backend::add_font()` were ignored;
- a frame that could not be drawn on the GPU was lost.

A program without a console, as most are on Windows, never showed the messages that were written.

Alternatives: a hook on `Window` or `Application` (too late for what the constructor of `Application` finds, and it
needs a window), severity levels and categories (no use for them yet), or an error value kept for the program to ask
for (nobody asks).

## Decision

- **One way out:** `details::report_diagnostic()` takes every error that no function can return. A handler the program
  sets with `set_diagnostic_handler()` hears it; without one it is a line on stderr after "ngui: ", as before.
- **The handler gets one line of text**, on the thread where the error arose. The library holds none of its locks
  meanwhile. The handler does not change windows or views and does not throw.
- **A window reports each failure of its drawing once,** since it would fail again with every frame. `not_found` from
  the platform (the window was closed meanwhile) and `not_supported` from `add_font()` (a backend that draws no text)
  are no failures.
- **A GPU frame that could not be shown is kept** until the window system asks for the window's pixels again, unless
  the window has drawn a newer one.
- **`SystemClock` starts its thread with the first timer.** If the system refuses the thread, that is reported and the
  next timer tries again; before, `std::system_error` left `Clock::get_default()`.
- `NGUI_TRACE_FRAME` keeps writing to stderr: it is output somebody asked for, not an error.

## Consequences

**Positive:**

- An empty window says why it is empty.
- A program can put the messages into its log.

**Negative:**

- The handler is the application's code on any of the library's threads; it has to be safe for that.
- A failed GPU frame is not tried again on its own: without a new frame or a request of the window system the window
  keeps what it shows.

**Neutral:**

- The text dump backend has no pixels, so a window drawn with it stays empty on a real display without a message; the
  headless platform uses it that way on purpose.
