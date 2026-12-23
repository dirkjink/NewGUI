# The gallery's window in the language of ADR-146

[ADR-146](../../docs/adr/146-ui-description-language.md) proposes a user interface description language that a
compiler, `ngui_uic`, turns into C++. It is not implemented: there is no `ngui_uic`, no `libngui_dsl` and no schema.
[`gallery_window.ngui`](../ngui_gallery/gallery_window.ngui) describes the content of the gallery's window in that
language. It was the first real window written in it, and its findings led to the ADR's sections Schema and Order of
construction and to the precise rules S3, S4 and S6 (History, 2026-12-22 and 2026-12-23). The file follows the ADR
as revised. Nothing compiles it; `GalleryWindow` builds the same tree by hand.

The file describes the window as of commit `90cb9dca` and need not follow later changes of the window until
`ngui_uic` exists: keeping it in step by hand would cost work that nothing checks. Whoever writes the compiler brings
it up to date first. Since that commit the window's `IconCache` and `set_icons()` are gone (a view takes a
`gfx::Icon`, which draws itself at the scale of the window); this page describes them as the file does.

The ADR names this window as its acceptance test: the tree that generated code builds and the tree built by hand
must give the same `test::layout_text()` (Placement). This page says what the file and the C++ share, how the file
was checked, which finding the ADR settles where, and what is still open. The libngui API the file was written
against is that of commit `958793a`.

## What the file and the C++ share

- **Structure:** the same views in the same nesting and order. The component is `GalleryContent : VGroup`, built into
  a `layout::GroupView` (S3): the window puts it into itself, a screenshot into a `DesktopFrame`. Every `VGroup`,
  `HGroup` and `Grid` of the file is a `GroupView` or `GridView` in C++, none a nested layout (S6).
- **Names:** every named instance of the file that is a `Handler` is the name of its object in C++ (S4): the views,
  such as `back_button`, `files_list` or `appearance_page`, and the menus `file_menu` to `help_menu` and `sort_menu`,
  whose labels are on the items that open them. `name_column` is no `Handler` and has no name; in C++ it is the
  variable on which `set_icons()` is called. `ngui-hey` reaches the views by these names, because the gallery
  installs remote control (`remote::install()`, `NGUI_REMOTE_CONTROL`).
- **Texts:** the same translated strings in the context `Gallery`.
- **Bindings:** where the file has a property of the binding `child_property`, `final` or a constructor argument,
  the C++ makes the same call: `Tab::set_label()` for `tab_label`, `TabView::select()` for `selected_page`,
  `Button::make_default()` for `default`, the label column of `add_text_control()` and `add_menu_field()` for
  `label_column`, `add_column()` with the field index for `field`, the constructor of `ScrollView`, `StatusBar` and
  the columns for their constructor properties.
- **Accessibility:** where the file says `labeled_by`, the C++ gives the control the label's text, colon included, as
  its accessible name; the two lists get one of their own.
- **The gallery's types:** `ToolButton`, `InfoHeader` and `NameColumn` take the window's `IconCache` through
  `set_icons()` and are valid without it, drawing no icon (Schema: views that need application state).

## How the file was checked

- **Grammar:** the file parses with the LALR(1) transcription of the ADR's grammar,
  [`docs/adr/assets/146/ngui.lark`](../../docs/adr/assets/146/ngui.lark), with lark 1.3.1, and uses no reserved word as
  an identifier, the two checks of `check_grammar.py`; from the repository's root:

  ```sh
  python3 -m venv /tmp/lark && /tmp/lark/bin/pip install lark
  /tmp/lark/bin/python - <<'EOF'
  from pathlib import Path
  from lark import Lark
  reserved = {"import", "export", "property", "bind", "on", "signal", "if", "for",
              "template", "in", "out", "self", "parent", "null"}
  parser = Lark(Path("docs/adr/assets/146/ngui.lark").read_text(), parser="lalr", lexer="basic")
  tree = parser.parse(Path("ngui_gallery/ngui_gallery/gallery_window.ngui").read_text())
  used = [t for t in tree.scan_values(lambda t: getattr(t, "type", None) == "IDENT") if t in reserved]
  assert not used, used
  print("ok")
  EOF
  ```

- **Names (S4):** 56 named instances among 102 objects of 36 types, each name once; no `MenuItem` has a name. None
  is a C++ keyword or the name of a generated function (`setup`, `take_focus`).
