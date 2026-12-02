# ADR-077: Clipboard and input methods from the platform

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-072 (the SDL platform), ADR-006 (text from assistive technology), ADR-087 (the virtual clipboard)

## Context

On Haiku, the clipboard is a system service, and input methods are add-ons that talk to the text view through a
messenger: they send `B_INPUT_METHOD_EVENT` messages and expect replies to `B_INPUT_METHOD_LOCATION_REQUEST`. On
Linux, Windows and macOS, both belong to the host system and reach NewGUI through SDL. Copied text must be readable
by other applications, and the system's candidate window must appear next to the caret.

Alternatives recorded: Haiku's input-method messenger with `LocationRequest` replies — not used, because no such
messenger exists; the platform composes.

## Decision

### Clipboard (PR #60)

- `BClipboard` keeps Haiku's API. `Data()` is a `BMessage` with one field per MIME type of type `BTypeCode::Mime`
  (Haiku's `B_MIME_TYPE`); `Clear()`, `Commit()` (also with `failIfChanged`), `Revert()`, the counts and `Unlock()`
  as in Haiku. Clipboards of the same name share their content within the process.
- `BClipboard::System()` (Haiku's `be_clipboard`) is the window system's clipboard when there is a platform, through
  `Platform::SetClipboard()`/`Clipboard()`, callable from any thread; the default reports `NotSupported`.
- SDL, on the main thread: plain text goes through `SDL_SetClipboardText()`/`SDL_GetClipboardText()`; several types
  go through `SDL_SetClipboardData()`, with `"text/plain"` also offered as `"text/plain;charset=utf-8"`. Reading
  takes the text and every other offered type.

### Input methods (PR #62)

- Messages follow Haiku: `kInputMethodEvent` with the opcodes Started, Stopped, Changed and LocationRequest and
  Haiku's fields (`be:string`, `be:confirmed`, `be:selection`, clause bounds). The window hands them to the focus
  view unless menus are open.
- SDL: `SDL_EVENT_TEXT_EDITING` becomes Changed with the uncommitted text; SDL's selection in characters is converted
  to Haiku's byte offsets; empty text becomes Stopped. Finished text still arrives as a key event
  (`SDL_EVENT_TEXT_INPUT`).
- Instead of answering `LocationRequest`, the view reports its caret area to the platform window:
  `PlatformWindow::SetTextInputArea()` and `ClearComposition()` (SDL: `SDL_SetTextInputArea()`,
  `SDL_ClearComposition()`).
- `BTextView` shows the composition inline, types confirmed text through `KeyDown()` as Haiku does, and cancels the
  composition at Haiku's places.

## Consequences

**Positive:**

- Text copied in NewGUI is pasted in other applications and vice versa; several MIME types travel together.
- The system's input methods work in every text view, with the candidate window at the caret.

**Negative:**

- No clipboard watching (`StartWatching()`, `B_CLIPBOARD_CHANGED`) and no `DataSource()`.
- During a composition, control keys (Backspace, arrows, Enter) belong to the input method; Stopped removes an active
  uncommitted text, while Haiku's input method sent it confirmed.
- Not tried with a real ibus or fcitx; that needs a desktop session.

**Neutral:**

- The headless platform has a virtual clipboard for tests.
- Recorded in PR #60 ("BClipboard", "Plattform") and PR #62 ("Abweichungen von Haiku").
