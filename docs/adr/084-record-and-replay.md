# ADR-084: Record and replay with consent

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-087 (the driver that replays), ADR-088 (the clock behind the timestamps), ADR-067 (password fields),
ADR-083 (the same consent pattern for remote control), ADR-154 (the library it is in)

## Context

A bug that only occurs on a user's machine is hard to reproduce. Recording the user's input with exact times and
replaying it in a test turns such a report into a regression test (spec 20.8). Recordings can contain typed text, so
rule T5 of the specification (2026-11-22) requires explicit consent before recording and never records password
fields in plain text.

Open point 15 asked which fields besides password fields should be masked by default. Decided on 2026-11-25: none
further; everything else is recorded in plain text so that a replay types real text.

## Decision

### Consent

Recording starts only through `BApplication::StartRecording(file)`, which the application calls after the user
agreed, or at start with `NGUI_RECORD=<file>`: whoever sets the variable consents. Since ADR-154 both need a program that
links `ngui::remote` and calls `remote::install()`. The file is created with mode
0600; `ngui-replay --dump <file>` shows its content before anyone passes it on. On Windows, since 2026-12-19, the
file gets an access list that grants only the user and inherits nothing, as the token file of remote control has;
a recording whose list cannot be set is refused. Since 2026-12-20 the file is always a new one: a file or a link of
its name is removed first, so that a file of another user that the user may write keeps neither its owner nor its
mode or list for the recording (comment audit 2026-12-20T01-16-07, finding 3).

### What is recorded (PR #107)

- SDL and the headless platform tag their input events (mouse, keyboard, input methods, window moved, resized,
  activated, closed, drops, quitting). The looper that dispatches a tagged event hands it to the recorder before the
  filters and removes the tag, so a copy sent on is not recorded twice. The recorder runs on the window thread,
  because only there is it certain whether the focus is in a private field.
- Windows are numbered in creation order, popups by their index among the window's open popups; each window first
  records its frame and scale. The initial state holds signature, look, languages and window titles.
- The file is frames of length plus flattened `BMessage`, as for remote control, written per event: a crash loses at
  most the current event, and a cut-off last frame counts as the end.

### Masking

Typing into password fields (`BTextView::HideTyping()`) and into views the application marks with
`BView::SetInputPrivate()`, including the views inside them, is masked: every typed character becomes "•", the key
code 0, and input-method selections are converted. Keys that type no character and key-downs with Command are kept,
with their key code, so the replay performs the editing without the characters and opens a context menu again
(Menu key, Shift+F10). A key that types a character is masked also when Control or Option is held: the window gives
such a key to the focus view, which may type it. (Until 2026-12-19 every key-down with Command, Control or Option
was kept, which let a character typed with Control or Option into the recording in plain text, and kept keys lost
their key code.)

### Replay

`test::Driver::Replay()` sets the look and sends each event at its time through the platform, as rule T2 asks,
advancing the `ManualClock` to the event's time and waiting for idle after each event. If the application runs
differently than recorded, it returns `NotFound` naming the event; without a `ManualClock`, `InvalidArgument`.

### The recorder behind an interface (2026-12-22)

The message loop does not know the recorder: `Looper` and `Window` tell a `PlatformEventObserver`
(`private/platform_event.hpp`), which the recorder installs while it runs. Before, the loop called the recorder, which
knows `Window`, so every program that used a `Message` linked the whole toolkit (ADR-152). The place in the dispatch,
the masking on the window's thread and the cost without a recording, one atomic read, are as before. The test
`MessagingOnly.LinksNoToolkit` looks at the symbols of a program that uses messages only.

## Consequences

**Positive:**

- A user's session becomes a headless, timed regression test.
- Passwords and marked fields never appear in the file; the user can inspect a recording before sharing it.

**Negative:**

- Text in unmarked fields is recorded in plain text; the application has to mark sensitive views itself.
- Replays are only as deterministic as the application: network, file system and randomness must be abstracted by
  the application (spec 20.8).
- The test, not the recording, sets the language.

**Neutral:**

- Recorded in spec 20.8 (T5) and section 24 point 15, overview 20.4 and PR #107.
