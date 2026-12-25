# Threading model

This page shows how NewGUI uses threads: which threads a running program has, who owns what, how threads talk to each other, how the main thread and the window system fit in, and how threads end. It collects what the decision records and the API reference say in many places. The binding terms ("thread-safe", "from any thread", "on the window's thread", "on the main thread") are defined on the API reference's `threads` page in [`libngui/docs/libngui.dox`](https://github.com/dirkjink/NewGUI/blob/main/libngui/docs/libngui.dox). Every class states its thread rule in those terms. Where this page and a class's documentation differ, the class's documentation wins.

## In short

- **Every window is a looper with a thread of its own.** A busy window does not stop the others (ADR-019). The thread owns its looper and destroys it when the loop ends. Other threads hold only a `Messenger`.
- **The application's loop runs on the main thread**, the thread that calls `Application::run()`. All work with the window system happens there, because SDL and macOS require it (ADR-020).
- **Threads talk to each other with messages.** No thread locks or touches another window's views. A message can be sent asynchronously, or synchronously with a deadline.
- **A window thread that needs the window system queues work for the main thread and waits for it.** Every wait of the main thread keeps serving that work, so a window that waits for the main thread never deadlocks with a main thread that waits for the window (ADR-002).
- **Time comes from a `Clock`.** The system clock runs timer actions on a thread of its own. The actions only send messages.
- **All lasting threads are `std::thread`.** Looper threads are detached and end themselves. Service threads are joined by their owner's destructor. One kind is short-lived: the wait for another window's picture runs in a `std::async` (below). Before it returns, `Application::run()` waits until every looper thread has ended (ADR-004).

## The threads of a running program

| Thread | Started by | Runs | Ends |
|---|---|---|---|
| Main thread | the program (`main()`) | `Application::run()`: the application's messages, the platform's events, the work other threads queue for the window system | when `run()` returns and `main()` ends |
| Looper thread, one per looper | `Looper::run()`, for every `Window`, `widgets::Alert`, print panel and every looper of the program | the looper's messages: events, drawing, the program's handlers; the window's popups, menus and tooltip | by itself, when the loop ends; `Application::run()` waits for it |
| Timer thread of `SystemClock` | the first timer on `SystemClock::instance()` | the actions scheduled on the clock: `MessageRunner`s, the pulse, cursor blinking, tooltips, key repeat | at the destruction of static objects, after `main()` returned |
| Remote-control server | `enable_remote_control()` (ADR-083) | the local socket: accepts a client, forwards its requests to the application | joined by the server's destructor |
| D-Bus accent listener (Linux) | the SDL platform, if a session bus is there | the portal's `SettingChanged` signal for the accent color | joined by its destructor |
| D-Bus notifications (Linux) | the first notification (ADR-079) | `ActionInvoked` of `org.freedesktop.Notifications`, sent on as a message | joined by its destructor |
| Windows accent listener | the SDL platform on Windows | the registry key of the accent color | joined by its destructor, woken by an event object |
| Windows notifications | the first notification (ADR-079) | the hidden window behind the notification-area icon | joined by its destructor after `WM_CLOSE` |
| Wait for a window's picture | `Window::snapshot()`, `capture_frame()` and `record()` with a `Messenger`, called from a thread that has no work of its own to serve while it waits (ADR-002, ADR-090) | `std::async`: waits for the window's reply and hands the result to the returned `std::future` | with the reply; the future's destructor waits for it |
| Test-driver runner (tests only) | `test::Driver` | `Application::run()` on the headless platform; for that application it is the main thread | joined by the driver's destructor |

On Windows each of these threads, except that of `std::async`, takes over the `std::terminate_handler` of the thread that starts it, because Microsoft's C++ library keeps it per thread (ADR-161). NewGUI starts no other threads. There is no thread pool. SDL and the system libraries may run threads of their own inside, which NewGUI does not see.

## Ownership: the thread owns its looper

