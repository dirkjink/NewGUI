# Code & Defect Analysis: NewGUI (`libngui` and its programs)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `2402e2ec56ef4d67ecc22d9aa1226ccc36d8ebc0` (2026-12-23 19:31:13 +0100)
   - **Reference (branch/tag):** `refs/heads/feat/gallery-window-frames` (draft PR #524); no tag on the commit, `git describe`: `v0.1.0-949-g2402e2ec`
   - **Working tree:** no modified files. One untracked file, outside the analyzed code: `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T19-51-02.md`. The analyzed code is the commit; no archived snapshot was made or needed.
2. Scope of the analysis
   - **Included:** `./libngui/libngui/` (production code and the shipped test kit in `test/`, 570 files), `./ngui_gallery/`, `./ngui_demo/`, `./ngui_hey/`, `./ngui_replay/`. Depth per area: section 4.
   - **Excluded:** `./ngui_bench/`, the generated `./libngui/libngui/private/foundation/mime_table.cpp`, data (`./libngui/data/`), build trees (`./build/`), vcpkg ports and third-party code. lunasvg 3.5.0 was read only where finding 10 leads there.
   - **Test-scope variant:** (b) - `./libngui/tests/`, `./libngui/libngui/**/*.test.cpp` and `*.fuzz.cpp` consulted as coverage evidence only; test quality not assessed. **One exception, variant (a):** the fuzz target `./libngui/libngui/gfx/svg_export/svg_export.fuzz.cpp`, because its nightly job fails (finding 14).
3. Analysis environment & tools
   - **Target environment:** x86_64 Linux (glibc 2.39), GCC 13.3.0 with libstdc++ 13, `-std=c++23`. Further supported: GCC 14, Clang 19/20, MSVC 2022, Apple Clang (`./.github/workflows/build.yml`); their branches were read, not analyzed separately.
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg in manifest mode, GoogleTest 1.18.0
   - **Analyzed build configuration:** preset `ci`, `Release`: `-O3 -DNDEBUG -std=c++23 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`; exceptions and RTTI on, no sanitizers, no `-ffast-math`, no `-fwrapv` or `-fno-strict-aliasing`. Source: `./build/ci/compile_commands.json` (entry of `looper.cpp`). The findings do not depend on the optimization level.
   - **Analysis tools used:** reading by the author and four read-only sub-agents, `grep`, `git log`/`git diff`, `gh` (read-only: job results, logs, the two crash inputs of the fuzz target). Nothing was built or run.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-23T20-33-14.md` (relative to the workdir)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>`; `W/` stands for `./libngui/libngui/`

---

## 1. Executive summary

The code is in good condition. Ten defect analyses came before this one, and nothing here lies on the everyday path of every program: there is no critical finding. Foreign data, integer limits, threads and shutdown, the usual sources of trouble, gave almost nothing new.

What remains has one main cause. ADR-150 promises that a hook may destroy views, even the one whose code is running. The library keeps this promise in most places with a `ViewWatch` or a life sign. Eight findings are places that lack the check. Four of them are High, because an ordinary action can trigger them: a layout pass (1), choosing a tab (2), a list or text that gets shorter (3) and a click into a text field (4). They need an application whose hook closes a part of the window, but then memory is used after it was freed.

Three findings affect every user without any special hook:

- A slider sends its message when Tab moves the focus to it (5). This was decided to be changed on 2026-12-17, and the change was never made.
- Option+Backspace after a word of one letter also deletes the word before it (6).
- After a change of the look, lists keep the row heights of the old one (8).

The nightly fuzz run failed on 2026-12-21 and 2026-12-23. This is a false alarm: the fuzz target rejects correct output (14).

**Test verdict (variant b; test quality not assessed)**

Searched: `./libngui/tests/` and `W/**/*.test.cpp`, by the names and patterns given in each finding.

| Risk path | Covering test | What it asserts |
|---|---|---|
| Hook ends a view during a layout (1) | `ViewHookTest.AViewMayEndItselfWhenALayoutPlacesIt`, `GroupLayoutTest.AFrameHookThatRemovesAnItemLaysOutAnew` | an *item* may go; no test found where the *owner* of the layout goes |
| Page hooks of `TabView` (2) | none found within the searched scope | - |
| Scroll bar ends in `value_changed()` (3) | `WidgetHookTest.AScrollBarMayEndInValueChanged` | bar alone, without a target |
| Focus hook during a click (4) | `WidgetHookTest.AViewMayEndWhileItGetsTheFocus` | clicks on `TextView` and `ListView`, not on a `TextField` |
| Slider messages (5) | `slider_test.cpp:373-374`, `:458-462`, `control_test.cpp:774-777` | key release after a key that changed the value |
| Change of the look (8, 15) | `SnapshotSkiaTest.SwitchingTheLookIsLikeStartingInIt` | one form; no test of a list or a default button found by `msg_look_changed` |

ASan, UBSan: configured, and executed with success on the analyzed commit (job `Preset asan`, run 51407547475). Since no test takes the paths above, that run says nothing about them. A race detector is not configured.

## 2. Scope & methodology

- **Analyzed and not analyzed:** see the metadata and section 4. The test-scope variant is (b), with one fuzz target under (a).
- **Focus:** everything rewritten since `34cd8344` (2026-12-21, 47 merges) was compared with its old behavior where a diff was still readable, then the files with the highest risk were read whole.
- **Detected stack:** C++23, no modules, no coroutines. One detached `std::thread` per looper; the main thread belongs to SDL3; service threads for D-Bus, remote control and clocks. Errors as `std::expected<T, ngui::Error>`; exceptions on, out of memory ends the program (ADR-151). Ownership by `std::unique_ptr`; `ViewWatch` and handler tokens tell whether an object still lives.
- **Static and dynamic analysis:**
  - *Warnings with `-Werror`, clang-tidy, ASan+UBSan, GCC, Clang, MSVC, Apple Clang:* configured and executed; run 51407547475 on the analyzed commit succeeded in every job, macOS included.
  - *libFuzzer (39 targets):* configured and executed each night; of the last six runs two failed (51294419093, 50772811058), both in the target of finding 14.
  - *ThreadSanitizer:* not configured (finding 1 of the architecture review of today).
- **Local verification:** none. The rules require a go-ahead for builds and test runs, and none was given. All evidence is a static argument, except finding 14, which rests on two executed CI runs.
- **How the findings were checked:** the sub-agents searched and tried to refute their own candidates. The author then followed the path of each finding in the code. What was taken over from a sub-agent without reading it again is marked in the text. The lists of searched tests are mostly theirs.
- **Severity of the destroyed-object findings:** High where an ordinary action (a click, a layout, a shorter text) reaches the hook, Medium where an unusual combination is needed, Low where the damage is limited. Earlier reports of this project rated comparable findings Medium.
- **Earlier reports:** used for what is decided or known, each point checked against the code. Not repeated here: the width of `GraphColumn` and the question of hiding a window with an open menu (findings 6 and 18 of `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T19-51-02.md`).
- **Limits:** the absence of findings covers only the depth given in section 4. Windows and macOS code was read without a check against the platforms' documentation. CoreText and DirectWrite were read only where they changed.

## 3. Statistics

| Finding type | 🔴 Critical | 🟠 High | 🟡 Medium | 🟢 Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 4 | 9 | 7 | 20 |
| Test defect | 0 | 0 | 1 | 0 | 1 |
| Maintainability risk | 0 | 0 | 0 | 1 | 1 |
| Build/link defect, coverage gap, convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Total** | **0** | **4** | **10** | **8** | **22** |

- Open questions (not counted above): 6
- Systemic patterns: 3

Missing tests are named in the findings and not counted as findings of their own.

## 4. File-ranking table

Files of the same kind, score and depth share a row.

| File or group | Score | Rationale | Review depth |
|---|---:|---|---|
| `W/looper.cpp`, `messenger.cpp`, `handler.cpp`, `message_runner.cpp`, `clock.cpp`, `clipboard.cpp`, `cursor.cpp`, `locker.cpp`, `private/looper_port.cpp` | 5 | Threads, locks, lifetime of loopers | full |
| `W/application.cpp` | 5 | Shutdown, waits | targeted (change, lines 350-1095) |
| `W/window.cpp`, `W/window/*.cpp`, `W/view.cpp`, `W/view/*.cpp` | 5 | Dispatch and tree walks with hooks | full |
| `W/message.cpp` | 4 | Typed fields | targeted (change, lines 60-560) |
| `W/message_flatten.cpp`, `W/remote/*.cpp` | 5 | Foreign bytes, sockets | full |
| `W/widgets/text_view.cpp`, `text_view/*.cpp`, `private/text_input.cpp`, `private/text_undo_buffer.hpp`, `private/text_selection.hpp` | 5 | Offsets, undo, input method | full |
| `W/widgets/list_view*.cpp`, `outline_list_view.cpp`, `column_list_view.cpp`, `column_list_view/*.cpp`, `column_types.cpp` | 5 | Indexes and hooks | full; accessibility source of the column list not reviewed |
| `W/widgets/menu.cpp`, `menu_bar.cpp`, `menu_item.cpp`, `menu_frame.cpp`, `pop_up_menu.cpp`, `private/menu_tracker.cpp` | 5 | State machine across windows | full; `menu_layout.cpp` skimmed |
| `W/widgets/scroll_bar.cpp`, `scroll_view.cpp`, `tab_view.cpp`, spinners, `text_field.cpp`, `control.cpp`, buttons, `color_*.cpp`, `slider.cpp`, `status_bar.cpp`, `menu_field.cpp`, `label.cpp`, `tool_tip.cpp` | 4 | Press, drag, focus, hooks | full; `decimal_spinner.cpp`, `channel_control.cpp`, `control_icon.cpp` in part |
| `W/widgets/alert.cpp`, `file_panel.cpp`, `private/text_style_buffer.cpp`, `private/menu_field_bar.cpp` | 3 | Smaller state | skimmed |
| `W/widgets/separator.cpp`, `private/menu_symbols.cpp` | 2 | Little logic | not reviewed |
| `W/platform/sdl3/*.cpp`, `linux/`, `windows/`, `macos/`, `headless_platform.cpp` | 5 | Main thread queue, native callbacks, foreign data | full |
| `W/platform/null/`, `extension/platform.hpp` | 2 | Interfaces, stand-ins | not reviewed |
| `W/layout/layout.cpp`, `layout_pass.cpp`, `layout_optimizer.cpp`, `complex_layouter.cpp`, `split_*.cpp`, `grid_layout.cpp`, `group_layout.cpp`, `card_layout.cpp`, other layouters | 4 | Hooks during a pass, numerics | full |
| `W/layout/two_dimensional_layout.cpp`, `abstract_layout.cpp`, `layout_item.cpp`, `view_layout_item.cpp` | 4 | As above | targeted (placing of items) |
| `W/layout/layout_builder.hpp`, `space_layout_item.cpp`, `layouter.cpp` | 2 | Thin | not reviewed |
| `W/look/look_plugins.cpp`, `look_registry.cpp`, `decorator.cpp`, `shared_parts.cpp`, `haiku/haiku_{parts,shapes,surfaces}.cpp`, `flat/flat_surfaces.cpp`, `control_look.cpp` | 4 | Plugin loading, rewritten drawing | full |
| Remaining files of `W/look/{haiku,be,flat}/` | 3 | Drawing without state | skimmed |
| `W/gfx/*.cpp`, `gfx/private/`, `skia/`, `blend2d/`, `svg_export/`, `dump/` | 4 | Foreign lists, sizes, strides | full |
| `W/text/*.cpp` | 4 | Offsets, caches, C libraries | full; `core_text_source.cpp`, `directwrite_source.cpp` targeted (change); `font_source.cpp` not reviewed |
| `W/svg/`, `W/print/`, `W/locale/` | 4 | Foreign files, system libraries | full |
| `W/accessibility/accessibility.cpp`, `W/private/`, `W/details/` | 3 | Helpers used everywhere | full |
| `W/property_info.cpp`, `mime_type.cpp` | 2 | Tables | skimmed |
| `W/error.cpp`, `version.cpp` | 1 | Trivial | not reviewed |
| `W/test/*.cpp` (test kit) | 3 | Shipped to applications | full |
| `./ngui_gallery/`, `./ngui_hey/`, `./ngui_replay/` | 2 | Programs | full |
| `./ngui_demo/` | 2 | Program | targeted (change) |
| Public headers without code of their own | 2 | Contracts | targeted, per finding |

`W/application.cpp`, `W/message.cpp`, four layout files and two font sources did not reach the depth `full` that their score asks for.

## 5. Findings

### 🔴 Critical

None.

### 🟠 High

- [x] 1. [W/layout/two_dimensional_layout.cpp:359-379] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `Layout::life_sign()` (protected, new) tells a `do_layout()` that a hook destroyed the layout; `Layout`, the two-dimensional and the split layout ask it after each placed item and each nested layout, `SplitView` has a `ViewWatch` in both mouse hooks. Tests: `LayoutHookTest.APlacedViewMayEndTheOwnerOfItsLayout`, `APaneMayEndItsSplitViewDuringADrag`.
  - A frame hook that destroys the view whose layout is running frees that layout → the layout goes on and reads and writes its own members.
    - Violated contract/invariant: `W/view.hpp:247-259`: `frame_moved()`, `frame_resized()` and others "may add, remove and destroy views, its own view included"; ADR-150, "Tree hooks".
    - Feasible path: `View::layout_tree()` (`W/view/view_layout.cpp:327`) → `do_layout()` → `Layout::layout_within_context()` (`W/layout/layout.cpp:446`) → `item->align_in_frame()` → `View::move_and_resize_to()` → the child's hook runs `parent()->remove_self().reset()` → `~View()` calls `drop_layout()` → back in the loop, `is_current()` reads `item_changes_` and `local_layouter_`; then `layout.cpp:447-460` writes `state_` and `context_`. The check in `layout_tree()` comes only after that.
    - Further places, the same cause: `W/layout/split_layout.cpp:383-391`, `:442-487`; `W/layout/split_view.cpp:174-205` (`mouse_up()` and `mouse_moved()` touch the view after a layout).
    - Triggering condition & premises: a view with `ViewFlag::frame_events` in a group, grid or split layout, whose frame hook closes its container, such as "close this pane when it gets too narrow". One thread, deterministic.
    - Tests: names with `Hook`, `Destroy`, `MayEnd` in `./libngui/tests/{layout,api}` and all overrides of the two hooks; none destroys the owner.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free, read and write)
  - Fix strategy: ask the life sign that `Layout` already has (`alive_`) after each placed item and each nested layout, and return without touching a member. A `ViewWatch` in the two mouse hooks of `SplitView`.

