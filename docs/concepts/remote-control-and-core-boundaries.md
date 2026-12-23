# Concept: taking remote control out of the core

**Status:** decided and done on 2026-12-22: option C of section 4 (ADR-154), section 5 (ADR-152), section 6 (ADR-153)  
**Date:** 2026-12-22  
**Scope:** where remote control and Record & Replay live, and two questions tied to it: the compatibility layer and the
direction of the dependencies inside the core  
**Related:** findings 2, 3 and 7 of the
[architecture review of 2026-12-19](../assessment/ARCHITECTURE_REVIEW-2026-12-19T15-25-23.md);
[ADR-011](../adr/011-compatibility-layer.md) (compatibility layer), [ADR-016](../adr/016-no-global-objects.md) (replaceable
defaults), [ADR-152](../adr/152-order-of-the-areas.md) (order of the areas),
[ADR-153](../adr/153-end-of-the-compatibility-layer.md) (end of the compatibility layer),
[ADR-082](../adr/082-scripting.md) (scripting), [ADR-083](../adr/083-remote-control.md) (remote control),
[ADR-084](../adr/084-record-and-replay.md) (Record & Replay), [ADR-094](../adr/094-core-without-dependencies.md) (core
without dependencies), [ADR-135](../adr/135-compatibility-layer-under-the-same-rules.md) (rules for the layer)

The lowest layer of NewGUI, the message loop, calls the recorder directly, and the recorder knows windows. As a result,
a program that only creates a `Message` links the whole toolkit: 3,070 KiB instead of 330 KiB. This document explains
the cause, what a separation has to preserve, and which ways there are. It recommends replacing that one call with a
hook first, and deciding separately whether remote control becomes a library of its own. It also plans two things that
are decided: a fixed order of the areas and the end of the compatibility layer.