`Looper::run(std::unique_ptr<Looper>)` hands a looper to a new thread and returns a `Messenger` to it:

```cpp
Messenger window = *Looper::run(std::make_unique<MyWindow>(...));
(void)window.send_message(msg_my_command);            // asynchronous
Message reply;
(void)window.send_message(Message(msg_ask), &reply, 1s);  // synchronous, with a deadline
(void)window.send_message(msg_quit_requested);        // asks quit_requested()
```

What follows from it:

- **Every member of a looper and of what belongs to it** (`Handler`, `Window`, `View`, every widget and layout) is called on the looper's thread, unless its documentation says "from any thread". Before the looper is handed to `Looper::run()`, it belongs to the thread that made it, which may call everything.
- **Few members check the thread.** `Looper::quit()`, `Window::quit()` and the members a class block names assert in a debug build and ignore the call in a release build (ADR-138). For every other member, a call from another thread is a data race, in a release build as well.
- **There is no `LockLooper()`, no `Messenger::target()` and no `lock_target()`.** Other threads cannot reach into a looper. Windows are referenced by `Messenger`, not by `Window*`: `Application::window_at()`, `Window::send_behind(const Messenger&)`, window subsets.
- **A `Messenger` is a value with a weak reference to the looper's queue.** Its `const` members are thread-safe: any thread may copy it, send with it and compare it, also while the looper ends. After the looper's end, sending fails with `not_found`. A `Messenger` never dangles.
- **Popups belong to the window that opened them** (ADR-057). Menus, tooltips and the drag image are surfaces of the window. They are drawn and fed events on the window's thread, so a menu needs no thread and no lock of its own.
- **Nothing blocks to wait for the user.** `widgets::PopUpMenu::go()` and `widgets::Alert::go()` return at once. The choice arrives as a message or through a callback (ADR-059). An alert is a window, so it runs on a thread of its own, and its callback runs there.
- **Process-wide registries and defaults** (`look::LookRegistry`, `gfx::BackendRegistry`, `platform::PlatformRegistry`, `text::TextSystem::get_default()`, `Clock::get_default()`) are thread-safe.
- **Shared, immutable data** is the way to share state between windows. A `look::ControlLook` is immutable and handed out as `std::shared_ptr<const ControlLook>`, so a look can be replaced while windows draw with the old one (ADR-050). A `gfx::DisplayList` is immutable once it is recorded (ADR-025).

## Messages between threads

Every looper has a queue (`details::LooperPort`, a `std::deque` under a `std::mutex` and a `std::condition_variable`). The looper's loop takes one message at a time and dispatches it. The queue has no limit. A mouse move of the window system that waited longer than 20 ms is dropped if the next message is a newer one (ADR-072). The rules of sending:

| Call | Result |
|---|---|
| `send_message(...)` without a reply | queued; `not_found` if the looper is gone |
| `send_message(message, &reply, timeout)` | waits for the reply; `timed_out` after `timeout` |
| the same on the target's own thread | `invalid_argument`, because the call would wait for itself |
| the same to a looper that was not started | `not_found` at once, because nothing would answer (Haiku waits) |
| the message is destroyed without a reply | the sender gets `msg_no_reply` |
| the looper's queue closes while the message waits in it | the message is destroyed, and a waiting sender gets `msg_no_reply` |

A handler may keep a delivered message (`Looper::detach_current_message()`) and answer it later, or pass it on with `Messenger::forward_message()`. The reply then goes to the original sender.

**A synchronous send is the only blocking call between loopers.** NewGUI detects a wait for one's own looper, but not a cycle across loopers: if window A waits for a reply from window B while B waits for a reply from A, both wait until their deadlines. Code that sends synchronously from a looper should therefore give a deadline, or send asynchronously and handle the reply as a message.

## The main thread and the platform

The platform (`platform::extension::Platform`, normally `SdlPlatform`) has a short thread contract:

- `process_events()`, `wait_for_events()` and `run_queued_work()` are called on the main thread only. The list is complete.
- Every other member, including those of its windows, is called from any thread. An implementation must make them thread-safe.

`Application::run()` waits for the platform's events and for its own messages together. Its loop (`Looper::run_on_this_thread()` with the platform as event source) runs `process_events()`, then one message of its queue, and sleeps in `wait_for_events()` when both are empty. A message sent to the application wakes the platform, so the main thread never sleeps on a full queue.

**`SdlPlatform` runs everything of SDL on the main thread.** A call from another thread is put into a queue as a task, an SDL user event wakes the main thread (one pending wake event at a time), and the caller waits for the task's result through a `std::promise`. `process_events()` and `run_queued_work()` run the tasks in the order they were queued. A call on the main thread runs directly. Examples are creating a platform window, the clipboard and the screens. Calls without a result are queued as well, but the caller goes on at once: setting the cursor, and moving, showing or destroying a platform window (`SdlWindow::run_on_main()`). What such a task uses must therefore outlive the call; the queued tasks share the window's state for that.

**Events go the other way as messages.** The main thread translates each SDL event into a `Message` (`platform/sdl3/sdl_events.cpp`) and sends it to the window's `Messenger`. `SDL_EVENT_WINDOW_CLOSE_REQUESTED` becomes `msg_quit_requested` for the window, and `SDL_EVENT_QUIT` (session end, SIGINT, SIGTERM) becomes `msg_quit_requested` for the application.

**The platform may be used at any time, also while the application ends** (ADR-003). Every internal user holds the platform through `details::PlatformUse` for the length of its call. At its end, `Application::run()` first withdraws the platform, so new calls do nothing or return `not_supported`, and then waits for the calls still running before the platform is destroyed.

## Waits on the main thread serve the platform's work

The model above has one trap. A window thread may wait for the main thread, for example to create the platform window of an alert it opens in `quit_requested()`. If the main thread waits for that window at the same moment, both wait forever.

NewGUI avoids it centrally (ADR-002). While `Application::run()` runs, the main thread has a `details::WaitingWork`, the platform's `run_queued_work()`. Every wait that goes through `details::wait_serving_work()` runs that work every 5 ms, outside the lock it waits on. These waits are:

- `Locker::lock()` and `Locker::lock_with_timeout()`,
- the wait for a reply in `Messenger::send_message()`,
- `Messenger::wait_for_looper_quit()`,
- the waits at the end of `Application::run()`.

Other threads have no `WaitingWork` and wait plainly. A wait of 0 never runs the work, so `Locker::try_lock()` has no side effects.

What follows from it:

- **A lock that the main thread and a window share must be a `Locker`, not a `std::mutex`.** Only a `Locker`'s wait serves the work. `Clipboard` follows this rule: its commit lock is a `Locker` because its holder may wait for the main thread in `set_clipboard()`.
- **The queued work runs nested.** It runs inside whatever the main thread was doing when it began to wait, with the locks that thread holds. A platform implementation must not assume that its tasks run at the top of the event loop.
- **`std::mutex` stays right for leaf locks**, which are held for a few statements and never across a wait for another thread: the registries, a looper's queue, a clock's timers.

## Drawing and presenting

Each window draws on its own thread. Views record `gfx::DisplayList`s, and the window puts them together into one frame (ADR-025, ADR-035). The way to the screen depends on the backend (ADR-034):

- **CPU (the default).** The window thread renders the frame with its backend into its own surface. `PlatformWindow::present()` copies the changed areas, under the window's lock, into a buffer of the platform and queues one task for the main thread, which hands the buffer to SDL's window surface. A second `present()` before that task runs only adds to the buffer. The accessibility tree goes the same way: the task passes on the newest one.
- **GPU (opt-in).** SDL allows OpenGL only on the main thread. The window thread still records, and hands the recorded list over with `present_list()`. The main thread renders only the newest list, without VSync, because it also serves the events.