- [x] 2. [W/widgets/tab_view.cpp:548-578] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `TabView::select()`, `remove_tab()` and `attached_to_window()` watch the view; the selection is set before the first hook, and a selection or removal made by a hook stays. A `Tab` has a life sign of its own. Test: `WidgetHookTest.APageMayEndItsTabViewOrChooseAnotherTab`.
  - Choosing a tab runs the attach and detach hooks of the pages; one that destroys the tab view leaves `select()` working on freed memory.
    - Violated contract/invariant: ADR-150, as in finding 1 (`attached_to_window()`, `detached_from_window()`). `TabView::make_focus()` (`:590`) has the check, `select()` does not.
    - Feasible path: click on a tab, `mouse_down()` (`:534`) → `select()` → `tab->deselect()` → `remove_self()` runs `detached_from_window()` of the old page, or `tab->select()` → `add_child()` runs `attached_to_window()` of the new one → the hook destroys the `TabView` → `tab_at()` reads, `selection_ = index` (`:565`) writes. `attached_to_window()` (`:445`) goes on in the same way after `select(0)`.
    - Triggering condition & premises: a tab view without a layout of its own (pages are added and removed), in a window; a page that closes the panel, for example because it cannot load.
    - Tests: `TabView` in `./libngui/tests/`; no page hook that ends the tab view found.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free, read and write)
  - Fix strategy: watch the tab view around both calls and return when it is gone; set the selection before the hooks.

