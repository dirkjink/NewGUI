# ADR-020: BApplication belongs to main

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-019 (the looper model it extends), ADR-016 (no be_app), ADR-002 (waits on the main thread),
ADR-003 (platform calls from any thread), ADR-004 (what Run() waits for before it returns)

## Context

In Haiku, a program creates its application with `new BApplication(…)`, reaches it everywhere through the global
`be_app` and `be_app_messenger`, and deletes it with `delete be_app`; `Run()` returns a `thread_id`. NewGUI's
looper model (ADR-019) gives every looper an owner and lets other threads use only messengers. The application's
loop also has to run on the main thread: the code documents this "as macOS and SDL require" (`Application.h`),
and the SDL platform runs all of SDL there (ADR-002).

The alternative was Haiku's model (heap object, global pointer, `Run()` returning a thread id). PR #31 records
the two decisions taken: "the application belongs to `main`, and from outside there is only `AppMessenger()`".

## Decision

**The application is an object on `main`'s stack, and its loop runs on the main thread** (PR #31, CONVENTIONS
rule 4, G4):

```cpp
int
main(int argc, char** argv)
{
	MyApp app("application/x-vnd.example", argc, argv);
	return app.Run();		// blocks; the loop runs on this thread
}

// from a window or any other thread:
AppMessenger().SendMessage(kQuitRequested);
```

- `Run()` blocks on the calling thread and returns an exit code (0, or 1 when `InitCheck()` failed). `BLooper`
  got the protected `_RunOnThisThread()` for this.
- There is **no `be_app` and no `be_app_messenger`**: other threads reach the application only through
  `AppMessenger()`, which is invalid while no application exists or after it quit.
- One application per process; the signature must start with `application/`. A second application or a wrong
  signature fails `InitCheck()` with `InvalidArgument`.
- `ArgvReceived()` takes `std::span<const std::string>`, the arguments after the program name.
- The pulse (0.5 s, as Haiku's) runs through a `BMessageRunner` on `Clock::Default()` and starts after
  `ReadyToRun()`.
- Functions that Haiku calls on `be_app` and that must work from any thread become static, e.g. the cursor calls
  `BApplication::SetCursor()`, `HideCursor()`, `ObscureCursor()` (PR #81).
- A session end, SIGINT or SIGTERM (`SDL_EVENT_QUIT`) becomes `kQuitRequested` to the application, which asks
  all windows, so a window can save or refuse (PR #69).

## Consequences

**Positive:**

- The application's lifetime is the scope of `main`; nobody deletes it by hand.
- The platform layer can rely on its loop running on the main thread.

**Negative:**

- The main thread is not free for the program while `Run()` runs; anything it must do there goes through
  messages or queued work.
- Waits on the main thread can deadlock with windows that need it; ADR-002 and ADR-003 address the cases found.

**Neutral:**

- When `Run()` ends, remaining windows and other loopers are quit without being asked, and `Run()` waits for
  their threads (PR #37, ADR-004).
- Recorded in PR #31, PR #37, PR #69, PR #81 and `CONVENTIONS.md` section 3 rule 4.