Statements about the code refer to commit `dde8818e`, before option B was done. Sizes are measured as described in
[Measurements](#measurements).

## Contents

1. [The terms](#1-the-terms)
2. [The problem: remote control in the core](#2-the-problem-remote-control-in-the-core) (finding 2)
3. [What a separation must preserve](#3-what-a-separation-must-preserve)
4. [Options](#4-options)
5. [Direction of the dependencies](#5-direction-of-the-dependencies) (finding 7)
6. [The compatibility layer](#6-the-compatibility-layer) (finding 3)
7. [Recommended order](#7-recommended-order)
8. [Decisions](#8-decisions)
9. [Measurements](#measurements)

## 1. The terms

Three features are easily taken for one. Only the last two are in question here.

| Feature | What it does | Where it is | In question |
|---|---|---|---|
| Scripting (ADR-082) | A message can read and set properties of a window or view, inside the process | `Message`, `Handler`, `Looper` | no, it stays in the core |
| Remote control (ADR-083) | Another process of the same user sends such messages over a local socket | `remote/remote_control.cpp`, `remote/local_socket.cpp` | yes |
| Record & Replay (ADR-084) | Input is written to a file and played back in a test | `remote/recorder.cpp`, `remote/recording.cpp` | yes |

Remote control and recording are off until the application or the user turns them on: by
`Application::enable_remote_control()` and `Application::start_recording()`, or by the environment variables
`NGUI_REMOTE_CONTROL` and `NGUI_RECORD`. The question is therefore not whether they run, but whether every program has
to carry them and whether the core has to know them.

ADR-083 and ADR-084 decide the features. Neither says whether they belong to the core or to an optional library.

## 2. The problem: remote control in the core

`libngui/libngui/remote/` has about 3,470 lines of production code, all part of the target `libngui`. The core reaches
into it in five places:

| Place in the core | What it does there | Kind of coupling |
|---|---|---|
| `looper.cpp:225` | `Looper::dispatch()` calls `record_platform_event()` for every event of the platform | direct call from the lowest layer |
| `window.cpp:871` | answers `window_state_request` with `record_window_state()` | direct call |
| `application.cpp:1068-1138` | starts and stops the server and the recorder | direct calls, public functions |
| `application.hpp:544` | owns the `RemoteServer` | private member |
| `message.hpp:1715` | befriends `RemoteSourceMark`, which sets the mark behind `Message::is_source_remote()` | friend declaration |

Ten more sources of `Window` include `remote/private/recorder.hpp` without using it; that is left over from splitting
`window.cpp` and can go at any time.

### 2.1 Why one call matters so much

The call in `Looper::dispatch()` closes a circle:

```text
Message -> Messenger -> Looper -> recorder -> Window -> View, widgets, looks, layout, text, gfx
                          ^                     |
                          +---------------------+   Window is a Looper
```

`Message` needs `Messenger` for replies, and `Messenger` needs `Looper`. Up to there everything is messaging. The
recorder, however, asks whether the looper is a `Window`, because it has to number windows and mask passwords. For the
linker that is a reference to `Window`, and `Window` brings everything else.

| Program | Today | With a hook instead of the call |
|---|---|---|
| creates one `Message` | 3,070 KiB | 330 KiB |
| runs one `Looper` | 3,070 KiB | 330 KiB |
| `ngui-replay` | 3,148 KiB | 548 KiB |
| `ngui-hey` | 3,147 KiB | 624 KiB |
| shows one empty window | 3,063 KiB | not measured; no large change expected, since it needs `Window` anyway |

The size is only the visible part. The same circle means that the messaging classes cannot be understood, tested or
reused without the toolkit above them.

### 2.2 What it costs a normal application

A program with a window gains little from the hook. What it carries for remote control and recording is about 173 KiB
of 3,063 KiB, or 6 %. On Windows the core also links `ws2_32`, `bcrypt` and `advapi32` for every program, for the
socket, the token and the access list of its files.

There is a further point that no number shows: a program that must not contain a listening socket, for example because
of a security policy, cannot leave the code out today. It can only leave it switched off.

### 2.3 What is not a problem

- **Run time.** Without a recording, the recorder's part of a dispatch is one check of an atomic flag.
- **Security.** Both features need consent, the socket is local, and a client needs the token
  ([ADR-083](../adr/083-remote-control.md)). No defect is known that a separation would fix.
- **Third-party code.** `remote/` uses none, so [ADR-094](../adr/094-core-without-dependencies.md) does not require a
  separation.

## 3. What a separation must preserve

The recorder is not called from the message loop by accident. Whatever replaces the call has to keep these properties:

1. **The place in the dispatch.** An event is recorded before the message filters see it, on the thread of its window,
   and with the target it had then. Recorded later, a filter could have changed it.
2. **Masking of passwords.** What is typed into a password field or a private view is replaced before it reaches the
   file (rule T5). Whether the focus is in such a field is known only on the window's thread at that moment
   (`WindowAccess::masks_input()`). An error here writes passwords to disk, so this is the most sensitive part.
3. **The initial state.** When a recording begins, each window's frame and scale come before its first event, even if
   an event is already waiting in the window's queue.
4. **Numbering.** Windows are numbered in the order in which they were made, popups by their index in the window.
5. **Stopping from another thread.** A recording can end while a window is recording an event. The recorder must stay
   alive until that call returns; today a `std::shared_ptr` sees to it.
6. **No cost while idle.** Without a recording there is one check per event, without a lock.
7. **Consent.** Nothing starts without the call or the environment variable (rules T4 and T5).
8. **The origin of a message.** `Message::is_source_remote()` and the filters that use it stay in the core. Only the
   server may set the mark.

`test::Driver::replay()` in the test kit reads recordings through the public header `remote/recording.hpp`. If
`remote/` becomes a library, the test kit has to link it.

## 4. Options

### Option A: leave it

No work and no risk. The circle stays, and with it the size of small programs and the missing direction between the
areas ([section 5](#5-direction-of-the-dependencies)).

### Option B: a hook, everything stays in the library

The core gets an internal interface that the recorder implements, roughly:

```cpp
// Internal: hears the platform's events as the loopers dispatch them.
class PlatformEventObserver {
 public:
  virtual ~PlatformEventObserver() = default;
  // On the looper's thread, before the filters.
  virtual void platform_event(Looper& looper, const Handler* target,
                              const Message& message) = 0;
  // On the window's thread, when a recording begins.
  virtual void window_state(Window& window, const gfx::Rect& frame,
                            float scale) = 0;
};
```

`start_recorder()` installs the observer and `stop_recorder()` removes it. `looper.cpp` and `window.cpp` no longer
include anything from `remote/`. `Application` keeps its functions and still starts both features.

- **Gains:** the circle is gone; small programs and the two tools shrink as shown above; the direction "remote depends
  on the core, never the reverse" holds except for `Application` and the friend declaration in `Message`.
- **Does not gain:** programs with a window keep the 173 KiB and the Windows libraries.
- **Cost and risk:** small. No public function changes. The existing tests of the recorder, including those for
  masking, cover the behavior.

### Option C: a library of its own, `ngui::remote`

Builds on option B. `remote/` becomes an optional library next to `text`, `svg` and `skia`, with the three Windows
libraries. A program that wants the features links it and installs it once, as it does with the text system
([ADR-016](../adr/016-no-global-objects.md)).

- **Gains:** programs without it contain neither the socket nor the recorder, and on Windows link three libraries
  fewer.
- **Main drawback:** today `NGUI_RECORD=<file>` works with every NewGUI program, without the developer having thought
  of it. That is what makes a bug on a user's machine reproducible. With option C it works only where the developer
  linked and installed the library. The same holds for `NGUI_REMOTE_CONTROL` and `ngui-hey`.
- **Cost and risk:** medium. One more target, package component, export macro and CI combination. The public functions
  of `Application` either move to `ngui::remote` or return `not_supported` without the library. Existing programs have
  to change.

### Option D: a build option

A CMake option builds the core without `remote/`. Every program using that build then lacks the features. It avoids a
new library, but it creates two variants of the core whose public functions behave differently, and both have to be
tested. It also needs option B, or the core is full of `#if`.

### Comparison

| | A: leave it | B: hook | C: own library | D: build option |
|---|---|---|---|---|
| Messaging usable without the toolkit | no | yes | yes | yes |
| Size of a program with a window | unchanged | about the same | about 6 % less | about 6 % less where off |
| Windows system libraries in the core | 3 | 3 | none for remote control | none where off |
| `NGUI_RECORD` works with every program | yes | yes | no | only where on |
| Public API changes | no | no | yes | behavior differs |
| Effort | none | small | medium | medium |

**Option B is done** (2026-12-22): `PlatformEventObserver` in `private/platform_event.hpp`. A program that runs one
`Looper` has 332 KiB, `ngui-replay` 544 KiB, `ngui-hey` 620 KiB.

**Option C is done** as well (2026-12-22, [ADR-154](../adr/154-remote-control-as-a-library.md)): `ngui::remote`, which a
program links and installs with `remote::install()`. The functions of `Application` stay and are `not_supported` without
it. A program with one empty window has 2,595 KiB instead of 2,854 KiB (GCC 13, headless platform).

**The recommendation before that decision: option B now.** It removes the actual defect in the structure at little risk, and options C and D
need it anyway. Option C is worth it only if there is a program that must not contain the socket, or for which 173 KiB
matter. No such program is known today.

## 5. Direction of the dependencies

**Decided:** the areas get a fixed order, and a script checks it. Where the code runs against the order, the direction
is turned round or the exception is justified. [ADR-152](../adr/152-order-of-the-areas.md) holds the order and the rule;
this section applies them to the code of today.

An earlier version of this document proposed messaging as the lowest layer. That does not fit: a `Message` can carry a
rectangle or a color, so `gfx` comes before it.

Of about 2,150 includes between the areas, 123 ran against the order on 2026-12-22. Unit tests are not counted, nor is
the compatibility layer, which goes ([section 6](#6-the-compatibility-layer)). Since then the includes left over from
splitting `window.cpp` are gone, and files that stood in the wrong area are assigned to the right one: `Locker` and
`app_defs.hpp` to messaging, the file types to `gfx`, `current_event.hpp` to the toolkit, the exporters behind `text`.
Then the small groups were turned round:

- The parser of a color stands with the colors (`gfx/private/hex_color.hpp`), and `size_unlimited` and `CommandKey` in
  `interface_defs.hpp`.
- `WindowLook`, `WindowFeel`, `WindowType` and `WindowFlag` have a header of their own, `window_defs.hpp`, which
  `window.hpp` includes.
- The look tells the text system the fonts of the roles (`text/private/role_fonts.hpp`), and a listener that the look or
  the colors changed (`look/private/appearance_listener.hpp`). The application registers it and tells the windows.
- The application puts its messenger, the Command key and the way of blending where the platforms read them
  (`platform/private/application_link.hpp`).
- The window knows its open menus by an interface (`private/window_menus.hpp`), which the menus implement. A menu item
  gives the window a function for its shortcut, and the menu bar gives its items to the system's menu bar.
- `View::is_input_private()` is virtual: a text view that hides typing says yes. Whether a view is a menu, assistive
  technology learns from its role, and the window asks the same.
- `ControlLook::flags()`, which read the state of a control, is gone. `Control::look_state()` gives it (interface
  version 25 of the looks).

20 includes are left, all justified:

| From | To | Includes | Why it is there | Answer |
|---|---|---|---|---|
| toolkit | `widgets` | 20 | see below | justified |

`.github/scripts/check-area-order.py` holds the current list, file by file, with these reasons.

The includes from the toolkit to the widgets have two causes, and both are justified:

- **Haiku's API** (16). The default button, the key menu bar, the scroll bars and the tooltips are part of the window's
  and the view's public functions ([ADR-074](../adr/074-windows-without-app-server.md)).
- **The layout builder** offers menus and text fields (4). It is a header of templates for programs and for the areas
  above the widgets (`alert.cpp`, the print panels). Nothing in the toolkit includes it, so no circle arises. Moving it
  would only change the include path of every program that uses it.

## 6. The compatibility layer

**Decided:** the layer is dissolved completely, in the looks as well
([ADR-153](../adr/153-end-of-the-compatibility-layer.md)). An earlier version of this document recommended keeping it for
the looks.

Haiku draws with other rules than NewGUI. Its rectangles include their last pixel, its colors have 8 bits per
component, and its views remember pen and color. The layer in `compat/` (about 2,150 lines) offered these rules on top
of NewGUI's canvas, so that Haiku's looks could be ported line by line. Its reasons no longer hold: a diff against Haiku
does not line up since ADR-135, and 17 files outside the looks used it.

The work, from easy to hard. All steps are done:

| Step | Files | What it means |
|---|---|---|
| 1. Color helpers | `abstract_spinner.cpp`, `alert.cpp`, `list_view.cpp`, `text_field.cpp`, `text_view_run_array.cpp` | move the helpers to `look` or `gfx` |
| 2. Rectangles and points | `private/screen_frame.hpp`, `menu_tracker.cpp`, `private/menu_tracker.hpp` | convert the arithmetic to half-open rectangles |
| 3. Drawing widgets | `group_box.cpp`, `menu_frame.cpp`, `menu_item.cpp`, `scroll_bar.cpp`, `scroll_view.cpp`, `slider.cpp`, `status_bar.cpp`, `tab_view.cpp`, `tool_tip.cpp` | draw with the canvas |
| 4. Window frames | `look/decorator.cpp` and the decorators of the three looks | the same |
| 5. Looks | Be, Haiku, Flat (`*_control_look*`), one look at a time | draw with the canvas, implement `look::ControlLook` directly |
| 6. Removal | `compat/`, `look/private/ported_look.hpp` | delete; update section 17 of the specification |

Step 5 is by far the largest. About 340 of its calls draw single lines, with coordinates that mean pixels and not edges;
each has to move by half a pixel or become a filled rectangle.

**What guarded the result:** the snapshots of the three looks in light and dark, at one and two pixels per unit. Every
step had to leave them unchanged. For the looks a program also compared 16,800 recorded drawing calls per look before and
after. Three traps were known:

- **Colors.** Haiku computes tints with 8 bits and rounds after every step. With NewGUI's floating-point colors a shade
  can differ by one. The tint functions must keep the rounding, or the snapshots change.
- **Gradients.** The layer has its own rule for where a gradient ends.
- **Gaps in the snapshots.** What no snapshot shows can change unnoticed. Before a look is converted, the coverage of
  its files is checked and missing states get a snapshot.

## 7. Recommended order

Each step is one or more pull requests, is useful by itself, and can be reverted alone.

1. **Includes that are left over**, without any change in behavior. Done.
2. **The hook** for the recorder (option B). Proof: the recorder's tests pass unchanged, and a new test links a program
   with only a `Message` and checks that it contains no `Window`. Done.
3. **The script** with the order and the exceptions that are left, in the Build workflow. From then on nothing gets
   worse unnoticed. Done, before step 2.
4. **The compatibility layer**, steps 1 to 3 of section 6. Done.
5. **The other directions** of section 5, one by one. Each removes an exception. Done: the exceptions that are left are
   justified in the script's list.
6. **The compatibility layer**, steps 4 to 6. Done, before step 5.
7. **A library of its own** for remote control (option C). Done, after the others.

## 8. Decisions

1. **Remote control and recording** become a library of their own, option C
   ([ADR-154](../adr/154-remote-control-as-a-library.md)).
2. **`NGUI_RECORD` in every program** is no promise of the library: it works where the developer linked and installed
   `ngui::remote`.

## Measurements

GCC 14, x86-64 Linux, `-O2`, static library from the preset `ci` (Release), commit `dde8818e`. The sizes are the text
segment as `size` prints it, which includes read-only data. The share of remote control is the sum of the symbols in
`ngui::remote`.

For the column "with a hook", a copy of `looper.cpp` called a function pointer instead of `record_platform_event()`;
nothing else was changed. That shows the effect on the linker. It is not a finished implementation, and the recorder
was not tested with it.

The includes of section 5 were counted by a script that reads the tracked sources, the forerunner of
`check-area-order.py`.

The sizes apply to static linking. A shared library contains everything in any case, so there the hook changes only
the structure of the code. Sizes on Windows and macOS were not measured.
