# ADR-163: Sounds are assigned to messages

**Status:** Accepted  
**Date:** 2026-12-26  
**Deciders:** Maintainer  
**Related:** ADR-016 (replaceable defaults), ADR-067 (hidden typing, where Haiku beeps), ADR-075 (system libraries
loaded at run time), ADR-154 (a library a program opts in to)

## Context

NewGUI makes no sound. Haiku plays one for an alert and beeps where typing or pasting has no effect; the port marks the
places in `TextView` with "no beep()". A program that wants feedback for its actions has to add a call to each handler.

Sounds could follow the widget: one for a button, one for a check box. That says little. A button that deletes and one
that saves would sound the same, and the same command would sound different from a button and from a menu.

What an action means is in its message. Buttons, menu items and lists send theirs through `Invoker::invoke()`, so one
place sees them all. Three facts limit what the message alone can do:

- Some events have no message: an alert appears, a key has no effect at the end of a text.
- `invoke()` also runs without the user, from the program or through scripting (ADR-082).
- Whether an action succeeded is not known when its message is sent.

The options:

1. **By widget.** Little to build, little to tell apart.
2. **A field in the message.** It would be copied, recorded and sent to other programs, whom it does not concern.
3. **A table from the message's `what` to a sound**, and named cues for the events without a message.

## Decision

Option 3.

```cpp
sound::assign(msg_delete, sound::Cue::removed);
sound::assign(msg_save, sound::Cue::done);
sound::play(sound::Cue::error);  // only the program knows that it did not work
```

### What sounds

Programs assign the cues below. Sound files of their own are not supported; they can follow when a program needs them.

The first of these that applies:

1. the sound the program assigned to the message's `what`,
2. the cue of the event: an alert by its type, `limit` where typing, deleting, cutting or pasting has no effect,
3. nothing.

An alert plays `notice` (info, idea), `warning` or `error` (stop) as it opens; one without a type is silent. A
`TextView` plays `limit` for a character that does not fit or is disallowed, for Backspace and Delete with nothing left
to delete, and for a cut or paste that changes nothing, also in a text that cannot be edited.

There is no sound for a press, a menu that opens or the mouse over a widget. A program assigns what it wants to hear.

### When it sounds

- **As the message is sent**, not as it is received: a busy receiver would delay the sound. A message that could not
  be sent is silent.
- **Only for the user.** The looper marks the time in which it filters and dispatches a mouse or key event, the window
  that of an item chosen in the system's menu bar and of an action of assistive technology. `Invoker::invoke()` plays an
  assigned sound only within it. Scripting and calls from the program's own code are silent; `sound::play()` does not
  ask who is behind it.
- **An alert sounds whoever opens it**: it may come while the user looks elsewhere.
- **A shortcut or a menu item reaches the text as a message.** Its delivery notes that the user is behind it, so that
  `TextView` can answer Command+V with `limit`. Only the receiver of that message hears of it, not what it sends on, and
  a handler's call of `Invoker::invoke()` stays silent.
- **At most one sound per input event**, and none for the repeats of a held key. The same sound does not start again
  within 50 ms.

### The cues

| Cue | Meaning |
|---|---|
| `notice` | something to read |
| `warning` | look here before going on |
| `error` | it did not work |
| `done` | it worked |
| `removed` | something is gone |
| `limit` | no further here |

Names say what a cue means, not how it sounds. The sounds are made by a script in the repository, so that they are under
the project's license and their origin is known. The maintainer chose the first set by ear on 2026-12-26. The sounds of
GNUstep, considered as a start, are under the LGPL, and their history does not say where they come from.

### Who plays

- **The core has an interface**, `sound::Player`, with a replaceable default as in ADR-016. Without a player everything
  is silent, and that is the default. A program opts in by installing one.
- **`play()` returns at once and is thread-safe**: every window has its own thread. A player that cannot keep up drops
  sounds and does not queue them.
- **No audio device is not an error.** The player stays silent.
- **The player of the SDL3 platform**, `platform::SdlSoundPlayer`, has the six sounds built in and mixes them on a thread
  of its own; what plays the result depends on the system, see below. A sound that cannot begin within half a second is
  left out.
- **The test kit has a player** that records what would have sounded.
- **The volume** belongs to the player, for the whole program.

