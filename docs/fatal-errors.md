# When an error ends the program

Some errors end a program at once. This guide shows what NewGUI does then, and how a program can report such an end
itself: in its log, with the window it happened in, and with a backtrace. The decision behind it is
[ADR-161](adr/161-the-program-reports-its-own-end.md).

## What ends a program

| Cause | What you see without a handler |
|---|---|
| An exception leaves a hook, a callback or a timer's action | one line of the C++ library on stderr, with GCC and Clang on Linux; it names the exception, not the place |
| A small allocation fails: `std::bad_alloc` ([ADR-151](adr/151-allocation-failure-and-throwing-callbacks.md)) | the same |
| An `assert` fails (debug builds only) | the condition, the file and the line |
| The system ends the process, for example an invalid memory access or Linux without memory | nothing of the program; the system's log |

An exception that leaves a hook on the main thread can still be caught around `Application::run()`. On a window's
thread nothing can catch it.

Errors that do not end the program are another matter: a function returns them, or they go to
`set_diagnostic_handler()` ([ADR-160](adr/160-errors-without-a-caller.md)).

## What NewGUI does, and what it leaves to you

NewGUI writes no report of its own and needs no library for it. It promises three things:

- It never sets a `std::terminate_handler`, so yours stays.
- It does not catch the exceptions of your hooks, so a backtrace reaches the place that threw.
- `ngui::current_activity()` tells which looper runs on the calling thread and which message it handles. It works
  without memory.

## A handler with a backtrace

`std::set_terminate()` names the function the C++ library calls before it ends the program, on the thread where the
error happened. This one uses [libbacktrace](https://github.com/dirkjink/libbacktrace) for the backtrace; the rest needs
only the standard library and NewGUI:

```cpp
#include <libbacktrace/backtrace.h>

#include <libngui/thread_activity.hpp>

#include <atomic>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>

namespace {

backtrace_state* state = nullptr;

int print_frame(void* /* data*/, std::uintptr_t pc, const char* file, int line,
                const char* function) {
  std::fprintf(stderr, "  0x%" PRIxPTR " %s  %s:%d\n", pc,
               function != nullptr ? function : "?",
               file != nullptr ? file : "?", line);
  return 0;
}

[[noreturn]] void on_fatal_error() {
  // two threads may fail at once: the first one reports
  static std::atomic_flag reporting;
  if (reporting.test_and_set()) {
    while (true) {
      reporting.wait(true);
    }
  }

  // what happened
  const char* what = "no exception";
  try {
    if (const std::exception_ptr error = std::current_exception()) {
      what = "an exception of an unknown type";
      std::rethrow_exception(error);
    }
  } catch (const std::exception& error) {
    std::fprintf(stderr, "The program ends: %s\n", error.what());
    what = nullptr;
  } catch (...) {
  }
  if (what != nullptr) {
    std::fprintf(stderr, "The program ends: %s\n", what);
  }

  // where, and doing what
  if (const auto activity = ngui::current_activity()) {
    std::fprintf(stderr, "in the looper \"%.*s\"",
                 static_cast<int>(activity->looper.size()),
                 activity->looper.data());
    if (activity->message.has_value()) {
      std::fprintf(stderr, ", message 0x%08" PRIx32, *activity->message);
    }
    std::fputc('\n', stderr);
  }

  // the way there
  backtrace_full(state, 1, print_frame, nullptr, nullptr);
  std::abort();
}

}  // namespace

int main() {
  state = backtrace_create_state(nullptr, 1, nullptr, nullptr);
  std::set_terminate(on_fatal_error);
  // ... make the Application and run it
}
```

A hook that throws in the looper "Import" then gives, shortened:

```text
The program ends: cannot parse line 12
in the looper "Import", message 0x6c6f6164
  0x5c57bd806e68 _ZN6Import16message_receivedEPN4ngui7MessageE  /home/anna/app/main.cpp:72
  0x5c57bd80cebf _ZN4ngui6Looper8dispatchESt10unique_ptrINS_7MessageESt14default_deleteIS2_EE  ?:0
  0x5c57bd80d1d1 _ZN4ngui6Looper4loopEv  ?:0
```

`c++filt` turns the names into readable ones. `abi::__cxa_demangle()` does it in the program, but it allocates memory.

## Points that need care

- **Set the handler first in `main()`**, before the first window or looper. On Windows a thread takes over the handler
  of the thread that starts it, so one that runs already does not get a later one.
- **Assume that there is no memory.** After `std::bad_alloc` the handler should allocate nothing: `std::fprintf()` rather
  than `std::format()` or a `std::string`. Write the message first and the backtrace after it, so that the message is
  out if the backtrace fails.
- **Do not go on, and do not use the library any more,** except for `current_activity()`. Its state is unspecified.
  No alert can be shown; a program that wants to tell the user starts a second process, or does it at its next start.
- **The message is a number.** NewGUI's own are made of four characters, as `0x6c6f6164` is `load`.
- **The handler does not hear of everything.** An `assert` and an invalid memory access raise a signal (`SIGABRT`,
  `SIGSEGV`), which needs a signal handler with far stricter rules.
- **A callback that C code calls**, as the file dialog's, shows itself in the backtrace, but not always the function
  below it that threw.

## What the build has to bring

What a backtrace shows depends on how the program was built, NewGUI included:

| Build | Backtrace with libbacktrace |
|---|---|
| with debug information (`-g`, the CMake build type `RelWithDebInfo`) | functions, files and lines |
| `Release` | functions only |
| `Release`, then `strip` | addresses only |

For a small program with useful reports, keep the debug information in a file of its own and look the addresses up
there.

## Other platforms

- **Windows with MSVC:** libbacktrace does not read PDB files. `std::stacktrace` of C++23 can take its place; it
  allocates memory, so write the message before it. This guide's authors have not tried it with NewGUI yet.
- **macOS:** the handler works the same. libbacktrace reads the debug information from the `.dSYM` directory beside the
  program.
- **Without a backtrace library** the handler is worth having too: the message and the looper are often enough.
