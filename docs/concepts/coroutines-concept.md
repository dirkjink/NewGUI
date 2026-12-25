# Concept: coroutines

**Status:** Draft concept, not decided. Nothing is implemented. The figures are as of `f268992d` (2026-12-25).

A program that asks the user something, waits for an answer from another thread and then goes on has to split that
flow over several functions today. C++ coroutines can keep it in one. This document describes how NewGUI handles such
flows now, with what is good and bad about it, and then three stages of using coroutines: a layer on top (A), an
asynchronous API made of coroutines (B), and a library whose hooks are coroutines (C).

## Contents

1. [In short](#1-in-short)
2. [Today](#2-today)
3. [What a coroutine adds](#3-what-a-coroutine-adds)
4. [Stage A: a layer on top](#4-stage-a-a-layer-on-top)
5. [Stage B: the asynchronous API returns tasks](#5-stage-b-the-asynchronous-api-returns-tasks)
6. [Stage C: hooks are coroutines](#6-stage-c-hooks-are-coroutines)
7. [Comparison](#7-comparison)
8. [Recommendation](#8-recommendation)
9. [Open decisions](#9-open-decisions)
10. [Experiment and measurements](#10-experiment-and-measurements)

## 1. In short

| Stage | What changes | Benefit | Effort | Breaks programs |
|---|---|---|---|---|
| Today | nothing | simple model, no hidden state | none | no |
| A | `Task<T>` and awaitable forms beside the present API | large for flows of several steps | small to medium, 2 to 3 pull requests | no |
| B | tasks replace futures and callbacks | medium: one pattern instead of three | medium | yes, 0.2.0 at the earliest |
| C | hooks may suspend, the looper schedules them | small beyond B | very large, touches nearly every area | yes, every subclass |

**Recommendation:** build a prototype of stage A, decide on B with the experience from it, and do not pursue C.

Coroutines make flows easier to write. They do not make the library faster: drawing, layout and text wait for nothing.

## 2. Today

### 2.1 The model

Every window is a looper with a thread of its own. The thread takes one message at a time from its queue and handles
it to the end (ADR-019, [threading model](../threading-model.md)). Nothing blocks to wait for the user (ADR-059), and
controls follow the mouse through events, not in a loop (ADR-060). So the library is asynchronous already; what it
lacks is a way to write an asynchronous flow as one piece of code.

A result that comes later reaches a program in one of these ways:

| Operation | How the result comes | On which thread |
|---|---|---|
| `Alert::go()` | the message of an `Invoker`, or a callback | the target's looper; the callback on the **alert's** thread |
| `PopUpMenu::go()` | a callback, or the item's message | the window's |
| `FilePanel::show()` | `msg_refs_received` or `msg_save_requested`, then `msg_cancel` as the dialog closes | the target's looper |
| `PrintJob::config_page()`, `config_job()` | a callback | the **panel's** thread |
| `Window::snapshot()`, `capture_frame()`, `record()` | `std::future` | whoever calls `get()`, which blocks |
| `Messenger::send_message(message, reply_to)` | a message to `reply_to` | that handler's looper |
| `Messenger::send_message(message, &reply, timeout)` | the return value | the caller's, which blocks |
| `MessageRunner`, `Clock::schedule()` | a message; an action | the target's looper; the **clock's** thread |

These are three patterns (message, callback, future) with four different answers to "where does my code go on?".

### 2.2 An example

A window closes a document: it asks whether to save, lets a worker looper save, and closes if that worked.

```cpp
void EditorWindow::message_received(Message* message) {
  switch (message->what) {
    case msg_close_document: {
      auto alert = std::make_unique<widgets::Alert>(
          "Close", "Save the changes?", "Cancel", "Discard", "Save");
      // the callback runs on the alert's thread: only send from it
      auto shown = widgets::Alert::go(
          std::move(alert), [window = Messenger(this)](std::int32_t which) {
            Message answer(msg_close_answer);
            (void)answer.add_int32("which", which);
            (void)window.send_message(answer);
          });
      closing_ = shown.has_value();
      return;
    }
    case msg_close_answer:
      switch (message->get_int32("which", 0)) {
        case 1:
          close_document();
          break;
        case 2:
          (void)worker_.send_message(save_request(), Messenger(this));
          return;  // goes on in msg_saved
        default:
          break;
      }
      closing_ = false;
      return;
    case msg_saved:
      closing_ = false;
      if (message->get_bool("ok", false)) {
        close_document();
      }
      return;
    default:
      Window::message_received(message);
  }
}
```

One flow has become three cases, two message codes of its own and a member (`closing_`) that says where the flow is.

### 2.3 Advantages

- **One rule explains everything.** A handler runs to its end before the next message. Between two lines of a handler,
  nothing else of the window changes, except through hooks the handler calls itself.
- **No hidden state.** What a window waits for is in its members, where a debugger and a reader find it.
- **Everything is a message.** Filters, scripting, remote control, Record & Replay and the test kit see each step.
- **Safe across threads.** A `Messenger` never dangles; an answer to a window that is gone goes nowhere.
- **No demands on the program.** No coroutine knowledge, no special rules for references or lambdas.
- **Proven.** The model is tested on every supported compiler, with AddressSanitizer and ThreadSanitizer.

### 2.4 Disadvantages

- **Flows are torn apart.** Each step of a flow is a case or a callback of its own. Order, loops and conditions have to
  be put back together in the reader's head.
- **State moves into members.** What would be a local variable has to live in the window, with the question of what it
  holds when the flow does not run.
- **The thread of a callback is easy to get wrong.** The callback of `Alert::go()` runs on the alert's thread. A
  callback that touches a view of the window is a data race that no compiler reports.
- **Blocking is tempting.** `send_message(message, &reply)` and `future.get()` are the short way to write a flow. Both
  stop the window, and two windows that wait for each other both stand still until their deadlines.
- **A dropped future waits.** From a window's thread, the future of another window's picture comes from `std::async()`:
  its destructor waits for the answer, even if nobody reads it.
- **Some endings are silent.** An alert that ends without a button pressed reports nothing. An asynchronous message
  that is destroyed unanswered tells its sender nothing; only a waiting sender gets `msg_no_reply`. A flow that depends
  on the answer then stays in its middle state (`closing_` above).
- **Errors are handled once per step**, or not at all, because no place sees the whole flow.

How much this matters depends on the program. One that reacts to single clicks hardly notices. One with dialogs of
several steps, background work or import and export flows meets it every time.

## 3. What a coroutine adds

A coroutine is a function that can suspend at `co_await` and go on later. The compiler keeps its local variables in a
frame on the heap. The language brings no scheduler: the library decides what resumes a coroutine, and where.

NewGUI has what is needed for that. A looper's queue is a scheduler: the answer arrives as a message on the window's
thread, and its handler resumes the coroutine. There it can use the window's views as any handler does.

```text
window's thread                                worker's thread
---------------                                ---------------
a handler starts the coroutine
co_await: sends the message, suspends  ----->  handles the message
handles other messages                         ...
the reply's handler resumes it         <-----  replies
the coroutine goes on
```

Three rules follow, whatever the stage:

1. **A coroutine belongs to a handler and ends with it.** If the window closes while a coroutine waits, its frame is
   destroyed with the window, on the window's thread. The destructors of its locals run; no code after the `co_await`
   does.
2. **It goes on where it began.** Every resumption happens on its looper's thread. An operation that ends on another
   thread, as an alert does, sends a message and does not resume the coroutine itself.
3. **After a `co_await` the world may have changed.** Other messages were handled in between. A `View*` from before may
   dangle; the code has to look it up again.

The third rule is the price of coroutines in a user interface. The code looks as if nothing happened between two
lines, but every `co_await` is a place where anything can happen.

## 4. Stage A: a layer on top

### 4.1 What it is

New types beside the present API, which stays as it is:

| New | Purpose | Built on |
|---|---|---|
| `Task<T>` | the return type of a coroutine; starts when awaited or started | the language |
| `Handler::start(Task<void>)` | runs a task that belongs to the handler | the handler's destructor |
| awaitable request | sends a message and waits for the reply | `send_message()` with a reply target |
| awaitable alert, menu, file and print dialog | the user's choice | `go()`, `show()`, `config_*()` |
| awaitable pictures | `snapshot()`, `capture_frame()`, `record()` | the work behind the futures |
| awaitable delay | waits on the toolkit's `Clock` | `Clock::schedule()` |

The names are placeholders ([section 9](#9-open-decisions)). The example of section 2.2 becomes:

```cpp
// start(close_flow()) in message_received()
Task<void> EditorWindow::close_flow() {
  const std::optional<std::int32_t> choice =
      co_await ask("Close", "Save the changes?", {"Cancel", "Discard", "Save"});
  if (!choice.has_value() || *choice == 0) {
    co_return;
  }
  if (*choice == 2) {
    const std::expected<Message, Error> saved =
        co_await request(worker_, save_request());
    if (!saved.has_value() || !saved->get_bool("ok", false)) {
      co_return;
    }
  }
  close_document();
}
```

The alert that ended without a button is a value here (`std::nullopt`), so the flow cannot stay in the middle.

### 4.2 Advantages

- **A flow is one function**, with local variables, loops and `if`. The two message codes and `closing_` are gone.
- **Waiting without blocking.** `co_await request()` is as short as the blocking call, and the window goes on handling
  messages. Two windows that ask each other no longer stand still.
- **The right thread by construction.** The code after an alert runs on the window's thread.
- **Errors stay together.** Each step gives a `std::expected`, checked in the line after it (ADR-015).
- **Safe at the end.** A waiting task goes with its handler; there is no callback left that holds `this`.
- **No break, and optional.** Programs without coroutines change nothing and pay nothing. The layer can be marked
  experimental and taken back.
- **Testable.** A delay on `ManualClock` stands still until the test advances it, and steps arrive as messages, so
  `wait_for_idle()` covers them as it covers messages today.

### 4.3 Disadvantages

- **Two ways to do the same.** The documentation has to say when to use which.
- **New kinds of mistakes in programs:**
    - a `View*` or an iterator kept across a `co_await` (rule 3),
    - a reference parameter or a lambda capture that is gone when the coroutine goes on,
    - a lock held across a `co_await`,
    - the same flow started twice by two clicks, which a blocked window prevented.

    clang-tidy finds the second and third (`cppcoreguidelines-avoid-reference-coroutine-parameters`,
    `cppcoreguidelines-avoid-capturing-lambda-coroutines`, `cppcoreguidelines-no-suspend-with-lock`). Nothing finds the
    first and the last.
- **Harder to debug.** The call stack of a resumed coroutine shows the looper, not the function that waits for it.
- **A heap allocation per coroutine.** It does not matter for a dialog; it would in drawing code, where coroutines
  have no place.
- **The hooks stay synchronous.** `quit_requested()` returns a `bool` at once. A window that wants to ask before it
  closes still refuses first, starts its flow, and quits at the flow's end.
- **More to maintain:** `Task` is small but subtle code, and coroutines are a younger part of the compilers than the
  rest of what NewGUI uses.

### 4.4 What the library needs for it

- **A sign for a request that is never answered.** Today only a blocked sender gets `msg_no_reply`. An awaiting one
  needs it too, or its flow waits until the window closes.
- **A sign for an alert that ends without a button**, for the awaitable form only; `go()` keeps its contract.
- **A cancellation rule for each operation.** If the window closes while a file dialog is open, the late answer has to
  be dropped, as messages to a closed window are now.
- **A rule for exceptions.** An exception that leaves a coroutine ends the program, as one that leaves a callback does
  (ADR-151).

### 4.5 Effort

Two to three pull requests: first `Task`, `start()`, the request and the delay with their tests; then the dialogs; then
the pictures, the documentation and an example in `ngui_showcase`. An ADR records the rules of section 3.

## 5. Stage B: the asynchronous API returns tasks

### 5.1 What it is

The awaitable forms of stage A become the only ones. `Window::snapshot()` returns a `Task` instead of a `std::future`,
`Alert::go()` one instead of taking a callback, and so on for menus, file and print dialogs.

Messages stay: they are how windows talk to each other, how controls report, and what filters, scripting and remote
control are built on. Hooks stay synchronous.

### 5.2 Advantages, besides those of A

- **One pattern instead of three** for "the result comes later", to learn, document and test.
- **The futures go.** A window can use a `std::future` only by blocking or by asking again and again. With them goes
  the short-lived thread of `std::async()` behind each picture of another window, and the destructor that waits.
- **The wrong-thread callbacks go.** No program code runs on an alert's or a print panel's thread any more.
- **Less code in the library** than with A, which keeps both ways.

### 5.3 Disadvantages, besides those of A

- **It breaks programs.** Every caller of the six picture functions and of the dialogs changes. In this repository
  alone, a text search finds about 90 lines that call `get()` on a picture's future and about 60 with `go()` or
  `config_*()`, most of them in tests.
- **Coroutines become a must.** A program that only wants to show an alert and ignore the answer has to know `Task`,
  at least in the form of a helper that starts one.
- **Code without a looper loses something.** Tests and tools call `snapshot().get()` from a plain thread, where a
  future fits well. They need a function that blocks until a task is done, which must refuse to run on a looper's
  thread.
- **`Task` becomes part of the core API.** Its layout and its rules are then as hard to change as those of `Message`.
  With A they can still be corrected.
- **Farther from Haiku.** Ported programs have to turn their handling of dialogs around, not only rename it.

### 5.4 Effort

Medium: the changes in the library are small once A exists. Most of the work is in the callers, the tests and the
documentation. It belongs in 0.2.0, with the other breaking changes such as the
[typed message fields](typed-message-fields-concept.md), so that programs change once.

A softer form is possible: add the tasks, mark futures and callbacks as deprecated in 0.2.0, and remove them later.

## 6. Stage C: hooks are coroutines

### 6.1 What it is

`message_received()`, `mouse_down()`, `quit_requested()` and the other event hooks return a `Task` and may suspend. The
looper becomes a scheduler that has several handlers in progress at a time.

### 6.2 Advantages, besides those of B

- **`co_await` in every hook**, without a `start()`. That saves about a line per hook.
- **`quit_requested()` could ask the user** and answer when they have decided. This is the one flow that A and B cannot
  write straight.
- **Tracking could be written as a loop:** press, follow the moves, release, as Haiku's synchronous `MouseDown()` did,
  but without blocking the window (ADR-060). A single widget can do that inside itself with stage A.
- **Several windows per thread** become thinkable. That does not need coroutines, though, and it gives up that a busy
  window does not stop the others, which is the reason for the present model (ADR-019).

### 6.3 Disadvantages, besides those of B

- **The central guarantee goes.** A handler no longer runs to its end before the next message. Every handler that
  suspends can meet another one that is half done: a second click during the first, a window that closes in between.
- **The safety rules have to be made anew.** ADR-150 says what hooks may do to the view tree, on the assumption that a
  hook returns before the walk goes on. The library asks a `ViewWatch` at about 80 places whether a view is still
  there. Each has to be examined again for a hook that returns much later.
- **Messages have to live longer.** `Looper` owns the message and destroys it after the handler. The current message,
  filters, reply rules and nested dispatch all rely on that.
- **It spreads.** A function that calls a suspending hook has to be a coroutine itself, and so on up to the loop. The
  public headers declare about 380 virtual functions. Even if only the event hooks change, their overrides in every
  widget and in every program do.
- **It costs where nothing waits.** Mouse moves and key presses would each need a frame unless the compiler can leave
  the allocation out, which it seldom can for virtual functions.
- **No partial success.** The library is of use again only when all of it is done.
- **The connection to Haiku ends.** Ported code no longer matches its origin in structure.

### 6.4 Effort

Very large: a rewrite of the message loop and of the event handling in all widgets, within about 150,000 lines of
sources and headers (100,000 without comments and blank lines), and a new defect analysis of all that depends on the
present guarantee. No drawing, layout or text code gains from it.

## 7. Comparison

| | Today | A | B | C |
|---|---|---|---|---|
| A flow of several steps in one function | no | yes | yes | yes |
| Waiting for an answer without blocking | only split up | yes | yes | yes |
| Code goes on on the window's thread | not in every callback | yes, with tasks | yes | yes |
| Patterns for a later result | 3 | 4 | 2: tasks and messages | 2 |
| Handlers run to their end | yes | yes, coroutines apart | as A | no |
| `quit_requested()` can wait | no | no | no | yes |
| Programs have to change | – | no | the callers of dialogs and pictures | every subclass |
| Programs have to know coroutines | no | no | for dialogs and pictures | yes |
| Can be taken back | – | yes | hardly | no |
| Speed | – | the same | the same | rather lower |

Most of the benefit comes with A. B tidies the API up. C pays the highest price for the smallest gain.

## 8. Recommendation

1. **Prototype of stage A:** `Task`, `start()`, the awaitable request and the alert, as a draft pull request that builds
   on every compiler of the CI. This answers the main technical question, the compilers not tried yet.
2. **Use it:** write one real flow in `ngui_showcase` in both ways and compare.
3. **Complete A** if the comparison convinces, marked as experimental.
4. **Decide on B before 0.2.0**, with the experience from A.
5. **Do not pursue C.** Its one real gain, a `quit_requested()` that waits, can be had by itself: the hook refuses, and
   a flow of stage A quits later. The library could offer that as a ready function.

Doing nothing is a sound choice too. The present model is complete and proven; if no program with longer flows is in
sight, the layer can wait without getting more expensive.

If coroutines are not wanted, two gaps of section 2.4 are still worth closing by themselves: the sign for a request
that is never answered, and an alert that ends without a report.

## 9. Open decisions

| # | Question | Proposal |
|---|---|---|
| 1 | Is stage A wanted? | prototype first |
| 2 | Names: `Task`, `start()`, `request()`, `ask()` | decide with the prototype, by effect (ADR-018) |
| 3 | Where does it live: `libngui` or a target of its own? | headers in `libngui` that nothing else includes |
| 4 | A window closes while a task waits: destroy it silently, or resume it with an error? | destroy; the locals' destructors clean up |
| 5 | A flow is started again while it runs: allow it, refuse it, or replace the first? | allow it, and show the usual guard in the documentation |
| 6 | Does B come in 0.2.0, softly or at once? | open until A has been used |

## 10. Experiment and measurements

An experiment outside the repository, about 100 lines on the public API alone, checked that the idea holds: a `Task`,
a list of tasks owned by a looper, an awaitable request and an awaitable delay. Two loopers without windows exchanged
messages.

| Check | Result |
|---|---|
| A flow of three requests and three delays | right result, on the looper's own thread |
| The looper ends while a coroutine waits for an answer that never comes | the frame and its locals are destroyed |
| GCC 13, GCC 14 and Clang 20 on Linux, `-O2` | builds and runs |
| GCC 13 with AddressSanitizer and UndefinedBehaviorSanitizer | no report |
| Largest coroutine frame | 664 bytes, 288 of them the awaitable request |

The time of one request and its answer between two threads, mean of 20,000, two runs each, on an AMD Ryzen AI 9
HX PRO 370:

| Compiler | `co_await` | blocking `send_message()` |
|---|---:|---:|
| GCC 13 | 6.1 and 7.3 µs | 6.2 and 5.3 µs |
| GCC 14 | 6.6 and 5.9 µs | 4.6 and 3.8 µs |
| Clang 20 | 5.9 and 6.4 µs | 5.3 and 4.4 µs |

Both are dominated by waking the other thread. The awaitable form sends its answer through the queue of the asking
looper and is a little slower; for a dialog or a worker's answer the difference does not matter. The figures are rough,
not a benchmark.

**Not checked:** Clang 19, MSVC and Xcode's Clang, which the CI also builds with; ThreadSanitizer; windows, dialogs and
pictures; a coroutine that ends its own window.

## References

- [Threading model](../threading-model.md)
- [ADR-015](../adr/015-api-style.md) (errors as `std::expected`), [ADR-019](../adr/019-thread-owns-looper.md) (the thread
  owns its looper), [ADR-059](../adr/059-go-is-asynchronous.md) (`go()` never blocks),
  [ADR-060](../adr/060-asynchronous-control-tracking.md) (controls track the mouse asynchronously),
  [ADR-090](../adr/090-snapshot-api.md) (snapshots),
  [ADR-150](../adr/150-hooks-that-change-the-view-tree.md) (hooks that change the view tree),
  [ADR-151](../adr/151-allocation-failure-and-throwing-callbacks.md) (exceptions of callbacks)
