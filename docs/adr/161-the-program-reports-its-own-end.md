# ADR-161: The program reports its own end

**Status:** Accepted  
**Date:** 2026-12-25  
**Deciders:** Maintainer  
**Related:** ADR-016 (process-wide replaceable defaults), ADR-019 (the thread owns its looper), ADR-151 (out of memory
ends the program, callbacks do not throw), ADR-160 (errors that no function can return)

## Context

An exception that leaves a hook ends the program (ADR-151). The C++ library then writes one line to stderr at best: not
which window it was, not what it was doing, and nothing that a program without a console could show. A program may want
more: a line in its log, a backtrace, a crash report.

The options:

1. The library installs a `std::terminate_handler` that reports through `set_diagnostic_handler()`.
2. The library offers that as a function a program calls, with a backtrace library as an optional feature.
3. The library installs nothing and depends on nothing; it tells the program what only the library knows.

What to report, where to, and with which tool is the program's decision, and a backtrace library that fits one
platform does not fit another. A terminate handler is one per process, so a library that sets it takes it from the
program.

Three things stood in the way of a handler of the program's own:

- It could not ask which looper runs on the thread and which message it handles.
- `MainThreadQueue::on_main()` caught an exception on the main thread and threw it again on the waiting one. The
  backtrace then showed the wait. A comparison with GCC 13, GCC 14 and Clang 20 on Linux gave: uncaught, the backtrace
  reaches the `throw`; through a `noexcept` function, it loses the frames below it that have something to destroy; caught
  and thrown again, it shows only the second throw.
- Microsoft's C++ library keeps the handler per thread. A handler set in `main()` was never called for a window's
  thread.

## Decision

Option 3.

- **`current_activity()`** gives the name of the looper that runs on the calling thread and the `what` of the message it
  handles. It allocates nothing, takes no lock and is `noexcept`.
- **The library sets no terminate handler of its own**, and it does not catch an exception of a hook to go on or to
  throw it again. `MainThreadQueue::on_main()` lets it pass.
- **On Windows a thread of the library takes over the handler** of the thread that starts it (`details::start_thread()`).
  Elsewhere the handler is the process's already.
- **Callbacks that C code calls stay `noexcept`** (ADR-151). The backtrace names the callback, though not always the
  `throw`; undefined behavior would be worse.
- **The guide** [When an error ends the program](../fatal-errors.md) shows a handler with a backtrace library.

## Consequences

**Positive:**

- A program reports a fatal error as it likes, with the tool it likes, and NewGUI has no dependency for it.
- A test holds the promise on every platform of the CI
  (`ThreadActivityTest.TheProgramsTerminateHandlerHearsOfEveryThread`).

**Negative:**

- A program that wants more than the line of the C++ library has to write its handler.
- An exception of a task on the main thread can no longer be caught by the thread that waits for it. No code of the
  library did, and callbacks do not throw.

**Neutral:**

- On Windows, a handler set after a thread started does not reach that thread: a program sets it first in `main()`.
- The threads of `std::async()` and those of other libraries are not covered on Windows.
