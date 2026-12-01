# ADR-006: Text from assistive technology counts as typing

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer

## Context

Screen readers can edit a BTextView through the accessibility actions `SetValue` and `ReplaceSelectedText`
(`BTextView::PerformAccessibleAction()`). `SetValue` called `SetText()`, which has no limit;
`ReplaceSelectedText` deleted the selection and inserted with `Insert()`, which drops a text that does not fit as
a whole. Neither filtered the characters `DisallowChar()` names.

Open question Q16 of the defect analysis: does such text count as typing? If not, the invariant
`TextLength() ≤ MaxBytes()` breaks and a numeric field accepts letters; `ReplaceSelectedText` with too long a
text deleted the selection and inserted nothing. Haiku has no assistive-technology API to compare with.

Options:

1. **Like typing:** `MaxBytes()` and `DisallowChar()` apply.
2. **Like program code:** no limits, as `SetText()`; document it.

## Decision

Text from assistive technology **counts as typing** (option 1). The screen reader types on behalf of the user.

- Both actions share one path. Disallowed characters are removed with `_FilterDisallowedChars()`, the filter
  paste and drop use.
- What does not fit into `MaxBytes()` — minus the text that stays outside the replaced range — is cut, never
  inside a UTF-8 code point. Unlike a paste, which is refused as a whole, the text is shortened: the user hears
  what was entered and can correct it.
- `SetValue` replaces the whole text, `ReplaceSelectedText` the selection; the caret goes after the new text.
- Both record in the typing undo buffer, so they can be undone and `UndoState()` reports typing.
- `BTextControl`'s `SetValue` forwards to its text view under the same rules.

## Consequences

**Positive:**

- `TextLength() ≤ MaxBytes()` holds for every way text enters a text view except the program's own `SetText()`.
- Fields that restrict their characters stay restricted for screen-reader users.

**Negative:**

- Behaviour changes for assistive technology: after `SetValue` the caret is at the end (before: at 0), and the
  edit can be undone (before: not).

**Neutral:**

- `SetText()` and `Insert()` from program code stay unlimited and unfiltered; their documentation says so.
- Implemented in PR #261.
