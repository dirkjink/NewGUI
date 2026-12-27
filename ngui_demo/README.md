# ngui-demo

A window with one page for each part of NewGUI, to try the toolkit by hand. It shows the path from the platform's
events to the pixels on screen: messages to the window, views drawing through the look, the window's display lists,
Skia rendering them, and text shaped by the text subsystem.

CI builds the demo but does not run it in a window; it only starts it on the headless platform.

## Build

The demo needs the libraries `ngui::skia`, `ngui::sdl3`, `ngui::svg` and `ngui::text`. In the workspace, the presets
`skia` (Linux, macOS) and `skia-msvc` (Windows) build it:

```sh
cmake --workflow --preset skia
build/skia/ngui_demo/ngui-demo
```

On Linux, SDL3 needs the development headers of the window system; the [README of the workspace](../README.md) lists
the packages. The first build of Skia takes a long time; after that, it comes from vcpkg's binary cache.

On its own, the package builds against an installed libngui that was built with `LIBNGUI_WITH_SKIA`,
`LIBNGUI_WITH_SDL3`, `LIBNGUI_WITH_SVG` and `LIBNGUI_WITH_TEXT`:

```sh
cmake -S ngui_demo -B build/ngui_demo -G Ninja -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/ngui_demo
```

If libngui also has Blend2D (`ngui::blend2d`), the demo can draw with it as a second backend.

The demo is not installed. It reads two directories from beside the executable, and the build copies both there:

| Directory | Contents | Source |
|---|---|---|
| `locale/` | the translations, `locale/<language>/LC_MESSAGES/ngui-demo.mo` | `ngui_demo/data/locale/`, built from `ngui_demo/data/po/*.po` |
| `icons/haiku/` | Haiku's icons that NewGUI does not build in, for the pages "Icons" and "Files" | `libngui/data/icons/haiku/svg/`, or the directory in the cache variable `NGUI_DEMO_ICON_DIR` |

## What it shows

The window "NewGUI" has a menu bar and a tab view with these pages:

| Page | Contents |
|---|---|
| Panels | A button that counts its clicks (Enter clicks it too, as the default button), a label, a slider driving a status bar, a menu field for the slider's hash marks, a spinner for its exact value, an option pop-up for its thumb, a name and a password field, and a list of check boxes in a scroll view; a split view puts both halves side by side. A right click on the label opens a context menu. |
| Notes | A text view to type into, styled from the menu "Text". Text dragged from another application drops in here. |
| Lists | A list view whose items can be dragged to another place, and an outline list view marked as a sidebar. |
| Files | A column list view: sortable by each column title, with columns to move, resize and hide, and folders to expand. |
| Icons | Haiku's icons at 16, 32 and 64 pixels: those NewGUI shows itself (alerts, notifications), file types, a flag; each drawn for the device pixels, so they stay sharp at a higher scale. |
| Colors | A color control (Haiku's 256-color palette at the click of a check box), color wells in their three styles, and a mixer of channel sliders with a mute switch made of picture buttons. |
| About | What NewGUI is. |

| Menu | Items |
|---|---|
| File | Open… (the system's file dialog), Reset (asks in an alert first), Quit |
| Text | Plain, Bold, Large, Red: the style of the selection on the page "Notes" |
| Look | every look the backend can draw; the choice switches all windows at once |
| Options | Linear blending; Sounds (off at first): of alerts, and where a key has no effect in a text |
| Notify | a notification of the system, as information, important or error |
| Help | About |

The menu shortcuts use the command key, which is Alt unless `NGUI_COMMAND_KEY=ctrl` is set: Alt+O opens, Alt+R
resets, Alt+Q quits, and Alt+P, Alt+B and Alt+L set the text style. Alt+Escape opens the menu bar from the keyboard;
the Menu key opens the context menu. Files dropped on the window are listed in an alert. Closing the window quits the
demo.

## Environment variables

Like every NewGUI application, the demo reads the environment variables of the library;
[`docs/feature-toggles.md`](../docs/feature-toggles.md) lists all of them. These are the ones worth trying:

| Variable | Example | Effect |
|---|---|---|
| `NGUI_CONTROL_LOOK` | `haiku`, `flat` | starts with another look than `be` |
| `NGUI_COLOR_SCHEME` | `dark` | dark colors |
| `NGUI_ACCENT_COLOR` | `#e86e14` | another accent color |
| `NGUI_SYSTEM_FONTS` | `on` | the desktop's interface font in every look; `off` in none |
| `NGUI_WINDOW_FRAMES` | `look` | the look draws the window frame |
| `NGUI_BACKEND` | `blend2d` | draws with Blend2D, where the demo has it |
| `NGUI_RENDERER` | `gpu` | renders with Skia on the GPU (OpenGL) |
| `NGUI_LANGUAGE` | `de`, `x-pseudo` | German, or a pseudo-localization that shows too-tight layouts and untranslated texts |
| `NGUI_PLATFORM` | `headless` | runs without a window, as CI does |
| `NGUI_REMOTE_CONTROL` | `1` | allows [`ngui-hey`](../ngui_hey/README.md) to script the demo |
| `NGUI_RECORD` | `demo.rec` | records the input into a file for [`ngui-replay`](../ngui_replay/README.md) |

For example:

```sh
NGUI_CONTROL_LOOK=haiku NGUI_COLOR_SCHEME=dark NGUI_LANGUAGE=de build/skia/ngui_demo/ngui-demo
```

## Translations

The texts go through `LIBNGUI_TRANSLATE()` in the context `Demo`. The German catalog is `data/po/de.po`; after a
change, rebuild the catalog that the demo reads and commit both:

```sh
cd ngui_demo/data/po
msgfmt -c -o ../locale/de/LC_MESSAGES/ngui-demo.mo de.po
```

The build only copies the catalog, so it needs no gettext. The job "Format and spelling" compiles each `.po` with
msgfmt of gettext 0.21 (Ubuntu 24.04) and fails if the result differs from the committed `.mo`.
