# Analysis: differences of the looks that NewGUI can remove

## 1. Identification

- **Input:** `docs/differences.md` of the repository NewGUI-Looks at `8969ac5` (branch `feat/syllable-look`), 62 look packages.
- **Code analyzed:** NewGUI at `028c3feb` (branch `build/template-476f844`), `ControlLook::interface_version` 29. NewGUI-Looks builds against `581ddb91`, which has the same interface version.
- **Question (user, 2026-12-30):** can the differences be removed or reduced in NewGUI, and how far? Grouped into packages and clusters, sorted by size.
- **Method:** reading only. The rows of the page were grouped by text search, then each group was checked against the look interface and the widgets. Nothing was built or rendered; every "possible today" below still needs a trial in one look.

**What is counted.** The page gives NewGUI as the reason in about 375 rows. About 140 more give no reason, and some of those come from NewGUI too. Rows with the reasons "choice", "no model" and "not measured" are left out. Numbers of looks come from the page's table of shared limits where it has them, otherwise from the text search; those are marked "about".

**Sizes** are estimates in added lines, tests included. The scale is what the last two versions of the interface took: version 28 about 1,000 lines (PR #558), version 29 about 1,800 (PR #559).

| Size | Added lines |
| --- | --- |
| S | up to 300 |
| M | 300 to 1,000 |
| L | 1,000 to 2,000 |
| XL | more than 2,000 |

## 2. Result

Most of the differences caused by NewGUI can be removed with small additions in the manner of interface versions 28 and 29: a method with a default implementation, or one more state. Some need no change to NewGUI at all, because the interface already offers a way that the look does not use. Two subjects that concern many looks are large: the window's menu, and tool and status bars. Animations are the third; they cut across the widgets and are therefore assessed on their own in section 7, not in the clusters.

| Cluster | Where | Size of each package | Effect |
| --- | --- | --- | --- |
| 0 | the looks only | none in NewGUI | mostly removed |
| 1 | small hooks and states | S | removed |
| 2 | changes inside widgets | M | removed, except the room around controls (reduced) |
| 3 | new concepts | L | mostly removed |
| Animations (section 7) | a library of its own, then widget by widget | M to L, together XL | removed or reduced |

## 3. Cluster 0: possible today, in the looks

| Difference | Looks | What the interface already has |
| --- | --- | --- |
| Spinner buttons above each other, with triangles | Fusion, Metal, Plastik, Keramik, Bluecurve, Industrial, Human, Crux, Windows Classic and others | `has_stepper()` and `draw_stepper_button()` (version 8); 24 looks use them |
| A chosen row turns gray when its list has no focus | Ocean Dream, Grand Canyon, Glider, Windows Classic | `draw_list_row()` and `list_item_text_color()` get `focused` only while the list has the focus |
| The part of a slider before the value is filled | Fusion, Metal, Plan 9 | `draw_slider_bar()` gets the position. Equal colors on both sides mean that the program gave none; the look can then use its own |
| Window buttons get lighter under the mouse | Bluecurve | `WindowDecorator::hover()` |
| The title of the selected tab has a color of its own | Materia | `Tab::draw_label()` passes `activated` without `is_control`. The titles that are not selected need package 1.5 |
| A line or shadow outside the default button | Raleigh, Crux, Mist, Industrial, RISC OS, Motif | `button_focus_insets()` with `default_button` (version 29) keeps room around the button. The canvas is clipped to the view, not to the button's rectangle, so the frame can use that room. The button then takes more space |
| Dots around the chosen row of a list | those with GTK 1 and 2 themes and others | in `ListView` through `activated` with `focused`; `ColumnListView` needs package 2.2 |
| Gradients of more than four colors | Nimbus, Metal | two gradients side by side |
| Every other pixel | Motif, Athena, OS/2 Warp and others | drawing the pattern; 22 looks have a function `draw_pattern` |
| A corner that resizes the window | about 13 | `resize_rect()`, `resize_areas()` and `content_cutout()` |

In 18 other looks the original never fills a slider, but the look does if the program gives a color. The program asks for that explicitly, so it should stay.

Several pages of the looks give NewGUI as the reason for differences of this cluster. These sentences are out of date and should be corrected together with the looks.

## 4. Cluster 1: small hooks and states (S)

| Package | Content | Looks | Effect |
| --- | --- | --- | --- |
| 1.1 Radio items | a state for `draw_menu_item_mark()`; `Menu::is_radio_mode()` is known in `MenuItem::draw_mark_symbol()` | 40 | removed |
| 1.2 Text colors in fields | the color of selected text and of the text of an invalid field. `TextView::draw()` already draws the selection a second time and can map its colors, as it does for the inversion | 28 | removed |
| 1.3 Line between menu items | a method for the line and one for its height; today fixed in `SeparatorItem::draw()` and `get_content_size()` | 20 | removed |
| 1.4 Bars in cells of a list | a method for the bar of `GraphColumn`, which now fills it with `control_highlight` | 26 | removed, if the number over the bar gets a color that can be read on it |
| 1.5 States that are not told | see below | 1 to 7 each | removed |

Package 1.5 consists of:

- **Button held or staying on:** `Button::draw()` passes `activated` for both; `clicked` while it is held would tell them apart (Deepin, UKUI). It also lets a look move the label of a pressed button without guessing (KDE 1, OS/2 Warp).
- **Titles of tabs:** a state for those that are not selected or are under the mouse (Arc, Greybird, Materia, Menta, Mint-Y, Numix).
- **Column titles under the mouse:** `ColumnTitleView` passes `clicked` but no `hover` (Xfce, Raleigh, QtCurve, Crux, Mist, ThinIce).
- **Window frame:** whether the window is maximized (Windows Classic, Nimbus, Openbox, Esco), which kind of dialog it is (Metal), and that the title bar or an edge is pressed (fvwm).

## 5. Cluster 2: changes inside widgets (M)

| Package | Content | Looks | Effect |
| --- | --- | --- | --- |
| 2.1 Drop-downs | color and vertical place of the text, hover and focus for the whole field. The text is an item of a `MenuBar` today, which decides all of these | 22 (place), 11 (color) | removed |
| 2.2 Focus beyond the mark | around the label or the row of check boxes and radio buttons, around a whole slider, around a row of `ColumnListView`. The slider and `ColumnListView` draw their focus marks themselves today | about 25, 12 and 17 | removed |
| 2.3 Details of menus | the border of an open menu, items at rest, an empty box for items without a mark, the side of the mark | about 10 | mostly removed |
| 2.4 Lists and trees | the index of a row for alternating colors, and the lines that connect the rows of a tree | about 4 and 9 | removed |
| 2.5 Scroll bars | the look arranges the arrows and sets their length; the place of a bar is given up when there is nothing to scroll | about 9 and 6 | removed |
| 2.6 Spinners inside the frame | buttons above each other within the field's frame; today `has_stepper()` rules `spinner_button_insets()` out | about 5 | removed |
| 2.7 Room around controls | insets like `button_focus_insets()` for more controls | 12 | reduced: rings fit, wide shadows cost space in the layout |

Two points need care:

- **2.5:** giving up the place of a scroll bar changes the size of the content, which can bring the bar back. The layout needs a rule that ends this. Scroll bars over the content (`scroll_bars_overlay()`) avoid the empty lane today, but look different.
- **2.7:** drawing beyond the bounds of a view is not proposed. [ADR-050](../adr/050-control-look.md) rejected it, because a neighbor would draw over the ring.

## 6. Cluster 3: new concepts (L)

| Package | Size | Content | Looks | Effect |
| --- | --- | --- | --- | --- |
| 3.1 Tool bars and status bars | L | NewGUI has no widget for either (`StatusBar` is a progress bar). Containers with a method of the look for surface, lines and handle | 9 (tool bars), about 10 (status bars) | removed, but only in programs that use the containers |
| 3.2 Window's menu and icon | L | a new `WindowDecorator::Region`, a menu with the actions NewGUI has (close, minimize, maximize), the program's icon | 37 | mostly removed |
| 3.3 Tabs | L | arrows or further rows when tabs do not fit, tabs that overlap | about 5 | removed, little use |

**On 3.2.** "On all desktops", "behind the others" and "roll up" depend on the window system. Whether SDL offers them on every platform was not checked.

## 7. Animations

45 looks name the missing course of time as a limit, more than any other. A look gets the state of a control only, so it draws the end of a change at once. The 45 looks fall into two groups that need different things:

- **Transitions between states**, 17 looks: Adwaita, Ambiance, Arc, Breeze, Clearlooks, COSMIC, Deepin, elementary, Enlightenment, Greybird, Materia, Menta, Mint-Y, Numix, Oxygen, UKUI, Yaru.
- **Progress bars without a known end**, 28 looks: the older ones, from Fusion and Plastik to Smokey and Glider. Their pages say that such bars do not move.

### 7.1 What is there today

- **No state for an unknown end.** `StatusBar` has no way to say that the end is not known, and `draw_status_bar()` gets a position only. For the 28 looks the course of time is therefore the second step; the first is missing in the widget.
- **One animation as a precedent.** Overlay scroll bars fade out: `ScrollBar` holds the time, asks for the next frame with `delayed_invalidate()` every 40 ms and passes the result to `draw_overlay_scroll_bar()` as `opacity`. The look stays without a state of its own.
- **Hiding scroll bars** need nothing new: Ambiance's bars, which lie on the content and hide when the mouse rests, are close to `scroll_bars_overlay()`.

### 7.2 A library of its own

**Direction (user, 2026-12-30):** animations are an addition that a program links when it wants them. The core runs without them, they can be tested without the core, they can be extended later, and they can be switched off while a program runs.

[ADR-164](../adr/164-animations-as-a-library.md) works this out: the library `ngui::animation`, with an engine that knows only the standard library and a connection to the core after the pattern of `ngui::remote` ([ADR-154](../adr/154-remote-control-as-a-library.md)). An interface and a few lines in each widget that takes part stay in the core. The library calculates, the widget passes the values on in the `DrawContext` (`look::Motion`), and the look draws them, so that look plugins work without the library.

### 7.3 Packages, by size

| Package | Size | Content | Looks | Effect |
| --- | --- | --- | --- | --- |
| A1 Library and interface | M to L | the engine, the connection with `install()` and the switches, the interface in the core, the query of the desktop's setting to reduce motion; packaging and tests | all below | needed by A2 to A5 |
| A2 Progress bars | M | a state "end not known" in `StatusBar`, and a method of the look that gets the phase. The same phase serves the moving shine of elementary's bar | 28, and elementary | removed |
| A3 Movement of a part | M | the thumb of a switch slides instead of jumping: the widget passes its position between off and on | COSMIC; useful to others with switches | removed |
| A4 Transitions of states | L | how far hover, pressed, on and focus are reached; buttons first, then the other controls | 17 | removed for controls that take part; Oxygen's glow fades this way |
| A5 Waves | none in NewGUI | `look::Motion` has the progress since the press; the look draws the wave, which in the theme starts in the middle of the control (`src/gtk-3.0/sass/_drawing.scss` of nana-4/materia-theme) | Materia | removed, once A4 is there |

Together they are XL. A1 and A2 alone settle the larger group of looks. The state "end not known" of A2 is useful without the library and can come first.

### 7.4 Conditions

- **The look stays immutable (L4).** Several windows draw with one look at the same time, so the widget holds the time and the look only draws a given moment.
- **Time comes from `Clock` (T1).** The core passes it to the library, whose engine asks no clock itself.
- **Defaults draw the end state.** A look that does not know the new methods looks as it does today, and its snapshots do not change.
- **It can be switched off at any time**, by the program or from outside, and the desktop's setting to reduce motion comes first. NewGUI does not query this setting today; the query belongs to A1.
- **No work at rest.** A widget asks for frames only while something changes and is visible. A bar without a known end is the exception: it runs as long as it is shown.

### 7.5 Costs and risks

- Each step records the whole view anew. For a button that is little; for large views on the CPU backend it has to be measured with `ngui_bench` first.
- The mouse can leave a control before its transition ends. The change must then turn back from where it is, not start over.
- A view can be hidden, removed or given another look during a change; this needs tests of its own.
- For A4 each look has to mix the colors of its states itself. How much work that is in 17 looks, and whether NewGUI should offer helpers for it, a trial with `Button` should show.

### 7.6 Recommendation

First the state "end not known", then A1 and the moving bar of A2, independent of the clusters. Then A4 as a trial with `Button` only, and the other controls after its cost is known. A3 follows from A1 at any time. A5 is then a matter of the Materia look alone.

## 8. Not worth it

- One menu bar for the whole screen (NeXTSTEP, GEM, Workbench)
- A meaning of its own for each mouse button in scroll bars (Athena, Plan 9)
- Menus that stay open on a pushpin (OPEN LOOK)
- The desktop showing through frames and menus, but not other windows (Waimea)

Each concerns one to three looks and would change how every program is operated or how windows are composed.

## 9. Recommended order

1. **Cluster 0** in NewGUI-Looks, with the outdated reasons on the pages of the looks.
2. **Interface version 30:** packages 1.1 to 1.5 and 2.1. This settles six of the eleven shared limits the page lists: radio items, the text color of fields, place and color of the text of drop-downs, held buttons, and pressed title bars.
3. **Interface version 31:** packages 2.2 to 2.6.
4. **Decision of its own:** 3.2. Packages 2.7, 3.1 and 3.3 only if a look or a program needs them.

Animations follow the order in section 7.6. Their methods should share an interface version with one of the steps above where the time fits.

Bundling matters, because plugins built for an older interface version are refused (L12) and have to be rebuilt. Every default should keep what is drawn today, as in versions 28 and 29, so that the snapshots of the built-in looks do not change.

## 10. Open questions

- Should cluster 0 be done before interface version 30, or together with it, so that each look is touched only once?
- Does 1.4 give the look the bar only, or the number as well?
- Is a menu of the window wanted on platforms whose own frames offer one, or only where NewGUI draws the frame?
