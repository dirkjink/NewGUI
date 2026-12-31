# ngui-gallery

One window that shows how NewGUI looks, made for the places where people first meet the library: the README and the
docs site. The window is a file browser, the kind of window that needs most of the controls at once: a menu bar, a
toolbar, a sidebar of places with a disk gauge, a table of files with icons and progress bars, and an inspector with
tabs, a menu field, radio buttons, a slider, a color well, a spinner, check boxes (one half on), a switch and buttons
(one the default button, one disabled). Every control is the library's own, drawn by the current look; the files are
made up, and nothing in the window touches the file system.

With `--snapshot` the gallery draws the window into PNG files instead of opening it: in every look, light and dark,
without a screen. The pictures show the window in the frame its look draws (Haiku's tab), with a soft shadow, on a
transparent background, so that they sit on light and dark pages alike. The Docs workflow draws them from the commit
it deploys and publishes them on the docs site, where the README's picture comes from; none of them is checked in.

Where [`ngui-demo`](../ngui_demo/README.md) is for trying the library out, the gallery is for looking at it.

## Build

The gallery needs the libraries `ngui::svg`, `ngui::text` and a drawing backend, `ngui::skia` or `ngui::blend2d`;
with `ngui::sdl3` it also opens its window on the screen, without it only takes the screenshots. In the workspace, the
presets `skia` (Linux, macOS) and `skia-msvc` (Windows) build it with the other programs (`NEWGUI_BUILD_DEMO`), the
preset `bench` builds it without them (`NEWGUI_BUILD_GALLERY`):

```sh
cmake --workflow --preset skia
build/skia/ngui_gallery/ngui-gallery
```

On its own, the package builds against an installed libngui, with the icons as below:

```sh
cmake --build build/ngui_gallery
```

The gallery is not installed. It reads Haiku's icons that NewGUI does not build in from `icons/haiku/` beside the
executable; the build copies them there from the directory in the cache variable `NGUI_GALLERY_ICON_DIR`. The presets
set it to `libngui/data/icons/haiku/svg/`; built on its own against an installation with the component
`libngui_icons`, the gallery takes the directory the package names in `LIBNGUI_ICON_DIR`
(`<prefix>/share/libngui/icons/haiku`):

```sh
cmake -S ngui_gallery -B build/ngui_gallery -G Ninja -DCMAKE_PREFIX_PATH=<prefix> \
  -DNGUI_GALLERY_ICON_DIR=<prefix>/share/libngui/icons/haiku
```

Without them the configuration warns, and the window and its screenshots show only the icons NewGUI builds in.

## The window

Without options, the gallery opens its window. The toolbar's **Look** pop-up switches the look of the application
(`LookRegistry::set_current()`), at once for every view. **Colors** chooses light or dark colors, or those of the
system (`Application::set_color_scheme()`), and for dark colors whether they are the look's own, designed ones or
computed from its light ones: **Dark, inverted** and **System, inverted** (`Application::set_dark_colors()`,
`DarkColors::inverted`). **Accent** chooses the accent color (`Application::set_accent_color()`): **System**, which
shows only while the colors follow the system; **Look**; one of eight fixed colors; or **Own**, the color of the well
beside it, which the well's color picker sets. Choosing a file in the table shows it in the inspector's head and the
status line. **Apply** on the page "Appearance" applies nothing, but its message has a sound (`sound::assign()`), as
have the alerts; **View › Sounds** switches them off (`sound::set_enabled()`). **View › Larger**, **Smaller** and **Normal size** (Command and +, - or 0) change the size of the whole interface (`Application::set_ui_scale()`). **Help › About NewGUI Gallery** opens an alert; **File › Close window** (Command+W) quits. The other menu
items and controls only show themselves.

The look draws the frame of the window too (`Application::set_window_frames(WindowFrames::look)`), such as the yellow
tab of the look `be`; it changes with the look. `NGUI_WINDOW_FRAMES=system` gives the window the frame of the window
system, and `NGUI_WINDOW_FRAMES=look:be` keeps the frame of one look. Where windows cannot be transparent (X11 without
a compositor), the frame of the window system stays. A window with the frame of a look is drawn on the CPU.

## Screenshots

```sh
ngui-gallery --snapshot <directory> [--scale <factor>] [--look <id>]...
```

| Option | Meaning |
|---|---|
| `--snapshot <directory>` | draws the window into `<directory>/gallery-<look>-<light\|dark>.png`, making the directory if needed, and quits |
| `--scale <factor>` | device pixels per logical pixel, 1 to 4 (default 1); the Docs workflow takes 2 |
| `--look <id>` | only this look, given more than once for several; by default every look registered (`be`, `haiku`, `flat`) |

The gallery runs on the headless platform (`platform::HeadlessPlatform`) at the scale given, whatever `NGUI_PLATFORM`
says, so it needs no window system. For each look and color scheme it opens the window in its screenshot form (of a
fixed size, inside a `DesktopFrame` that draws the look's `WindowDecorator` and the shadow), and takes two snapshots
with `Window::snapshot()`: one on a black desktop, one on a white one. Where the two differ, the desktop shows
through, and by how much gives the pixel's transparency (difference matting); the window's own pixels are equal in
both. `gfx::encode_png()` writes the result. It prints each file with its size and ends with 0, or with 1 and the
reason on stderr if a look is unknown or a picture cannot be drawn or written; a wrong option ends with 2.

The pictures are reproducible from the sources: the same commit, backend and fonts draw the same pixels. The colors
are the looks' own (an explicit light or dark scheme takes no system accent color).

To build the docs site locally, draw the pictures into `docs/gallery/` first, as the Docs workflow does; the site's
start page shows them, and `mkdocs build --strict` fails without them:

```sh
build/bench/ngui_gallery/ngui-gallery --snapshot docs/gallery --scale 2
```

## The window in the language of ADR-146

[`ngui_gallery/gallery_window.ngui`](ngui_gallery/gallery_window.ngui) describes the content of the window in the
user interface description language that [ADR-146](../docs/adr/146-ui-description-language.md) proposes; the ADR
names this window as its acceptance test. The language has no compiler yet, so the file is not built:
`GalleryWindow` builds the same tree in C++, with the same names. [docs/ui-description.md](docs/ui-description.md)
says what the two share, how the file is checked, where the ADR settles what describing the window found, and what
is still open.

With `NGUI_REMOTE_CONTROL` set, the gallery takes remote control (`remote::install()`), so `ngui-hey` reaches its
views by the names of the file.

## Code

| File | Contents |
|---|---|
| `ngui_gallery/ngui_gallery.cpp` | `main()`, the options, the application and the screenshots: the snapshot loop and the difference matting |
| `ngui_gallery/gallery_window.hpp`, `.cpp` | the window: menu bar, toolbar, sidebar, table, inspector with its three pages, the look, colors and accent choices |
| `ngui_gallery/gallery_window.ngui` | the window's content in the language of ADR-146; not built |
| `ngui_gallery/gallery_views.hpp`, `.cpp` | what the gallery adds: a toolbar button of a fixed size, the inspector's head, and `DesktopFrame` |

Haiku's icons are `gfx::Icon`s, drawn from their SVG files for the window's scale, so that they stay sharp at
`--scale 2`.