- [x] 3. [W/widgets/private/scroll_extent.hpp:17-20] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `set_scroll_extent()` returns whether the bar still exists; its callers set the steps only then, and look up the first item and the other bar after the hook. Tests: `WidgetHookTest.AScrollBarMayEndWhenItsContentShrinks`, `AListMayBecomeEmptyWhenItsScrollBarMoves`.
  - When the content gets shorter, the scroll bar's `value_changed()` runs in the middle of a function that goes on using the bar.
    - Violated contract/invariant: `W/widgets/scroll_bar.hpp:163-168`: the hook "may remove the bar from its parent and destroy it (ADR-150)".
    - Feasible path: `ListView::remove_item()` or an edit in a `TextView`, scrolled down → `fixup_scroll_bar()` (`W/widgets/list_view_selection.cpp:402`) or `update_scrollbars()` (`W/widgets/text_view/text_view_mouse.cpp:526`) → `set_scroll_extent()` → `set_range()` → `set_value()` (`W/widgets/scroll_bar.cpp:611`) → an override destroys the bar → `bar.set_proportion()`, then `set_steps()` on the freed bar.
    - Second effect: `fixup_scroll_bar()` reads the number of items before the hook. A hook that empties the list makes `first_item()->height()` a null dereference (`:417`).
    - Triggering condition & premises: an own scroll bar class that removes itself, for example when nothing is left to scroll.
    - Tests: `AScrollBarMayEndInValueChanged` uses a bar without a target.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free, or null dereference)
  - Fix strategy: watch the bar inside `set_scroll_extent()` and tell the caller whether it is still there; read the count again afterwards.