- **First focus:** one view sets `focus: true;`, the named `files_list`, which is on no page of a `TabView`.
- **Layout (S6):** every child of the three grids has `row` and `column`, no two share a cell, the label columns
  counted; the one `Strut` is in an `HGroup`; each of the three pages of `inspector_tabs` has a `tab_label`. A script
  checked the cells and the strut on the syntax tree, and finds the cases it should when a cell is shared, a column is
  missing or a strut is put into a grid.
- **Root (S3):** the only property of the component's root is `spacing`, which goes to its layout, not to a
  constructor.
- **Tree:** the 62 views that the file describes (without layout items, menus, menu items and columns, which are no
  views) have the same class, name and nesting, in the same order, as the views of `test::layout_text()` of the window
  that `GalleryWindow` builds on the headless platform, the views that libngui makes inside its own widgets left out:
  at `958793a`, and again at `90cb9dca` in the looks `be`, `haiku` and `flat`. This is the comparison of the
  acceptance test, with the file in place of the generated code. It was made with a program linked to the test kit
  and a script, neither of which is in the repository; renaming a view or leaving one out in the file makes the
  script report the first difference.
- **Not checked:** everything a schema would decide. The types, properties and symbols are those the gallery needs,
  named after libngui's setters, constructor parameters and functions at `958793a`; whether each binding is the one
  the schema will give is open until the schema exists.

## Where the ADR settles the findings

| # | Finding | Settled by | The file now |
|---|---|---|---|
| 1 | Constructor arguments without a setter | Schema, binding `constructor` | `vertical_scroll_bar`, `border`, `trailing_label`, the columns' `width` as properties |
| 2 | Setters of several parameters | Schema, several parameters | `range: [16, 64]`, `limit_labels: [...]`, `insets` with four values, `spacing` with two |
| 3 | Characters | Schema, characters | `shortcut: "N";` |
| 4 | `on` is reserved | S9: the diagnostic names `control_on` | `value: control_on;` |
| 5 | Children not added with `add_child()` | Schema, binding `child` | menus and their items, the target of a `ScrollView`, pages of a `TabView`, columns |
| 6 | Tab labels against S4 | S6 and the binding `child_property` | `layout { tab_label: _("Appearance"); }` |
| 7 | Calls that are no setters | Schema, binding `final`; default button | `selected_page: appearance_page;`, `default: true;` |
| 8 | Content that is data | Schema, columns and rows; S8 stands | the five columns are children; places, rows, options, the sample color and texts set at run time stay in C++ |
| 9 | Application types with a dependency | Schema, views that need application state | `set_icons()` on the named members |
| 10 | No strut | Vocabulary; S6, struts | `Strut { length: 6px; }` |
| 11 | Label and field in two grid columns | S6, label in a column of its own | `layout { row: 0; label_column: 0; column: 1; }` |
| 12 | A component that is not a window | S3; Generated code: `setup(ngui::layout::GroupView&)`; Order of construction | `component GalleryContent : VGroup` |
| 13 | The screenshot with frame and transparency | Not a matter of the language | Unchanged: `ngui-gallery --snapshot` |

## What the comparison of the trees settled

Comparing the two trees raised three more questions, which the ADR answers since 2026-12-23:

- **The first focus:** the table has the focus when the window opens, so the arrow keys work at once. The file says
  `focus: true;` on `files_list` (Schema, first focus). `View::make_focus()` does nothing outside a window, and the
  content is built before it is put into one, so the generated type gets `take_focus()`, which the application calls
  afterwards. The C++ does the same: `files_->make_focus(true)` is the last call of the constructor.
- **The names of unnamed instances:** they are empty (S4). In the hand-built tree all thirteen unnamed views have the
  empty name: six `GroupView`, two `GridView`, two `ScrollView`, two `Separator` and the `SplitView`. The views that
  libngui makes inside its own, such as the `ScrollBar` `_VSB_` of a `ScrollView`, are the same in both trees.
- **A nested group is a view:** a `VGroup`, `HGroup` or `Grid` is always a `GroupView` or `GridView`, never a nested
  layout (S6). The gallery's C++ had one nested layout, the area under the toolbar, and makes it a `GroupView`.

Open is what the ADR leaves open itself: the grammar of schema files, and with it whether each binding is the one
this file assumes.
