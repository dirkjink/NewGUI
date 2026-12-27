# ngui-showcase

NewGUI's functions, one topic per window. Every window has the menus **Look** and **Colors**, which switch the look
and the colors of the whole application independently of each other (light or dark, dark colors designed or inverted,
the accent color), and beside its topic a **message
monitor**: the messages the window's looper dispatches, as they come, with their command, the handler they go to and
their fields. A look also loads as a **plugin** from a file, and when the loader refuses one, the showcase says why.

Where [`ngui-demo`](../ngui_demo/README.md) puts everything into one window with tabs, the showcase gives each topic a
window of its own, so that the windows' loopers, their messages and the application's broadcasts can be watched side
by side.

CI builds the showcase, in the workspace and on its own against an installation, and starts it on the headless
platform, but does not run it in a window.

## Build

The showcase needs the libraries `ngui::svg`, `ngui::text` and a drawing backend, `ngui::skia` or `ngui::blend2d`;
with `ngui::sdl3` it opens real windows, without it runs on the headless platform only. In the workspace, the presets
`skia` (Linux, macOS) and `skia-msvc` (Windows) build it with the other programs (`NEWGUI_BUILD_DEMO`):

```sh
cmake --workflow --preset skia
build/skia/ngui_showcase/ngui-showcase
```

On its own, the package builds against an installed libngui, with the icons as below:

```sh
cmake --build build/ngui_showcase
```

The showcase is not installed. It reads Haiku's icons that NewGUI does not build in, for the windows "Drawing" and
"Drag and drop", from `icons/haiku/` beside the executable; the build copies them there from the directory in the
cache variable `NGUI_SHOWCASE_ICON_DIR`. The presets set it to `libngui/data/icons/haiku/svg/`; built on its own
against an installation with the component `libngui_icons`, the showcase takes the directory the package names in
`LIBNGUI_ICON_DIR` (`<prefix>/share/libngui/icons/haiku`):

```sh
cmake -S ngui_showcase -B build/ngui_showcase -G Ninja -DCMAKE_PREFIX_PATH=<prefix> \
  -DNGUI_SHOWCASE_ICON_DIR=<prefix>/share/libngui/icons/haiku
```

Without them the configuration warns, and those windows show only the icons NewGUI builds in.

## The windows

The window "NewGUI Showcase" opens at start; its buttons, and the menu **Topics** of every window, open the others or
bring them to the front. Closing it quits the showcase.

| Window | What it shows |
|---|---|
| NewGUI Showcase | What NewGUI is, a button per topic, the look and colors the application shows now |
| Controls | Buttons (one the default button), a check box, switches, radio buttons, a slider driving a status bar and a spinner, a decimal spinner, a menu field and an option pop-up; a switch disables them all |
| Text | A name field, a password field, a stylable text view whose selection buttons style, the menu **Edit** for the clipboard, numbers and dates in the user's formats |
| Lists and tables | A list whose items are dragged to another place, with items to add and remove; an outline list marked as a sidebar; a column list view to sort, with folders to expand |
| Layout | A tab view with a page each for groups (glue and weights), a grid (a form), split views and a card layout |
| Looks and colors | The registered looks, for all windows or only this one (`Window::set_control_look()`); a look plugin loaded from a file; light, dark or the system's colors; dark colors designed or inverted from the light ones; the system's, the look's, a fixed or an own accent color; the palette the window draws with |
| Messaging | A message with a command and a field of your own, posted to the window; a ping to every window, whose replies come back; a synchronous question to the application; a message runner; an alert whose answer comes as a message; a notification of the system |
| Drawing | A view that draws itself with its canvas, in the palette's colors: rounded rects with a gradient, ellipses, a ring, a path, arcs, line caps, lines of their own colors and Haiku's icons; clicks put marks on it |
| Drag and drop | Three sources to drag: a color that stays in the application, a text and a file that also go to other programs; a drop zone that shows what was dropped, from this application or another, and answers the drag; a text view and a color control that take a text and a color by themselves |

## The menus