- [x] 4. [W/widgets/private/text_input.cpp:43-47] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): A `ViewWatch` in `TextInput::mouse_down()`. Test: the case "text field clicked" of `WidgetHookTest.AViewMayEndWhileItGetsTheFocus`.
  - A click into a text field moves the focus; the view that loses it may destroy the field → `in_mouse_down_ = false` writes into freed memory.
    - Violated contract/invariant: ADR-150: `make_focus(false)` of the view that loses the focus may destroy views. The base class handles just this and returns early (`W/widgets/text_view/text_view_mouse.cpp:80-88`).
    - Feasible path: click on a `TextField` or on the field of a spinner → `TextInput::mouse_down()` → `TextView::mouse_down()` → `make_focus()` → hook of the old focus view destroys the field → return to `TextInput::mouse_down()` → write.
    - Triggering condition & premises: a view that rebuilds its form when it loses the focus.
    - Tests: `AViewMayEndWhileItGetsTheFocus` reaches the text field through `make_focus()` only.
    - Evidence status: static argument
    - Impact: undefined behavior (write of one byte after free)
  - Fix strategy: a `ViewWatch` in `mouse_down()`; reset the flag only when the view is there.

### 🟡 Medium

- [x] 5. [W/widgets/slider.cpp:238-249, :286-308, :358-375] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The slider notes that a key moved the value instead of comparing places, and a press notes its place wherever it is. Test: `SliderTest.OnlyAKeyThatMovedTheValueSendsTheMessageWhenReleased`.
  - The slider compares its position on every key release with a start position that most changes do not update → it sends its message although the user changed nothing, or sends it twice.
    - Violated contract/invariant: ADR-140 (a setter sends no message), and the decision on Q6 in `./docs/assessment/API_CONSISTENCY-2026-12-16T15-02-14.md`: "`set_value()` also moves the position `key_up()` compares with". The code does not do it.
    - Feasible path: (a) Tab moves the focus to a slider → the release of Tab goes to the new focus view (`W/window/window_keyboard.cpp:153`) → `initial_location_` is still (0, 0), the thumb is not → `invoke()`. (b) `set_value(40)`, then any key release → `invoke()`. (c) After a drag, `mouse_up()` sends and does not update the position; the next key release sends again.
    - Triggering condition & premises: always, for (a) once per slider. No special hook needed.
    - Tests: key releases only after a key that changed the value.
    - Evidence status: static argument
    - Impact: wrong result (the program acts on input that did not happen)
  - Fix strategy: carry out the decision: move the compared position in `set_value()` from outside, on attaching, on each press and at the end of a drag.

- [x] 6. [W/widgets/text_view/text_view_keys.cpp:255-257, :394-395; W/widgets/text_view/text_view_navigation.cpp:195-221] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `previous_word_start()` takes the caret and goes back one character itself. Test: `TextViewKeysTest.AWordOfOneLetterIsAWord`.
  - Going back by a word steps back twice → a word of one letter is skipped.
    - Violated contract/invariant: `./libngui/tests/api/text_view_test.cpp:602`: "Option+Backspace removes the word before the caret".
    - Feasible path: text "abc x", caret at the end (5) → the caller passes 4 → `previous_word_start()` subtracts 1 again and looks at the space (3) → skips to "abc" → returns 0. Option+Backspace deletes everything, Option+Left goes to 0 instead of 4.
    - Triggering condition & premises: the word before the caret has one letter ("a", "I", a digit).
    - Tests: `text_view_test.cpp:594-602`, `text_view_keys_test.cpp:206`; no word of one letter there.
    - Evidence status: static argument
    - Impact: wrong result; more text is deleted than asked for, undo brings it back
  - Fix strategy: step back once, inside the function.

- [x] 7. [W/widgets/text_view/text_view_editing.cpp:723-751, :783-797] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): Composed text that stays is recorded as typed; cut, paste, drop, clear and undo end the composition first. Test: `TextViewInputMethodTest.UndoTakesOutAKeptComposition`.
  - Text that an input method was composing stays in the view when the composition is canceled, but the undo step does not know it → undo removes other text.
    - Violated contract/invariant: the comment at `handle_input_method_changed()`: "composed text is typed text", and a composition "that ends and stays". A typing step is undone at the offsets it recorded (`W/widgets/private/text_undo_buffer.hpp:357-366`).
    - Feasible path: type "abc" (step 0 to 3) → Home → compose "X" → click elsewhere → `cancel_input_method()` keeps the text "Xabc" → undo erases 0 to 3 → "c" is left.
    - Triggering condition & premises: an input method (Japanese, Chinese, dead keys on some systems) and a click during the composition, before the place of the last typing.
    - Tests: names in `text_view_undo_test.cpp` and `text_view_input_method_test.cpp`; no undo after a canceled composition.
    - Evidence status: static argument
    - Impact: wrong result (text damaged by undo)
  - Fix strategy: record composed text that stays as typed, or at least drop the recorded step, as `set_text()` does.

