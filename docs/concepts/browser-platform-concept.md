# Browser platform: concept for pixel streaming

**Status:** Draft concept, not decided  
**Date:** 2026-12-14  
**Scope:** one user, one browser, local network (LAN)  
**Related:** ADR-008 (bounded peers), ADR-034 (CPU raster), ADR-035 (frame cycle), ADR-053 (window frames),
ADR-064 (Command key), ADR-071 (cursors), ADR-074 (windows without an app_server), ADR-076 (file dialogs),
ADR-077 (clipboard and input methods), ADR-083 (remote control), ADR-087 (headless platform)

This document describes a new platform, `browser`, that lets a NewGUI application run on one machine and be used
from a web browser on another machine on the same network. The application renders its windows on the server, the
same way it does on a desktop, and sends the changed pixels to the browser. The browser shows them and sends mouse,
keyboard and window events back. Nothing of the application runs in the browser.

It is a concept: the sections below describe the intended behavior in detail and lay out implementation options
with a recommendation where one is clear. The decisions it needs are collected in [section 15](#15-open-questions)
and would be recorded as ADRs before the first PR.

## Contents

1. [Goal and scope](#1-goal-and-scope)
2. [How it works at a glance](#2-how-it-works-at-a-glance)
3. [Using it](#3-using-it)
4. [Place in NewGUI's architecture](#4-place-in-newguis-architecture)
5. [Window model in the browser](#5-window-model-in-the-browser)
6. [Pixel path](#6-pixel-path)
7. [Input](#7-input)
8. [Other platform services](#8-other-platform-services)
9. [Session lifecycle](#9-session-lifecycle)
10. [Protocol](#10-protocol)
11. [Security](#11-security)
12. [Implementation approaches](#12-implementation-approaches)
13. [Testing and measurement](#13-testing-and-measurement)
14. [Effort and PR plan](#14-effort-and-pr-plan)
15. [Open questions](#15-open-questions)
16. [Later extensions](#16-later-extensions)

## 1. Goal and scope

### 1.1 Goal

A NewGUI application on a machine without a screen, or on a machine one is not sitting at (a measuring device,
a home server, a Raspberry Pi in a cabinet, a build machine), can be used from any current browser on the LAN as if
it ran locally: windows, menus, dialogs, text input with input methods, clipboard, cursors, light or dark colors.
The application itself is unchanged; the platform is chosen at start.

### 1.2 Requirements

| # | Requirement |
|---|---|
| B1 | An application needs no code changes: choosing the platform by name or environment variable is enough. |
| B2 | What the browser shows is pixel-identical to what the same application renders on the headless platform at the same size and scale. |
| B3 | Only changed pixels travel; a blinking caret costs a few hundred bytes, not a frame. |
| B4 | A slow or paused browser never blocks a window thread or the main thread; frames are coalesced, not queued. |
| B5 | Off unless explicitly enabled. When enabled, a client must present a secret before it sees or controls anything. |
| B6 | One client at a time. A second browser cannot watch along unnoticed. |
| B7 | Input reaches the application as the same messages the SDL platform sends (rule T2 of the test kit), so focus, menus, tracking and shortcuts behave as on the desktop. |
| B8 | Works in current Chrome/Edge, Firefox and Safari on desktop systems, and usably on tablets (touch, on-screen keyboard). |
| B9 | No third-party code in the browser and no build step for the client: it is a few static files embedded in the library. |
| B10 | All bytes that arrive from the network are parsed by code that has fuzz targets (ADR-091) and size limits (ADR-008). |

### 1.3 Non-goals

- **Several users or several simultaneous viewers.** The session model is one person, one browser (B6).
- **Exposure to the internet.** The design assumes a LAN and a single user. Access from outside goes through
  a VPN or an SSH tunnel, never through a forwarded port.
- **Running the application in the browser (WebAssembly).** That is a different goal with different trade-offs:
  threads need cross-origin isolation, `dlopen` is unavailable, and the application's data would live on the
  client.
- **Display-list streaming** (sending DisplayLists instead of pixels). It is a possible later step
  ([section 16](#16-later-extensions)) and shares the window and input protocol with this concept.
- **Mirroring a local screen.** The browser platform replaces the SDL platform in the process; it does not show the
  same windows on a local display at the same time.
- **Audio, video playback and game-style frame rates.** Lossless UI streaming is the target. Content that changes
  every frame over large areas works, but costs bandwidth.

## 2. How it works at a glance

```
 Server (application process)                              Browser (client)
 ┌──────────────────────────────────────────┐              ┌───────────────────────────────┐
 │ Window threads                           │              │ index.html + client.js        │
 │  record DisplayList → render (Skia/CPU)  │              │                               │
 │  → PlatformWindow::present(pixels, dirty)│              │  window manager:              │
 │                │                         │              │   stacking, focus, frames,    │
 │                ▼                         │   WebSocket  │   move, resize, popups        │
 │ Frame store (per window: latest pixels,  │ ───────────► │  one <canvas> per window,     │
 │   union of dirty regions, sequence no.)  │  tiles (PNG) │   drawn from received tiles   │
 │                │                         │              │                               │
 │ Encoder thread(s): tile, compress        │ ◄─────────── │  input capture:               │
 │                │                         │  input, acks │   pointer, wheel, keys,       │
 │ Network thread: HTTP + WebSocket         │              │   composition (hidden         │
 │                │                         │              │   <textarea>), clipboard      │
 │ Main thread: Platform::process_events()  │              │                               │
 │  turns client input into messages        │              │                               │
 └──────────────────────────────────────────┘              └───────────────────────────────┘
```

Terms used below:

- **Server:** the application process with the browser platform.
- **Client:** the page in the browser, served by the server itself.
- **Session:** the one authenticated WebSocket connection between them.
- **Tile:** a rectangle of device pixels, encoded on its own.
- **Frame update:** all tiles of one `present()` call of one window, with a sequence number.

## 3. Using it

### 3.1 Starting an application

```sh
# Listen on all interfaces of the LAN, port 8080
NGUI_PLATFORM=browser NGUI_BROWSER_ADDRESS=0.0.0.0:8080 ./ngui_demo
```

The application prints one line to standard error and, when a logger is set, to the log:

```
ngui: browser platform at http://192.168.1.20:8080/#token=3f9c…e1 (one client; Ctrl+C ends the application)
```

Opening that link shows the application's windows in the browser tab. The token travels in the URL fragment, which
the browser never sends in an HTTP request, so it does not end up in access logs or proxies; the page reads it and
presents it when it opens the WebSocket ([section 11](#11-security)).

Program code can choose the platform as well:

```cpp
app.use_platform("browser");  // same as NGUI_PLATFORM=browser
```

### 3.2 Settings

| Environment variable | Meaning | Default |
|---|---|---|
| `NGUI_PLATFORM=browser` | choose the platform (it has a negative priority, like `headless`, so it is never picked by default) | — |
| `NGUI_BROWSER_ADDRESS` | address and port to listen on | `127.0.0.1:8080` |
| `NGUI_BROWSER_TOKEN_FILE` | file with a fixed token (mode 0600, checked like ADR-083's directory), so a bookmark keeps working | a new random token per start |
| `NGUI_BROWSER_MODE` | `desktop` (windows float on a desktop area) or `app` (the main window fills the tab) | `desktop` |
| `NGUI_BROWSER_SCREEN` | size of the virtual screen while no client is connected, e.g. `1280x800@1` | `1280x800@1` |
| `NGUI_BROWSER_TLS_CERT`, `NGUI_BROWSER_TLS_KEY` | certificate and key for HTTPS (only with the TLS option of [section 12.1](#121-http-and-websocket-server)) | none: plain HTTP |

The default address is the loopback interface. Listening on the LAN needs an explicit address. With the default,
an SSH tunnel is the safe way to reach it from another machine, and gives the page a secure context without any
certificate:

```sh
ssh -L 8080:localhost:8080 device   # then open http://localhost:8080/#token=… on the own machine
```

Each variable has a matching setter on the application (e.g. `Application::set_browser_address()`), following the
pattern of `enable_remote_control()`. The exact API is part of the first ADR.

## 4. Place in NewGUI's architecture

### 4.1 A platform like SDL3 and headless

The browser platform implements `platform::extension::Platform` and `PlatformWindow`, the same interface the SDL3
and headless platforms implement. Everything above that boundary stays unchanged: loopers, windows, the frame cycle,
the looks, the canvas and its backends.

- **Library:** `ngui_browser`, its own target behind a vcpkg feature `browser`, like `ngui_sdl3` (ADR-094: the core
  has no third-party dependencies, features are libraries).
- **Sources:** `libngui/libngui/platform/browser/`, the client files under `platform/browser/client/`, embedded into
  the library at build time (as the icons are) so the program needs no files next to it.
- **Registration:** `BrowserPlatform::add_to_registry()` adds `"browser"` to the `PlatformRegistry` with priority
  −1, so it is only created by name: a program must never open a network port because no display was found.
- **Rendering:** always the CPU presenter path. `draws_lists()` returns false, so windows render with the
  configured backend (Skia or Blend2D) into their CPU surface and call `present(pixels, dirty)` (ADR-034,
  ADR-035). The server needs no GPU.

`HeadlessPlatform` is the natural starting point: it already keeps windows on a virtual screen, their state,
stacking order and last frame, and turns events into messages. The browser platform does the same, with the
client as the source of events and the sink of frames.

### 4.2 Threads

| Thread | Work |
|---|---|
| Main thread (application) | `process_events()` delivers queued client input as messages to the windows' targets; `wait_for_events()` waits on a condition that the network thread and `wake()` signal; `run_queued_work()` runs work other threads queued (ADR-002). |
| Window threads | `present()` copies the dirty regions into the window's frame store and returns at once; other `PlatformWindow` calls update the window's state and queue a protocol message. No window thread ever waits for the network (B4). |
| Encoder thread(s) | take dirty regions from frame stores, split them into tiles, encode them, hand finished updates to the network thread. A small pool (e.g. half the cores, at most 4) so one large window does not delay the caret of another. |
| Network thread | accepts connections, serves the static files, runs the WebSocket, parses client messages into a bounded queue for the main thread, writes server messages. |

All state shared between these threads lives in the platform object behind one mutex per window plus one for the
session, so every `PlatformWindow` method stays callable from any thread at any time (ADR-003).

### 4.3 What the server keeps

The server is authoritative for all window state: frame, title, size limits, shown/hidden, stacking order, which
window is active, the frame layout, the cursor. The client is a view of it that can request changes (a drag of a
title bar is a request to move). When a client connects or reconnects, the server sends the whole state
([section 9](#9-session-lifecycle)); a client therefore never has to remember anything between sessions.

## 5. Window model in the browser

A browser has no window manager for NewGUI's windows. The client therefore is one: it places one `<canvas>` per
window on a desktop area, stacks them, moves and resizes them, and decides which window has the focus. This is
the same role X11's or Wayland's window manager plays for the SDL platform.

### 5.1 Screen

- The **virtual screen** is the browser tab's viewport. `displays()` returns one `DisplayInfo`: `frame` is
  `{0, 0, viewport width, viewport height}` in CSS pixels (NewGUI's logical pixels), `scale` is the browser's
  `devicePixelRatio`, `usable` excludes the client's task strip ([section 5.5](#55-minimizing-and-the-task-strip)).
- A change of the viewport (resizing the browser window) or of `devicePixelRatio` (browser zoom, moving the window
  to another monitor) is a screen change: the windows get `msg_screen_changed`, and with a new scale
  `msg_window_resized` with the new `be:scale`, so they render at the new device-pixel size.
- While no client is connected, the virtual screen has the size of `NGUI_BROWSER_SCREEN`. When a client connects,
  the screen takes the client's size; windows outside it are moved inside, as a window manager does after a
  monitor change.

### 5.2 Windows

| `WindowSpec` / `PlatformWindow` | In the browser |
|---|---|
| `create_platform_window()` | a hidden window; the client creates a `<canvas>` when it is shown |
| `show()`, `hide()` | the canvas (and its frame) appear or disappear; `show()` puts the window in front |
| `move_to()`, `resize_to()`, `frame()` | the server updates the frame and tells the client; the client's moves and resizes arrive as requests, the server applies them (respecting size limits) and answers with `msg_window_moved` / `msg_window_resized` |
| `set_size_limits()` | enforced by the client's resize handles and checked again on the server |
| `set_title()` | shown in the client frame, and as `document.title` for the active window |
| `activate()` | front and focus, `msg_window_activated` as the headless platform does it |
| `send_behind()` | fully supported: the client is the window manager, so restacking is never refused |
| `set_always_on_top()` | a separate layer of the stacking order |
| `minimize()` | see [section 5.5](#55-minimizing-and-the-task-strip) |
| `scale()` | the session's `devicePixelRatio` |
| `outer_frame()` | the window including the client frame |

### 5.3 Frames: client frames or the look's frames

NewGUI windows have two kinds of frames (ADR-053):

- **`WindowFrames::system` (default):** the window system draws the frame. In the browser, the client draws a
  simple frame in HTML and CSS: a title bar with the title and a close button, and resize edges for resizable
  windows. Utility windows get a smaller title bar. A press on the close button sends `msg_quit_requested` to the
  window, as the SDL platform does on a close request.
- **`WindowFrames::look`:** NewGUI draws the look's frame (Be's yellow tab, Haiku's, Flat's) into a transparent
  window. The browser platform reports `has_transparent_windows() == true`, so this works: canvases have an alpha
  channel and the browser composes them. The client uses the `WindowFrameLayout` from `set_frame_layout()` for hit
  testing, exactly as SDL's hit test does: `areas` say which regions move or resize the window, `input` says where
  the window takes the mouse at all, so a click into a shadow reaches the window below.

Because the client draws nothing of its own around a window with a look frame, the browser then shows the same
frames as the desktop.

### 5.4 Popups, tooltips and modal windows

- **Popups** (`WindowSpec::popup`: menus, pop-up menus, completion lists) are canvases without a frame directly above
  their parent, in desktop coordinates, never taking the focus away from the parent (ADR-057).
- **Tooltips** (`WindowSpec::tooltip`) are canvases with `pointer-events: none`, so the mouse reaches what is below.
- **Modal windows** need nothing from the platform: NewGUI implements modality itself (ADR-061).

### 5.5 Minimizing and the task strip

In `desktop` mode the client shows a narrow task strip at the bottom of the tab, with one entry per shown,
non-popup window. A click on an entry activates the window or brings it back. `minimize(true)` hides the canvas and
answers with `msg_minimize`, as a window system does. The strip's height is excluded from `DisplayInfo::usable`.

### 5.6 App mode

In `app` mode there is no desktop: the application's first decorated, resizable window fills the viewport without a
client frame and follows the viewport's size. Other windows (dialogs, alerts, palettes) float above it with client
frames, centered on first show. Nothing in the application changes; the mode only changes how the client lays out
windows. It suits devices with one main window, which is the most likely use of this platform.

## 6. Pixel path

### 6.1 From present() to the frame store

`PlatformWindow::present(pixels, dirty)` receives the window's whole CPU surface and the dirty regions in device
pixels (ADR-035). The browser platform:

1. copies only the dirty regions into the window's **frame store**, a buffer of the window's size, under the window's
   mutex;
2. adds the regions to the store's **pending region** (a union, kept as a small list of rectangles: when it exceeds
   a limit, e.g. 32 rectangles, nearby ones are merged into their bounding box);
3. increments the window's **content version** and signals the encoder pool;
4. returns. The copy is the only work on the window thread: about 1 ms for a full 1920 × 1080 frame on a current
   CPU, far less for typical updates.

A resize replaces the frame store with one of the new size and makes the whole window pending.

### 6.2 Coalescing and flow control

The encoders never work on a queue of frames. They take the latest pixels of the pending region at the moment they
start. If the window presents three frames while an update is being encoded or sent, the next update carries the
union of their regions with the newest pixels. This is the key property for B4: a slow client costs frames, never
memory or latency on the window thread.

Flow control is by acknowledgment:

- every frame update carries a sequence number per window;
- the client acknowledges an update after drawing it (`frame_ack`);
- the server keeps at most **two updates in flight** per window; while two are unacknowledged, the window's pending
  region grows and nothing more is encoded for it;
- when the page is hidden (the Page Visibility API reports `hidden`, e.g. a background tab), the client says so and
  the server stops sending updates; on `visible` it sends the pending region at once.

The limit of two keeps the pipeline full on a LAN (round trip below 1 ms) without building a backlog behind a slow
client. It is a setting of the platform, not of the protocol.

### 6.3 Tiles

A pending region is split into tiles of at most 256 × 256 device pixels, aligned to a grid of the window. Tiles:

- encode in parallel and decode in parallel in the browser;
- allow skipping: the encoder keeps a 64-bit hash of each tile as last sent and drops a tile whose content did not
  change (common after a whole-window repaint, e.g. a look change that keeps most of the background);
- allow a cheap special case: a tile of a single color is sent as that color (8 bytes), which covers large plain
  backgrounds.

### 6.4 Encodings

All encodings are lossless (B2). Text and thin lines must stay exact; the snapshot comparison in
[section 13](#13-testing-and-measurement) depends on it.

| Encoding | Server cost | Size (UI content) | Browser decoding | Notes |
|---|---|---|---|---|
| **PNG**, zlib level 1, filter Sub/Up | moderate | small | native, off the main thread (`createImageBitmap`) | libpng is already a dependency of the tests feature |
| **QOI** | very low (its author measures 20–50× faster than libpng) | similar to PNG on UI | ~150 lines of JavaScript, or in a worker | encoder is ~300 lines, MIT, could be written from the specification |
| **WebP lossless** | high | smallest | native | libwebp would be a new dependency |
| Raw + deflate | low | larger | `DecompressionStream`, then `putImageData` | simplest, a fallback |
| Solid color | none | 8 bytes | trivial | always used where it applies |

**Recommendation:** start with PNG at a fast level, because the browser decodes it natively and off the main
thread, and the encoder is already in the dependency tree. Keep the encoder behind a small interface and measure QOI
against it with the benchmark of [section 13.3](#133-benchmarks); switch if the server-side cost matters on small
devices (a Raspberry Pi encodes PNG noticeably slower than a desktop CPU).

Rough sizes, to be confirmed by the benchmark: a full 1920 × 1080 frame is 8.3 MB raw and typically 0.3–1 MB as PNG
for UI content; on 100 Mbit/s Ethernet that is 25–80 ms, on Gigabit or 5 GHz Wi-Fi a few ms. Typical updates
(caret, hover, a pressed button, a typed character) are a few hundred bytes to a few kilobytes.

### 6.5 Alpha and color

- The frame store holds the window's pixels as rendered: premultiplied RGBA (ADR-037 colors are sRGB, not
  premultiplied, at the API; surfaces are premultiplied).
- **Opaque windows** (the normal case) are encoded as RGB without alpha.
- **Transparent windows** (look frames, menus with shadows) are un-premultiplied and encoded with alpha; the browser
  composes them over what lies below.
- The client draws into canvases in the sRGB color space with no color management or smoothing
  (`imageSmoothingEnabled = false`), so pixels arrive as rendered.

### 6.6 Scale and sharpness

The server renders at the client's `devicePixelRatio`, so text is as sharp as in a native application. A canvas gets
a backing store of exactly the window's device-pixel size and a CSS size of its logical size. For fractional ratios
(1.25, 1.5), the client uses `ResizeObserver` with `devicePixelContentBoxSize` where available, so the canvas maps
1:1 to screen pixels; otherwise it rounds as NewGUI rounds (ADR-031). A canvas that does not map 1:1 would be
resampled by the browser and look blurred, so this is checked by an end-to-end test.

## 7. Input

All input arrives as messages from the main thread's `process_events()`, built the way `sdl_events.cpp` builds
them (rule T2), so the window cannot tell the two platforms apart.

### 7.1 Pointer

The client listens to Pointer Events on the desktop area, not on the individual canvases, and does its own hit
testing through the stacking order and each window's input region ([section 5.3](#53-frames-client-frames-or-the-looks-frames)).

| Browser | NewGUI |
|---|---|
| `pointerdown` | `msg_mouse_down`: `where` in window coordinates (logical), `buttons` (browser button 0/1/2 → 1 primary / 4 tertiary / 2 secondary), `modifiers`, `clicks` |
| `pointerup` | `msg_mouse_up` |
| `pointermove` (coalesced events dropped, only the latest per frame of the browser) | `msg_mouse_moved` |
| leaving a window | `msg_mouse_moved` with `be:exited` |
| `wheel` | `msg_mouse_wheel_changed`: `be:wheel_delta_x/y`, normalized from `deltaMode` (pixels, lines, pages) to SDL's units of one per notch |

- **Click count** is computed on the server with the platform's double-click time and distance, as SDL does, not
  taken from the browser, whose `detail` differs between browsers for pointer events.
- **Capture:** on a press the client calls `setPointerCapture()`, so a drag that leaves the canvas (or the browser
  window) still sends moves and the release to the same window, as a desktop window system does.
- **Context menu:** the browser's own context menu is suppressed on the desktop area; the secondary button reaches
  the application.
- **Touch and pen** are Pointer Events too: a touch is the primary button, a long press the secondary one (as on
  tablets), two-finger scrolling becomes wheel deltas. This makes tablets usable (B8) without NewGUI knowing about
  touch.
- **Mouse idle** (`msg_mouse_idle`) is produced by the window itself, as on every platform.

### 7.2 Keyboard

The client captures keys on a hidden `<textarea>` that has the focus while the application has it. This element is
needed for text input and input methods anyway ([section 7.3](#73-text-and-input-methods)).

- **Key code:** `KeyboardEvent.code` names the physical key (`"KeyA"`, `"ArrowLeft"`, `"ContextMenu"`). The W3C
  values map one-to-one onto USB HID usage IDs, which are NewGUI's key codes (`msg_key_down` `key`). The client
  sends the code string's index in a fixed table; the server maps it. Unknown codes become 0, as specified.
- **Modifiers:** from the event's `shiftKey`, `ctrlKey`, `altKey`, `metaKey` and `getModifierState()` for Caps
  Lock and Num Lock, mapped to `Modifier` bits with the Command key rules of ADR-064. The client reports its
  operating system in the hello message; a client on macOS gets the Mac row of ADR-064 (Cmd is Command), whatever
  the server runs on, so a Mac user presses Cmd+C as usual.
- **Repeat:** `KeyboardEvent.repeat` counts into `be:key_repeat`.
- **Text of a key:** printable keys get their text from the `input` event of the textarea (`insertText`), not from
  `KeyboardEvent.key`, because only the input event is right for dead keys, compose sequences, on-screen keyboards
  and paste. The platform joins key and text into one `msg_key_down` the way the SDL platform joins a key event and
  the following `SDL_EVENT_TEXT_INPUT`.

**Keys the browser keeps.** A web page cannot receive some shortcuts: Ctrl+W, Ctrl+T, Ctrl+N, Ctrl+Tab, Ctrl+Shift+Q
and the like close or open browser tabs and windows before the page sees them, and browsers do not let a page
prevent that. Consequences and mitigations:

- With the default Command key (Alt, ADR-064), NewGUI's own shortcuts (Alt+W, Alt+Q …) are mostly not taken by
  browsers. This is a point in favor of the default.
- In full screen, Chromium-based browsers offer the Keyboard Lock API (`navigator.keyboard.lock()`), which delivers
  these keys to the page; the client uses it when available and in full screen.
- The concept documents the limit; it does not try to work around it.

### 7.3 Text and input methods

Input methods (Chinese, Japanese, Korean, and the on-screen keyboards of tablets) need a real text element with the
focus, placed where the text is typed, so that the system shows its candidate window in the right place.

- `set_text_input_area(rect, cursor)` moves the hidden textarea (transparent, 1 px wide, no caret) to that
  rectangle of the active window, so candidates appear next to the caret.
- `compositionstart` → `msg_input_method_event` with `be:opcode` `input_method_started`.
- `compositionupdate` → `input_method_changed` with `be:string` (the composed text so far), `be:selection` converted
  from UTF-16 offsets to byte offsets, `be:confirmed` false.
- `compositionend` → the confirmed text as `input_method_changed` with `be:confirmed` true, then
  `input_method_stopped`, as ADR-077 describes for SDL.
- `clear_composition()` blurs and refocuses the textarea, which makes browsers drop an open composition.
- The textarea's content is cleared after every input event, so it never grows and never shows anything.

### 7.4 Focus and activation

- The browser tab gaining or losing focus (`focus`/`blur` of the window, `visibilitychange`) sends
  `msg_app_activated` with `active` true or false to the application, and deactivates or reactivates the active
  window, as switching applications on a desktop does.
- A press on a window that is not active activates it before the press is delivered, as the headless platform's
  `activate()` does.

## 8. Other platform services

| Service | Browser platform |
|---|---|
| **Clipboard** (`set_clipboard`, `clipboard`) | See [section 8.1](#81-clipboard). |
| **Cursor** (`set_cursor`, `set_cursor_visible`) | System cursors map to CSS cursor keywords (`default`, `text`, `pointer`, `move`, `grab`, `grabbing`, `not-allowed`, `ew-resize` …, `none`); image cursors as `url(data:image/png…) x y, auto`, with the hotspot. CSS cursors larger than 32 × 32 CSS pixels are not shown by every browser; larger images are scaled down. |
| **File dialogs** (`show_file_dialog`) | See [section 8.2](#82-file-dialogs). |
| **Drag and drop from other applications** | Files dropped from the client's desktop onto a window are uploaded into a temporary folder of the session on the server and delivered as `msg_drop_*` with their server paths; dropped text as `text/plain`. Size limit per drop. Later PR. |
| **Drags to other applications** (`can_drag_to_system`) | false: a drag ends at the browser tab. |
| **Notifications** (`show_notification`) | Shown by the client as a toast in a corner of the tab; a click sends `on_click`. The Web Notifications API would also reach the client's system notifications, but needs a secure context and a permission prompt; optional. |
| **Color scheme** (`color_scheme`) | The client's `prefers-color-scheme`, live through a media query listener; a change sends `system_colors_changed`. The application then follows the *client's* light or dark setting. |
| **Accent color** (`accent_color`) | Where the browser exposes the CSS system color `AccentColor`, the client reads it and sends it; otherwise none. |
| **Transparent windows** (`has_transparent_windows`) | true. |
| **Materials** (`has_materials`, `set_materials`) | Possible with CSS `backdrop-filter: blur(…)` on an element below the canvas at each material area; false in the first version. |
| **System menu bar** | false: menus stay in the windows. |
| **Accessibility** | `is_accessibility_active()` false in the first version; see [section 16](#16-later-extensions). |
| **App metadata** (`set_app_metadata`) | The tab's title and, later, a web app manifest so the page can be installed as an app window. |

### 8.1 Clipboard

The asynchronous Clipboard API (`navigator.clipboard`) exists only in a secure context (HTTPS or `localhost`) and,
for reading, asks for permission in some browsers. Plain HTTP on the LAN is not a secure context. The concept
therefore relies on the `copy` and `paste` events, which work everywhere because they are triggered by the user's
own keystrokes:

- **Copy from the application:** whenever the application sets the system clipboard, the server sends the text and
  other types to the client, which keeps them. When the user presses the copy shortcut, the application handles it
  (Command+C reaches it as a key) and the browser fires a `copy` event on the focused textarea; the client fills
  the event's `clipboardData` with what it keeps. Result: the client's system clipboard has the text.
- **Paste into the application:** the browser fires `paste` on the focused textarea with the client's clipboard
  content. The client sends it to the server *before* the key event, so `clipboard()` returns it when the application
  handles the paste shortcut.
- The client's clipboard and the server's virtual clipboard are therefore synchronized at the moments that matter,
  and never read behind the user's back.

The limit: copy and paste through the application's *menus* (Edit → Paste with the mouse) cannot read the client's
clipboard without the asynchronous API. In a secure context (SSH tunnel, HTTPS) the client uses
`navigator.clipboard.readText()` for that case; on plain HTTP the menu item pastes what the application itself last
copied.

### 8.2 File dialogs

NewGUI's `FilePanel` shows the platform's dialog through `show_file_dialog()` (ADR-076). In the browser, the
client is the window system and supplies the dialog:

- **Recommended:** an HTML dialog in the client that browses the **server's** file system through the protocol
  (`list_directory` requests, answered by the platform with names, kinds, sizes and dates; the filters of the spec
  applied on the server). The result goes back as UTF-8 paths, exactly as from a native dialog. This keeps the
  meaning of paths intact: the application works with files on its own machine.
- **Addition, later:** "Upload…" and "Download" buttons in that dialog, to move a file between the client machine
  and the chosen server folder. This is a convenience of the dialog, not a change of the API.

A file dialog exposes the server's file system to whoever holds the session; that is intended (it is the user's
own machine and account), and it is one more reason for the access rules of [section 11](#11-security).

## 9. Session lifecycle

| Situation | Behavior |
|---|---|
| Application starts | Server listens; windows render as usual into frame stores; nothing is sent. |
| Client opens the page | Static files are served without a token; the page opens the WebSocket and sends `hello` with the token, its viewport, `devicePixelRatio`, color scheme, operating system and protocol version. |
| Token wrong or missing | The connection closes without any data; repeated failures are delayed (rate limit). |
| Token right | `welcome`, then the full state: screen, all windows with their state and stacking order, the cursor, then a full frame update of every shown window. |
| A second client connects while one is active | It gets `busy` and the choice to take over. Taking over needs the token again; the first client then gets `taken_over` and shows a notice with a button to take the session back. Never two at once (B6). |
| Connection drops (Wi-Fi, sleep) | The application goes on; the session counts as inactive; windows keep rendering into frame stores. Input state is reset as when focus leaves an application: buttons up, modifiers released, composition cleared, active window deactivated. |
| Client reconnects | Same as a new connection: the full state and full frames. The client reconnects automatically with backoff and shows "reconnecting…" meanwhile. |
| Tab hidden | Updates pause ([section 6.2](#62-coalescing-and-flow-control)); the session stays. |
| Application quits | The server sends `bye`, closes the connection and the listening socket; the page shows "The application has ended". |

There is deliberately no session state on the client that survives a reload: a reload is a reconnect.

## 10. Protocol

### 10.1 Transport

- **HTTP/1.1** serves three static files (`/`, `/client.js`, `/client.css`) and nothing else; every other path is
  404. Responses carry a strict `Content-Security-Policy` (`default-src 'self'`, no inline script), `no-store`
  caching and `X-Content-Type-Options: nosniff`.
- **One WebSocket** at `/session` (RFC 6455), binary messages only. Text frames, fragmented control frames and
  oversized messages close the connection.
- With the TLS option, the same over HTTPS and `wss:`.

### 10.2 Encoding

Binary, little endian, each message a fixed header (`u16 type`, `u16 flags`, `u32 payload length`) and a payload of
fixed fields plus length-prefixed UTF-8 strings and byte arrays. This keeps the server-side parser small, free of a
JSON dependency, and fuzzable (B10); the client reads it with `DataView`.

Two alternatives were considered:

- **JSON text messages:** easier to debug, but the server would need a JSON parser for untrusted input.
- **Flattened `Message`s** (ADR-021's canonical format, as remote control uses): reuses a fuzzed parser on the
  server, but the client would need a JavaScript implementation of the format. A reasonable choice if the
  protocol is ever to be spoken by other tools; not needed for the first version.

### 10.3 Messages

Client to server:

| Message | Content |
|---|---|
| `hello` | protocol version, token, viewport (CSS px), `devicePixelRatio`, color scheme, client OS, mode request |
| `screen_changed` | viewport, `devicePixelRatio` |
| `pointer` | window id, kind (down, up, move, leave), position (logical, window coordinates), buttons, modifiers, pointer type |
| `wheel` | window id, position, delta x/y (normalized), modifiers |
| `key` | down/up, key code, modifiers, repeat |
| `text` | UTF-8 text typed (the `input` event), modifiers |
| `composition` | started / changed / committed / stopped, text, selection |
| `window_request` | window id, move / resize / close / activate / minimize / restore, rectangle |
| `frame_ack` | window id, sequence number |
| `clipboard` | MIME type → bytes (from a `paste` event) |
| `visibility` | visible / hidden |
| `color_scheme` | light / dark, accent color |
| `dialog_request` | `list_directory` and the dialog's result (paths or cancel) |
| `notification_click` | notification id |

Server to client:

| Message | Content |
|---|---|
| `welcome` / `busy` / `taken_over` / `bye` | session state |
| `screen` | virtual screen and usable area |
| `window_created` | window id and its `WindowSpec` (title, frame, decorated, resizable, utility, popup, tooltip, parent, transparent) |
| `window_changed` | window id and the changed fields: title, frame, size limits, shown, minimized, always on top, decorated, active |
| `window_destroyed` | window id |
| `stacking` | the order of all windows, front first |
| `frame_layout` | window id, content offset, input regions, hit areas |
| `frame_update` | window id, sequence number, window size in device pixels, scale, tiles (rectangle, encoding, bytes) |
| `cursor` / `cursor_visible` | system cursor id or image; shown or not |
| `text_input_area` / `clear_composition` | rectangle and caret offset |
| `clipboard` | MIME type → bytes, kept by the client for the next `copy` event |
| `notification` | the toast to show |
| `dialog` | open a file dialog (spec), directory listings |

### 10.4 Versioning and limits

- `hello` carries the protocol version; the server answers an unknown major version with `bye` and a reason the page
  can show ("This page belongs to another version; reload").
- Because the server serves the client itself, both are always the same version except for a page that stays open
  across an update of the application; the version check covers that case.
- Limits (ADR-008): 64 KiB per message before authentication, 1 MiB per message afterwards (16 MiB for a
  clipboard paste or an upload chunk), a bounded input queue (e.g. 1024 events; on overflow, moves are dropped
  before presses and keys), and at most one connection being authenticated at a time.

## 11. Security

### 11.1 Threat model

The application is reachable on the LAN. Others on the same network (guests on the Wi-Fi, other devices, malware on
another machine) must not be able to see the application's windows, type into it, or read its clipboard or files.
Websites the user visits in the same browser must not be able to drive the session (cross-site WebSocket
hijacking, DNS rebinding). The user themself, holding the token, is trusted: the session is as powerful as sitting
at the machine.

This deliberately differs from ADR-083, whose rule T4 says remote control "must never be reachable over the
network". The browser platform is a separate feature with a separate decision; its ADR has to record why network
exposure is acceptable here and under which conditions.

### 11.2 Rules

| # | Rule |
|---|---|
| S1 | Off by default; created only by name; the platform never starts because no display was found. |
| S2 | Listens on `127.0.0.1` unless an address is given explicitly. |
| S3 | Every session starts with the token: 32 random bytes (`getentropy()` / `BCryptGenRandom()`), compared in constant time, as ADR-083 does. A token file is read only if it is the user's own, mode 0600, not a link. |
| S4 | The WebSocket handshake checks `Origin` against the page's own origin and `Host` against the configured address, its IP or `localhost`; this stops other websites and DNS rebinding. |
| S5 | Failed authentication closes without a reply; after three failures from an address, further attempts are delayed exponentially. |
| S6 | One session at a time; taking over needs the token (B6). |
| S7 | All parsing of network input has fuzz targets and size limits (B10): HTTP request line and headers, WebSocket frames, every protocol message, clipboard data, file names of uploads. |
| S8 | No token in logs or URLs sent to the server; the printed URL carries it in the fragment only. |
| S9 | Static responses send a strict Content Security Policy and no third-party resources; the client contains no `eval` and no HTML built from server strings (titles and file names are set as text). |
| S10 | Uploads land in a private temporary folder of the session (mode 0700), with sanitized names; never written to a path the client names. |

### 11.3 Encryption

On a LAN without TLS, someone who can read the traffic (an open Wi-Fi, a compromised switch) sees the token and the
screen. Three ways to encrypt, in order of preference:

1. **SSH tunnel** to the default loopback address: no certificate, encrypted, a secure context in the browser.
   Recommended and documented first.
2. **Reverse proxy** with TLS (Caddy, nginx) in front of the loopback address: for a permanent installation.
3. **Built-in TLS** with a certificate and key given by the user (option of [section 12.1](#121-http-and-websocket-server)).
   Self-signed certificates make browsers warn once; that is acceptable for a single user who knows the device.

Plain HTTP on the LAN stays possible (with S3–S5 it is no open door), but the documentation names its limit.

## 12. Implementation approaches

### 12.1 HTTP and WebSocket server

| Option | License | TLS | Fit |
|---|---|---|---|
| **Own minimal server** (HTTP/1.1 for three files + RFC 6455) | MIT (own) | no; through SSH or a proxy | ~1,000–1,500 lines with SHA-1 and Base64 for the handshake; no dependency; fully fuzzable; same style as the remote-control transport, which already handles sockets on all three systems |
| **CivetWeb** | MIT | OpenSSL (loaded at run time or linked) | embeddable C library, WebSocket built in, simple API, in vcpkg |
| **libwebsockets** | MIT | OpenSSL or mbedTLS | mature and fast, but a large, callback-heavy C API; in vcpkg |
| **uWebSockets** | Apache-2.0 | through uSockets | very fast, C++, but its event loop wants to own the thread; in vcpkg |
| **Boost.Beast** | BSL-1.0 | Asio + OpenSSL | complete, but pulls in Boost |

**Recommendation:** the own minimal server for the first PRs. The server only has to serve three files and one
WebSocket to one client; the attack surface is small, the code is ours to fuzz, and the project avoids a network
library dependency with its own vulnerability history (ADR-099). Encryption comes from an SSH tunnel or a proxy
([section 11.3](#113-encryption)). If built-in TLS turns out to be needed, CivetWeb is the most suitable library and
would replace only the transport layer, not the protocol.

### 12.2 Encoders

PNG through libpng (already in vcpkg for the tests feature, then also a dependency of `browser`), behind an
`Encoder` interface with `encode(tile) → bytes`; QOI as an own implementation if measurements favor it
([section 6.4](#64-encodings)).

### 12.3 Client

- Plain modern JavaScript (ES modules), one HTML and one CSS file, no framework, no npm, no build step (B9). No new
  ecosystem for Dependabot.
- Decoding of PNG tiles through `createImageBitmap(blob)`, which browsers run off the main thread, then
  `drawImage` into the window's canvas; QOI, if chosen, in a Web Worker writing into an `ImageData`.
- Window manager, hit testing, task strip and file dialog as small modules; the whole client is expected at
  1,500–2,500 lines.
- Embedded into `ngui_browser` as byte arrays generated at build time, with fixed timestamps so builds stay
  reproducible (ADR-098).

### 12.4 Alternative without code: an X server and VNC

For comparison, a NewGUI application can be used from a browser today without any new code: run it with the SDL
platform under Xvfb, export the display with x11vnc and show it with noVNC in the browser. This is a fair
stopgap, and the reason to build a platform anyway is what it cannot do:

| | Xvfb + VNC + noVNC | Browser platform |
|---|---|---|
| Code in NewGUI | none | new platform and client |
| Dirty regions | guessed by polling or damage tracking of the whole screen | exact, from the frame cycle |
| Scale | fixed screen DPI | the client's `devicePixelRatio`, live |
| Windows | one remote screen, X window manager inside it | real browser-side window management, app mode |
| Input methods, on-screen keyboards | mostly not | through the hidden textarea |
| Clipboard | text through VNC's side channel | `copy`/`paste` events, all MIME text types |
| Light/dark | the server's setting | the client's setting |
| Security | VNC password (8 characters) unless tunneled | token, origin checks, one session |
| Processes to run | four (Xvfb, WM, x11vnc, websockify) | one |

The VNC route is worth writing down in the documentation as a workaround until the platform exists.

## 13. Testing and measurement

### 13.1 Unit and fuzz tests

- Protocol encoder and decoder: round trips of every message; malformed input is rejected with the right error.
- WebSocket framing and the HTTP parser: RFC 6455 test vectors for the handshake; masking, fragmentation and size
  limits.
- Frame store: coalescing of regions, tiling, skipping unchanged tiles, flow control with a fake client that
  acknowledges late or never.
- Key code table: every W3C `code` maps to the HID usage NewGUI uses.
- Fuzz targets (ADR-091) for the HTTP request parser, WebSocket frames and every client message type.

### 13.2 Integration tests

- **Pixel identity (B2):** an application on the browser platform, driven by a small C++ WebSocket test client,
  versus the same application on the headless platform; the test client decodes all frame updates and the result
  must equal the headless frame byte for byte.
- **Input parity (B7):** the test client sends pointer and key sequences; the messages the window receives must
  equal those the test kit's driver produces for the same actions (the driver sends what `sdl_events.cpp` sends).
- **Flow control (B4):** a client that never acknowledges; the window thread's `present()` time must stay constant
  and memory bounded.
- **Security:** wrong tokens, foreign `Origin` and `Host` headers, a second client, oversized messages.

### 13.3 Benchmarks

A benchmark in `ngui_bench` (ADR-093, reported, not gated): encoding cost and size per tile and per frame for the
demo's windows at 1× and 2× scale, for PNG levels and QOI. The numbers decide [section 6.4](#64-encodings) and
document what a frame costs on small devices.

### 13.4 End-to-end in a real browser

In a container like the AT-SPI end-to-end test: the demo on the browser platform, a headless Chromium driven by
Playwright (Python), checks that windows appear, a click on a button arrives, typed text and an IME composition
reach a text field (Chromium's input method testing hooks), copy and paste work, and a screenshot of the page at
`devicePixelRatio` 1, 1.5 and 2 equals the server's frame (sharpness check of [section 6.6](#66-scale-and-sharpness)).
Firefox runs the same tests where Playwright supports it. Playwright brings a pip dependency for the test
container only, pinned and covered by Dependabot.

## 14. Effort and PR plan

| PR | Content | Rough size |
|---|---|---|
| 0 | ADRs: browser platform and network exposure; protocol and encoding; server without a library | docs only |
| 1 | `ngui_browser` core: own HTTP + WebSocket server, token, one session, window model in `desktop` mode with client frames, pointer, wheel, keys with text, PNG tiles with coalescing and flow control, cursor, screen and scale, color scheme; unit, fuzz and integration tests | 4,000–5,000 lines incl. client and tests |
| 2 | Input methods, clipboard, look frames (hit areas, input regions), popups/tooltips polish, `app` mode, task strip, touch | 1,500–2,500 lines |
| 3 | File dialog over the server's file system, notifications as toasts, drops with upload, reconnect and takeover polish, end-to-end tests in CI | 2,000–3,000 lines |
| later | QOI encoder if measured faster; built-in TLS; materials; accessibility mirror; display-list streaming | — |

The first PR alone makes most applications usable from a browser. Each PR is opened as a draft until CI is green
on all platforms, one at a time, as usual.

## 15. Open questions

1. **Name of the platform:** `browser` (describes where it shows, ADR-018) or `web`?
2. **Default mode:** `desktop` or `app`? A device with one main window suggests `app`.
3. **Server:** own minimal server without TLS (recommended) or CivetWeb with built-in TLS from the start?
4. **Plain HTTP on the LAN:** allowed with a warning on start (recommended), or refused unless TLS or loopback?
5. **Token:** a new one per start (safer) or a fixed one from a file by default (bookmarks keep working)?
6. **Encoding:** PNG first and QOI after measuring (recommended), or decide by benchmark before PR 1?
7. **Client OS for the Command key:** follow the client's OS (recommended: a Mac user expects Cmd) or always the
   server's mapping?
8. **File dialog:** server file system only (recommended), or also upload/download in the first version?
9. **Platforms of the server:** Linux only at first (most likely for headless devices), or Windows and macOS from
   the start (the socket code of remote control already covers them)?

## 16. Later extensions

- **Display-list streaming.** Instead of pixels, the server sends serialized DisplayLists (`DisplayList::serialize()`
  is versioned, canonical and fuzzed, ADR-027), and the client renders them with NewGUI's Skia backend compiled to
  WebAssembly. Much less bandwidth and resolution independence, at the cost of transferring fonts and images to the
  client and a WebAssembly build of the backend. The window, input and session protocol of this concept stays as
  it is; only `frame_update` gets a second form.
- **Accessibility mirror.** The window's `AccessibleTree` mirrored into an invisible DOM with ARIA roles above the
  canvases, as Flutter's web engine does with its semantics tree. Screen readers on the client could then read the
  application.
- **Materials** through CSS `backdrop-filter`.
- **Installable app window:** a web app manifest, so Chromium-based browsers can open the session in its own
  window without browser UI, which also frees more keyboard shortcuts.
- **Scroll by copy:** a window that scrolls could report the moved rectangle, and the client would copy it
  instead of receiving the pixels again (VNC's CopyRect). This needs a hint from the frame cycle and is only worth
  it if benchmarks show scrolling as the expensive case.
