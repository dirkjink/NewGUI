# ADR-078: Drag and drop through MIME fields

**Status:** Accepted  
**Date:** 2026-11-27  
**Deciders:** Maintainer  
**Related:** ADR-008 (the cap on X11 drop data), ADR-072 (the SDL platform), ADR-075 (Xlib and libXcursor at run
time), ADR-076 (files as paths), ADR-057 (the drag image as a popup)

## Context

On Haiku, drag and drop carries a `BMessage` with the mouse, and the app_server delivers it; every application
speaks `BMessage`. Other programs on Linux, Windows and macOS speak OLE, NSPasteboard, XDND or the Wayland data
device. SDL accepts only files and text on a drop and starts no drags. Within the application, a drag has to cross
window threads, and a `BMessage` cannot carry a messenger for the reply.

For Wayland the sources record two rejected alternatives (PR #166):

1. **An own second `wl_data_device`** beside SDL's: Mutter serves only the newest device of a program, for drops and
   for the clipboard, so SDL's clipboard would be dead under GNOME.
2. **Patching SDL's Wayland driver** as an overlay port, estimated at 1,200 to 1,900 lines with tests under Sway: it
   would have to be maintained with every SDL update.

## Decision

### Inside the application (PR #131)

`BView::DragMessage()` works as on Haiku, between views and between the application's windows. The drag image is the
view's excerpt (Haiku showed only an outline) or an own `BBitmap`, moved in an input-less popup. The source window
receives all mouse moves until release and finds the target through the window directory, which now keeps frames,
visibility and front-to-back order. The target gets `kDragTrack` and gives its views `MouseMoved()` with the real
message. Replies go to `replyTo`, kept in a registry under the drag number.

### Out of and into the application (PR #132)

A drag that leaves the application's windows goes to the system only if the message has **MIME fields**
(`BTypeCode::Mime`, field name = MIME type) or `"paths"`, which become a `text/uri-list` of `file://` URIs; otherwise
it stays inside. A drop from outside arrives as `kMimeData` with one field per MIME type; files from a
`text/uri-list` arrive as `kSimpleData` with `"paths"`.

| System | Mechanism | In | Out |
|---|---|---|---|
| Windows | OLE: own `IDataObject`, `IDropSource`; NewGUI's `IDropTarget` replaces SDL's (PR #132) | all MIME types | yes |
| macOS | NSPasteboard; SDL's `performDragOperation:` replaced with `class_replaceMethod` (PR #135) | all MIME types | yes |
| X11 | own XDND through `SDL_SetX11EventHook`, Xlib loaded at run time; INCR both ways, chunks over 256 KiB; drag cursors from the cursor theme via libXcursor (PRs #136, #137, #175) | all offered types | yes |
| Wayland | SDL's own handling (PR #166) | files and text | no |

On macOS and X11 drop data travels as a `DropPayload` event through SDL's queue, so it stays in order with SDL's begin
and position events. On Windows NewGUI's drop target sends the messages of the whole drag to the window itself:
`DoDragDrop()` runs OLE's modal loop on the main thread until a drag of the application's own ends, and SDL's queue is
not handled meanwhile, so a window under the drag would learn of it only after the drop. The begin and position events
come from the same target there, so the order holds, and the same functions make the messages on every system
(`sdl_events.hpp`). Under XWayland (SDL's x11 driver) XDND applies.

## Consequences

**Positive:**

- Drags carry any MIME type to and from other programs on Windows, macOS and X11.
- Inside the application, the user sees the dragged content instead of an outline.

**Negative:**

- Under Wayland only files and text come in and nothing goes out, until SDL can do more; listed as a deviation in
  overview 25.1.
- The bridges replace parts of SDL (its OLE drop target, a method of its Cocoa window class, its X11 event handling)
  and inject a `kMouseUp`, because OLE and AppKit keep the button release for themselves.
- X11 drop data is capped at 64 MiB per type (ADR-008).

**Neutral:**

- Recorded in PR #131, PR #132, PR #135, PR #136, PR #137, PR #166 and PR #175, `toolkit-gesamtumfang.md` row P4 and
  overview 15.3.

## Addendum: one reading of the offered names (2026-12-23)

`mime_of()` in `platform/private/mime_type_names.hpp` turns the name under which another program offers data into a
MIME type, for XDND, the clipboard and OLE. Parameters are cut off everywhere: on Windows a format such as
`image/png;q=1` used to reach the view with them. The clipboard also takes `TEXT` and `STRING` as plain text, and OLE
the registered format `PNG`.
