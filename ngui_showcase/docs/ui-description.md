# The showcase's windows in the language of ADR-146

[ADR-146](../../docs/adr/146-ui-description-language.md) proposes a user interface description language that a
compiler, `ngui_uic`, turns into C++. It is not implemented: there is no `ngui_uic`, no `libngui_dsl` and no schema.
The `.ngui` files beside the showcase's sources describe its windows in that language, as
[`gallery_window.ngui`](../../ngui_gallery/ngui_gallery/gallery_window.ngui) describes the gallery's. Nothing
compiles them; the windows build the same trees by hand, with the same names. The files follow the ADR as of commit
`0c9a35f6` and describe the windows of that commit with the choices of dark colors and accent colors added later.

This page says how the files fit together, what they and the C++ share, how they were checked and what describing
nine windows with one frame found that one window did not.

## How the files fit together

| File | Components | Built by |
|---|---|---|
| [`showcase_window.ngui`](../ngui_showcase/showcase_window.ngui) | `ShowcaseFrame : VGroup`: the menu bar, the topic's side with its intro and status line, the monitor | `ShowcaseWindow::set_content()` |
| [`message_monitor.ngui`](../ngui_showcase/message_monitor.ngui) | `MonitorContent : VGroup`: what the monitor sets up into itself | the constructor of `MessageMonitor` |
| `overview_window.ngui` to `drag_drop_window.ngui`, one per topic | `OverviewContent`, `ControlsContent` and so on; `text_window.ngui` also `EditMenu : Menu` | the constructor of each window |

- **The topic in the frame:** a component has no parameters, so the frame cannot name the topic it holds. It has an
  empty group, `topic_content`, and each topic window sets up its own component into it: the group's orientation,
  insets and spacing are the component root's. In C++ the topic window makes the group and `set_content()` names it.
- **The monitor in the frame:** S3 lets a component use another component as a child type only within one file, and
  the monitor also has behavior (its message filter). So the frame uses `MessageMonitor`, a type of the showcase's
  own, and the monitor sets up `MonitorContent` into itself, as a generated type would be used.
- **A menu of a topic's own:** the window "Text" adds the menu "Edit" to the frame's menu bar
  (`ShowcaseWindow::add_menu()`). `EditMenu : Menu` describes it; the label "Edit" is an argument of `Menu`'s
  constructor, which S3 does not allow in the body of a component, so the code that creates the menu passes it.