- [x] 8. [W/widgets/list_view.cpp:142-162; W/widgets/list_view_selection.cpp:437-443] {Medium} {Confidence: high for lists, medium for the others} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `ListView` measures its items and the scroll range anew for `msg_look_changed` and in `set_sidebar()`; `RadioButton` follows `CheckBox`; a spinner without a layout arranges its parts anew. Tests: `ANewLookMeasuresTheItemsAnew`, `RadioButtonTest.ANewLookRestoresTheHeightOfItsFrame`, `ANewLookPlacesTheFieldAndTheButtonsAnew`.
  - The items of a list are measured on attaching, on resizing and on `set_font()`, but not when the look changes → rows, baselines and the scroll range stay those of the old look.
    - Violated contract/invariant: `./docs/canvas-core-profile-specification.md:727`: after a switch "the rendered image MUST be identical to the image after a restart with look `b`".
    - Feasible path: `LookRegistry::set_current()` → the window lays out and draws anew and tells its views → `ListView` and `OutlineListView` do not handle `msg_look_changed` → `ListItem::update()` is not called; `StringItem` keeps height and baseline (`W/widgets/string_item.cpp:80-95`) while the text is drawn in the new font.
    - Also: `ListView::set_sidebar()` (`:804`) measures the items anew without correcting the scroll bar; `RadioButton` grows to the font's height in its constructor only, unlike `CheckBox`; a spinner without a layout arranges its parts only on attaching.
    - Triggering condition & premises: a change of the look while the program runs, between looks with different fonts or row heights ("be" and "haiku"). A resize of the list corrects it.
    - Tests: `msg_look_changed` in the tests: no list, spinner or radio button.
    - Evidence status: static argument
    - Impact: wrong picture
  - Fix strategy: handle the message in `ListView` as `set_font()` does; follow `CheckBox` in `RadioButton`; arrange the spinner's parts anew.

- [x] 9. [W/window/window_surface.cpp:268-300; W/window/window_popup.cpp:322-362; W/view/view_drawing.cpp:454-458] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The areas are taken before the views draw, in the window and in popups. Decided differently from the strategy in one point: a view that invalidates itself in its own `draw()` is still not drawn again, since that would never end; the description of `View::invalidate()` says so. Test: `WindowDrawTest.WhatADrawInvalidatesIsShownInTheNextFrame`.
  - What a `draw()` hook reports as changed is noted while the frame is recorded and cleared with the frame's own areas → the change never reaches the screen.
    - Violated contract/invariant: `W/view.hpp:247-259`: a child added while drawing is visited with the next frame; `W/view/view_drawing.cpp:471-472`: "are drawn with the next frame, which adding them asks for".
    - Feasible path: *Popup:* `draw()` adds a view → `popup.dirty` grows → `popup.dirty.clear()` (`:362`) → the next update finds nothing to do and returns (`:291`). *Main window, drawn by the CPU:* `dirty_.clear()` (`:300`) → the next update renders everything into the surface but presents an empty list of areas, and `SdlWindow::present()` copies only the listed ones. *A view that calls `invalidate()` in its own `draw()`:* `record_tree()` stores the list just recorded, so the view is not drawn again.
    - Triggering condition & premises: a `draw()` of an application that adds a view, or invalidates one drawn before it, or itself. No `draw()` of the library does so (sub-agent's search). Drawing on the GPU avoids the case of the main window. The report of 2026-12-19T20-52-47 named the main window under "Seen, not changed".
    - Tests: `ViewHookTest.ADrawHookMayChangeTheSiblingsThatFollow` has no window and no second frame. The headless platform copies the whole surface and cannot show the case.
    - Evidence status: static argument
    - Impact: wrong picture until something else changes there
  - Fix strategy: take the list of areas before recording, so that new ones stay for the next frame; notice in `record_tree()` that the view was invalidated meanwhile.

- [x] 10. [W/svg/lunasvg_renderer.cpp:264, :287-300] {Medium} {Confidence: high for the missing check, medium for the effect} {Runtime defect} {robustness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The `<svg>` elements are counted again after the media queries are resolved. Test: `IconUtilsTest.SvgElementsAMediaQueryLeavesBehindAreCounted`.
  - The limit of 8 nested `<svg>` elements is checked before the media queries are resolved, and the resolved text is parsed without a check → a crafted icon can hang the thread.
    - Violated contract/invariant: the comment at `max_svg_elements` (`:52-57`): each nested element doubles the work, "30 of them in 4 KB took two minutes".
    - Feasible path: `IconUtils::get_vector_icon()` → `LunaSvgRenderer::render()` → one `<svg` counted → `resolve_media_queries()` removes `@media … {` and `}` anywhere in the text, not only in styles → pieces such as `<@media all{svg}>` become `<svg>`; a comment that hid them in the first parse ends earlier in the second → about 40 nested elements → `boundingBox()` or `render()` asks each viewport twice per level.
    - Triggering condition & premises: a file made for this purpose; ordinary icons are not affected. The construction was reasoned through both parsers, not run.
    - Tests: `IconUtilsTest.NestedSvgElementsAreCounted` and `svg_cursor_test.cpp:425` have no media query.
    - Evidence status: static argument
    - Impact: hang of the thread that draws the icon
  - Fix strategy: check the limit again on the resolved text, or resolve only inside style sheets.

- [x] 11. [W/layout/card_layout.cpp:43-64] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The new item is the visible one before the first hook, and the layout stops when a hook took it, chose another one or destroyed the layout. Test: `LayoutHookTest.ACardMayGoWhileItIsShown`.
  - `set_visible_item()` checks the new item, hides the old one, and then uses the new one, although hiding runs a hook that may have destroyed it.
    - Violated contract/invariant: as in finding 1; `layout_invalidated()` is in the list of hooks. `Layout::add_item()` and `invalidate_layout()` check for this very hook.
    - Feasible path: `set_visible_item(item)` → `visible_item_->set_visible(false)` → `View::hide()` → `invalidate_parent_layout()` → `layout_invalidated()` of the card view removes the page to be shown → `visible_item_ = item` stores a dangling pointer → `set_visible(true)` calls through it.
    - Triggering condition & premises: an own card view that changes its pages in that hook. Rare, hence Medium.
    - Tests: `Card` and `set_visible_item` in the tests; none with such a hook.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free)
  - Fix strategy: look the item up again after hiding, and check the layout's life sign after both steps.

- [x] 12. [W/widgets/outline_list_view.cpp:1022-1105] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The whole subtree leaves before the scroll bar and the selection hook run, once. Test: `WidgetHookTest.AListMayBecomeEmptyWhenItsScrollBarMoves`.
  - Removing an item with subitems keeps raw pointers to all of them while the scroll bar's hook runs after each.
    - Violated contract/invariant: the function's own comment: a hook "may have destroyed one". Only the results are checked for this, not the pointers still in `sub_items`.
    - Feasible path: `remove_subtree()` of an item with several visible subitems, scrolled down → first `take()` → `ListView::remove_item()` → `fixup_scroll_bar()` → `value_changed()` empties the list → next `take()` → `leaving->is_selected()` on a destroyed item.
    - Triggering condition & premises: an own scroll bar, or an override of `get_preferred_size()`, that removes items. Rare, hence Medium.
    - Tests: `remove_subtree` in `outline_list_view_test.cpp`; none with a hook that destroys items.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free)
  - Fix strategy: take all items out first and correct the scroll bar once at the end.