The SDL platform documents its locks and their order at the top of `platform/sdl3/sdl_platform.cpp`. A thread other than the main thread holds at most one of them at a time, and `present()` leaves the window's lock before it queues work.

## Time: clocks and timers

Everything that depends on time asks a `Clock`, never the system clock directly (rule T1 of specification 20.3, ADR-088):

- **`SystemClock`** runs each action on its own timer thread, with none of its locks held. Actions must be short and should only send messages. A `MessageRunner` is such an action: it sends its message to the target looper, and the looper handles it on its own thread.
- **`ManualClock`** stands still until a test calls `advance()`, and then runs the due actions on the calling thread.
- The clock's four members are thread-safe, also while an action runs: every looper schedules and cancels on it, and an action may schedule again.

The timer thread belongs to the process, not to the application. `SystemClock::instance()` is a function-local static, so the thread lives until static destruction after `main()` returned. `Application::run()` does not end it. A timer that fires after its looper is gone sends to a stale `Messenger` and gets `not_found`.

## The life of a looper thread

### Start

`Looper::run()` registers the coming thread with `details::LooperThreads`, then starts a `std::thread` and detaches it. If no thread can be started, the looper is destroyed as one that never ran and `run()` returns `out_of_memory`. The new thread first creates a `thread_local` guard (`LooperThreadExit`). Because it is created first, it is destroyed last. Then the thread takes over the looper, records its id and runs the loop.

### End, for example when a window is closed

1. **Request.** The user clicks the close button. The main thread translates `SDL_EVENT_WINDOW_CLOSE_REQUESTED` into `msg_quit_requested`, marked as the user's request, and sends it to the window. A program sends the same message to close a window from another thread.
2. **Decision, on the window's thread.** `Window::dispatch_message()` drops the user's request if the window is `not_closable`. Otherwise `Looper` calls the hook `quit_requested()`, which returns `true` unless a subclass refuses, for example to ask about unsaved changes. A waiting sender gets the result as its reply.
3. **Quit.** On `true`, `quit()` marks the looper as quitting. `Window::quit()` also ends the menus, the tooltip and a drag, and closes the popups.
4. **The loop ends.** `Looper::loop()` checks the mark before every message and stops. It closes the queue: the messages still in it are destroyed, and their waiting senders get `msg_no_reply`.
5. **The looper is destroyed on its own thread.** For a window this removes it from the window list, takes down the view tree, and destroys the surface and the platform window. Destroying the platform window is work for the main thread; the window thread queues it and does not wait. If the window has `quit_on_window_close`, it asks the application to quit as well.
6. **The waiters are released.** `LooperPort::finish()` wakes everyone in `wait_for_looper_quit()`.
7. **The thread ends.** The thread function returns. The thread's `thread_local` objects are destroyed, the cached control look among them. Last, the guard removes the thread from `LooperThreads`. Only now does the thread count as gone for the application.

A window keeps its thread while it is only hidden (`hide()`), while `quit_requested()` refuses, and while it is `not_closable` and the request came from the user. A window that was never handed to `Looper::run()` has no thread of its own. It is destroyed by the thread that owns it.

`Messenger::wait_for_looper_quit()` returns after step 6, not after step 7. A tool or test without a running application that unloads a plugin right after the wait can still meet the thread's `thread_local` destructors.

## The end of `Application::run()`

When the application's loop ends, `run()` ends the rest in this order (ADR-004):

1. **The windows that ran** are sent `quit_now`, one after the other, and each one is waited for. `quit_now` asks no `quit_requested()` and passes no filter.
2. **Every other looper thread** is sent `quit_now` by `LooperThreads::quit_all()`, which waits until all looper threads have ended, the windows' included. This also covers loopers the program forgot, and loopers started while it waits.
3. **The platform's callers** from other threads are waited for (ADR-003). Then the platform goes with the application.

