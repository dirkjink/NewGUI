# ADR-067: Hidden typing in password fields

**Status:** Accepted  
**Date:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-084 (record and replay masks password fields), ADR-082 (the scripting protocol that must not
read them), ADR-081 (accessibility reports a password role), ADR-006 (assistive technology text counts as typing)

## Context

Record and replay (spec 20.8, rule T5) requires that "Password fields are never recorded in plain text", so
NewGUI first needs password fields. Haiku's `BTextView::HideTyping()` draws hidden text as bullets but still
checks word and line boundaries on the real text, and its clipboard commands beep on hidden text.

The question is how much of the hidden text may leak through behaviour: word jumps, double-click selection, line
breaks, right-to-left runs, scripting.

## Decision

NewGUI ports `BTextView::HideTyping(bool)` / `IsTypingHidden()` and treats hidden text as **one word and one
line**, so that "no boundary reveals anything about the text".

- `TextLayoutOptions::hideText`: every code point, also tab and line break, is measured and drawn as "•" in the
  font of its run; offsets stay those of the real text, so all editing in `BTextView` works unchanged. The caret
  stands only between characters; lines break only where they must; there are no right-to-left runs.
- Turning it on clears the text, as in Haiku, and also discards the undo buffer, so undo cannot bring the old text
  back.
- `kCut` and `kCopy` do nothing on hidden text (Haiku beeps).
- Scripting: `"Value"` and `"Text"` of a `BTextControl` with hidden text cannot be read (`NotSupported`, "the text
  is hidden"), following Haiku's "Do not allow stealing passwords via scripting"; setting stays allowed.
- Accessibility reports the field as `AccessibleRole::PasswordInput` and leaves out its value.

## Consequences

**Positive:**

- No boundary, selection or layout reveals anything about the hidden text, and neither scripting nor the
  clipboard reads it.
- Record and replay can mask password fields by `IsTypingHidden()`.

**Negative:**

- Deviation from Haiku: a double click selects everything, word jumps and Down go to the end, and there is no
  auto-indent in hidden text.
- Copying hidden text fails silently where Haiku beeps.

**Neutral:**

- SDL's password input type (`SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN`, which turns off e.g. word suggestions) is
  not used, because NewGUI starts text input per window, not per field; PR #106 left it for later, and the SDL
  platform does not use it as of this writing.
- Recorded in PR #106; the accessibility role is in `src/TextView.cpp` and `src/TextControl.cpp`.