- [x] 13. [W/widgets/text_view/text_view_editing.cpp:113-118, :783-797] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): A `ViewWatch` around the end of a composition; `cancel_input_method()` only invalidates, as the layout does not change. Test: `TextViewHookTest.AContainerMayEndAsACompositionEnds`.
  - The end of a composition lays the text out anew, which may resize the container and destroy the view → `composition_.reset()` on freed memory.
    - Violated contract/invariant: the comment at `TextView::refresh()` (`W/widgets/text_view.cpp:1088`): "a frame hook may destroy the view (ADR-150)". `remove_inline_input()` returns nothing and hides that result.
    - Feasible path: `make_resizable(true, container)`, text being composed → the platform ends the composition → `remove_inline_input()` → `refresh()` returns false after the container's `frame_resized()` destroyed both → `composition_.reset()`. `cancel_input_method()` calls `window()` after `refresh()` in the same way.
    - Triggering condition & premises: a resizable container, an input method and a hook that ends the container. Rare, hence Medium.
    - Tests: `AContainerMayEndWhenItFollowsTheText` covers `insert()` only.
    - Evidence status: static argument
    - Impact: undefined behavior (use after free)
  - Fix strategy: reset the composition before the layout, or pass on the result of `refresh()`.

- [x] 14. [W/gfx/svg_export/svg_export.fuzz.cpp:23-34] {Medium} {Confidence: high} {Test defect} {test quality}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The target accepts `&#9;`, `&#10;` and `&#13;`; both crash inputs are in the corpus (`text-with-tab`, `text-with-line-feed`). 4.7 million local runs without a crash.
  - The nightly fuzz run fails on correct output: the target's check for well-formed XML knows four entities, the export writes seven.
    - Safeguarded behavior: the SVG export writes well-formed XML for every display list.
    - Misleading case: a text with a tab, a line feed or a carriage return. Since `348a5487` (2026-12-19) `escape_xml()` writes them as `&#9;`, `&#10;`, `&#13;`, which is right and which `svg_export.test.cpp:854` asserts. `skip_entity()` accepts only `&amp;`, `&lt;`, `&gt;` and `&quot;` → "fuzz invariant failed: is_well_formed(*first)".
    - Linked finding: none; the export is right.
    - Evidence status: confirmed by execution in CI: runs 50772811058 (2026-12-21) and 51294419093 (2026-12-23), preset `fuzz`, Clang 20. In both crash inputs the text "Hi" of the seed `every-operation` has become a line feed or a tab followed by "i" (byte 1829). That this byte is the cause follows from reading; the inputs were not run again.
    - Impact: two of the last six nightly runs red without a defect; the target stops at the first such input (on 2026-12-23 within a minute) and searches no further; a real finding would be easy to overlook
  - Fix strategy: accept the three character references, and add both crash inputs to the corpus.

### 🟢 Low

- [x] 15. [W/widgets/button.cpp:187-198] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The growth of a default button is added to the height for the new look. Test: `ButtonTest.ADefaultButtonStaysLargerInANewLook`.
  - After a change of the look, a default button without a layout loses the 6 pixels of extra height, but not of width.
    - Violated contract/invariant: the comment there: "switching the look is like starting in it (18.7)".
    - Feasible path: `make_default(true)` grows the frame by 6 → `msg_look_changed` sets the height without them → a later `make_default(false)` takes 6 away again, below the minimum.
    - Triggering condition & premises: a button made with a frame, default, and a change of the look.
    - Tests: `button_test.cpp`, `control_test.cpp`; none with both.
    - Evidence status: static argument
    - Impact: wrong picture
  - Fix strategy: add the extra height while the button is the default.

- [x] 16. [W/gfx/svg_export/svg_export_backend.cpp:443-450, :718-740] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): A part that begins before the image is cut together with its place. Test: `SvgExportTest.APartThatBeginsBeforeTheImageKeepsItsPlace`.
  - The SVG export puts an image in the wrong place when its source begins left of or above the image.
    - Violated contract/invariant: `W/gfx/canvas.hpp:180-182` and specification 6.1: what lies outside is not drawn, "and `dst` shrinks accordingly".
    - Feasible path: `draw_image(image, {-1, 0, 3, 1}, {0, 4, 8, 6})` → `image_id()` cuts the source to the image → `write_image()` still starts at the uncut `dst` → for an image 2 pixels wide, x 0 to 4 instead of 2 to 6.
    - Triggering condition & premises: such a source, and export as SVG. Skia and Blend2D are right.
    - Tests: the case is in the tests of Skia and Blend2D (`PartsOfAnImageMayBeginBetweenPixels`), not in `svg_export.test.cpp`.
    - Evidence status: static argument
    - Impact: wrong picture in the exported file
  - Fix strategy: cut the source once and move the destination by the part cut off.

