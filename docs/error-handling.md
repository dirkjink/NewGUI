# Error handling

This guide explains how NewGUI reports errors and what that asks of a program that uses it. It is for application
developers; the decisions behind it are linked at the [end](#references).

## In short

NewGUI knows four kinds of trouble, and each one reaches the program in its own way:

| What happened | How the program learns of it | What the program does |
|---|---|---|
| **A condition at run time:** a file is missing, a window is gone, data is damaged | the function returns an `Error` in a `std::expected` | decides, right there |
| **An error without a caller:** a window cannot be drawn | one line of text, on stderr or in the program's [diagnostic handler](#3-errors-without-a-caller) | writes it to its log |
| **A programming error:** a call from the wrong thread, a `nullptr` | an `assert` in a debug build of the library; a release build ignores the call | corrects its code |
| **An error that cannot be survived:** no memory, an exception that leaves a hook | the program ends, through its [terminate handler](#4-errors-that-end-the-program) | reports it and lets it end |

For a program that means, above all:

1. Look at every `std::expected`; write `(void)` where the result really does not matter.
2. Let no exception leave a hook or a callback.
3. Set the diagnostic handler and the terminate handler first in `main()`.
4. Test with a debug build of NewGUI, which finds the calls that a release build swallows.

## 1. Conditions at run time: `std::expected`

Every function that can fail at run time returns `std::expected<T, ngui::Error>`: the result, or the error. NewGUI's
functions do not throw to report one.

```cpp
void load_brand_font(text::Font& font, const std::filesystem::path& path) {
  if (const auto loaded = font.load_font(path); !loaded.has_value()) {
    log_line(std::format("{}: {}", path.string(), loaded.error().message));
    // the font stays as it was: the program goes on with it
  }
}
```

An `Error` has two parts:

- `code`, an `ErrorCode`, for the program to decide by. It is small on purpose: a dozen values.
- `message`, for a human: English, not translated, meant for a log. It may be empty, and its wording may change. Show
  the user a sentence of your own, and never compare the message.

### The codes

| Code | Meaning | Usual reaction |
|---|---|---|
| `invalid_argument` | an argument is outside its domain | mostly a mistake in the program: log it, correct the call |
| `out_of_range` | an index or a size does not fit | as above, or the user's input is too large |
| `not_supported` | this platform, backend or build cannot do it | go on without the feature, for example disable its menu item |
| `not_found` | what was asked for does not exist, or a looper is gone | often normal: the window was closed meanwhile |
| `out_of_memory` | a large amount of memory, or a thread, was refused | give up this operation, the program goes on |
| `bad_data` | a file or a message is damaged | tell the user which file |
| `io_error` | reading or writing failed | tell the user, let them try again or choose another place |
| `timed_out` | a wait ended before its answer came | try again, or go on without it |
| `bad_type` | a field of a message has another type | a mistake in the program, or a sender that is not trusted |
| `bad_script_syntax` | a scripting message cannot be understood | answer the sender |
| `already_exists` | the name is taken | use another one, or take what is there |
| `conflict` | the state changed since it was read | read it again, then decide |

The documentation of each function names the codes it returns and what they mean there.

### Ignoring a result

Every such result is `[[nodiscard]]`, so the compiler warns if a program drops it. `(void)` says that this is on
purpose. Good places for it:

- **Sending to a window that may be gone.** `not_found` then means that nobody is left who cares.
- **Adding a field to a message just made.** It fails only for a mistake in the call.

```cpp
void tell_progress(const Messenger& window, std::int32_t percent) {
  Message progress(msg_progress);
  (void)progress.add_int32("percent", percent);
  (void)window.send_message(progress);  // the window may be closed by now
}
```

A bad place is every operation the user asked for. If saving fails, they have to know.

### Objects that may be half there

A constructor cannot return an error. Classes whose constructor can fail have `init_check()`:

| Class | What it tells |
|---|---|
| `Application` | whether it can run; if not, `run()` returns 1 at once and says nothing more |
| `Window` | whether the platform could make the window; if not, it works, but nobody sees it |
| `gfx::Bitmap` | whether size and format are valid and there was memory; if not, it has no pixels |
| `Cursor`, `MimeType`, `MessageRunner` | whether what they were given was valid |

Such an object is safe to use: its functions do nothing or return an error. Ask where it is made, since later nobody
will look for the reason there.

## 2. Programming errors: assert, then ignore

A call that a correct program never makes is not reported as an error at run time: a view changed from a foreign
thread, `nullptr` where an object is required, an enumerator that does not exist.

- **A debug build of NewGUI** stops with an `assert`, which gives the file, the line and mostly the function.
- **A release build of NewGUI** ignores the call. It does nothing, or returns "nothing": `false`, `nullptr`, an empty
  result, an error.

What counts is how the *library* was built, not the program.

For the program this means:

- **Develop and test with a debug build of NewGUI.** In a release build, the mistake shows only as something that does
  not happen.
- **"Nothing happens" is a hint.** If a call has no effect in a release build, run it with the debug build first.
- **Do not rely on the check.** Only some functions ask for the thread. For all others, a call from the wrong thread is
  a data race, with any outcome.
- **An index outside is refused**, not moved to the nearest one, unless the documentation says so. A function that adds
  several things adds all or none.

Values that are merely unusual are neither: a negative size becomes 0, a count is limited to its maximum. The
documentation says where.

## 3. Errors without a caller

Some errors arise where no function call could return them: a window draws because its loop runs, `Application` reads
the environment. NewGUI reports those as one line of text. Without a handler, it goes to stderr:

```text
ngui: window "Settings": no drawing backend: no backend named skai
```

A program started from a desktop, and most programs on Windows, have no console. They set a handler that writes to
their log:

```cpp
void send_diagnostics_to_the_log() {
  set_diagnostic_handler([](std::string_view message) { log_line(message); });
}
```

What to know about it:

- **Set it before the `Application` is made**, whose constructor may have something to say already.
- **It runs on any thread**, on several at once too. `log_line()` has to be thread-safe.
- **It only takes the message.** It changes no windows and does not throw. To show something to the user, it sends a
  message to a window.
- **It is not for decisions.** The text is for a human, and its wording may change. A window reports each reason only
  once.

Errors that NewGUI returns do *not* come here. Whoever drops them loses them.

## 4. Errors that end the program

Two things end the program at once:

- **An exception leaves a hook, a callback or a timer's action.** On a window's thread nobody could catch it: the
  window's state would be unknown.
- **A small allocation fails** (`std::bad_alloc`). A program that cannot get 100 bytes cannot show a message either.
  Large amounts, such as a bitmap's pixels, are an ordinary error (`out_of_memory`) instead.

NewGUI writes no report of its own then. A program that wants one sets a `std::terminate_handler`, in which
`current_activity()` tells which window it was and what it was doing. The guide
[When an error ends the program](fatal-errors.md) has a complete one, with a backtrace.

### Keep exceptions inside the hook

Your own code and other libraries may throw as they like, as long as nothing leaves the hook. Catch at its edge, and
turn the exception into what the program does with an error:

```cpp
void ImportWindow::message_received(Message* message) {
  if (message->what != msg_import) {
    Window::message_received(message);
    return;
  }
  try {
    import_file(message->get_string("path", ""));
  } catch (const std::bad_alloc&) {
    throw;  // no memory: let the program end
  } catch (const std::exception& error) {
    log_line(error.what());
    show_error("The file could not be imported.");
  }
}
```

Catch what you can handle, and let `std::bad_alloc` pass: after it, the library's state is unspecified, so going on
does more harm than ending. `throw;` keeps the exception, but a backtrace then shows this line and not the place where
the memory ran out.

## 5. Errors across threads

Every window has a thread of its own, so an error often arises on another thread than the one that has to react.

- **A result stays on its thread.** A worker that fails sends the error to the window as a message.
- **A callback runs where its documentation says.** That of `widgets::Alert::go()` runs on the alert's thread: it only
  sends a message and touches no view.
- **`not_found` from `send_message()` is ordinary.** The receiver was closed. Nothing needs to be cleaned up.
- **A wait needs a limit.** `send_message(message, &reply, timeout)` returns `timed_out` when it is over. Without a
  limit, two windows that wait for each other wait for ever.

A worker reports success and failure in the same message:

```cpp
void SaveWorker::reply_with(const std::expected<void, Error>& saved,
                            const Messenger& window) {
  Message result(msg_saved);
  (void)result.add_bool("ok", saved.has_value());
  if (!saved.has_value()) {
    (void)result.add_string("details", saved.error().message);
  }
  (void)window.send_message(result);
}
```

**Two endings are silent**, and a program has to plan for them:

- An alert that is closed without a button pressed reports nothing.
- Who sends a message and expects the answer as a message does not learn that it was never answered. Only a waiting
  `send_message()` gets `msg_no_reply`.

So do not leave a window in a state that only such an answer ends, such as a disabled button, without another way out.

## 6. Telling the user

NewGUI never shows an error to the user by itself. That is the program's task, in its words and its language:

```cpp
void show_error(std::string_view text) {
  auto shown = widgets::Alert::go(
      std::make_unique<widgets::Alert>("Import", text, "OK", "", "",
                                       ButtonWidth::as_usual,
                                       widgets::AlertType::stop));
  if (!shown.has_value()) {
    log_line(shown.error().message);
  }
}
```

`Alert::go()` returns at once; it can itself fail, and then the log is the last place left.

A good rule: **the log gets the `message` of the error, the user gets a sentence that says what did not work and what
they can do.**

## 7. A complete start

At the start of a program every error matters, since without a font system or a platform there is no window that could
show one:

```cpp
int main(int argc, char** argv) {
  // first of all: who hears of errors that nobody can return
  std::set_terminate(on_fatal_error);
  send_diagnostics_to_the_log();

  auto fonts = text::FontTextSystem::create(text::system_font_source());
  if (!fonts.has_value()) {
    log_line("no fonts: " + fonts.error().message);
    return 1;
  }
  text::TextSystem::set_default(fonts->get());

  Application app("application/x-vnd.example-import", argc, argv);
  if (const auto ready = app.init_check(); !ready.has_value()) {
    log_line("cannot run: " + ready.error().message);
    return 1;
  }
  if (const auto used = app.use_platform(std::string_view()); !used.has_value()) {
    log_line("no platform: " + used.error().message);
    return 1;
  }

  auto window = std::make_unique<ImportWindow>();
  window->show();
  if (const auto running = Looper::run(std::move(window));
      !running.has_value()) {
    log_line("no window: " + running.error().message);
    return 1;
  }
  const int result = app.run();
  text::TextSystem::set_default(nullptr);
  return result;
}
```

A program also registers its platform and its drawing backends here, as `ngui_showcase` does.

## 8. Testing the error paths

- **Run the tests against a debug build of NewGUI** as well, so that a wrong call stops the test.
- **Collect the diagnostics** in a test with a handler of its own, and expect none. An empty window is then a failed
  test and not a puzzle.
- **The headless platform** needs no display, so error dialogs can be tested in the CI: `test::Driver` finds the alert
  and presses its button.
- **Send the failure.** Since a worker's error is a message, a test can send it to the window without making the worker
  fail.

## 9. Checklist

- [ ] The diagnostic handler and the terminate handler are set before anything else in `main()`.
- [ ] `init_check()` of the `Application` is asked, not only the result of `run()`.
- [ ] No `std::expected` is dropped without `(void)`, and each `(void)` has a reason.
- [ ] Decisions use `error().code`, never the message.
- [ ] No exception leaves a hook, a callback or a timer's action, except `std::bad_alloc`.
- [ ] Callbacks from other threads only send messages.
- [ ] Each synchronous `send_message()` from a window has a time limit.
- [ ] No state waits for an answer that may never come.
- [ ] The user hears of every failure of something they asked for.
- [ ] The tests also run with a debug build of NewGUI.

## References

- [When an error ends the program](fatal-errors.md): the terminate handler and the backtrace.
- [Threading model](threading-model.md): which code runs on which thread.
- [ADR-015](adr/015-api-style.md) (`std::expected`), [ADR-137](adr/137-nodiscard-on-results.md) (`[[nodiscard]]`),
  [ADR-138](adr/138-failure-contract.md) (programming errors and conditions at run time),
  [ADR-151](adr/151-allocation-failure-and-throwing-callbacks.md) (no memory, exceptions of callbacks),
  [ADR-160](adr/160-errors-without-a-caller.md) (errors without a caller),
  [ADR-161](adr/161-the-program-reports-its-own-end.md) (the program reports its own end).