| Menu | Items |
|---|---|
| Showcase | Overview, Sounds (`sound::set_enabled()`; on from the start), Close window (Command+W), Quit (Command+Q) |
| Topics | a window per topic (Command+1 to Command+9) |
| Edit | only in "Text": Undo, Cut, Copy, Paste, Select all, for the text view with the focus |
| Look | every look the backend can draw, then **Load look plugin…** (Command+L), the system's file dialog |
| Colors | Light, Dark, As the system (`Application::set_color_scheme()`); Designed or Inverted dark colors (`Application::set_dark_colors()`); **Accent** ▸ The system's, The look's, Own color… (opens "Looks and colors", whose color well chooses it), and eight fixed colors (`Application::set_accent_color()`) |

The showcase installs a `platform::SdlSoundPlayer`: alerts have the sound of their type, "Layout" assigns one to the
message of its form (`sound::assign()`), "Lists and tables" plays one when an item was removed (`sound::play()`), and
the text views tell that a key had no effect. **Sounds** is disabled without a player, for example on the headless
platform. `NGUI_SOUND=0`, or the system's own setting for interface sounds, keeps the showcase silent.

A choice in **Look** or **Colors** reaches every window as a message (`_LKC` look changed, `_CLU` colors updated):
each window marks the new choice in its menus, and its monitor shows the message. A choice that leaves the colors as
they are sends no `_CLU`: inverted dark colors while the colors are light, or the system's accent color, which shows
only while the colors follow the system. The window tells the application (`CLCH` colors chosen), which tells every
window (`MKCL` mark colors), so that the menus mark it all the same. After a look change a window grows
if its views report that they need more room. A loaded plugin goes into the menu **Look** of every window: the window
that loaded it tells the application, which tells every window.

## The message monitor

Each window installs a common filter (`Looper::add_common_filter()`) that sees every message before its handler and
lets it pass. The monitor lists the latest 400: the running number, the command as four characters with a readable
name for the toolkit's own messages, the handler it goes to and its fields; the selected one shows in full below,
as `Message::to_string()` writes it.