- [x] 17. [W/locale/formats.cpp:317-338] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): `without_seconds()` skips modifiers and flags; it is in `W/locale/private/time_pattern.hpp`, so that a test reaches it without the locale. Test: `FormatsTest.TheShortTimeLeavesOutSecondsWithAModifier`.
  - The short form of a time keeps the seconds in locales that write them with `%OS`.
    - Violated contract/invariant: `W/locale/date_format.hpp:37-38`: the short form is "hours and minutes".
    - Feasible path: `TimeFormat("fa_IR")`, short form → `T_FMT` is `%OH:%OM:%OS` → `without_seconds()` looks only at the character after `%` → nothing is removed. `without_time()` above it skips the modifiers.
    - Triggering condition & premises: glibc with one of `fa_IR`, `az_IR`, `my_MM`, `shn_MM`, `mnw_MM`, `lzh_TW` (their definitions in `/usr/share/i18n/locales/` were read).
    - Tests: `%O` and `fa_IR` in the tests: no match.
    - Evidence status: static argument
    - Impact: wrong result
  - Fix strategy: skip the modifiers as `without_time()` does.

- [x] 18. [W/layout/grid_layout.cpp:271-289, :314-330, :404-432] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The cells are checked again after the item was added. Test: `LayoutHookTest.AGridCellAHookFilledIsNotFilledTwice`.
  - The grid checks that cells are free, then runs attach hooks, then enters the item without a new check → an item added by the hook is overwritten in part, and a pointer to it stays when it is removed.
    - Violated contract/invariant: `add_item()` refuses cells that are taken (`:271`).
    - Feasible path: `add_view(A, 0, 0, 1, 1)` → the hook of A adds B over two columns → A overwrites the first cell → B is removed: `item_removed()` finds A in B's first cell and leaves the second → `item_at(1, 0)` returns the freed B.
    - Triggering condition & premises: a hook that fills the same cells, contrived. The library only compares the pointer; a caller may follow it.
    - Tests: `GridLayoutTest`; none with such a hook.
    - Evidence status: static argument
    - Impact: dangling pointer from a public function; the cell stays taken
  - Fix strategy: check the cells again before entering the item; on removal clear every cell that holds it.

- [x] 19. [W/widgets/text_field.cpp:256-262; W/widgets/menu_field.cpp:335-343] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): A position that is no finite number keeps the divider. Test: `MenuFieldTest.ADividerThatIsNoNumberKeepsTheOldOne`.
  - `set_divider()` stores a value that is no finite number and arranges the parts with it.
    - Violated contract/invariant: ADR-138: such a value keeps the old one. `AbstractSpinner::set_divider()` was corrected for this (finding 67 of 2026-12-19T20-52-47); these two were not.
    - Feasible path: `set_divider(NaN)` → `divider_` → frames of the text and the menu bar.
    - Triggering condition & premises: only a wrong value from the application.
    - Tests: `set_divider` in the tests; no such value for these two.
    - Evidence status: static argument
    - Impact: a field without a usable place
  - Fix strategy: the same check as in the spinner.

- [x] 20. [W/widgets/color_well.cpp:287-300] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The press asks for the pointer events. Test: `ColorWellTest.APressThatClosesThePickerEndsWithTheReleaseOutside`.
  - The press that closes the picker marks the well as pressed without capturing the mouse → released outside, the well stays drawn as pressed.
    - Violated contract/invariant: the other press in the same function (`:305-307`) captures the pointer, so that the release always arrives.
    - Feasible path: picker open → press on the well → `close_picker()`, `pressed_ = true` → pointer leaves → release elsewhere → no `mouse_up()`.
    - Triggering condition & premises: release outside the well.
    - Tests: `TheKeyboardAndTheWellItselfOpenAndCloseThePicker` releases on the well.
    - Evidence status: static argument
    - Impact: wrong picture until the next release on the well
  - Fix strategy: capture the pointer there too.

- [x] 21. [W/test/lint.cpp:186-217, :321-335] {Low} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): The lint goes by handler tokens and forgets the views that left after each drawing. Test: `LintTest.AViewMayGoWhileTheLintDraws`.
  - The layout lint of the test kit keeps pointers to all views of a window while it draws them, and a `draw()` may destroy views.
    - Violated contract/invariant: ADR-150; `W/view.hpp:247-259` names `draw()`.
    - Feasible path: `lint_window()` collects the views → `check_truncated()` draws each → one destroys another → `invalidate()` and the later checks use it.
    - Triggering condition & premises: the lint on a window whose views change the tree while drawing.
    - Tests: `LintTest`; no own `draw()` there.
    - Evidence status: static argument
    - Impact: undefined behavior in a test process of an application, not in the program itself
  - Fix strategy: remember the views by token and look each up before use.

- [x] 22. [./docs/threading-model.md:79, :135; W/platform/sdl3/private/sdl_window.hpp:92-99] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - **Fix:** PR #526 (`fix/defect-analysis-2026-12-23`): Both places say that the window thread queues the destruction and does not wait.
  - The document says a window thread waits until its platform window is destroyed; `~SdlWindow()` only queues that work.
    - Locations: the two lines of the document, `run_on_main()` and `~SdlWindow()` (`W/platform/sdl3/sdl_window.cpp:90`).
    - Mechanism: whoever relies on the document may free something the queued task still uses. No code that does so was found. Finding 12 of today's architecture review names the same kind of error for the cursor.
    - Evidence status: static argument
    - Impact: maintainability
  - Fix strategy: correct the two sentences.

### ❔ Open questions

