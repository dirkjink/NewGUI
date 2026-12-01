# ADR-079: System notifications

**Status:** Accepted  
**Date:** 2026-11-27  
**Deciders:** Maintainer  
**Related:** ADR-003 (Send() from any thread at any time), ADR-075 (libdbus at run time), ADR-068 (the default
icons), ADR-087 (notifications in the headless platform)

## Context

Haiku's `BNotification` goes to its notification server; a click can launch a program or open files. Linux, Windows
and macOS each have their own notification service with its own constraints: a D-Bus service on Linux desktops,
the notification area and its toasts on Windows, and `UNUserNotificationCenter` on macOS, which accepts only
programs inside an app bundle and throws an exception for others.

The sources record the per-system choice as decided before the work started ("as decided") and no alternatives to
it.

## Decision

### API (PR #139)

`BNotification` is ported from Haiku (MIT): type (information, important, error, progress), group, title, content,
`MessageID()` (a notification with the same ID replaces the previous one), progress clamped to 0..1, an icon copied
from a `BBitmap`. `Send(timeout)` returns `std::expected` and reports `NotSupported` without a running application.

Deviations from Haiku: a click sends the message from `SetOnClickMessage()` to the application instead of launching
a program or opening files; no archiving; `SourceName()` is the end of the signature. Without an own icon, Haiku's
icon for the type is shown (PR #153).

### Platforms

`Platform::ShowNotification(NotificationSpec)` reports `NotSupported` by default.

| System | Mechanism |
|---|---|
| Linux | `org.freedesktop.Notifications` over its own session-bus connection and thread, libdbus loaded at run time; group → `app_name`, important and error → urgency critical, progress as hint `value`, icon as `image-data`; clicks through `ActionInvoked` "default". Without a session bus `NotSupported`, since libdbus would otherwise try to start a bus over X11 (PR #139) |
| Windows | a balloon of an icon in the notification area (`Shell_NotifyIcon`) with a hidden window on its own thread, shown as a toast by Windows 10 and 11; needs neither an AUMID nor a Start-menu shortcut; a new balloon replaces the shown one; re-created after an Explorer restart (PR #141) |
| macOS | `UNUserNotificationCenter`, only inside an app bundle, otherwise `NotSupported` instead of a crash; asks for permission when showing; important and error are time-sensitive; icon as a PNG attachment (PR #142) |
| Headless | records notifications and can click them for tests |

## Consequences

**Positive:**

- One API on three systems; a click is an ordinary message, filterable and handled on the application's thread.
- Tests can check and click notifications without a desktop.

**Negative:**

- On macOS, notifications work only for bundled programs; listed as a deviation in overview 25.1.
- Progress is shown as a percentage in the text on Windows and macOS; Windows shows one balloon at a time and limits
  title and text to 63 and 255 UTF-16 units.
- Haiku's launch-on-click behaviour is not available.

**Neutral:**

- macOS has no timeout; a notification stays until the user removes it.
- Recorded in PR #139, PR #141, PR #142, PR #153, `toolkit-gesamtumfang.md` row P5 and overview chapter 16.