Steps 1 and 2 share one patience of 10 s, counted from the end of the loop. A thread that has not ended by then is named on stderr, and `run()` goes on and returns. Step 3 waits without a limit and reports on stderr after 10 s. During all these waits the main thread keeps serving the platform's work, so a window that needs the main thread to close can close.

The windows go first because a window may still need a looper of the program while it quits, such as a worker that saves its document.

## Service threads

The service threads are internal. Each one blocks on a single source of events and turns what it receives into messages or into state behind a lock. Each one is owned by one object and joined by that object's destructor:

| Thread | Blocks on | Woken to stop by |
|---|---|---|
| `SystemClock` timer | a `std::condition_variable` until the next due time | `stopping_` and `notify_all()` |
| remote-control server | the socket, in slices of 200 ms | `stop_` (atomic), checked every slice |
| D-Bus accent listener | the session-bus connection | `stop_` (atomic) |
| D-Bus notifications | the session-bus connection | `stop` (atomic) |
| Windows accent listener | `WaitForMultipleObjects` on the registry key and a stop event | `SetEvent()` on the stop event |
| Windows notifications | the message loop of its hidden window | `WM_CLOSE` to that window |

## Locks

- **`Locker`** has Haiku's semantics: recursive, with an owner thread (`std::thread::id`), and `lock_with_timeout()` returns `std::expected<void, Error>`. It is built from a `std::mutex` and a `std::condition_variable`, and on the main thread its wait serves the platform's work. Unlocking without owning asserts in a debug build and is ignored in a release build. A looper has no lock, because other threads send messages instead (ADR-019). A `Locker` is for data that a program shares between its threads. `Autolock` is the scoped form that can tell whether it got the lock.
- **`std::mutex`** guards the leaf state: queues, registries, the clock's timers, caches. These locks are held for a few statements only.
- **No semaphores.** Haiku's `Sem()` and the benaphore option are gone; a free `Locker` is always cheap.
- **The handlers run on their looper's thread, one message at a time.** A handler may therefore call the looper's members directly, and the program's own data of that window needs no lock as long as only the window's thread uses it.

## Per-thread state

Some state is `thread_local`, because it belongs to the looper that runs on the thread:

- the looper and the window of the current thread (`looper.cpp`, `window.cpp`), which for example lets `widgets::PopUpMenu::go()` find the window whose message is being handled,
- the control look a view caches (`View::look()`),
- the `WaitingWork` of the main thread,
- the watch over the views a hook may destroy (`view.cpp`, ADR-150),
- the layout pass under way (`layout/layout_pass.cpp`),
- the observer of truncated texts, for the test kit (`text/text_system.cpp`),
- the `LooperThreadExit` guard.

This is why a looper must not move between threads, and why the end of `Application::run()` waits for the `thread_local` destructors as well. On Windows each module runs its own `thread_local` destructors, so "last" there reaches only over libngui's objects (ADR-004).

## Tests

- **`test::Driver`** runs `Application::run()` with the headless platform on a runner thread of its own. For that application the runner is the main thread in the sense of the terms above. The test's own thread drives it from outside, as any other thread would (ADR-087).
- **Queries of the test kit** (`find<T>()`, `find_by_label()`, `frame()`, `value()`, ...) run on the window's thread through `details::run_on_looper()`, which runs work on a looper's thread and waits for it. The member forms of `Window::snapshot()`, `capture_frame()` and `record()` may be called from any thread for the same reason (ADR-090).
- **`ManualClock`** makes time a parameter of the test: timers run when the test advances the clock, on the test's thread.
- The thread tests run in every build of the matrix and in the AddressSanitizer + UndefinedBehaviorSanitizer preset. The preset `tsan` runs every test under ThreadSanitizer, with text and SVG but without Skia, Blend2D and SDL3. CI runs it for each push to `main` and weekly, not for a pull request. GCC 13's ThreadSanitizer ends a program at its start ("unexpected memory mapping") when the kernel randomizes addresses with more than 28 bits; locally, `setarch -R ctest --preset tsan` avoids that.