- [x] 23. [W/widgets/private/menu_tracker.cpp:968-1030] {Potential severity: High} {Open question} {lifetime & memory}
  - `update_state_open_select()` holds a reference into `levels_` while `select_item()` opens a submenu and so runs attach hooks; `stop()` clears `levels_`.
    - Missing premise: whether an attach hook of a submenu may end the tracking. ADR-150 gives the tracker "its own sign of life", which this function does not ask.
    - Missing evidence: the rule, and a test under ASan whose submenu takes the menu bar out of the window when it is attached.
    - Potential impact if confirmed: use after free.
    - **Decided 2026-12-23:** yes. The tracker asks its sign of life, and a watch of the menu, after each `select_item()`; a menu knows its popup before its attach hooks run, so that one ended meanwhile is closed. Branch `fix/defect-analysis-open-questions`. Test: `MenuHookTest.AMenuBarMayEndWhileASubmenuOpensOrAnItemIsInvoked`.

- [x] 24. [W/widgets/private/text_input.cpp:60-73] {Potential severity: High} {Open question} {lifetime & memory}
  - Enter calls `control->invoke()` and then writes `previous_text_` and selects the text, without a check.
    - Missing premise: whether an override of `invoke()` may destroy the control. `make_focus()` in the same file says so and checks; ADR-150 does not name `invoke()` among the hooks.
    - Missing evidence: the maintainer's rule.
    - Potential impact if confirmed: use after free on Enter.
    - **Decided 2026-12-23:** yes, recorded in ADR-150 with two limits (the modification message of a text field, the selection message of a list). All callers were read; besides the text field, the spinners, `Slider`, `ChannelSlider`, `ColorControl`, `ColorWell`, `ListView` and the menu tracker went on after it and no longer do. Branch `fix/defect-analysis-open-questions`. Test: `InvokeHookTest.AWidgetMayEndInItsInvoke`, `MenuHookTest.AMenuBarMayEndWhileASubmenuOpensOrAnItemIsInvoked`.

- [x] 25. [W/widgets/list_view.cpp:247-250, :367-373] {Potential severity: Low} {Open question} {correctness}
  - A double click on the empty part of a list without a selection invokes, since -1 lies within -1 to -1. Enter and Space invoke without a selection too.
    - Missing premise: whether a list may send its message without a chosen item.
    - Missing evidence: a rule; none was found in the class description or the ADRs.
    - Potential impact if confirmed: a message without an index that a program does not expect.
    - **Decided 2026-12-23:** no. Enter, Space and a double click invoke only with a selection; a call of `invoke()` sends as before. Branch `fix/defect-analysis-open-questions`. Test: `ListViewTest.OnlyAnItemIsInvoked`.

- [x] 26. [W/widgets/text_view/text_view_editing.cpp:723-751] {Potential severity: Medium} {Open question} {correctness}
  - Composed text is inserted at the start of a selection, and the selected text stays.
    - Missing premise: whether composing replaces the selection, as typing does.
    - Missing evidence: a decision, and the behavior of a real input method on each system.
    - Potential impact if confirmed: selected text survives where the user expects it replaced.
    - **Decided 2026-12-23:** yes, as typing does. One undo brings the selection back, also after a composition that was canceled. Not tried with a real input method. Branch `fix/defect-analysis-open-questions`. Test: `TextViewInputMethodTest.ACompositionReplacesTheSelection`.

- [x] 27. [W/widgets/outline_list_view.cpp:995-1001] {Potential severity: Low} {Open question} {correctness}
  - The change of the selection is reported before the scroll bar is corrected.
    - Missing premise: whether the scroll range belongs to the state that ADR-140 wants complete before the report.
    - Missing evidence: the maintainer's reading of ADR-140.
    - Potential impact if confirmed: a hook reads an old scroll range.
    - **Decided 2026-12-23:** yes, recorded in ADR-140. `expand_or_collapse()` had the same order and was changed too. Branch `fix/defect-analysis-open-questions`. Test: `WidgetHookTest.AnOutlineIsScrollableRightWhenItsSelectionChanged`.

- [x] 28. [W/widgets/list_view.cpp, W/widgets/text_view/text_view_mouse.cpp] {Potential severity: Low} {Open question} {correctness}
  - When the window is deactivated during a press, scroll bars and spinner buttons end the press; selecting with the mouse in a list or a text goes on (sub-agent's reading, not checked again).
    - Missing premise: whether the rule for scroll bars and spinners is meant for all widgets.
    - Missing evidence: a decision; which events each system sends in that case.
    - Potential impact if confirmed: a selection that follows the mouse without a button held.
    - **Decided 2026-12-23:** yes; what is selected stays. In the source of SDL3 as built here, Windows gets no release when the focus is lost, only once the mouse or the focus comes back; read, not tried. Branch `fix/defect-analysis-open-questions`. Test: `ListViewTest.APressEndsWithTheWindowsActivation`, `TextViewInputMethodTest.AMouseSelectionEndsWithTheWindowsActivation`.

## 6. Systemic patterns

- **P1 - Code goes on after a hook that may have destroyed its object.** About 11 places in 8 findings (1, 2, 3, 4, 11, 12, 13, 21), plus questions 23 and 24; counted by reading. The rule and the tools exist (ADR-150, `ViewWatch`, `alive_`), and most places use them. The gaps are in functions that call a helper which runs the hook two or three levels deeper, or whose helper knows that the object is gone and does not say so. Fixing single places will not end this: every report since 2026-12-19 found some. More would come from helpers that return the answer as a `[[nodiscard]]` result, and one test per hook that destroys the caller's owner under ASan.
- **P2 - Each widget must follow a change of the look by itself.** 5 widgets affected (findings 8 and 15), by `grep` for `msg_look_changed`; 11 files handle it. The specification asks for one result, and the one test for it uses one form. A test that switches the look on a window with every widget would find all of them.
- **P3 - A correction does not reach its siblings.** 5 occurrences: findings 5 (decided, not carried out), 14 (export changed, fuzz target not), 16 (two backends changed, the third not), 17 and 19 (a sibling in the same file or family is right).
