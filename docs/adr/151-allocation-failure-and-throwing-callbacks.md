# ADR-151: Allocation failure and exceptions of callbacks

**Status:** Accepted  
**Date:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-015 (`std::expected` errors, no exception crosses the API), ADR-138 (the failure contract),
ADR-150 (what hooks may do to the view tree)

## Context

"No exception crosses the API" (ADR-015) left two questions open, which the defect analyses of 2026-12-19 and
2026-12-21 asked again:

- **`std::bad_alloc`.** Several operations change state before the allocation that completes them: `Message::add()`
  puts the field in before its first item, `FontTextSystem::add()` registers an index before the style it names, the
  constructor of `Window` enters the window in the registry before its last allocation. That matters only if a
  program catches the exception and goes on.
- **Exceptions of the application's code.** A callback may run inside a C library's: the file dialog's `done` runs in
  SDL's callback. An exception through C frames is undefined behavior.

The options for allocation failure were to give every operation the strong guarantee, tested with an allocator that
fails, or to say that a program does not go on after it. On the desktops NewGUI runs on, small allocations hardly
ever fail (Linux overcommits), and a program that could not get 100 bytes cannot show the user anything either.

## Decision

- **Running out of memory ends the program.** The library does not catch `std::bad_alloc` to go on, and its state
  after one is unspecified: a program that catches it may only save what it can without the library, and end. This is
  no defect to report. Where the library asks for a large amount whose size comes from outside (a bitmap, a file, a
  frame of the remote control), it checks the size first or reports `ErrorCode::out_of_memory`, as before.
- **Hooks and callbacks of the application do not throw.** An exception that leaves one is a programming error.
- **A callback that C code calls is `noexcept`:** SDL's, Xlib's, AccessKit's, the window procedures of Windows and the
  methods of COM objects. An exception that reaches one ends the program with `std::terminate()`, at the place where
  it happened, instead of undefined behavior.

## Consequences

**Positive:**

- One answer to a question that every analysis raised; no guards or tests for states that no program sees.
- An exception in a callback gives a stack trace that names it.

**Negative:**

- A program cannot survive a failed small allocation inside the library.

**Neutral:**

- Errors of the system that the standard library throws (no thread, a path that is not text) are caught where they
  arise and returned as `Error`, as before.