| Option | Effect |
|---|---|
| Mouse moves | also lists what the mouse sends while it moves (`_MMV`, `_MSI`) |
| Internal | also lists the window's messages to itself (menu tracking, tool tips, drag tracking, the pulse) and its views' timers (the caret's blink every 500 ms, the repeats of scroll bars and spinners) |
| Pause | stops listing; the count goes on |
| Clear | empties the list |

The window's update message (`_UPD`) is never listed: listing it draws the list, which asks for the next one.

## Environment variables

Like every NewGUI application, the showcase reads the environment variables of the library;
[`docs/feature-toggles.md`](../docs/feature-toggles.md) lists all of them. These fit the showcase:

| Variable | Example | Effect |
|---|---|---|
| `NGUI_CONTROL_LOOK` | `haiku`, `flat` | starts with another look than `be`, also a plugin's from `NGUI_LOOK_PATH` |
| `NGUI_LOOK_PATH` | `build/skia/libngui/tests/lookplugins` | loads the look plugins in these directories at start |
| `NGUI_COLOR_SCHEME` | `dark` | dark colors |
| `NGUI_DARK_COLORS` | `inverted` | dark colors computed from the light ones |
| `NGUI_ACCENT_COLOR` | `#e86e14` | another accent color |
| `NGUI_SYSTEM_FONTS` | `on` | the desktop's interface font in every look; `off` in none |
| `NGUI_WINDOW_FRAMES` | `look` | the look draws the window frames |
| `NGUI_BACKEND` | `blend2d` | draws with Blend2D, where the build has both backends |
| `NGUI_PLATFORM` | `headless` | runs without windows, as CI does |
| `NGUI_SOUND` | `0` | no sounds, whatever the menu says |
| `NGUI_REMOTE_CONTROL` | `1` | allows [`ngui-hey`](../ngui_hey/README.md) to script the showcase |

For example, the Haiku look in dark colors from the start:

```sh
NGUI_CONTROL_LOOK=haiku NGUI_COLOR_SCHEME=dark build/skia/ngui_showcase/ngui-showcase
```

## Loading a look plugin

A look plugin is a shared library made with `LIBNGUI_LOOK_PLUGIN()` (README of the workspace, "Look plugins"). The
showcase builds none of its own; it loads one with `LookRegistry::load_plugin()`, from the window "Looks and colors"
(a path to type or browse for, then **Load**) or with **Look ▸ Load look plugin…**. A loaded look goes into the menu
**Look** of every window and becomes the application's look.

The loader refuses a plugin that was not built like the showcase, and the status line says why. When the workspace
builds libngui's tests (presets `dev`, `skia` and others), `build/<preset>/libngui/tests/lookplugins/` holds the test
plugins of `LookPluginTest`, made with the same compiler, one for each case:

| File | Result |
|---|---|
| `test_look_plugin.so` | loaded: the look "Plugin look" (`plugin-look`), a stub for tests that draws labels but no controls; **Look ▸ BeOS** goes back |
| `test_look_plugin_twin.so`, or `test_look_plugin.so` a second time | refused: the look id "plugin-look" is taken |
| `test_look_plugin_old.so` | refused: it declines the look interface version (rule L12) |
| `test_look_plugin_other_build.so` | refused: it was built otherwise (`look_plugin_build_key()`) |
| `test_look_plugin_none.so` | refused: no look plugin (`LIBNGUI_LOOK_PLUGIN()` missing) |
| `readme.txt` | refused: the file cannot be loaded |

Under Windows the files end in `.dll`.

## Drag and drop

A drag in the application is a message (`View::drag_message()`, ADR-078). The views the mouse passes get it in
`mouse_moved()`, which lets the drop zone light up; the view under the release gets it with `Message::was_dropped()`
and `drop_point()`. The drop zone answers the drags of the application (`Message::send_reply()`), and the source
shows the answer in the status line.

What leaves the application depends on the message: the color's has no MIME field, so it stays inside; the text's
has `text/plain` (`TypeCode::mime`) and goes to any program that takes text; the file's has `"paths"`, which become a
`text/uri-list` of `file://` URIs that a file manager takes. The file is `NewGUI Showcase.txt` in the temporary
directory, written anew for each drag. From other programs text arrives as `msg_mime_data`, files as
`msg_simple_data` with `"paths"`; the drop zone lists the MIME types they came with. The text view takes a dropped
text where the mouse is, and its selection can be dragged out; the color control takes the color.

## The windows in the language of ADR-146

Each window is also described in the user interface description language that
[ADR-146](../docs/adr/146-ui-description-language.md) proposes: the frame every window shares in
[`showcase_window.ngui`](ngui_showcase/showcase_window.ngui), the monitor's content in
[`message_monitor.ngui`](ngui_showcase/message_monitor.ngui) and each topic in a file of its own, such as
[`controls_window.ngui`](ngui_showcase/controls_window.ngui). The language has no compiler yet, so the files are not
built: the windows build the same trees in C++, with the same names. [docs/ui-description.md](docs/ui-description.md)
says how the files fit together, how they were checked and what describing the windows found.

With `NGUI_REMOTE_CONTROL` set, the showcase takes remote control (`remote::install()`), so `ngui-hey` reaches the
views by the names of the files.

## Code

| File | Contents |
|---|---|
| `ngui_showcase/ngui_showcase.cpp` | `main()` and the application, which opens the windows of the topics |
| `ngui_showcase/showcase_window.hpp`, `.cpp` | the frame of every window: the menus, the topic and the monitor, the look and color switches, loading a plugin |
| `ngui_showcase/message_monitor.hpp`, `.cpp` | the monitor of a window's messages, a common filter of its looper |
| `ngui_showcase/commands.hpp`, `.cpp` | the topics, the commands between windows and application, the names of the messages |
| `ngui_showcase/*_window.cpp`, `topic_windows.hpp` | a window per topic |
| `ngui_showcase/*.ngui` | the frame, the monitor and each topic in the language of ADR-146; not built |

## Translations

The texts go through `LIBNGUI_TRANSLATE()` in the context `Showcase`; the showcase loads the catalog `ngui-showcase`
(`locale/<language>/LC_MESSAGES/ngui-showcase.mo` beside it) if there is one. It does not bring one yet, so it shows
English; `NGUI_LANGUAGE=x-pseudo` shows which texts would be translated and where layouts are too tight.