- **The showcase's own types** (`using showcase 1;`, a schema that does not exist yet): `MessageMonitor`, `MessageLog`
  (the monitor's column list), `ReorderList`, `Swatch`, `CanvasView`, `DragSource` and `DropZone`. `Swatch` takes a
  color role (`role: panel_text;`, S8), `DragSource` its payload, title and detail. `DragSource` and `DropZone` take
  the function that reports to the status line through a setter after setup and do nothing without it (Schema: views
  that need application state).

## What the files and the C++ share

- **Structure:** the same views in the same nesting and order. Every `VGroup`, `HGroup` and `Grid` is a `GroupView`
  or `GridView`, none a nested layout (S6); 16 nested layouts of `layout::builder` became views for that.
- **Names:** every named instance that is a `Handler` has its name in C++ (S4), including the menus (`showcase_menu`,
  `topics_menu`, `edit_menu`, `look_menu`, `colors_menu`, `accent_menu`), whose labels stay on the items that open
  them. Unnamed
  views have empty names. The C++ had names with spaces (`"message monitor"`), repeated ones (`"box"`, `"pane"`,
  `"summary"`) and labels as names (radio buttons, buttons); all were changed.
- **Texts:** the same translated strings in the context `Showcase`.
- **Bindings:** `tab_label` is `Tab::set_label()`, `default` `Button::make_default()`, `label_column`
  `add_text_control()` and `add_menu_field()`, `field` `add_column()` with the field index; constructor properties
  (`vertical_scroll_bar`, `border`, `orientation`, the columns' widths, `truncation`, `cell_layout`) go to the
  constructors.
- **What stays in C++,** each named in a comment of its file: list items, rows and options; the looks of the menu
  "Look"; texts written at run time (intro, counts, the user's formats); the bold and the fixed font; the accent
  well's first color; marking the application's color settings in the menu "Colors" and the radio buttons of "Looks
  and colors"; the name of the pop-up of fixed accent colors for screen readers; hiding the typing of the password
  field; the targets of the monitor's controls; and the messages that carry a field.

## How the files were checked

- **Grammar:** all eleven files parse with the ADR's grammar (`docs/adr/assets/146/ngui.lark`, Lark, LALR). No
  reserved word is a value or a name: `value: on;` became `value: control_on;` (S9).
- **Names (S4):** each file names every instance once; 156 named instances in all. None is a C++ keyword or `setup`
  or `take_focus`. No view sets `focus`.
- **Layout (S6):** the three grids (the overview's topics, the form of "Layout", the palette of "Looks and colors")
  have `row` and `column` for every child, no shared cell, the label columns counted; the four pages of the tab view
  have a `tab_label`.
- **Trees:** for each window, the views that the frame, the monitor and the topic describe, put together as above,
  have the same class, name and nesting, in the same order, as the views of `test::layout_text()` of the window that
  the showcase builds on the headless platform, the views that libngui makes inside its own widgets left out. The
  comparison was made for the nine windows in the looks `be`, `haiku` and `flat`, between 29 views ("Drawing") and 89
  ("Looks and colors"). A renamed or missing view in any of the three files makes it report the first difference. The
  program and the script are not in the repository.
- **Not checked:** everything a schema would decide, for libngui's types and the showcase's own; whether each
  binding is the one the schema will give is open until the schemas exist.

## What describing the windows found

| # | Finding | Where | In the files |
|---|---|---|---|
| 1 | A component has no parameters: a frame cannot take its content, a pane cannot take its label | the frame; the panes of "Layout", written out eight times | `topic_content`, set up into; the panes as text |
| 2 | A component of another file cannot be a child type (S3) | the monitor in the frame | `MessageMonitor` as an own type |
| 3 | `setup()` is named for `Window` and group components only | `EditMenu : Menu` | the menu as a component, its label from its creator |
| 4 | Message fields are not in version 1 (S7) | "Topics", "Colors" and "Accent", the overview's buttons, the color schemes and dark colors | named items and radio buttons; elsewhere the window reads the label of the message's `"source"` instead of a field |
| 5 | Fonts are no property | the monitor's title (bold) and detail (fixed) | in C++ |
| 6 | An option pop-up's options have no description | "Controls" | in C++, as data |
| 7 | A property of a part: the text view of a text field, the menu field of an option pop-up | the password field; the name of the unlabeled pop-up of fixed accent colors | in C++ |
| 8 | A constructor argument named `layout` clashes with the block `layout { }` | `ColorControl` | `cell_layout:` |
| 9 | S4 refuses keywords but not the macros of system headers: `small` is one in Windows' `rpcndr.h` | the size radio buttons | `small_size`, `medium_size`, `large_size` |

## What is still open

- Whether a frame that holds a component of another file is meant to be written with an empty group and a second
  `setup()`, or whether the language should have a way to say so (finding 1).
- Whether a `Menu` component is meant (finding 3), and with it a menu that a window adds to a menu bar of another
  component.
- Whether the checker should warn on names that are macros of common system headers (finding 9).

`test::lint()` of the nine windows also reports what is libngui's, not the language's: minimum sizes missed by a
fraction of a pixel in every window; the text field of a spinner below its own minimum ("Controls"); and in
`ColorControl` text fields below their minimum, overlapping and reaching beyond the control ("Drag and drop"). Its
warnings about the focus order come from the monitor and the boxes side by side: Tab reaches the monitor after the
topic, the reading order puts its top first.