A sound never carries information alone: what it says is also on the screen.

### Switching it off

There are two switches, for two different people, and the user's setting in the system.

- **At run time**, for the user: `sound::set_enabled(false)` silences the whole program at once, also `sound::play()`,
  and ends a sound that is playing. It is thread-safe, can be called at any time and keeps the assignments and the
  player, so that `set_enabled(true)` brings everything back. A program puts it behind its own setting. The environment
  variable `NGUI_SOUND=0` keeps a program silent whatever it calls.
- **At compile time**, for who builds the library: the CMake option `LIBNGUI_WITH_SOUND`, on by default. With `OFF` the
  library contains no player, no sounds and no code that loads an audio library.

- **In the system.** Who switched the interface sounds of the desktop off hears none from NewGUI: no sound of a
  message, no cue and no `sound::play()`. `set_enabled(true)` does not override it. A change takes effect while the
  program runs. Where the setting cannot be read, it counts as on.

A sound is heard only if none of these says no. Where the system's setting is found:

| System | Setting | State |
|---|---|---|
| Linux | `event-sounds` of `org.gnome.desktop.sound`, through the settings portal that the accent color comes from | read on GNOME on 2026-12-26; other desktops may not offer it |
| macOS | "Play user interface sound effects": `com.apple.sound.uiaudio.enabled` in the global preferences | tested in the CI with a preference of the test's own; not verified by hand on a Mac |
| Windows | the sound scheme "No Sounds": `.None` in `HKEY_CURRENT_USER\AppEvents\Schemes` | tested in the CI with a key of the test's own; not verified by hand on Windows |

The API does not depend on the option. Without sound its functions do nothing, `sound::is_available()` returns `false`
and `set_enabled(true)` has no effect, so a program compiles and links against both variants without an `#if`. The
public headers are the same for both, which keeps a program and a library built with different settings from
disagreeing about a class. One job of the CI builds and tests with `OFF`.

### Output on Linux

The player loads the system's `libpulse-simple` at run time, as printing does with CUPS (ADR-075). PipeWire offers the
same interface. The SDL of NewGUI has audio, but on Linux no driver for a device: vcpkg's features `alsa`, `pulseaudio`
and `pipewire` are off, and each would bring its library as a dependency. On Windows and macOS SDL plays.

**A system without PulseAudio and PipeWire, for example with ALSA only, stays silent and nothing else happens**: no
error to the caller, no message on stderr, no dialog, no wait. That holds

- without the library, or with one that lacks a function,
- with the library and no server: `pa_simple_new()` fails at once (measured on 2026-12-26: under 1 ms, no output),
- with a server that ends while the program runs. A later sound tries again, not more often than every few seconds,
- with a server that takes the connection and never answers: `pa_simple_new()` gives up after 30 seconds (measured the
  same day). It runs on the player's own thread, so no window waits, and the end of the program does not wait for it
  either.

`sound::is_available()` tells whether the library was built with sound, not whether a device is there. Tests cover each
case with a stand-in library, as `tests/print/fake_cups.cpp` does for CUPS.

## Consequences

**Positive:**

- The same command sounds the same from a button, a menu and a shortcut, and different commands can be told apart.
- One place in the library plays the sounds of all messages; widgets need no code of their own for them.
- Existing programs stay silent and do not change.

**Negative:**

- A program has to assign its sounds; NewGUI cannot know what a message means.
- `what` is unique only within a program. Two parts of it that use the same code share the sound.
- The mark for the user's input is new state of each thread that dispatches, and every path of input has to set it.
- `sound::play()` can stay silent although the program did everything right, because the system's setting says so.
- On Linux a system with ALSA only has no sounds, and the player needs a thread of its own, because
  `libpulse-simple` blocks.
- The compile-time option makes two variants of the library, which ADR-154 avoided for remote control. Here the
  difference is only whether something is heard.

**Neutral:**

- Three pull requests: the interface with the table, both switches and the test player; the cues of `Alert` and
  `TextView`; the player of SDL3 with the sounds and a switch in the programs. `ngui_gallery` and `ngui_showcase` have
  sound on from the start, except on the headless platform and for screenshots; `ngui_demo` has it off.