## Rules for application code

- Make a window on any thread, then hand it to `Looper::run()`. From then on, touch it only on its own thread: in its hooks, its handlers and the views' hooks.
- Reach other windows and the application only through their `Messenger` (`app_messenger()` for the application). Do not keep a `Window*` or `View*` of another window.
- Send asynchronously by default. A synchronous `send_message()` from a looper needs a deadline, or a cycle of two windows waiting for each other blocks both until it expires.
- Keep hooks short. A long computation in a hook stops only its own window, but it does stop that window. Move it to a looper of its own and send the result back as a message.
- Close a window with `msg_quit_requested`, from any thread. Call `quit()` only on the window's own thread.
- Share data between threads as immutable values or behind a `Locker`. Use a `Locker` and not a `std::mutex` for a lock that the main thread may wait for.
- Timer actions run on the clock's thread. Schedule through a `MessageRunner`, or send a message from the action, and do the work in the handler.

## Why `std::thread`, no `std::jthread` and no thread pool

- **`std::jthread`** would need `-fexperimental-library` on the libc++ of Xcode 16 (libc++ before LLVM 20). Looper threads are detached by design and have no owner that could join them. The service threads already join in their owner's destructor, and `std::stop_token` would not interrupt their blocking waits. The question is to be revisited when the lowest supported Xcode version rises (ADR-148).
- **A thread pool** does not fit the looper model. A looper is bound to one thread by its `thread_local` state and by `Locker`'s owner id. A worker blocked in a synchronous `send_message()` would hold up the other loopers queued on it, and a pool of fixed size would break the rule that a busy window does not stop the others. The service threads block on I/O, which a pool is not made for. A pool could only serve future CPU work outside the loopers, such as decoding images or rasterizing icons, and only if a measurement shows the need (specification 24.12).

## References

- API reference: the `threads` and `ownership` pages in [`libngui/docs/libngui.dox`](https://github.com/dirkjink/NewGUI/blob/main/libngui/docs/libngui.dox); the class documentation of `Looper`, `Window`, `Messenger`, `Locker`, `Application`, `Clock` and `platform::extension::Platform`.
- Decision records: [ADR-002](adr/002-locker-waits-serve-main-thread-work.md) (waits on the main thread serve the platform's work), [ADR-003](adr/003-platform-calls-safe-at-any-time.md) (platform calls from any thread at any time), [ADR-004](adr/004-application-ends-all-looper-threads.md) (the application ends all looper threads), [ADR-019](adr/019-thread-owns-looper.md) (the thread owns its looper), [ADR-020](adr/020-application-on-main-thread.md) (the application belongs to `main`), [ADR-022](adr/022-virtual-quit.md) (`quit()` is virtual), [ADR-034](adr/034-cpu-default-gpu-opt-in.md) (CPU by default, GPU on the main thread), [ADR-050](adr/050-control-look.md) (immutable control look), [ADR-057](adr/057-popups-belong-to-window.md) (popups belong to their window), [ADR-059](adr/059-go-is-asynchronous.md) (`go()` never blocks), [ADR-088](adr/088-controllable-clock.md) (controllable clock), [ADR-138](adr/138-failure-contract.md) (failure contract), [ADR-148](adr/148-comments-and-their-carriers.md) (`std::thread` and CODE-29).
- Sources: [`looper.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/looper.cpp), [`looper_port.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/private/looper_port.cpp) and [`private/looper_port.hpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/private/looper_port.hpp) (queues, waits, `LooperThreads`), [`locker.hpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/locker.hpp), [`clock.hpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/clock.hpp), [`platform/sdl3/sdl_platform.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/platform/sdl3/sdl_platform.cpp) (main-thread queue, presenting, lock order), [`platform/sdl3/sdl_events.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/platform/sdl3/sdl_events.cpp) (events to messages).
