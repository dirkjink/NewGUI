# Code & Defect Analysis: NewGUI

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `4b9c20b9dab2c976f770712aa6deb645c66986f7`
   - **Reference (branch/tag):** `refs/heads/main` / no tag on the commit (`git describe`: `v0.1.0-212-g4b9c20b9`)
   - **Working tree:** no modified tracked files. Two untracked files outside the code scope: `./docs/showcase-agent-prompt.md` and `./docs/ui-library-categories.md`. No archived snapshot was made (no go-ahead for Phase 3), so the analyzed state of the untracked files and of the local build directory cannot be reconstructed beyond the commit; the commit identifies all analyzed sources.
2. Scope of the analysis
   - **Included:** `./libngui/libngui/` (core, public and private headers, widgets, layout, graphics, text, print, locale, remote control, looks, compatibility layer, the platform parts compiled on Linux), `./ngui_demo/`, `./ngui_hey/`, `./ngui_replay/`. The 429 entries of section 4 are decisive.
   - **Excluded:** `./ngui_bench/` (not built in the analyzed configuration), the test kit `./libngui/libngui/test/`, `./libngui/tests/` and `./libngui/fuzz/` as subjects of their own, `./libngui/data/`, `./vcpkg-ports/`, `./vcpkg_installed/`, everything under `./build/`, scripts and workflows, and all sources that are not compiled on Linux (Windows, macOS, Objective-C++; listed as "not reviewed" in section 4). Third-party sources (SDL, libdbus, SheenBidi) were read outside the workdir only to check premises.
   - **Test-scope variant:** (b) - `./libngui/tests/`, `./libngui/libngui/**/*.test.cpp` and `./libngui/libngui/**/*.fuzz.cpp` consulted as coverage evidence only; test quality not assessed
3. Analysis environment & tools
   - **Target environment:** Linux 7.0.0-44-generic x86_64, glibc 2.39 (Ubuntu GLIBC 2.39-0ubuntu8.13). GCC 13.3.0 (`/usr/bin/c++`, Ubuntu 13.3.0-6ubuntu2~24.04.2) with libstdc++ headers of the same version (`__GLIBCXX__` 20240904); installed runtime `libstdc++6` 14.2.0-4ubuntu2~24.04.2. Effective language level `-std=c++23` (`__cpp_lib_expected` 202211L, `__cpp_lib_move_only_function` 202110L, `__cpp_lib_format` 202110L, `__cpp_range_based_for` 201603L; not available: `<print>`, `std::generator`, `std::flat_map`, `std::mdspan`, explicit object parameters).
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg with triplet `x64-linux` (vcpkg `2026-11-30-43a535d19973ad34883828ded8ccac274e6905ed` and baseline `277978ad2eddc3b05ecf288dcd33071968cd2f79` from `./vcpkg-configuration.json` as recorded by the analysis of 2026-12-19T12-40-14; not re-read for this report).
   - **Analyzed build configuration:** preset `skia`, `RelWithDebInfo`, static library: `-O2 -g -DNDEBUG -std=c++23 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -DLIBNGUI_STATIC_DEFINE`, exceptions and RTTI enabled, no sanitizers, no `-ffast-math`, no `-fno-strict-aliasing`, no `-fwrapv`, no `_GLIBCXX_ASSERTIONS`. Options: `LIBNGUI_WITH_SKIA`, `_SVG`, `_TEXT`, `_ACCESSKIT` on, `LIBNGUI_HIDE_SDL` on, test kit and examples on, benchmarks and fuzzing off. Flags taken from `./build/skia/compile_commands.json` (599 entries, written 2026-12-19 19:50, after the commit) and `./build/skia/CMakeCache.txt`. With `-DNDEBUG` every `assert` is compiled out.
   - **Analysis tools used:** manual static analysis; Git, grep, sed, the GitHub command line client (read-only queries of workflow runs), one preprocessor-only probe of feature-test macros (`g++ -E` to standard output). The project's own warning set is `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`; its `./.clang-tidy` profile was read, not run. No compilation, no test, no sanitizer and no program was run for this report.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T20-52-47.md` (relative to the workdir; local time Europe/Berlin, UTC+01:00)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>`, ranges with their last line; a location that starts with `:` continues the file named before it. All locations refer to the commit above.

## 1. Executive summary

The analysis of the Linux configuration found 76 defects by static argument: none Critical, 4 High, 24 Medium and 48 Low, plus 43 open questions. The messaging core, the graphics and text subsystems and the remote and print parts are in good shape: every fix of the previous analysis (2026-12-19T12-40-14) that was re-checked holds, and their new findings are Low apart from four siblings of earlier fixes. The dominant risk is one class: the library calls a virtual hook synchronously and afterwards uses an iterator, a cached pointer or the object itself, which the hook was allowed to invalidate. This class accounts for three of the four High findings (a pane removed while a splitter is dragged, a spinner removed in `value_changed()`, a view tree changed in `draw()`) and for most Medium findings in the view tree and the layout; earlier analyses fixed single walks of this kind, while sibling walks next to them remained. The fourth High finding is an asymmetric registration between a scroll bar and its target view, which ends in a write into a destroyed view when two bars of one orientation target the same view. Further clusters are raw pointers to child views that the generic tree interface can remove, `std::string_view` arguments read after the member they may alias was changed, NaN that passes float setters contrary to ADR-138, and three places where a third-party library ends the process instead of returning an error (libdbus argument checks, Xlib errors, a double release of a clipboard offer). Three Medium findings are plain wrong results in ordinary use: an undo sequence that loses a character, a stale selection range after sorting a list, and a channel control whose value is stale after its channel count went through zero. Nothing was built or run for this report; every finding is a static argument for GCC 13.3 with `-O2 -DNDEBUG`, and reproduction under the sanitizers awaits the go-ahead for local verification. Test verdict for variant (b): for each of the 76 examined risk paths the table below names the nearest test, what it asserts and the search patterns; for 73 paths no test of the triggering condition was found within the searched scope, the behavior of finding 73 is pinned by a test that contradicts the header, and findings 72 and 76 have no path to test. Test quality was not assessed.

### Test verdict for variant (b)

Search scope: `./libngui/tests/**`, `./libngui/libngui/**/*.test.cpp` and `./libngui/libngui/**/*.fuzz.cpp` (245 files). The pattern column gives the regular expressions used per path. "Ø" means "no test found within the searched scope" for the precise condition in the last column. Line numbers after a file name are the test's first line. Test quality was not assessed.

| No. | Search patterns | Nearest test and asserted result | Risk path |
|---:|---|---|---|
| 1 | `frame_resized\|frame_moved`, `mouse_moved\|drag`, `remove_item\|remove_view\|remove_self` | `./libngui/tests/layout/split_view_test.cpp:513` AFrameHookThatAddsAPaneLaysOutAnew: three items, order and frames after a hook that adds a pane | hook removes a pane during a drag (Ø) |
| 2 | `value_changed`, `remove_self\|remove_child` | `./libngui/tests/api/abstract_spinner_test.cpp:1224`: a counting hook is called once per change | hook removes the spinner (Ø) |
| 3 | `void draw\(look::DrawContext` with `add_child\|remove_self\|remove_child` | `./libngui/tests/api/window_popup_test.cpp:461` ADrawHookMayOpenAndCloseOtherPopups, `:503`, `:599`: popup and draw counts | `draw()` changes the view tree (Ø) |
| 4 | `set_target\(`, `widgets::ScrollBar>\(` | `./libngui/tests/api/scroll_bar_test.cpp:563` TheTargetScrollsWithTheValue: one bar per orientation, slot empty after the bar is destroyed | two bars of one orientation on one view (Ø) |
| 5 | `attached_to_window\(\) override\|all_attached\(\) override` with `remove_self\|remove_child` | `./libngui/tests/api/view_test.cpp:178` AChildAddedInAttachedToWindowIsAttachedOnce: a child added in the hook is attached once | hook removes itself or an earlier sibling (Ø) |
| 6 | as no. 3, with `resize_to\|resize_by\|set_size_limits\|zoom\(` | as no. 3 | `draw()` resizes the window (Ø) |
| 7 | `void layout_invalidated\(bool` with `add_child\|remove_self` | `./libngui/tests/api/window_popup_test.cpp:538` ALayoutHookMayOpenAndClosePopups: popups changed in the hook | hook changes siblings (Ø) |
| 8 | `void frame_moved\(\|void frame_resized\(\|layout_changed\(\) override` with `remove_self\|remove_child` | `./libngui/tests/api/view_test.cpp:331` AFrameHookMayChangeTheSiblingsThatFollow, `:407`; `./libngui/tests/layout/group_grid_test.cpp:534`: a sibling removed in the hook | hook removes its own view (Ø) |
| 9 | as no. 1 | `./libngui/tests/layout/group_grid_test.cpp:534` AFrameHookThatRemovesAnItemLaysOutAnew: two items and new frames after a removal | hook removes one item and adds another (Ø) |
| 10 | `align_layout_with`, `frame_resized\|frame_moved` | `./libngui/tests/layout/group_grid_test.cpp:293`, `:396`, `:446`; `./libngui/tests/layout/layout_core_test.cpp:738`: aligned layouts without a frame hook | hook invalidates the aligned layout (Ø) |
| 11 | `attached_to_window\|all_attached` in the layout tests | one comment at `./libngui/tests/layout/split_view_test.cpp:575` | attach hook removes an item of the layout (Ø) |
| 12 | as no. 1 | `./libngui/tests/layout/layout_core_test.cpp:114`, `:186`, `:320`: a hook that lays out a nested layout | hook removes a later nested layout (Ø) |
| 13 | `set_orientation` | `./libngui/tests/api/scroll_bar_test.cpp:476` StepsAndProportionAreKeptInShape: `orientation()` after the call on a bar without a target | orientation changed with a target (Ø) |
| 14 | `remove_self\|remove_child` in the scroll view, list and group box tests; `label_view\(\)->remove_self` | `./libngui/tests/api/scroll_view_test.cpp:175`, `:581`: `set_target()` only | target or label view removed through the tree (Ø) |
| 15 | `add_tab\(nullptr`, `Tab>\(\)`, `TabView\("` | `./libngui/tests/api/tab_view_test.cpp:697` ALayoutedTabViewShowsItsPagesAsCards: two tabs with views | view-less tab in layout mode (Ø) |
| 16 | `set_label\([^)]*label\(\)` | group box tests set literals only | label set from itself (Ø) |
| 17 | `add_strings\|ANameMayBeAView` | `./libngui/tests/api/message_test.cpp:936` ANameMayBeAViewIntoTheMessage: `set_strings` and `remove_data` with such a name | `add_strings` with such a name (Ø) |
| 18 | `[Uu]ndo`, `insert_text\|delete_text` overrides | `./libngui/tests/api/text_view_api_test.cpp:1070`: a subclass that exposes `delete_text` | hook replaces the text during undo (Ø) |
| 19 | `set_clipboard\(`, `ClipboardOffer` | `./libngui/tests/sdl3/sdl_window_test.cpp:531` TheClipboardCanBeEmptiedAndOffersOnlyWhatItHolds: success path with two types | SDL refuses the offer (Ø) |
| 20 | `utf`, `\\x[89a-f]`, `4097\|16777216\|large icon` | `./libngui/tests/sdl3/dbus_notifications_test.cpp:437` NotificationsGoToTheDesktop; `./libngui/tests/api/notification_test.cpp:59`: ASCII text, small icons | invalid UTF-8 or oversized icon (Ø) |
| 21 | `BadAtom\|invalid atom\|bogus` | `./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:1005` ATypeListOfBytesOffersNothing, `:1271`: formats and sizes | invalid atom from the source (Ø) |
| 22 | `exceptions\(` | `./libngui/libngui/gfx/svg_export.test.cpp:378` BadArgumentsAndAFailingStreamAreErrors: `io_error` for a stream with the bad bit set | stream with an exception mask (Ø) |
| 23 | `hash_mark_count\(\|draw_slider_hash_marks\(` | `./libngui/tests/api/slider_test.cpp:237`, `:275`: counts 5 and 6 | huge count (Ø) |
| 24 | `^TEST.*([Uu]ndo\|[Rr]edo)`, `undo\(` | `./libngui/tests/api/text_view_keys_test.cpp:1064` DeletingAfterTypingIsUndoneAsOneChange: Delete, undo, Home, Delete | Delete, undo, Backspace, undo, undo (Ø) |
| 25 | `sort_items`, `selection_changed` | `./libngui/tests/api/list_view_test.cpp:75` ItemsStackAndKeepTheirSelection (sort with a plain hook: nothing selected after it); `:577` TheSelectionHookMayChangeTheList (not `sort_items`) | hook selects during the sort's notification (Ø) |
| 26 | `set_channel_count\(` | `./libngui/tests/api/channel_control_test.cpp:63`: counts 3 to 1 and 1 to 0, value follows | count through zero and up again (Ø) |
| 27 | `compose\(\|input_method`, `set_max_bytes\|disallow_char` | `./libngui/tests/api/text_view_test.cpp:808` ADeletionWhileComposingEndsTheComposition: the kept text | composition with a limit or filter (Ø) |
| 28 | `PIXEL_SIZE\|pixel density\|scale` | `./libngui/libngui/platform/sdl3/sdl_events.test.cpp:305` WindowEventsAndModifiers: `be:scale` for a resize event | scale change without a size change (Ø) |
| 29 | `detached_from_window\(\) override\|all_detached\(\) override` with `remove_self` | `./libngui/tests/api/view_test.cpp:230` ADetachedChildIsInTheTreeDuringItsHooks: a sibling removed | hook removes its own view (Ø) |
| 30 | `menus_beginning` | `./libngui/libngui/widgets/menu.test.cpp:443`: call counts; `./libngui/tests/api/system_menu_bar_test.cpp:95` | hook destroys the bar (Ø) |
| 31 | `attached_to_window\(\) override\|detached_from_window\(\) override` in the tool tip tests | no hook override re-enters the manager | hook shows a tip again (Ø) |
| 32 | `overflow`, `remove_self\|remove_child` in the menu tests | `./libngui/libngui/widgets/menu.test.cpp:997` ItemShortcutsLiveWithTheirItems (no overflow), `:1307` (attached bar) | detach under overflow, then a submenu change (Ø) |
| 33 | `remove_handler\|FilterResult::` | `./libngui/libngui/looper.test.cpp:516` FiltersThatLoseTheTargetAndBadSpecifiersDropTheMessage: other looper, null target | the handler's own filter removes it (Ø) |
| 34 | `detach_current_message`, `quit_requested` | `./libngui/libngui/looper.test.cpp:146` QuitRequestedMayRefuse | hook detaches the message (Ø) |
| 35 | `set_next_handler` | `./libngui/libngui/looper.test.cpp:410` (call at `:449`): links inside one looper | link without a looper (Ø) |
| 36 | `Locker` with threads | `./libngui/tests/api/locker_test.cpp:148`: lock hand-over between threads | destruction right after the last unlock (Ø) |
| 37 | `set_truncation_observer` | no hit | observer replaces itself (Ø) |
| 38 | `set_limit_labels\(.*limit_label\(\)` | no hit | crosswise self-arguments (Ø) |
| 39 | `set_enabled\(false\)` near a press | `./libngui/tests/api/picture_button_test.cpp:479`: disabled without a press | disabled between press and release (Ø) |
| 40 | `remove_self\|remove_child` between press and release | `./libngui/tests/api/scroll_bar_test.cpp:614`: a bar removed without a press | detached while pressed (Ø) |
| 41 | `set_limit_labels_for` | `./libngui/tests/api/channel_control_test.cpp:133`: count 2 | huge count (Ø) |
| 42 | `/dev/\|fifo\|mkfifo\|limit` | `./libngui/libngui/remote/recording.test.cpp:514`: directory and missing file; `./libngui/libngui/locale/catalog.test.cpp:266` | endless file (Ø) |
| 43 | `std::system_error`, `= std::thread\(` | `./libngui/libngui/looper.test.cpp:260`: the looper's start failure only | thread start failure at the three sites (Ø) |
| 44 | `deep\|depth\|stack\|nest\|recurs` in the column list tests | `./libngui/tests/api/outline_list_view_test.cpp:558`: depth 100,000 for the outline list | deep row tree destroyed (Ø) |
| 45 | `set_position`, `quiet_NaN` | `./libngui/tests/api/slider_test.cpp:380`: positions -1 and 2 | NaN (Ø) |
| 46 | `quiet_NaN` with `Color\|color` | `./libngui/tests/gfx/color_test.cpp:50`: `is_valid()` is false for NaN | NaN color into a view or palette (Ø) |
| 47 | `nan\|infinity\|FLT_MAX` in the split view tests | `./libngui/tests/layout/group_grid_test.cpp:613`: NaN spacing for group and grid | NaN spacing in a split view (Ø) |
| 48 | `size_unlimited\|FLT_MAX\|SimpleLayouter` | `./libngui/libngui/layout/layouter.test.cpp:250` ComplexLayouterKeepsHugeMinimumsAndSpacingsIn32Bits | huge minimums in the simple layouter (Ø) |
| 49 | `flatten` with `UINT32\|numeric_limits<std::uint32_t>` | no hit | payload from 4 GiB (Ø) |
| 50 | `undo\(`, `set_does_undo\(true\)` | `./libngui/tests/api/text_view_api_test.cpp:827` UndoWithNothingToUndoChangesNothing: no selection | undo with a selection captured by the placeholder (Ø) |
| 51 | `set_max_bytes` with `undo` | `./libngui/tests/api/text_view_test.cpp:360`, `./libngui/tests/api/text_view_keys_test.cpp:667`: the limit without undo | undo of a text above the limit (Ø) |
| 52 | `set_autoindent` | `./libngui/tests/api/text_view_keys_test.cpp:367`: indentation without undo | undo after an indented line break (Ø) |
| 53 | `make_selectable\(false\)` | `./libngui/tests/api/text_view_test.cpp:1383`, `./libngui/tests/api/text_view_keys_test.cpp:1097`: drop undo in a selectable view | redo of a drop in a view that is not selectable (Ø) |
| 54 | `cut\(\)` | `./libngui/tests/api/text_view_api_test.cpp:271`: cut and undo with a working clipboard; `:312`: read-only view | cut with a failed commit (Ø) |
| 55 | `character_lengths` | `./libngui/tests/api/accessibility_test.cpp:1046`: lengths of characters of one and two bytes; `:1061`: runs of at most 255 characters | cluster longer than 255 bytes (Ø) |
| 56 | `be:value`, `without a value` | `./libngui/tests/api/separator_option_test.cpp:542` ItemsWithoutAValueAreSkipped: an item with a null message | value 0 with a value-less message (Ø) |
| 57 | `set_enabled\(false\)` in the color control tests | `./libngui/tests/api/color_control_test.cpp:688`: mouse ignored while disabled | key while disabled (Ø) |
| 58 | `set_target` in the SDL tests | `./libngui/tests/sdl3/sdl_window_test.cpp:222`: the resize message reaches the new target | accessibility after `set_target()` (Ø) |
| 59 | `paths_of\|file_uri` | `./libngui/libngui/drag_data.test.cpp:19` PathsBecomeFileUrisAndComeBack: other path shapes | `/a:/x` (Ø) |
| 60 | `mask_typing\|u2022\|•` | `./libngui/libngui/remote/recording.test.cpp:701` TypingIsMaskedButNotItsKeys: five other keys | typed bullet (Ø) |
| 61 | `next_window_serial\|window_entries\|start_recording` | `./libngui/libngui/remote/recording.test.cpp:286`: single-threaded start | window created during the start (Ø) |
| 62 | `\.width = ([0-9]\|1[0-9])`, `narrow\|wider than` | `./libngui/tests/api/text_layout_test.cpp:54` LinesWrapAsInHaikusTextView: partial fit | width below one glyph (Ø) |
| 63 | `001[cCdDeE]\|ClassB` | `./libngui/tests/text/bidi_test.cpp:426` ControlsOfClassBInsideALineDoNotEndIt: left-to-right text | right-to-left text with such a control (Ø) |
| 64 | `visual_runs` | `./libngui/tests/text/bidi_test.cpp:78`: runs of left-to-right and right-to-left text; `./libngui/tests/api/text_layout_test.cpp:319`: left-to-right paragraphs ask once | cost for right-to-left paragraphs (Ø) |
| 65 | `well-formed\|escape` | `./libngui/libngui/gfx/svg_export.test.cpp:635`: four characters and a two-byte character | control characters, invalid UTF-8 (Ø) |
| 66 | `cannot be made` (no hit in the look tests) | `./libngui/tests/look/look_compatibility_test.cpp:115`: the id in the not-found text | wording of the two messages (Ø) |
| 67 | `nan\|quiet_NaN\|infinity` in the view, window, scripting, scroll bar, spinner and column list tests | `./libngui/tests/api/view_test.cpp:516` TheSizeStopsAtZero; `./libngui/tests/api/scroll_bar_test.cpp:375` (NaN for value and range); `./libngui/tests/api/spinner_test.cpp:263` (NaN for `set_range`) | NaN at the listed setters (Ø) |
| 68 | `static_cast<(widgets::)?(ColorControlLayout\|ColumnListViewColor\|IconState\|LineCap)>\(` (no hit) | `./libngui/tests/api/column_list_view_test.cpp:1549`: valid enumerators | enumerator outside the enumeration (Ø) |
| 69 | `sort_items\((nullptr\|\{\})\|do_for_each\((nullptr\|\{\})` | no hit | empty callable (Ø) |
| 70 | `nullptr`, `add_menu_field\|add_text_control` in the builder tests | `./libngui/tests/layout/layout_builder_test.cpp:571`, `:779`, `:850`, `:895`: builders without layout, null views in `add()` | null field, control, window or view (Ø) |
| 71 | `set_default_button\|make_default` | `./libngui/tests/api/accessibility_test.cpp:134`, `./libngui/tests/api/button_test.cpp:348`: buttons of the window | button of another window (Ø) |
| 72 | not applicable (attribute) | - | - |
| 73 | `set_trigger` | `./libngui/tests/api/menu_drawing_test.cpp:145` TriggersUnderlineWholeCharacters: "a letter the label lacks gives none" | the header's promise (a trigger chosen by the menu) is contradicted by this test |
| 74 | `Decorator.*(get_button_size_and_offset\|do_layout)` | no hit | override used during construction (Ø) |
| 75 | `IntRect.*(1 << 30)` | `./libngui/tests/gfx/int_rect_test.cpp:94`: the clamped rectangle from -2^30 to 2^30 | its width (Ø) |
| 76 | `run.font` | `./libngui/libngui/text/text.fuzz.cpp:156`: font identifier at most 6 | - |

## 2. Scope & methodology

### Subject and order of work

The subject is the production code of the commit above as it is compiled on Linux by the preset `skia`: 429 files (section 4), of which 372 were read completely, 19 in their risk-relevant parts, 14 skimmed and 24 not reviewed (22 sources and private headers for Windows or macOS that the configuration does not compile, one configure template and one header that only declares embedded data). Every file with score 4 or 5 was read completely. The absence of findings covers a file only at the depth stated for it.

The work followed the phases of the method. Phase 1 established the structure, the toolchain and the flags from the build directory, the conventions (`./CONVENTION.md`, the decision records under `./docs/adr/`, above all ADR-138 on the failure contract) and the existing analysis history under `./docs/assessment/`. In Phase 2 the code was divided into twelve subject batches (messaging core; window and view tree; Linux platform; remote control, print, locale and programs; text; text widgets; graphics; layout; list and scroll widgets; menus, popups, dialogs and tabs; controls; looks and compatibility layer). Each batch was read by a separate reviewer with the same written brief; every candidate that a reviewer reported was then checked again at the cited lines by the lead before it entered this report. Candidates whose essential premise could not be established became open questions; several proposed severities were lowered, and sibling candidates with one cause were merged (findings 8, 14, 67 and 68).

Earlier results were used only after verification against the current code. The findings of the analysis of 2026-12-19T12-40-14 (18 findings at commit `1edf5d33c16d590064c677838a67a64689119aee`) were re-checked where they lie in the scope: numbers 1 to 9 and 12 to 18 are closed for the reported paths. Four of them left a sibling that this report lists as a finding: 17 (of number 4), 22 (of number 7), 26 (of number 11) and 42 (of number 8); findings 3, 5 and 7 are siblings of number 2 and of finding 12 of 2026-12-06 in the same file. Number 10 is closed; number 11 is closed for the reported path.

### Severity calibration

Severity follows the impact and the reachable trigger of the single finding. No finding is Critical because no path was established on which the library reaches undefined behavior, a crash or a wrong documented result without specific application code in a hook or an unusual call sequence. A memory-unsafe finding is High when the triggering call is one that the documentation permits or the project's own tests treat as supported and one plausible application action suffices; it is Medium when two or more unusual conditions must coincide, when the environment is rare, or when the validity of the call rests on the silence of the documentation. The method's scale places "lifetime defects on rare but reachable paths" under High; a reader who weighs the hook-re-entrancy class that way should read findings 5 to 19 as High. The earlier analysis rated the layout-walk sibling of finding 3 as Critical.

### Detected stack

- **Language and library:** C++23 with GCC 13.3 and libstdc++ 13; heavy use of `std::expected` (899 uses in production code), `std::span` (507), `std::format` (119); no coroutines, no `std::move_only_function`, `std::flat_map`, `std::generator`, `std::mdspan`, `std::unreachable` or `[[assume]]`. Range-based for loops do not extend temporaries in this compiler (`__cpp_range_based_for` 201603L); no finding depends on it.
- **Concurrency model:** one thread per looper; `Application` runs on the main thread and `Window` is a looper with its own thread; views are touched only from their window's thread, which the code does not check. Between windows only messages travel. Further threads: one timer thread of the system clock, the remote-control server, two D-Bus threads (accent color, notifications), AccessKit's thread, SDL's file-dialog thread. Production code uses `std::mutex` (78 uses), `std::atomic` (62), `std::thread` (36), `std::condition_variable` (13), `thread_local` (14) and one `std::async`. Work for the SDL main thread goes through a queue with a documented lock order (`./libngui/libngui/platform/sdl3/sdl_platform.cpp:100-121`). Application shutdown waits ten seconds for loopers (ADR-004).
- **Error model:** `std::expected<T, ngui::Error>` at the API, "No exception crosses the API" (`./CONVENTION.md:270-271`); ADR-138: a programming error asserts and is ignored in a release build, a runtime condition returns an error, a value outside its domain is normalized. Exceptions from application hooks are not caught on looper threads and end the process. Third-party transitions: SDL returns `bool` plus an error text; libdbus aborts on failed argument checks; Xlib errors are asynchronous and fatal unless trapped; the Rust side of AccessKit panics.
- **Ownership:** `std::unique_ptr` for children, items, rows and layouts; everything a window or a widget remembers about a view is a raw pointer that is cleared when the view is detached (`./libngui/libngui/window.cpp:2550-2589`); display lists are shared immutable objects.
- **Persistence and messaging:** flattened messages (bounded on reading), recordings as length-prefixed frames, message catalogs, a token file for remote control over a local socket with peer credentials; no database.

### Existing static and dynamic analysis

- **Configured:** `./.clang-tidy` with the groups bugprone, clang-analyzer, cppcoreguidelines, misc, modernize, performance, portability and readability, warnings as errors; presets `asan` (address and undefined-behavior sanitizers, debug build), `fuzz` (libFuzzer with both sanitizers; 38 fuzz targets), `tidy`, `multi`, `shared`, `ci`, `skia`, `bench`. No thread sanitizer, memory sanitizer or Valgrind preset; GCC's undefined-behavior sanitizer does not include the float-cast check that findings 45 to 47 concern.
- **Demonstrably executed (hosted CI, read through the GitHub client):** workflow run 50524807804 "Build" on the analyzed commit: all jobs succeeded that had finished, among them "Preset asan (gcc-13)", Linux with gcc-13, gcc-14, clang-19 and clang-20, Windows and macOS; the job "Preset tidy (gcc-13)" was still in progress at 20:41 local time. CodeQL, Scorecard and the documentation workflow succeeded on the commit. The last scheduled fuzz run (50466370798) succeeded on the older commit `d5af69c5`; no fuzz run exists for the analyzed commit.
- **Result for this report:** these runs are green and do not exercise the triggering conditions of the findings (see the test verdict); none of the findings contradicts a green run.

### Verification and limits

- **Local verification:** none. Phase 3 needs the user's explicit go-ahead, which was not given; no build, test, sanitizer run or reproduction was made, and no snapshot was archived. Every evidence status is therefore "static argument". The hand traces behind findings 24, 25 and 26 are complete call sequences; the lifetime findings would be confirmed most directly by small tests under the `asan` preset.
- **Configurations not analyzed:** Windows, macOS, the shared-library build, the Blend2D-only build without Skia, debug builds (where assertions fire first on several ruled-out calls), 32-bit targets.
- **Third-party behavior:** SDL 3.4.20, libdbus 1.16.4 and SheenBidi 3.0.0 were read from the vcpkg build trees on disk. The installed system `libdbus-1-3` is 1.14.10 and was not read (finding 20). libX11 and the AccessKit consumer crate are not on disk (finding 21, open question 81). The Wayland clipboard backend of SDL was read by the batch reviewer only (finding 19).
- **Not carried over:** four minor observations of the batch reviewers were dropped because their premise could not be stated from the notes: `./libngui/libngui/widgets/radio_button.cpp:136-167` (sibling walk), `./libngui/libngui/widgets/slider.cpp:234-245` (key release after a drag), `./libngui/libngui/gfx/path.cpp:191-205` (sequence check), `./libngui/libngui/widgets/text_view.cpp:1058-1063` (chained role fonts); and two small platform notes without an established effect: `SDL_Quit()` twice on one failure path (`./libngui/libngui/platform/sdl3/sdl_platform.cpp:1792-1794`, `:1805`) and a file-dialog request queued just before the platform is destroyed (`:2359-2360`).
- **Security:** exploitability was not assessed. Findings 20 and 21 and open question 81 touch data from other processes; remote control is off by default and authenticated (ADR-083).

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 4 | 24 | 38 | 66 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Test defect (not in scope, variant b) | 0 | 0 | 0 | 0 | 0 |
| Coverage gap (reported in the test verdict, not as findings) | 0 | 0 | 0 | 0 | 0 |
| Maintainability risk | 0 | 0 | 0 | 4 | 4 |
| Convention deviation | 0 | 0 | 0 | 6 | 6 |
| **Total** | **0** | **4** | **24** | **48** | **76** |

- Open questions (not counted above): 43, of which 6 with potential severity High, 12 Medium and 25 Low.
- Systemic patterns: 12 (section 6).
- Confirmed findings by category: lifetime & memory 25, correctness 23, robustness 10, undefined behavior 6, error handling 7, concurrency 2, performance 1, consistency 2.

## 4. File-ranking table

Score 5 is the highest risk. The score determines the review depth, never the severity of a finding. "-" marks a file that the analyzed configuration does not compile. Depth: full (read completely), targeted (the named parts), skimmed, not reviewed.

| File | Score | Rationale | Review depth |
|---|:---:|---|---|
| `./libngui/libngui/gfx/blend2d/blend2d_backend.cpp` | 5 | second backend, clip passes, ignored results | full |
| `./libngui/libngui/gfx/color_conversion.cpp` | 5 | pixel format conversion, offsets, stride, memcpy | full |
| `./libngui/libngui/gfx/display_list.cpp` | 5 | parser of untrusted bytes (deserialize), op decoding | full |
| `./libngui/libngui/gfx/region_support.cpp` | 5 | banding code, realloc, index arithmetic | full |
| `./libngui/libngui/gfx/skia/skia_backend.cpp` | 5 | backend boundary, GL, partial frames, caches, locks | full |
| `./libngui/libngui/layout/split_layout.cpp` | 5 | drag arithmetic, raw item/info pointers across hooks, caches | full |
| `./libngui/libngui/layout/two_dimensional_layout.cpp` | 5 | shared compound layouters, raw item caches, re-layout loop | full |
| `./libngui/libngui/looper.cpp` | 5 | dispatch, filters, hooks, thread hand-over | full |
| `./libngui/libngui/looper_port.cpp` | 5 | queue, condition variables, reply tokens, thread registry | full |
| `./libngui/libngui/message.cpp` | 5 | flatten/unflatten, aliasing views, replies | full |
| `./libngui/libngui/platform/sdl3/sdl_platform.cpp` | 5 | two-thread model, raw SDL handles, C callbacks | full |
| `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp` | 5 | XDND parsing of another client's data, Xlib via dlopen, process statics | full |
| `./libngui/libngui/private/looper_port.hpp` | 5 | waiting with main-thread work, ownership rules | full |
| `./libngui/libngui/remote/recorder.cpp` | 5 | process-global recorder, masking, window numbering | full |
| `./libngui/libngui/view.cpp` | 5 | tree mutation, attach/detach, hooks called from walks, layout, recording | full |
| `./libngui/libngui/widgets/abstract_spinner.cpp` | 5 | hook re-entrancy, raw child/back pointers, repeat timer, scripting | full |
| `./libngui/libngui/widgets/text_view.cpp` | 5 | undo state machine, input method, hooks mid-edit, offsets | full |
| `./libngui/libngui/window.cpp` | 5 | borrowed View* members, dispatch, popups, drag, shortcuts, scripting, frames | full |
| `./libngui/libngui/application.cpp` | 4 | shutdown sequence, statics, platform uses | full |
| `./libngui/libngui/clipboard.cpp` | 4 | lock/commit | full |
| `./libngui/libngui/clock.cpp` | 4 | timer thread, re-entrancy | full |
| `./libngui/libngui/compat/compat_view.cpp` | 4 | coordinate conversion, state stack, line array, gradients | full |
| `./libngui/libngui/gfx/bitmap.cpp` | 4 | pixel buffers, size overflow, import | full |
| `./libngui/libngui/gfx/canvas.cpp` | 4 | recording, validation, save/restore, nesting | full |
| `./libngui/libngui/gfx/display_list.hpp` | 4 | format contract, limits | full |
| `./libngui/libngui/gfx/display_list_builder.cpp` | 4 | byte layout of ops, copies of spans | full |
| `./libngui/libngui/gfx/dump.cpp` | 4 | text/JSON writer, UTF-8 decoding, depth guard | full |
| `./libngui/libngui/gfx/icon_utils.cpp` | 4 | static state, file reads, path checks | full |
| `./libngui/libngui/gfx/image_registry.cpp` | 4 | shared state, reference counts, lock, backend callbacks | full |
| `./libngui/libngui/gfx/int_rect.hpp` | 4 | float-to-int, clamp, int32 arithmetic | full |
| `./libngui/libngui/gfx/path.cpp` | 4 | verb/point sync, flattening limits | full |
| `./libngui/libngui/gfx/png_writer.cpp` | 4 | encoder: lengths, block sizes, CRC, base64 | full |
| `./libngui/libngui/gfx/rect.hpp` | 4 | inline float geometry, NaN | full |
| `./libngui/libngui/gfx/region.cpp` | 4 | region operations over the banding code | full |
| `./libngui/libngui/gfx/shape.cpp` | 4 | op/point bookkeeping, iterator hooks, arcs | full |
| `./libngui/libngui/gfx/skia/pdf_document.cpp` | 4 | stream, destructor, prior finding 7 | full |
| `./libngui/libngui/gfx/svg_export_backend.cpp` | 4 | stream output, XML escaping, image embedding | full |
| `./libngui/libngui/layout/complex_layouter.cpp` | 4 | index arithmetic, 64-bit sums, optimizer hand-off | full |
| `./libngui/libngui/layout/layout.cpp` | 4 | item ownership, hooks between check and use, nested list | full |
| `./libngui/libngui/layout/layout_optimizer.cpp` | 4 | active-set QP, unbounded loop, matrix indices | full |
| `./libngui/libngui/locale/catalog.cpp` | 4 | untrusted .mo reader | full |
| `./libngui/libngui/look/decorator.cpp` | 4 | frame geometry, hit testing, float-to-int casts, tab arithmetic | full |
| `./libngui/libngui/look/look_plugins.cpp` | 4 | dlopen/dlsym, plugin lifetime bound to a deleter | full |
| `./libngui/libngui/look/look_registry.cpp` | 4 | two mutexes, factories under lock, current look swapped across threads | full |
| `./libngui/libngui/look/private/ported_look.hpp` | 4 | adapter for every draw call, label handling | full |
| `./libngui/libngui/message_runner.cpp` | 4 | shared state, generations, lock order | full |
| `./libngui/libngui/messenger.cpp` | 4 | synchronous send, weak port | full |
| `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp` | 4 | callbacks on AccessKit's thread, prebuilt Rust library | full |
| `./libngui/libngui/platform/sdl3/dbus_notifications.cpp` | 4 | own thread, libdbus via dlopen, unchecked appends | full |
| `./libngui/libngui/print/skia_print_service.cpp` | 4 | file output, lock across I/O | full |
| `./libngui/libngui/remote/local_socket.cpp` | 4 | sockets, deadlines, frames from a peer | full |
| `./libngui/libngui/remote/recording.cpp` | 4 | untrusted file parsing, save atomicity | full |
| `./libngui/libngui/remote/remote_control.cpp` | 4 | server thread, token, timeouts, shutdown | full |
| `./libngui/libngui/text/font_text_system.cpp` | 4 | C APIs (HarfBuzz, SheenBidi, libunibreak), shared font tables, lazy loading, malformed UTF-8 | full |
| `./libngui/libngui/text/text_layout.cpp` | 4 | index arithmetic over bytes, carets and clusters; BiDi | full |
| `./libngui/libngui/widgets/channel_control.cpp` | 4 | channel ranges, prior findings 10/11 | full |
| `./libngui/libngui/widgets/channel_slider.cpp` | 4 | tracking state, fixed 32-entry masks | full |
| `./libngui/libngui/widgets/decimal_spinner.cpp` | 4 | double domain, NaN, precision, scripting | full |
| `./libngui/libngui/widgets/group_box.cpp` | 4 | label aliasing, raw label-view pointer | full |
| `./libngui/libngui/widgets/menu.cpp` | 4 | item ownership, lending menus to popups, index layout, hooks | full (lines 1-59 license/includes not read) |
| `./libngui/libngui/widgets/menu_bar.cpp` | 4 | overflow stand-ins borrow submenus | full |
| `./libngui/libngui/widgets/menu_tracker.cpp` | 4 | state machine, hooks, raw pointers | full |
| `./libngui/libngui/widgets/scroll_bar.cpp` | 4 | asymmetric target registration, NaN in two setters, press state | full |
| `./libngui/libngui/widgets/slider.cpp` | 4 | float-to-int conversion, tracking, labels | full |
| `./libngui/libngui/widgets/spinner.cpp` | 4 | hook call followed by use of the object, range setters | full |
| `./libngui/libngui/widgets/tab_view.cpp` | 4 | tab/card index coupling | full |
| `./libngui/libngui/compat/private/compat_view.hpp` | 3 | state and ownership of the per-call view | full |
| `./libngui/libngui/compat/private/interface_defs.hpp` | 3 | color conversion casts | full |
| `./libngui/libngui/compat/private/region.hpp` | 3 | float-to-int rect conversion | full |
| `./libngui/libngui/cursor.cpp` | 3 | pixel buffers, hotspots | full |
| `./libngui/libngui/drag_data.cpp` | 3 | URI encoding and decoding | full |
| `./libngui/libngui/gfx/backend_registry.cpp` | 3 | leaked singleton, lock, factory outside the lock | full |
| `./libngui/libngui/gfx/bitmap.hpp` | 3 | contract of the bitmap API | full |
| `./libngui/libngui/gfx/blend2d_backend.hpp` | 3 | thread statements | skimmed |
| `./libngui/libngui/gfx/canvas.hpp` | 3 | contract of the recording API | full |
| `./libngui/libngui/gfx/dump_backend.cpp` | 3 | raw current-surface pointer | full |
| `./libngui/libngui/gfx/extension/backend.cpp` | 3 | PixelData validity check | full |
| `./libngui/libngui/gfx/extension/backend.hpp` | 3 | thread and lifetime contract of backends | full |
| `./libngui/libngui/gfx/image_registry.hpp` | 3 | reference and lock contract | full |
| `./libngui/libngui/gfx/linear_gradient.cpp` | 3 | stops, color_at | full |
| `./libngui/libngui/gfx/path.hpp` | 3 | path invariants | full |
| `./libngui/libngui/gfx/pdf_document.hpp` | 3 | stream/close contract | full |
| `./libngui/libngui/gfx/picture.cpp` | 3 | image reference via Canvas | full |
| `./libngui/libngui/gfx/polygon.cpp` | 3 | point limit, mapping | full |
| `./libngui/libngui/gfx/private/color_conversion.hpp` | 3 | signature of convert_bits | full |
| `./libngui/libngui/gfx/private/display_list_builder.hpp` | 3 | builder state | full |
| `./libngui/libngui/gfx/private/dump_number.hpp` | 3 | number formatting incl. NaN/inf | full |
| `./libngui/libngui/gfx/private/region_support.hpp` | 3 | buffer handling helpers | full |
| `./libngui/libngui/gfx/region.hpp` | 3 | inline region code | full |
| `./libngui/libngui/gfx/rrect.cpp` | 3 | radius normalization, NaN | full |
| `./libngui/libngui/gfx/shape.hpp` | 3 | hook contract | full |
| `./libngui/libngui/gfx/skia_backend.hpp` | 3 | thread statements | targeted (declarations, thread and lifetime documentation) |
| `./libngui/libngui/handler.cpp` | 3 | next-handler chain, filters, destructor | full |
| `./libngui/libngui/layout/abstract_layout.cpp` | 3 | proxies, same set_frame shape | full |
| `./libngui/libngui/layout/collapsing_layouter.cpp` | 3 | proxy info vs. replaced inner layouter | full |
| `./libngui/libngui/layout/grid_layout.cpp` | 3 | grid bounds, shrink on removal | full |
| `./libngui/libngui/layout/layout_builder.hpp` | 3 | ownership on failed add, null targets | targeted (lines 1-275, 400-511, 576-706; code of 1100-1215, 1470-1530, 1704-1800; rest by outline) |
| `./libngui/libngui/layout/simple_layouter.cpp` | 3 | int sums near size_unlimited | full |
| `./libngui/libngui/layout/split_view.cpp` | 3 | mouse to drag entry | full |
| `./libngui/libngui/layout/view_layout_item.cpp` | 3 | set_frame across two hooks | full |
| `./libngui/libngui/locale/formats.cpp` | 3 | number parsing and formatting, strftime_l | full (POSIX branch) |
| `./libngui/libngui/locale/plural_forms.cpp` | 3 | parser and evaluator of an untrusted formula | full |
| `./libngui/libngui/locker.cpp` | 3 | recursive lock on a condition variable | full |
| `./libngui/libngui/look/be/be_control_look.cpp` | 3 | ported drawing code, same loop shapes | targeted (lines 56-132, 205-226, 1470-1530, 2025-2090, 2380-2470; pattern search over the rest) |
| `./libngui/libngui/look/be/be_decorator.cpp` | 3 | color arrays, bitmap tables, virtual override used in layout | full |
| `./libngui/libngui/look/control_look.hpp` | 3 | contracts of every look | full |
| `./libngui/libngui/look/extension/look_plugin.hpp` | 3 | plugin ABI macro and build key | full |
| `./libngui/libngui/look/flat/flat_control_look.cpp` | 3 | drawing code derived from the Haiku look | targeted (lines 528-560, 1190-1250, 1625-1645, 1860-1895; pattern search over the rest) |
| `./libngui/libngui/look/flat/flat_decorator.cpp` | 3 | color arrays indexed by border width | full |
| `./libngui/libngui/look/haiku/haiku_control_look.cpp` | 3 | ported drawing code, loops bounded by caller values | targeted (lines 1-348, 588-645, 1161-1300, 1671-1960, 2040-2592, 2904-2920, 3105-3165, 3859-3944; pattern search over the rest) |
| `./libngui/libngui/look/haiku/haiku_decorator.cpp` | 3 | color arrays indexed by border width | full |
| `./libngui/libngui/look/look_registry.hpp` | 3 | thread and lifetime contracts of the registry | full |
| `./libngui/libngui/look/palette.cpp` | 3 | process-wide palette under a mutex, tint arithmetic | full |
| `./libngui/libngui/look/private/decorator.hpp` | 3 | virtual hooks, member order | full |
| `./libngui/libngui/look/window_decorator.cpp` | 3 | state setters and notification | full |
| `./libngui/libngui/message.hpp` | 3 | contracts of views and flattening | targeted (lines 1-620, 1000-1064, 1286-1721 read; the repetitive typed-accessor blocks 620-1000 and 1064-1286 skimmed) |
| `./libngui/libngui/notification.cpp` | 3 | builds the spec, copies the icon | full |
| `./libngui/libngui/platform/cpu_presenter.cpp` | 3 | pixel copies with clipping | full |
| `./libngui/libngui/platform/headless_platform.cpp` | 3 | shared lock plus per-window lock, fake clipboard and queues | full |
| `./libngui/libngui/platform/sdl3/dbus_accent.cpp` | 3 | own thread, D-Bus iterator reads | full |
| `./libngui/libngui/platform/sdl3/linux_input_shape.cpp` | 3 | raw Wayland proxies, X Shape, static map | full |
| `./libngui/libngui/platform/sdl3/sdl_events.cpp` | 3 | event translation, SDL temporary pointers | full |
| `./libngui/libngui/print/cups_printers.cpp` | 3 | dlopen, C ABI, job submission | full |
| `./libngui/libngui/print/print_job.cpp` | 3 | job state machine, panel callbacks | full |
| `./libngui/libngui/print/print_panels.cpp` | 3 | dialog parsing, done callback | full |
| `./libngui/libngui/private/read_file.hpp` | 3 | file read helper (fix of prior finding 8) | full |
| `./libngui/libngui/remote/details/hey.cpp` | 3 | command parser, numeric parsing | full |
| `./libngui/libngui/svg/lunasvg_renderer.cpp` | 3 | untrusted SVG, bitmap copy | full |
| `./libngui/libngui/text/fontconfig_source.cpp` | 3 | dlopen, hand-declared ABI, C object lifetimes | full |
| `./libngui/libngui/text/text_system.cpp` | 3 | caret placement from clusters, process default, thread_local observer | full |
| `./libngui/libngui/text/truncate_string.cpp` | 3 | signed index loops, escapement array against character count | full |
| `./libngui/libngui/view.hpp` | 3 | hook and ownership contracts | full |
| `./libngui/libngui/widgets/abstract_spinner.hpp` | 3 | hook and ownership contracts | full |
| `./libngui/libngui/widgets/button.cpp` | 3 | default button, tracking | full |
| `./libngui/libngui/widgets/color_control.cpp` | 3 | enum division, keys, child fields | full |
| `./libngui/libngui/widgets/color_well.cpp` | 3 | picker lifetime | full |
| `./libngui/libngui/widgets/control.cpp` | 3 | base value/enabled/invoke | full |
| `./libngui/libngui/widgets/control_icon.cpp` | 3 | bitmap buffer arithmetic, .at() | full |
| `./libngui/libngui/widgets/file_panel.cpp` | 3 | cross-thread callback | full |
| `./libngui/libngui/widgets/list_view.cpp` | 3 | selection range, hooks, tracking state | full |
| `./libngui/libngui/widgets/menu_field.cpp` | 3 | raw part pointers, layout items | full |
| `./libngui/libngui/widgets/menu_item.cpp` | 3 | raw window_ pointer, shortcuts, triggers | full |
| `./libngui/libngui/widgets/option_pop_up.cpp` | 3 | value/mark synchronization | full |
| `./libngui/libngui/widgets/picture_button.cpp` | 3 | tracking state | full |
| `./libngui/libngui/widgets/pop_up_menu.cpp` | 3 | asynchronous go(), self-ownership | full |
| `./libngui/libngui/widgets/scroll_view.cpp` | 3 | raw cached child pointers, 0/0 proportion | full |
| `./libngui/libngui/widgets/separator.cpp` | 3 | raw label-view pointer | full |
| `./libngui/libngui/widgets/status_bar.cpp` | 3 | float domain, text aliasing | full |
| `./libngui/libngui/widgets/text_field.cpp` | 3 | raw pointer to the inner view, layout items, accessibility | full |
| `./libngui/libngui/widgets/text_input.cpp` | 3 | key handling before the composition guard | full |
| `./libngui/libngui/widgets/text_style_buffer.cpp` | 3 | run split/merge, binary search | full |
| `./libngui/libngui/widgets/tool_tip.cpp` | 3 | hooks in mid-state, shared tip | full |
| `./libngui/libngui/window.hpp` | 3 | contracts, members | full |
| `./libngui/libngui/application.hpp` | 2 | documentation of the shutdown | full |
| `./libngui/libngui/autolock.hpp` | 2 | inline RAII | full |
| `./libngui/libngui/clipboard.hpp` | 2 | contracts | full |
| `./libngui/libngui/clock.hpp` | 2 | contracts, member order of SystemClock | full |
| `./libngui/libngui/compat/private/font.hpp` | 2 | wrapper over the text system | full |
| `./libngui/libngui/compat/private/gradient.hpp` | 2 | stop list | full |
| `./libngui/libngui/compat/private/layout_utils.hpp` | 2 | alignment arithmetic | full |
| `./libngui/libngui/compat/private/rect.hpp` | 2 | inclusive rect | full |
| `./libngui/libngui/compat/private/shape.hpp` | 2 | path wrapper | full |
| `./libngui/libngui/compat/private/size.hpp` | 2 | size type | full |
| `./libngui/libngui/compat/rect.cpp` | 2 | inclusive rect arithmetic | full |
| `./libngui/libngui/environment.cpp` | 2 | environment parsing | full |
| `./libngui/libngui/gfx/backend_registry.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/gfx/color.hpp` | 2 | is_valid, NaN | full |
| `./libngui/libngui/gfx/dump.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/gfx/dump_backend.hpp` | 2 | members | skimmed |
| `./libngui/libngui/gfx/export_backend.hpp` | 2 | contract of write | full |
| `./libngui/libngui/gfx/extension/native_window.hpp` | 2 | struct with native handles | full |
| `./libngui/libngui/gfx/glyph_run.hpp` | 2 | spans of a run | full |
| `./libngui/libngui/gfx/icon_utils.hpp` | 2 | thread/lifetime statements | targeted (lines 95-130) |
| `./libngui/libngui/gfx/linear_gradient.hpp` | 2 | gradient value type | full |
| `./libngui/libngui/gfx/paint.hpp` | 2 | Paint::is_valid | full |
| `./libngui/libngui/gfx/picture.hpp` | 2 | lifetime statement | full |
| `./libngui/libngui/gfx/point.hpp` | 2 | inline float code | full |
| `./libngui/libngui/gfx/polygon.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/gfx/private/png_writer.hpp` | 2 | declarations | full |
| `./libngui/libngui/gfx/rrect.hpp` | 2 | value type | full |
| `./libngui/libngui/gfx/size.hpp` | 2 | inline float code | full |
| `./libngui/libngui/gfx/svg_export_backend.hpp` | 2 | contract of the SVG export | full |
| `./libngui/libngui/handler.hpp` | 2 | contracts | full |
| `./libngui/libngui/invoker.hpp` | 2 | contracts | full |
| `./libngui/libngui/layout/card_layout.cpp` | 2 | visible index bookkeeping | full |
| `./libngui/libngui/layout/group_layout.cpp` | 2 | visible item cache | full |
| `./libngui/libngui/layout/layout.hpp` | 2 | contracts | full |
| `./libngui/libngui/layout/layout_context.cpp` | 2 | listener lifetime | full |
| `./libngui/libngui/layout/layout_item.cpp` | 2 | removed view, registration | full |
| `./libngui/libngui/layout/layout_utils.cpp` | 2 | size arithmetic | full |
| `./libngui/libngui/layout/layout_views.cpp` | 2 | set_layout type checks | full |
| `./libngui/libngui/layout/layouter.cpp` | 2 | float-to-int clamps | full |
| `./libngui/libngui/layout/private/split_layout.hpp` | 2 | member lifetimes | full |
| `./libngui/libngui/layout/two_dimensional_layout.hpp` | 2 | contracts | full |
| `./libngui/libngui/locale/catalog.hpp` | 2 | contract, macros | full |
| `./libngui/libngui/locale/languages.cpp` | 2 | environment parsing | full (POSIX branch) |
| `./libngui/libngui/locale/locale_roster.cpp` | 2 | singleton, lock, catalog lifetime | full |
| `./libngui/libngui/locale/number_grouping.cpp` | 2 | grouping bytes from libc | full |
| `./libngui/libngui/locker.hpp` | 2 | contracts | full |
| `./libngui/libngui/look/be/private/be_control_look.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/look/control_look.cpp` | 2 | default implementations | full |
| `./libngui/libngui/look/flat/private/flat_control_look.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/look/haiku/private/haiku_control_look.hpp` | 2 | declarations | skimmed |
| `./libngui/libngui/look/hsl.cpp` | 2 | color math with casts | full |
| `./libngui/libngui/look/palette.hpp` | 2 | value type, tint constants | full |
| `./libngui/libngui/look/window_decorator.hpp` | 2 | interface | full |
| `./libngui/libngui/looper.hpp` | 2 | contracts | full |
| `./libngui/libngui/message_filter.cpp` | 2 | applies(), hook | full |
| `./libngui/libngui/message_filter.hpp` | 2 | filter contract | full |
| `./libngui/libngui/message_runner.hpp` | 2 | contracts | full |
| `./libngui/libngui/messenger.hpp` | 2 | move operations | full |
| `./libngui/libngui/mime_type.cpp` | 2 | string parsing | full |
| `./libngui/libngui/platform/extension/platform.hpp` | 2 | contracts of the platform interface | full |
| `./libngui/libngui/platform/headless_platform.hpp` | 2 | interface | targeted (lines 36-120, 196-330) |
| `./libngui/libngui/platform/platform_registry.cpp` | 2 | locked factory list | full |
| `./libngui/libngui/platform/sdl3/dbus.cpp` | 2 | dlopen and symbol lookup | full |
| `./libngui/libngui/platform/sdl3/private/accesskit_bridge.hpp` | 2 | bridge state and locks | full |
| `./libngui/libngui/platform/sdl3/private/dbus.hpp` | 2 | function table | full |
| `./libngui/libngui/platform/sdl_platform.hpp` | 2 | thread and lifetime contracts | full |
| `./libngui/libngui/print/print_job.hpp` | 2 | public contract | full |
| `./libngui/libngui/print/skia_print_service.hpp` | 2 | public contract | full |
| `./libngui/libngui/private/cursor_state.hpp` | 2 | process state with a lock | full |
| `./libngui/libngui/private/scripting_support.hpp` | 2 | index resolution of specifiers | full |
| `./libngui/libngui/process_info.cpp` | 2 | /proc reads | full |
| `./libngui/libngui/property_info.cpp` | 2 | specifier matching for untrusted messages | full |
| `./libngui/libngui/remote/private/local_socket.hpp` | 2 | contracts of the socket layer | full |
| `./libngui/libngui/remote/private/recorder.hpp` | 2 | masking contract | full |
| `./libngui/libngui/remote/private/remote_server.hpp` | 2 | thread and member order | full |
| `./libngui/libngui/remote/private/remote_source.hpp` | 2 | reply token wiring | full |
| `./libngui/libngui/remote/recording.hpp` | 2 | public contract | full |
| `./libngui/libngui/remote/remote_control.hpp` | 2 | public contract | full |
| `./libngui/libngui/svg/icon_gamma.cpp` | 2 | text rewriting, lookup-table indices | full |
| `./libngui/libngui/svg/media_queries.cpp` | 2 | untrusted CSS text | full |
| `./libngui/libngui/text/font.cpp` | 2 | facade; per-character layout loops | full |
| `./libngui/libngui/text/font_text_system.hpp` | 2 | thread-safety contract, member guards | full |
| `./libngui/libngui/text/text_layout.hpp` | 2 | contract | full |
| `./libngui/libngui/text/text_system.hpp` | 2 | contract | full |
| `./libngui/libngui/widgets/alert.cpp` | 2 | own looper, result once | full |
| `./libngui/libngui/widgets/channel_control.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/channel_slider.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/check_box.cpp` | 2 | event handling | targeted (lines 120-255: keys, mouse, set_value) |
| `./libngui/libngui/widgets/color_control.hpp` | 2 | contracts | targeted (lines 25-75, 95-248) |
| `./libngui/libngui/widgets/color_well.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/column_list_view.cpp` | 2 | row tree, back pointers, persisted state | full |
| `./libngui/libngui/widgets/column_list_view_views.cpp` | 2 | hooks in draw and mouse paths | full |
| `./libngui/libngui/widgets/column_types.cpp` | 2 | comparators, dynamic_cast in typed hooks | full |
| `./libngui/libngui/widgets/control.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/decimal_spinner.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/group_box.hpp` | 2 | contracts | targeted (lines 26-60, 84-125, 150-191) |
| `./libngui/libngui/widgets/label.cpp` | 2 | text and line arithmetic | full |
| `./libngui/libngui/widgets/menu.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/menu_bar.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/menu_field.hpp` | 2 | contracts | targeted (declarations 30-255) |
| `./libngui/libngui/widgets/menu_field_bar.cpp` | 2 | small | full |
| `./libngui/libngui/widgets/menu_item.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/option_control.cpp` | 2 | small | full |
| `./libngui/libngui/widgets/outline_list_view.cpp` | 2 | full/visible mapping after structural changes | full |
| `./libngui/libngui/widgets/picture_button.hpp` | 2 | contracts | targeted (lines 22-60, 84-120) |
| `./libngui/libngui/widgets/private/menu_private.hpp` | 2 | MenuFrame, scrollers | full |
| `./libngui/libngui/widgets/private/menu_tracker.hpp` | 2 | state | full |
| `./libngui/libngui/widgets/radio_button.cpp` | 2 | sibling walk | full |
| `./libngui/libngui/widgets/scroll_bar.hpp` | 2 | contracts of set_target()/set_orientation() | full |
| `./libngui/libngui/widgets/scroll_view.hpp` | 2 | three raw child pointers, no removal hook | full |
| `./libngui/libngui/widgets/slider.hpp` | 2 | contracts | targeted (lines 28-75, 120-330) |
| `./libngui/libngui/widgets/spinner.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/status_bar.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/switch.cpp` | 2 | event handling | full |
| `./libngui/libngui/widgets/tab_view.hpp` | 2 | contracts | targeted (lines 40-150, 205-270; rest declarations only) |
| `./libngui/libngui/widgets/text_view.hpp` | 2 | contracts | full |
| `./libngui/libngui/widgets/tool_tip.hpp` | 2 | contracts | full |
| `./ngui_demo/ngui_demo/ngui_demo.cpp` | 2 | reference usage of the API | full |
| `./ngui_hey/ngui_hey/ngui_hey.cpp` | 2 | arguments, exit codes | full |
| `./ngui_replay/ngui_replay/ngui_replay.cpp` | 2 | arguments, exit codes | full |
| `./libngui/libngui/accessibility/accessibility.cpp` | 1 | text dump, linear lookups | full |
| `./libngui/libngui/accessibility/accessibility.hpp` | 1 | plain structs | targeted (lines 150-297) |
| `./libngui/libngui/app_defs.hpp` | 1 | constants | full |
| `./libngui/libngui/compat/point.cpp` | 1 | trivial | full |
| `./libngui/libngui/compat/private/bitmap.hpp` | 1 | trivial wrapper | full |
| `./libngui/libngui/compat/private/control_look.hpp` | 1 | one helper | full |
| `./libngui/libngui/compat/private/point.hpp` | 1 | trivial | full |
| `./libngui/libngui/compat/private/string.hpp` | 1 | trivial | full |
| `./libngui/libngui/cursor.hpp` | 1 | interface | full |
| `./libngui/libngui/error.cpp` | 1 | trivial | full |
| `./libngui/libngui/error.hpp` | 1 | error type | full |
| `./libngui/libngui/flags.hpp` | 1 | flag set template | full |
| `./libngui/libngui/frame_trace.cpp` | 1 | 34 lines | full |
| `./libngui/libngui/gfx/insets.hpp` | 1 | trivial value type | full |
| `./libngui/libngui/gfx/line.hpp` | 1 | trivial value type | full |
| `./libngui/libngui/gfx/private/embedded_icons.hpp` | 1 | declarations of embedded data | not reviewed |
| `./libngui/libngui/interface_defs.hpp` | 1 | enums and constants | full |
| `./libngui/libngui/invoker.cpp` | 1 | thin wrapper | full |
| `./libngui/libngui/layout/abstract_layout.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/abstract_layout_item.cpp` | 1 | value holder | full |
| `./libngui/libngui/layout/abstract_layout_item.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/card_layout.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/card_view.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/grid_layout.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/grid_view.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/group_layout.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/group_view.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/layout_context.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/layout_item.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/layout_utils.hpp` | 1 | constants, contracts | full |
| `./libngui/libngui/layout/one_element_layouter.cpp` | 1 | trivial | full |
| `./libngui/libngui/layout/private/collapsing_layouter.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/private/complex_layouter.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/private/layout_optimizer.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/private/layouter.hpp` | 1 | clamp helpers | full |
| `./libngui/libngui/layout/private/one_element_layouter.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/private/simple_layouter.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/private/view_layout_item.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/space_layout_item.cpp` | 1 | value holder | full |
| `./libngui/libngui/layout/space_layout_item.hpp` | 1 | declarations | full |
| `./libngui/libngui/layout/split_view.hpp` | 1 | declarations | full |
| `./libngui/libngui/locale/date_format.hpp` | 1 | contract | full |
| `./libngui/libngui/locale/locale_roster.hpp` | 1 | contract | full |
| `./libngui/libngui/locale/number_format.hpp` | 1 | contract | full |
| `./libngui/libngui/locale/private/languages.hpp` | 1 | declarations | full |
| `./libngui/libngui/locale/private/number_grouping.hpp` | 1 | contract | full |
| `./libngui/libngui/locale/private/plural_forms.hpp` | 1 | node layout | full |
| `./libngui/libngui/look/be/be_look.cpp` | 1 | factory | full |
| `./libngui/libngui/look/be/private/be_decorator.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/be_look.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/flat/flat_look.cpp` | 1 | factory | full |
| `./libngui/libngui/look/flat/private/flat_decorator.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/flat_look.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/haiku/haiku_look.cpp` | 1 | factory | full |
| `./libngui/libngui/look/haiku/private/haiku_decorator.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/haiku_look.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/material.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/private/drawing_engine.hpp` | 1 | declaration | full |
| `./libngui/libngui/look/private/hsl.hpp` | 1 | declaration | full |
| `./libngui/libngui/mime_table.cpp` | 1 | static table | skimmed |
| `./libngui/libngui/mime_type.hpp` | 1 | interface | full |
| `./libngui/libngui/notification.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/cpu_presenter.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/extension/platform.cpp` | 1 | defaults | full |
| `./libngui/libngui/platform/platform_registry.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/accesskit.hpp` | 1 | include wrapper | full |
| `./libngui/libngui/platform/sdl3/private/accesskit_tree.hpp` | 1 | declarations | full |
| `./libngui/libngui/platform/sdl3/private/cocoa_drag_drop.hpp` | 1 | macOS only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/cocoa_input_shape.hpp` | 1 | macOS only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/cocoa_materials.hpp` | 1 | macOS only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/cocoa_menu_bar.hpp` | 1 | macOS only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/cocoa_notifications.hpp` | 1 | macOS only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/dbus_notifications.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/drop_payload.hpp` | 1 | payload struct | full |
| `./libngui/libngui/platform/sdl3/private/frame_hit.hpp` | 1 | hit-test helpers | full |
| `./libngui/libngui/platform/sdl3/private/linux_input_shape.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/ole_drag_drop.hpp` | 1 | Windows only | not reviewed |
| `./libngui/libngui/platform/sdl3/private/sdl_events.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/system_accent.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/window_stacking.hpp` | 1 | interface | full |
| `./libngui/libngui/platform/sdl3/private/x11_drag_drop.hpp` | 1 | interface | full |
| `./libngui/libngui/print/private/print_panels.hpp` | 1 | declarations | full |
| `./libngui/libngui/print/private/system_printers.hpp` | 1 | declarations | full |
| `./libngui/libngui/private/application_private.hpp` | 1 | declarations | full |
| `./libngui/libngui/private/byte_view.hpp` | 1 | byte casts | full |
| `./libngui/libngui/private/drag_data.hpp` | 1 | interface | full |
| `./libngui/libngui/private/environment.hpp` | 1 | interface | full |
| `./libngui/libngui/private/frame_trace.hpp` | 1 | interface | full |
| `./libngui/libngui/private/function_symbol.hpp` | 1 | dlsym cast | full |
| `./libngui/libngui/private/mime_table.hpp` | 1 | interface | full |
| `./libngui/libngui/private/platform_event.hpp` | 1 | declarations | full |
| `./libngui/libngui/private/process_info.hpp` | 1 | interface | full |
| `./libngui/libngui/private/screen_frame.hpp` | 1 | small helper | full |
| `./libngui/libngui/private/utf8_path.hpp` | 1 | path conversion | full |
| `./libngui/libngui/private/view_private.hpp` | 1 | small helpers | full |
| `./libngui/libngui/private/view_text.hpp` | 1 | small helpers | full |
| `./libngui/libngui/private/window_list.hpp` | 1 | declarations | full |
| `./libngui/libngui/property_info.hpp` | 1 | declarations | targeted (lines 20-136) |
| `./libngui/libngui/remote/details/hey.hpp` | 1 | grammar | full |
| `./libngui/libngui/svg/lunasvg_renderer.hpp` | 1 | contract | full |
| `./libngui/libngui/svg/media_queries.hpp` | 1 | contract | full |
| `./libngui/libngui/svg/private/icon_gamma.hpp` | 1 | declarations | full |
| `./libngui/libngui/text/font.hpp` | 1 | declarations | full |
| `./libngui/libngui/text/font_source.cpp` | 1 | 31 lines | full |
| `./libngui/libngui/text/font_source.hpp` | 1 | interface | full |
| `./libngui/libngui/text/private/embedded_fonts.hpp` | 1 | declarations | full |
| `./libngui/libngui/text/private/truncate_string.hpp` | 1 | one declaration | full |
| `./libngui/libngui/text/unicode_block.hpp` | 1 | constant table | full |
| `./libngui/libngui/version.cpp` | 1 | one accessor | full |
| `./libngui/libngui/version.hpp.in` | 1 | configure template | not reviewed |
| `./libngui/libngui/widgets/alert.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/button.hpp` | 1 | contracts | skimmed |
| `./libngui/libngui/widgets/check_box.hpp` | 1 | contracts | skimmed |
| `./libngui/libngui/widgets/column_list_view.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/column_types.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/file_panel.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/label.hpp` | 1 | contracts | skimmed |
| `./libngui/libngui/widgets/list_item.cpp` | 1 | trivial; atomic serial | full |
| `./libngui/libngui/widgets/list_item.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/list_view.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/menu_symbols.cpp` | 1 | constant tables, call_once | full for code (lines 1-70, 160-264); bitmap tables skimmed |
| `./libngui/libngui/widgets/option_control.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/option_pop_up.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/outline_list_view.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/pop_up_menu.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/private/column_list_view_private.hpp` | 1 | internal | full |
| `./libngui/libngui/widgets/private/control_icon.hpp` | 1 | internal | full |
| `./libngui/libngui/widgets/private/menu_field_bar.hpp` | 1 | small | full |
| `./libngui/libngui/widgets/private/menu_symbols.hpp` | 1 | declarations | full |
| `./libngui/libngui/widgets/private/text_input.hpp` | 1 | declarations | full |
| `./libngui/libngui/widgets/private/text_style_buffer.hpp` | 1 | declarations | full |
| `./libngui/libngui/widgets/private/tool_tip_popup.hpp` | 1 | declarations | full |
| `./libngui/libngui/widgets/radio_button.hpp` | 1 | contracts | skimmed |
| `./libngui/libngui/widgets/range.hpp` | 1 | plain pair | full |
| `./libngui/libngui/widgets/separator.hpp` | 1 | contracts | targeted (lines 125-160) |
| `./libngui/libngui/widgets/separator_item.hpp` | 1 | declarations | full |
| `./libngui/libngui/widgets/string_item.cpp` | 1 | trivial | full |
| `./libngui/libngui/widgets/string_item.hpp` | 1 | contracts | full |
| `./libngui/libngui/widgets/switch.hpp` | 1 | contracts | skimmed |
| `./libngui/libngui/widgets/text_field.hpp` | 1 | declarations | targeted (all declarations) |
| `./libngui/libngui/platform/sdl3/cocoa_accent.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_drag_drop.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_input_shape.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_materials.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_menu_bar.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_notifications.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/cocoa_stacking.mm` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/ole_drag_drop.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/private/win_accent.hpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/private/win_notifications.hpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/win_accent.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/win_notifications.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/platform/sdl3/win_stacking.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/print/gdi_printers.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/text/core_text_source.cpp` | - | macOS only, not compiled in the analyzed configuration | not reviewed |
| `./libngui/libngui/text/directwrite_source.cpp` | - | Windows only, not compiled in the analyzed configuration | not reviewed |
## 5. Findings as a checklist

Paths are relative to the workdir. Every evidence status is "static argument": nothing was built or run for this analysis (see section 2). "Hook" always means a virtual member function that the library calls synchronously and that an application overrides.

**Addendum on the fix status (2026-12-19, PR #464, branch `fix/defects-2026-12-19b`).** All 76 findings were checked against the code and confirmed; all are fixed. Of the 43 open questions, 31 are settled (27 by a change, 4 by a documented rule: 78, 82, 84, 110), 4 are settled in part (79, 86, 109, 119) and 8 are left open with what a decision or a measurement takes (94, 98, 100, 103, 104, 105, 114, 115). Entries that are done are ticked and carry a line **Fix** with the change and its test; the others carry **Fix (partly)** or **Status** and stay unticked. The status of the systemic patterns is in section 6.

- **Reproduction.** Where a path can be reached from a test, the test was written first and seen failing against the unfixed code; the fix lines name the failure (mostly a heap-use-after-free or another report of AddressSanitizer or UndefinedBehaviorSanitizer in the preset `asan`, otherwise a failed expectation, an exception across the API or a call that did not return). Exceptions, as the fix lines say: no test for findings 36, 43, 49, 61, 72 and 76, for question 90 and for the entries settled by documentation (no path a test can provoke, or a compile-time property); the test of finding 64 guards the results only, its cost was not measured; `ViewTest.AViewMayEndItselfWhenALayoutPlacesIt` was changed after its run against the unfixed code. About 140 tests are new.
- **Checks run on the final state** (GCC 13.3 and Clang 20 on Linux): the presets `ci` (release build, warnings as errors) and `asan` (AddressSanitizer and UndefinedBehaviorSanitizer) build without a warning and pass 1541 of 1541 tests each (5 and 9 of them skip themselves: other systems, a locale the machine lacks, tests that do not run under the sanitizers); Clang 20 with the flags of `ci` passes 1541 of 1541; the preset `skia` (Skia, SDL3, Blend2D, AccessKit) passes 1763 of 1763, and the D-Bus tests, which skip there without a session bus of their own, pass 11 of 11 under `dbus-run-session`; clang-tidy 20 over the whole tree of the preset `tidy` reports nothing; clang-format 20, the test catalog (1801 tests), the layout check, the SDL boundary check and codespell are clean; the 133 new tests that the `ci` build holds run under valgrind without a report (one of them skips itself). `FormatsTest.ALocaleInAnotherEncodingStillGivesUtf8` skips on every machine without a German or French locale in another encoding; it was run once with locales compiled for it.
- **Not verified locally:** MSVC and Apple Clang, and the code compiled only on Windows or macOS. That concerns the two Windows files of the follow-up to finding 43 (`win_accent.cpp`, `win_notifications.cpp`), the Windows and macOS callers of `details::file_uri()` and `details::paths_of()` (finding 59, unchanged callers of a new default argument) and the portable code that those compilers see for the first time in CI. The X11 tests (`SdlX11…`) were not run on the final state: this machine has neither Xvfb nor the XTest headers. The test of finding 21 ran in a container on the commits of the platform part only; CI runs these tests.

**Behavior an application can notice.**

- *View and window:* `frame_moved()` sees the new size when position and size change together (finding 8). Geometry that is not a finite number is ignored per coordinate (67). `Window::set_default_button()` refuses a button of another window (71). A hook may take the window's current message; the library then sends no reply for it (question 77). While a private view listens to keys, all typing in its window is masked in a recording (87). A platform that makes no window writes a line to stderr (109). `View::set_view_color()` and `Palette::set()` clamp a color's components and ignore NaN (46).
- *Layout:* `do_layout()` of a layout may run up to three times in one pass when a hook changes the items (9, 10, 12). `SplitView` ignores NaN and limits spacing and splitter size; the getters return the limited values (47). The layout builders assert on a null window, view or destination (70). The layout optimizer gives up on a solve that does not converge (79).
- *Text view:* `copy()`, `cut()` and `clear()` without a selection do nothing; `cut()` keeps the text when the clipboard refuses it (54, 102). Undo and redo are not limited by `max_bytes()`, and a hook that replaces the text while a step is undone ends the replay (18, 50 to 53). Composed text is filtered and cut like typed text (27); `make_editable(false)` ends a composition (101); Enter, Tab and the word shortcuts are left to an input method that composes, also in a spinner (88). A grapheme of more than 255 bytes is several characters for assistive technology (55). `TextView` changed its layout (`undo_` is a `std::shared_ptr`, one more `bool`): an ABI change of an exported class.
- *Lists and scrolling:* a second scroll bar of an orientation takes the target over (4, 13). The target of a scroll view and the label view of a group box or separator may be removed; the widget then has none (14). A scroll bar and the lists end a press when they leave their window (40, 116). `make_empty()` and `remove_items()` notify once more when a hook selected an item that left (117, 118).
- *Controls:* a spinner sends its message before `value_changed()`, which is the last step (2); a single limit that passes the other one moves it along (107). The user cannot select a disabled tab (111). A picture button disabled between press and release does not invoke (39). A slider draws at most one hash mark per pixel (23). Float setters keep the old value for NaN (45, 67); enumerators outside their enumeration assert (68). The cell size of a color control is at most 1024 (108).
- *Menus, tool tips, messaging:* `Looper::add_handler()` always makes the looper the next handler (35). The quit message at the application's end passes no filter (89). `Message::flatten()` can return `out_of_range` (49); `Message::get_pointer()` is `[[nodiscard]]` (72). `ToolTip::attached_to_window()` runs after the popup opened (31); a window that closes its popups shows no tip any more. A menu bar whose `menus_beginning()` removed it opens nothing (30).
- *Platform, remote control, files, printing:* `Notification::set_icon()` refuses more than 4096 × 4096 pixels, and text goes on with U+FFFD for bytes that are no UTF-8 (20). `Catalog::load()` reads at most 64 MiB, `Recording::load()` 1 GiB, and both only regular files (42). A change of the pixel density alone arrives as `msg_window_resized` with the new `be:scale` (28). Off Windows a `:` or `\` in a file URI is no drive (59). Print copies are 1 to 9999 (97). A refused print or PDF export writes nothing (86). Threads the system refuses are reported as `out_of_memory` (43). Number and date formats of a locale in another encoding are well-formed UTF-8 (96).
- *Text system, graphics, looks:* a display list holds an image from `draw_image()` on (99). The SVG export writes text that XML cannot hold as paths (65) and reports a throwing stream as `io_error` (22). `IntRect::width()` and `height()` saturate (75). `Paint::is_valid()` is false for a cap or join outside its enumeration (68). `Bitmap::import_bits()` takes the bitmap's own pixels (92). `ShapeIterator::iterate()` ends when a hook changes the shape (85). A wrapped line of one too wide grapheme has the height of its font (62).

**New public names.** `gfx::Color::normalized()` (finding 46). Everything else is private or a new override of an existing virtual function (`invalidate_layout()` in `ScrollView`, `GroupBox` and `Separator`, `detached_from_window()` in `ScrollBar` and `ListView`).

**Deviations from the proposed strategies** (details in the fix lines): 46 closes the entries and the conversions and adds `Color::normalized()`; 60 decides by the bytes, not the key code; 61 cuts at the window serial instead of a common lock; 64 reuses the analysis inside the text system instead of handing it to the layout; 70 skips a null menu field or text control without an assertion, as every other `add()` of the builders does; 75 saturates the difference and keeps the clamp of `rounded_from()`; 86 renders first instead of writing a temporary file; 95 keeps the float position and ends the loop when it stops moving; 42 also refuses what is no regular file.

**Beyond the entries.** Three changes follow from the fixes: the field of a spinner leaves its keys to a composition, as the text field does since question 88; a window that closes its popups retires its tool tip popup, because the hook order of finding 31 let a tip return into the closing window and keep a pointer to a destroyed view (test `ToolTipTest.AClosingWindowShowsNoTipFromATipsHook`); and the three other thread starts of the kind of finding 43 (Windows accent color, Windows notifications, the `std::async` of the window's snapshot functions) report a refused thread.

**Left to the maintainer.**

- *Open questions:* 94 and 105 need a measurement (font fallback queries, the copy of the style list per call); 98 and 100 need a rule (whether the operation budget bounds the backend's work; fractional source rectangles of images); 103 needs 64-bit handler tokens across `handler.cpp`, `messenger.cpp`, the looper port and `window.cpp`; 104 needs the mapping of variable font instances; 114 needs the project's position on `std::bad_alloc` at C boundaries; 115 needs a time limit for XDND peers with a decision on what the view hears.
- *Open parts:* 79 (the unchecked last pivot and the cost near the grid limit), 86 (a write that fails midway leaves a partial file), 109 (an API such as `Window::init_check()`), 119 (an invalidation that a hook raises during a running pass is still dropped).
- *Decisions taken here that may belong in a decision record:* single limit setters of the spinners move the other limit along (107, ADR-141); key listeners and masking (87, ADR-084); composed text is under the limits of typed text and the input method's keys are its own (27, 88, ADR-077); destroying a handler from another thread while its looper runs is ruled out (78); the quit at the application's end passes no filter (89); a tool tip may be shared between windows (90); an alert that ends without a button reports nothing (110); parts a widget builds itself must stay, the target of a scroll view and the labels of group box and separator may leave (82); drawing and measuring hooks of the lists must not change their container (84, 85). No decision record was edited.
- *Seen, not changed:* `Button`, `CheckBox`, `RadioButton` and `Switch` invoke when they were disabled between press and release (`PictureButton` no longer does, finding 39). `Window::draw_main_surface()` clears damage added while the views were recorded. The looks' hash mark functions take any count from a direct caller. `gdi_printers.cpp:97` clamps the copies with a literal 9999. SDL 3.4.20 leaks the MIME type names it copied before one it could not copy (no issue filed). `AbstractSpinner::set_alignment()` stores a value outside its enumeration.

### 🔴 Critical

No finding. No path was established on which ordinary operation of the library itself, without specific application code in a hook or an unusual call sequence, reaches undefined behavior, a deadlock, a crash or a wrong documented result.

### 🟠 High

- [x] 1. [./libngui/libngui/layout/split_layout.cpp:992] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `SplitLayout` counts every item added and removed (`item_changes_`, raised in `item_added()` and `item_removed()`). `SplitLayout::layout_item(item, info)` returns `false` as soon as a hook that it ran (showing or hiding, `align_in_frame()`, the relayout) changed the items, and the new `SplitLayout::place_dragged_items()`, the end of `set_splitter_value()`, stops there: it looks each info up only when the item's turn comes, uses nothing that was fetched before the hook, and leaves `dragging_current_value_` alone; the drag itself has ended through `item_removed()` as before. The splitter item is fetched once at the start of `set_splitter_value()` instead of again after the first hook. This is the first alternative of the proposed strategy ("stop when the drag was ended"), told by the counter rather than by the drag index, so that it also holds when a hook starts nothing new but exchanges items. The placing moved into a function of its own because `set_splitter_value()` was at clang-tidy's complexity limit. Test: `SplitViewTest.APaneRemovedByAFrameHookEndsTheDrag` (without the fix: UBSan "member access within null pointer of type LayoutItem" at `split_layout.cpp:683`, the splitter item that was gone).
  - While the user drags a splitter, a frame hook of a pane that removes a pane leads to a null virtual call or a use of destroyed layout data → `set_splitter_value()` fetches three item pointers and three info pointers up front and uses them after each `layout_item()` call, which runs hooks.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:243-247` ("When a layout places the view, a hook may add or remove items of that layout"); the code's own note at `./libngui/libngui/layout/split_layout.cpp:563-565` expects a removal during a drag.
    - Feasible path: `./libngui/libngui/layout/split_view.cpp:196` (`mouse_moved`) → `./libngui/libngui/layout/split_layout.cpp:523` → `:839-845` (pointers taken) → `:991` → `:694` → `./libngui/libngui/layout/view_layout_item.cpp:68` → `./libngui/libngui/view.cpp:310` (`frame_resized()` removes a pane) → `./libngui/libngui/layout/layout.cpp:212` → `./libngui/libngui/layout/split_layout.cpp:561-573` (ends the drag, erases the infos, pops the last splitter) → `:992` (`splitter_item_at(index)` is `nullptr`, `:598-604`) → `:683` (`item->is_visible()`); `splitter_info` and `next_info` dangle at `:992-993`.
    - Triggering condition & premises: only edge case; split view with at least two panes; a pane's view (or a view below it) has `ViewFlag::frame_events` and removes a pane in `frame_resized()` or `frame_moved()`, for instance "close the pane below a width"; one thread.
    - Evidence status: static argument
    - Impact: crash / undefined behavior (use-after-free) on the window thread during a mouse drag
  - Fix strategy: After each `layout_item()` call, stop when the drag was ended, or look the items and infos up again and stop when one is missing.

- [x] 2. [./libngui/libngui/widgets/spinner.cpp:234] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Spinner::update_value()` and `DecimalSpinner::update_value()` now show the new value, send the message of a change by the user and only then call `value_changed()`, as their last statement; nothing touches the spinner after the hook. The callers do their own work first and make the call that can change the value last: `AbstractSpinner::Button::mouse_down()` (pressed state, event mask and repeater before the step), `Button::message_received()` (repeat), `Field::key_down()` and `Field::make_focus()` (the spinner is invalidated before `set_value_from_text()`). `set_range()` of both spinners sets both limits and clips the value once instead of calling the two single setters, so no second call follows a hook. Deviation from the proposed strategy: the callers are reordered so that the step is their last statement instead of checking afterwards whether the spinner is still attached; a check after the call would itself read a destroyed button or field. The hook's documentation in `abstract_spinner.hpp` says that it is the last step and may remove and destroy the spinner. Test: `AbstractSpinnerTest.ASpinnerMayEndItselfWhenItsValueChanges` (without the fix: heap-use-after-free under ASan in `Spinner::update_value()` after the hook, reached from `Button::mouse_down()`).
  - A `value_changed()` hook that removes the spinner from its parent (and lets it expire) makes the caller continue on the removed or destroyed spinner → the hook is called in the middle of `update_value()`, and three callers use the spinner or their back pointer afterwards.
    - Violated contract/invariant: the hook is documented without any limit (`./libngui/libngui/widgets/abstract_spinner.hpp:109-110`); `View::remove_self()` is valid on any view with a parent and hands the view to the caller (`./libngui/libngui/view.hpp:306-314`); the project states the rule for hooks in `./libngui/libngui/view.cpp:61-65` ("may add children, remove them or destroy the removed ones") and tests self-removal in a hook (`./libngui/tests/api/window_placement_test.cpp:532`).
    - Feasible path: button press `./libngui/libngui/widgets/abstract_spinner.cpp:243-251` → `parent_->increment()` → `./libngui/libngui/widgets/spinner.cpp:203-206` → `:209-236` (`value_changed()` at `:232`, then `invalidate()` at `:234`, then `invoke()` at `:206`, then `invalidate()`, `set_mouse_event_mask()` and `repeater_` on the button at `./libngui/libngui/widgets/abstract_spinner.cpp:248-251`). Second path: focus leaves the text field `./libngui/libngui/widgets/abstract_spinner.cpp:466-482` → `parent_->set_value_from_text()` (`:477`) → hook → `parent_->invalidate()` (`:481`) with `parent_` set to `nullptr` by `detached_from_window()` (`:394-397`). `DecimalSpinner` has the same shape (`./libngui/libngui/widgets/decimal_spinner.cpp:280`, `:304-307`).
    - Triggering condition & premises: only edge case; a subclass whose `value_changed()` rebuilds the user interface and removes the spinner (null dereference when the spinner is kept alive, use-after-free when it is destroyed); reached by an ordinary click, key press or focus change; one thread.
    - Evidence status: static argument
    - Impact: crash / undefined behavior (use-after-free)
  - Fix strategy: Call the hook as the last step of the value change and let the callers check that the spinner is still attached before they touch it again.

- [x] 3. [./libngui/libngui/view.cpp:1153] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::record_tree()` visits the children with `for_each_child_still_there()`, as the layout walk does, and no longer touches a view after its `draw()` or `draw_after_children()` without asking: a view destroyed in its own hook gets no list stored, and a child that left its parent while it was drawn is not placed in the frame. What tells is the new `details::ViewWatch` (`libngui/private/view_private.hpp`), a stack object that `~View()` marks, so the destroyed view itself is never read; `for_each_child_still_there()` takes the watch of the view the children belong to and ends when a hook destroyed that view. Tests: `ViewTest.ADrawHookMayChangeTheSiblingsThatFollow` (heap use after free under the address sanitizer without the fix), `ViewTest.AViewMayEndItselfWhileItDraws` (heap use after free without the fix).
  - A `draw()` that adds or removes a sibling, or removes and destroys its own view, makes the frame recording read freed memory → `View::record_tree()` runs a range-for over `children_` across each child's `draw()` hook and assigns to `list_` after the hook. This is the structure of finding 2 of the analysis of 2026-12-19 (layout walk); the draw walk did not get the helper.
    - Violated contract/invariant: `draw()` is documented without a limit on tree changes (`./libngui/libngui/view.hpp:496-500`); iterators of `children_` are invalidated by insert and erase (C++23 [vector.modifiers]); the helper's contract at `./libngui/libngui/view.cpp:61-65`; the project treats `draw()` as a hook that may change window state (`./libngui/libngui/window.cpp:4617-4620`).
    - Feasible path: `./libngui/libngui/window.cpp:4549` → `:4475` → `./libngui/libngui/view.cpp:1153` → `:1171` → `:1143` → `:1056` (`draw()` calls `parent()->add_child()`) → `./libngui/libngui/view.cpp:137-153` (`children_.insert` reallocates) → back at `:1153` on an invalid iterator. Self-removal: `draw()` calls `remove_self()` (`./libngui/libngui/view.cpp:189`, `:162-187`) → back at `:1143` the assignment writes `list_` of the destroyed view.
    - Triggering condition & premises: only edge case; a view that creates a sibling lazily while drawing, or a view that ends itself while drawing; the same walk serves popups (`./libngui/libngui/window.cpp:4622`), snapshots and printing; one thread.
    - Evidence status: static argument
    - Impact: undefined behavior (heap use-after-free) or null dereference during a frame
  - Fix strategy: Walk the children with the existing still-there helper and do not touch the view's own members after its `draw()` without checking that it is still in the tree.

- [x] 4. [./libngui/libngui/widgets/scroll_bar.cpp:838] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ScrollBar::set_target()` clears the old target's entry only if it names this bar, and the bar that scrolled the new target so far loses its target before this one is entered, so a view names one bar per orientation and a bar has a target exactly while the view names it; fixed in `scroll_bar.cpp` alone, no change to `view.cpp`. Test `ScrollBarTest.ASecondBarOfAnOrientationTakesTheTargetOver`; without the fix a heap-use-after-free under ASan in `ScrollBar::set_target()`.
  - A second scroll bar of the same orientation for one view ends in a write into, or a read of, a destroyed view → a view has one slot per orientation, `ScrollBar::set_target()` overwrites the slot without detaching the bar registered there and, on leaving, clears the slot even when it names another bar.
    - Violated contract/invariant: invariant "`bar.target_ == v` exactly when `v`'s slot names `bar`", on which `View::~View()` (`./libngui/libngui/view.cpp:109-114`) and `ScrollBar::~ScrollBar()` (`./libngui/libngui/widgets/scroll_bar.cpp:322`) rely; `./libngui/libngui/widgets/scroll_bar.hpp:189-198` and `./libngui/libngui/view.hpp:381-384` do not limit a view to one bar per orientation.
    - Feasible path: bar A (vertical) targets V → bar B (vertical) for V: `./libngui/libngui/widgets/scroll_bar.cpp:844-851` (slot names B, A keeps `target_ == V`) → A is destroyed: `:322` → `:835-838` clears the slot that names B → V is destroyed: `./libngui/libngui/view.cpp:109` finds no bar and tells nobody → B is destroyed: `:838` writes `ver_scroller_` of the freed V; before that, `B.set_value()` → `value_changed()` (`./libngui/libngui/widgets/scroll_bar.cpp:739`) reads `target_->bounds()`.
    - Triggering condition & premises: only edge case; two `ScrollBar`s of one orientation with the same target at overlapping times (a replacement built before the old bar is destroyed, or a program's own bar for the target of a `ScrollView`); no library code does this itself; one thread.
    - Evidence status: static argument
    - Impact: undefined behavior (heap write or read after free), typically at teardown; before that, silently lost coupling of view and bar
  - Fix strategy: When a bar takes a target, first detach the bar registered in that slot; when a bar leaves a target, clear the slot only if it names this bar.

### 🟡 Medium

- [x] 5. [./libngui/libngui/view.cpp:1334] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::attach()` ends for a view that left the window or was destroyed in its own `attached_to_window()` or in a child's hook (asked through `details::ViewWatch`, which `View::detach()` marks as well), so the window keeps no view that left it as a key or pointer listener; the walk over the children starts over when the list changed, past the children attached already, as the walk of `View::detach()` does, so that no child stays in an attached parent without a window. Tests: `ViewTest.AnAttachHookMayTakeItsViewOutOfTheWindow` (assertion in `Handler::set_next_handler()` without the fix), `ViewTest.AnAttachHookMayEndItsView` (heap use after free without the fix), `ViewTest.AnAttachHookMayRemoveAnEarlierSibling` (the child after the removed one was attached 0 times instead of once without the fix).
  - When a subtree is attached and a child's `attached_to_window()` removes itself or an earlier sibling, the index walk skips the next sibling, which stays in an attached tree with `window_ == nullptr` → `View::attach()` does not restart its walk as `View::detach()` does (`./libngui/libngui/view.cpp:1343-1362`, finding 12 of 2026-12-06).
    - Violated contract/invariant: every view of an attached subtree is attached once, so that `Window::view_detached()` (`./libngui/libngui/window.cpp:2550-2589`), the only place that clears the window's borrowed view pointers, runs when it leaves; `./libngui/tests/api/view_test.cpp:178` establishes that this hook may change the siblings.
    - Feasible path: parent with children A, B, C is added to a window: `./libngui/libngui/view.cpp:155` → `:1334` (i = 0) → A's hook `:1324` calls `remove_self()` → loop continues with i = 1, which is C; B is never attached → mouse over B: `./libngui/libngui/window.cpp:246-259` (no look at `window_`) → `:3278` (`mouse_view_ = under`) → B removed and destroyed: `./libngui/libngui/view.cpp:171` skips `detach()` → next mouse move `./libngui/libngui/window.cpp:3280` calls `previous->mouse_moved()` on the freed view. Self-destruction: `attach()` continues on the destroyed view at `./libngui/libngui/view.cpp:1325-1340`.
    - Triggering condition & premises: only edge case; `attached_to_window()` removes its own view or an earlier sibling while the parent is being attached; one thread.
    - Evidence status: static argument
    - Impact: a view without attach hook and handler registration; later undefined behavior (use-after-free) through `mouse_view_`
  - Fix strategy: Make the attach walk robust like the detach walk and stop working on a view that left the window during its own attach hook.

- [x] 6. [./libngui/libngui/window.cpp:4482] {Medium} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Window::draw_main_surface()` checks the surface again after `View::record_tree()`, as the popup path does. Without a surface the frame ends there, before the frame counter and the damage are touched, and the window asks for the next update itself (`main_update_wanted_`, `schedule_update()`), which draws it as it is then. Asking there deviates slightly from "leave the frame to the update that the resize asked for": `use_backend()` during the first frame drops the surface as well and asks for no update. Test: `WindowTest.ADrawHookMayResizeItsWindow` (UBSan: reference binding to a null pointer, the null surface, without the fix).
  - A `draw()` that resizes its window drops the main surface during recording; the frame then dereferences an empty `std::shared_ptr` → `draw_main_surface()` checks `surface_` before `record_tree()` only; the popup path has the check after it (`./libngui/libngui/window.cpp:4617-4628`).
    - Violated contract/invariant: `*surface_` requires a non-empty pointer (C++23 [util.smartptr.shared.obs]); `Window::resize_to()` is documented without a limit on when it may be called (`./libngui/libngui/window.hpp:413-416`).
    - Feasible path: `./libngui/libngui/window.cpp:4549` → `:4469` → `:4475` → `./libngui/libngui/view.cpp:1056` (`draw()` calls `window()->resize_to()`) → `./libngui/libngui/window.cpp:1014-1034` → `:3892-3901` (`surface_.reset()`) → `:4482` or `:4485`, then `:4489`, `:4492`.
    - Triggering condition & premises: only edge case; a window without GPU presentation whose view resizes the window while drawing; other routes to the same reset are `resize_by`, `resize_to_preferred` (`./libngui/libngui/window.cpp:882`), `set_size_limits` (`:900`), `zoom` (`:1268`), `set_look` (`:1426`) and `use_backend` during the first frame (`:705`).
    - Evidence status: static argument
    - Impact: crash (null dereference) in the frame
  - Fix strategy: After recording, check the surface as the popup path does and leave the frame to the update that the resize asked for.

- [x] 7. [./libngui/libngui/view.cpp:1678] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `View::invalidate_layout()` walks the children with `for_each_child_still_there()` and does not touch the view any more once its own `layout_invalidated()`, a child's hook or its layout's destroyed it. Test: `ViewTest.ALayoutInvalidatedHookMayChangeTheSiblingsThatFollow` (heap use after free under the address sanitizer without the fix).
  - `invalidate_layout(true)` walks `children_` with a range-for while each child's `layout_invalidated()` hook runs; a hook that adds or removes a sibling invalidates the iterator.
    - Violated contract/invariant: `layout_invalidated()` is a hook without limits (`./libngui/libngui/view.hpp:1078-1080`); [vector.modifiers]; `./libngui/libngui/view.cpp:61-65`.
    - Feasible path: `Window::invalidate_layout(true)` (`./libngui/libngui/window.cpp:871`) or a look change (`./libngui/libngui/window.cpp:818`, `:823`, `:1989`, `:2185`, `:2190`) → `./libngui/libngui/view.cpp:1678` → `:1679` → child's `:1675` hook calls `parent()->add_child()` → `:153` → back at `:1678`.
    - Triggering condition & premises: only edge case; a view whose `layout_invalidated()` adds or removes a sibling; the parent's nested `invalidate_layout()` returns early (`./libngui/libngui/view.cpp:1668-1671`), so nothing restarts the walk.
    - Evidence status: static argument
    - Impact: undefined behavior (heap use-after-free) when the look or the layout changes
  - Fix strategy: Use the still-there helper for this walk too.

- [x] 8. [./libngui/libngui/view.cpp:705] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The new private `View::move_and_resize_to()` applies position and size (`View::shift_frame()`, `View::grow_frame()`, the parts of `move_by()` and `resize_by()` without hooks) and calls `frame_moved()` and `frame_resized()` last, `frame_resized()` only if the view is still alive and in the same parent. `View::parent_resized()`, `ViewLayoutItem::set_frame()`, the layout's view proxy in `abstract_layout.cpp`, `LayoutUtils::align_in_frame(View*, ...)` and the scripting property "Frame" (`View::property_result()`) use it as their last statement. `View::layout_tree()` asks a `details::ViewWatch` after `do_layout()`, after the children and after `layout_changed()`, and the resizing of the children in `View::grow_frame()` ends for a view that a hook destroyed, so a view that ended itself in a hook is not written to. `layout_item.cpp:110` needed no change (`set_frame()` is the last statement already). Behavior change: `frame_moved()` sees the new size when position and size change together. Tests: `ViewTest.AViewMayEndItselfInAFrameHook`, `ViewTest.AViewMayEndItselfWhenALayoutPlacesIt`, `ViewTest.AViewMayEndItselfInLayoutChanged` (each a heap use after free under the address sanitizer without the fix).
  - A view, or the layout item that places it, is used after the view's own frame hook returned → position and size are applied as `move_to()` followed by `resize_to()`, and `frame_moved()` runs at the end of the first call; a hook that removes its view destroys the layout item and, if the view is dropped, the view.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:243-247` (frame hooks are synchronous and may remove items of the layout); `./libngui/libngui/view.cpp:61-65`; self-removal in a hook is the supported pattern of `./libngui/tests/api/window_placement_test.cpp:532`.
    - Feasible path: parent without a layout is resized → `./libngui/libngui/view.cpp:306-307` → `:704` → `:268` (`frame_moved()` calls `remove_self()`) → `:705` reads `frame_` of the destroyed view. Layout: `./libngui/libngui/layout/layout_item.cpp:110` → `./libngui/libngui/layout/view_layout_item.cpp:67` → hook → `./libngui/libngui/view.cpp:184` → `:1823` (item destroyed) → `./libngui/libngui/layout/view_layout_item.cpp:68` reads `view_` of the freed item. Same two calls at `./libngui/libngui/view.cpp:441-442`, `./libngui/libngui/layout/abstract_layout.cpp:138-139` and `./libngui/libngui/layout/layout_utils.cpp:224-225`. Layout hook: `./libngui/libngui/view.cpp:1776` (`layout_changed()` destroys its view) → `:1778`, `:1781`.
    - Triggering condition & premises: only edge case; a view with `ViewFlag::frame_events` that removes itself in `frame_moved()` when its parent or a layout moves it, or a view that ends itself in `layout_changed()`.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free read and write)
  - Fix strategy: Apply position and size with one operation that calls the hooks last, and continue after a hook of the view itself only if the view is still where it was.

- [x] 9. [./libngui/libngui/layout/two_dimensional_layout.cpp:367] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Layout` counts every item added and removed (`item_changes_`, raised in `add_item()` and `remove_item()`); `TwoDimensionalLayout::do_layout()` compares that counter after every item instead of `count_items()`, and `SplitLayout::place_items()` compares its own counter of the same kind (raised in `item_added()` and `item_removed()`). When it differs, the pass stops, `layout_invalidated(false)` drops what was computed from the old items and the items are placed again, in `max_layout_passes` (3) passes at most; if the hooks changed the items in every pass, both layouts end with `layout_invalidated(false)`, so that no list with a destroyed item survives the pass. This is the proposed strategy; `View::invalidate_layout()` is not touched, the counter makes the dropped invalidation irrelevant for this case. `TwoDimensionalLayout` reads the private counter as a friend of `Layout`, which adds nothing to the public interface. Tests: `GroupLayoutTest.AFrameHookThatReplacesAnItemLaysOutAnew` (without the fix: heap-use-after-free under ASan in `LocalLayouter::add_height_for_width_constraints()`) and `SplitViewTest.AFrameHookThatReplacesAPaneLaysOutAnew` (heap-use-after-free under ASan in `SplitLayout::internal_get_height_for_width()`).
  - A frame hook that removes one item and adds another during a layout pass (same count) leaves the layouters "valid" with a list that still holds the destroyed item; the next layout calls a virtual function on it → the re-layout loop compares only `count_items()`, and every invalidation raised during a pass is dropped.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:243-247` ("the layout then lays out anew"); invariant "`height_for_width_items_` holds only items of the layout" (fix notes at `./libngui/libngui/layout/two_dimensional_layout.cpp:610-612` and `:851-854`).
    - Feasible path: `./libngui/libngui/view.cpp:1759` → `./libngui/libngui/layout/layout.cpp:347-348` → `./libngui/libngui/layout/two_dimensional_layout.cpp:363` (hook swaps items) → invalidations return at `./libngui/libngui/layout/layout.cpp:271-273` and `./libngui/libngui/view.cpp:1668` → `./libngui/libngui/layout/two_dimensional_layout.cpp:367` (count equal) → `./libngui/libngui/layout/layout.cpp:360` (`layout_all_clear`). Next layout: `./libngui/libngui/layout/two_dimensional_layout.cpp:791-793` (no-op) → `:947-954` (`item->get_height_for_width()` on the destroyed item). `SplitLayout` has the same shape (`./libngui/libngui/layout/split_layout.cpp:421`, `:466`, `:1029-1031`, `:1146`).
    - Triggering condition & premises: only edge case; group, grid or split layout; a frame hook replaces an item of the same layout; the removed item has height-for-width. Without height-for-width the new item is not placed until another invalidation, contrary to the documented behavior.
    - Evidence status: static argument
    - Impact: undefined behavior (virtual call on a destroyed item) at the next layout; otherwise a stale layout
  - Fix strategy: Detect a change by a modification counter instead of the count, and let an item change during a pass invalidate the layouter caches after the pass.

- [x] 10. [./libngui/libngui/layout/two_dimensional_layout.cpp:782] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The local layouter of a two-dimensional layout counts how often its layout is dropped (`LocalLayouter::invalidations()`, raised in `internal_invalidate_layout()`, which the shared compound layouter calls for every layout aligned with it). `TwoDimensionalLayout::do_layout()` compares that counter, together with the item counter of finding 9, after every item; when an aligned layout was invalidated by a frame hook, the placing stops and a new pass computes the layout of the shared columns or rows anew (first alternative of the proposed strategy). Test: `GridLayoutTest.AFrameHookThatInvalidatesAnAlignedGridLaysOutAnew` (without the fix: UBSan "member access within null pointer of type LayoutInfo" at `two_dimensional_layout.cpp:782`).
  - With two layouts aligned by `align_layout_with()`, a frame hook fired while layout A places its items that invalidates layout B makes A's next `item_frame()` dereference a null layout info → both share one compound layouter; B's invalidation resets it, A's own invalidation is dropped because A is in progress, and A's loop continues.
    - Violated contract/invariant: between `local_layouter_->layout(size)` (`./libngui/libngui/layout/two_dimensional_layout.cpp:345`) and the end of the item loop the layout infos exist; `./libngui/libngui/view.hpp:243-247`.
    - Feasible path: `./libngui/libngui/layout/two_dimensional_layout.cpp:345` → `:363` (hook changes a view of B's owner) → `./libngui/libngui/view.cpp:1667-1684` → `./libngui/libngui/layout/layout.cpp:276-277` → `./libngui/libngui/layout/two_dimensional_layout.cpp:326` → `:480-481` (`layouter_.reset(); layout_info_.reset();`) → A: `./libngui/libngui/layout/layout.cpp:271-273` returns → `./libngui/libngui/layout/two_dimensional_layout.cpp:351` → `:357` → `:779-782`.
    - Triggering condition & premises: only edge case; two aligned two-dimensional layouts; a `frame_events` hook in A's subtree that invalidates B; at least one more visible item in A after the hook's item.
    - Evidence status: static argument
    - Impact: crash (null dereference)
  - Fix strategy: Let the placing loop notice that the layouters were invalidated and start a new pass, or keep the shared layouter alive for the duration of a placement.

- [x] 11. [./libngui/libngui/layout/layout.cpp:154] {Medium} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Layout::add_item()` notes before `attach_child()` whether the item was to be appended, and reads the count again afterwards: an item that was to go to the end still goes there, any other index is limited to the items that are there then (the proposed strategy, both halves). Test: `LayoutTest.AnAttachHookThatRemovesAnItemLeavesAPlaceForTheNewOne` (without the fix: heap-buffer-overflow under ASan in the insert into the item vector).
  - Adding a view through `Layout::add_view()` to a layout whose target is in a window runs the new view's attach hooks between the index check and the insertion; if a hook removes an item of that layout, the insert position lies past the end.
    - Violated contract/invariant: `std::vector::insert` requires a valid position; "an index out of range is refused" (`./docs/adr/138-failure-contract.md:45`, implemented at `./libngui/libngui/layout/layout.cpp:117-118`).
    - Feasible path: `./libngui/libngui/layout/layout.cpp:68` (`count_items()` taken) → `:78` → `:117-118` → `:149` (`attach_child`) → `./libngui/libngui/view.cpp:155` → `:1324` / `:1340` (hook removes another item) → `./libngui/libngui/layout/layout.cpp:154` (`items_.begin() + index` beyond `end()`).
    - Triggering condition & premises: only edge case; target view in a window; the added view (or a descendant) removes an item of the same layout in `attached_to_window()` or `all_attached()`, for instance a placeholder; all `add_view(std::unique_ptr<View>, ...)` overloads and the builders' `add()` end here.
    - Evidence status: static argument
    - Impact: undefined behavior (insertion past the end: heap corruption or crash)
  - Fix strategy: Validate the index again, or recompute "append", after `attach_child()` returns.

- [x] 12. [./libngui/libngui/layout/layout.cpp:356] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The loop over the nested layouts moved from `Layout::layout_within_context()` into `Layout::layout_nested_layouts()`, which looks each pointer of its copy up in `nested_layouts_` before it follows it (the proposed strategy). In addition, and beyond the strategy: a hook that removes a nested layout changes the items of the layout in progress, which takes no invalidation, so its caches kept the removed item. `layout_within_context()` therefore compares the item counter of finding 9 around the nested layouts and, when it changed, calls `layout_invalidated(false)` and `do_layout()` again, three passes at most; the documentation of `Layout::do_layout()` says that it may be called again. Test: `LayoutTest.ANestedLayoutRemovedByAFrameHookIsNotLaidOut` (without the fix: heap-use-after-free under ASan at `layout.cpp:356`).
  - A frame hook fired while a nested layout places its items that removes a later nested layout from the enclosing layout leaves that layout's pointer in the copied list; the loop then reads its state → the copy protects against reallocation, not against destruction.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:243-247`; the code comment at `./libngui/libngui/layout/layout.cpp:353` ("a nested layout may change the list").
    - Feasible path: `./libngui/libngui/layout/layout.cpp:348` → `:354` (copy) → `:357` (first nested layout) → hook → enclosing `remove_item()` with the result dropped (`:207-229`, `:392-396`) → `:356` on the freed layout.
    - Triggering condition & premises: only edge case; at least two view-less nested layouts in one layout; a `frame_events` hook of a view in an earlier one removes a later one.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free read, then a call on a destroyed layout)
  - Fix strategy: Before each visit, check that the pointer is still in the list of nested layouts.

- [x] 13. [./libngui/libngui/widgets/scroll_bar.cpp:875] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ScrollBar::set_orientation()` leaves the target under the old orientation and enters it under the new one (through `set_target()`, so the bar it displaces there loses its target). Test `ScrollBarTest.ANewOrientationMovesTheBarToTheTargetsOtherSide`; without the fix a heap-use-after-free under ASan in `View::scroll_to()`.
  - After `set_orientation()` on a bar that has a target, the view keeps a pointer to the bar in the slot of the old orientation; destroying the bar clears the other slot and leaves that pointer dangling → `set_orientation()` changes `orientation_` only.
    - Violated contract/invariant: `./libngui/libngui/widgets/scroll_bar.hpp:200-202` (no precondition "without a target"); the registration invariant of finding 4.
    - Feasible path: horizontal bar with target V → `./libngui/libngui/widgets/scroll_bar.cpp:870-878` → bar destroyed: `:322` → `:837-838` (clears the vertical slot, leaves `hor_scroller_`) → `View::scroll_to()` (`./libngui/libngui/view.cpp:335-336`, `:364-365`) or `View::~View()` (`:112-113`) calls into the freed bar.
    - Triggering condition & premises: only edge case; orientation changed after the bar got its target; the bar is destroyed before the view; no library caller of `ScrollBar::set_orientation()`.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free); wrong-axis scrolling before that
  - Fix strategy: Leave the target under the old orientation and enter it under the new one around the change.

- [x] 14. [./libngui/libngui/widgets/scroll_view.cpp:304] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ScrollView`, `GroupBox` and `Separator` override `invalidate_layout()`, which `View::remove_child()` calls last while the removed view is still alive and without a parent, and let go of a target or label view that is no longer their child (the scroll view also takes the target from its bars and calls `targeted_by_scroll_view(nullptr)`, which clears the list's pointer back); the cached pointers are set only once the view is a child, and `Separator::init()` sets its members directly instead of calling the setters. Tests `ScrollViewTest.ATargetTakenOutAsAChildIsNoLongerTheTarget`, `GroupBoxTest.ALabelViewTakenOutAsAChildIsNoLongerTheLabel`, `SeparatorViewTest.ALabelViewTakenOutAsAChildIsNoLongerTheLabel`; without the fix each a heap-use-after-free under ASan (`ScrollView::min_size()`, `GroupBox::validate_layout_data()`, `Separator::get_preferred_size()`).
  - Widgets keep raw pointers to a child view the application supplied and use them unguarded; `View::remove_child()` and `remove_self()` are public and have no notification, so a child taken out that way leaves the pointer behind.
    - Violated contract/invariant: `./libngui/libngui/view.hpp:306-314` ("The removed view, now owned by the caller") and `./libngui/libngui/view.hpp:231-234`; the accessors hand out a mutable `View*` (`./libngui/libngui/widgets/scroll_view.hpp:143-145`, `./libngui/libngui/widgets/group_box.hpp:101-103`, `./libngui/libngui/widgets/separator.hpp:151`); no header rules out the generic removal (the intended ways are `set_target()` and `set_label()`).
    - Feasible path: `scroll_view->target()->remove_self()` and the result dropped → next layout: `./libngui/libngui/widgets/scroll_view.cpp:302-305`, `:324-327`, `:221`, or `:457-458`. Reverse order: the scroll view dies first, the removed `ListView` keeps `scroll_view_` (`./libngui/libngui/widgets/list_view.cpp:169-171`) → `:542-544`. Label views: `./libngui/libngui/widgets/group_box.cpp:490-492` (also `:187-188`, `:343-346`), `./libngui/libngui/widgets/separator.cpp:141-142`, `:298-301`, `:353-354`.
    - Triggering condition & premises: only edge case; a program that reparents or deletes a scroll view's target or a group box's or separator's label view with the generic child API; the premise that this is a valid call rests on the silence of the headers.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free) during layout, drawing or a focus change
  - Fix strategy: Either verify before use that the cached pointer is still a child and drop it otherwise, or document that these views leave only through the widget's own setter and assert it.

- [x] 15. [./libngui/libngui/widgets/tab_view.cpp:823] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. In a tab view made for layouts every tab now has exactly one card, so a tab's index is its card's: `Tab::add_card()` (new, private) gives a tab without a view an empty card (`SpaceLayoutItem::create_glue()`), `Tab::set_view()` replaces that card with the view's and `TabView::remove_tab()` takes it out with the tab. `add_card()` hands the view to the layout only for an index the layout can take; otherwise the tab keeps its view, and a view the layout refuses all the same is forgotten by the tab (`view_` cleared) instead of left dangling. The same holds for the result of `add_view()` in `Tab::set_view()`, which was ignored. `TabView::add_tab()` documents the empty page. Test: `TabViewTest.ALayoutedTabWithoutAViewHasACardOfItsOwn` (without the fix: heap-use-after-free under ASan in `is_layouted()` called from `Tab::deselect()`, on the page view the layout had destroyed).
  - After one tab without a view was added to a `TabView` built with the layout constructor, each later `add_tab(view)` destroys the page view and leaves `Tab::view_` dangling → `add_tab()` uses the tab count as the card index, a view-less tab adds no card, the layout refuses the index and the result is ignored.
    - Violated contract/invariant: `./libngui/libngui/widgets/tab_view.hpp:254-256` ("The view of the new page, taken over"); a view-less tab is a documented state (`./libngui/libngui/widgets/tab_view.hpp:52-56`, "nullptr for none"); invariant "card index equals tab index" (`./libngui/libngui/widgets/tab_view.cpp:527`).
    - Feasible path: layout-mode `TabView` (`./libngui/libngui/widgets/tab_view.cpp:391`) → `add_tab(nullptr)`: `:816` → `:823` → `./libngui/libngui/layout/layout.cpp:71-74` (no card) → `./libngui/libngui/widgets/tab_view.cpp:827` → `add_tab(view)`: `:823` → `./libngui/libngui/layout/layout.cpp:78` → `:117-119` (index 1 > 0 items, refused; item and view destroyed) → `Tab::view_` (set at `./libngui/libngui/widgets/tab_view.cpp:118`) dangles → `~Tab` `:130-131`, `Tab::deselect` `:169`, `remove_tab` `:849-851`, `view_for_tab()` `:949-952`.
    - Triggering condition & premises: only edge case; layout-mode tab view; one view-less tab before another tab is added; whether `add_tab(nullptr)` itself is a valid call is not stated in the header (a `Tab()` with a null target reaches the same state).
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free), at the latest when the tab view is destroyed
  - Fix strategy: Keep exactly one card per tab in layout mode and take the view back into the tab when the layout refuses it.

- [x] 16. [./libngui/libngui/widgets/group_box.cpp:149] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `GroupBox::set_label(std::string_view)` copies the string before it clears the old label or destroys the label view, so the argument may be a part of `label()` or belong to the label view. Test `GroupBoxTest.ALabelMayBeSetFromItselfOrFromTheLabelViewsText`; without the fix ASan reports memcpy-param-overlap in the assignment (the first of the two cases; the run ends there).
  - `GroupBox::set_label(std::string_view)` reads its argument after it cleared the label → `clear_label()` runs first (`label_.clear()` or destruction of the old label view), then `label_ = string`; a view into the old label, or into the old label view's text, is read after its storage was cleared or freed.
    - Violated contract/invariant: a `std::string_view` argument may refer to the object's own data; the project states this at `./libngui/libngui/widgets/status_bar.cpp:298` ("copies, the views may point into the texts") and fixed the class in findings 14 and 15 of 2026-12-19; `./libngui/libngui/widgets/group_box.hpp:87-88` excludes nothing.
    - Feasible path: `box.set_label(box.label())` or a view into part of it → `./libngui/libngui/widgets/group_box.cpp:149` → `:447-456` (`label_.clear()` at `:451`) → `:151` (assignment from a view into the cleared string). Second path: the argument views text owned by the old label view, which the temporary `std::unique_ptr` destroys at the end of `:149`.
    - Triggering condition & premises: only edge case; argument derived from the current label or from the old label view.
    - Evidence status: static argument
    - Impact: wrong label; undefined behavior (read of freed memory) on the second path
  - Fix strategy: Copy the argument before the old label is cleared.

- [x] 17. [./libngui/libngui/message.cpp:1213] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Message::add_strings()` copies the name once before its loop, so that every `add_string()` call gets a name that the growing field cannot move; this is the strategy the report proposes. Test: `MessageTest.AddStringsTakesANameThatIsAViewIntoTheMessage` (without the fix: heap-use-after-free under ASan in the field lookup of the second string).
  - `Message::add_strings()` with a name view that points into the message reads freed memory on the second string → the same `name` view is passed to `add_string()` per string, and the first insertion may reallocate the field's items. This is a sibling of finding 4 of 2026-12-19.
    - Violated contract/invariant: `./libngui/libngui/message.hpp:130-134` ("views stay valid until the message changes") together with the fix comments at `./libngui/libngui/message.cpp:938-939` and `:1256-1258`, which establish that a name may be a view into the message.
    - Feasible path: `./libngui/libngui/message.cpp:1213-1222` → `:963-980` (`find_field(name)` at `:971`, `emplace_back` at `:978` reallocates) → second iteration → `:859-864` (`candidate.name == name` reads the freed buffer).
    - Triggering condition & premises: only edge case; the name view was obtained from a string item of the same field whose value equals the field's name (short-string buffer); items vector full (always after `unflatten()` and `set_strings()`, `./libngui/libngui/message.cpp:464`, `:1266`); at least two strings.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free read)
  - Fix strategy: Copy the name once before the loop, as the fixed siblings do.

- [x] 18. [./libngui/libngui/widgets/text_view.cpp:526] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed (both sites). `TextView::undo()` holds the record in a local `std::shared_ptr` until its replay is over (the member `undo_` is a `std::shared_ptr<UndoBuffer>` now), and the record's replay steps do nothing once `UndoBuffer::replaced()` tells that a hook replaced the record (`set_text()`, `set_does_undo(false)`, a new step). This goes one step beyond the proposed strategy: keeping the record alive alone would be memory-safe but would replay offsets of the old text into the new one. For the composition, `handle_input_method_changed()` and `remove_inline_input()` check after the `delete_text()` hook whether `inline_` still exists and return if the hook ended the composition; the other uses of `inline_` come before a hook or re-read the member. The header says at the `insert_text()` hook that an override may change the text, also with `set_text()`, and that this holds for `delete_text()` and `select()`. Tests: `TextViewApiTest.AHookMayReplaceTheTextWhileAStepIsUndone` (heap-use-after-free under ASan in `TypingUndoBuffer::undo_self()`), `TextViewApiTest. AHookMayReplaceTheTextWhileAnInputMethodComposes` (UBSan stops at "member access within null pointer of type 'struct InlineInput'" in `handle_input_method_changed()`; the second half of the test covers `remove_inline_input()`).
  - An undo record is destroyed while it replays → the records replay through the view's public virtual functions; an override of `insert_text()`, `delete_text()` or `select()` that calls `set_text()` replaces `undo_`, and the replay returns into the freed record.
    - Violated contract/invariant: the hooks are documented without a limit (`./libngui/libngui/widgets/text_view.hpp:718-732`, `:352`); `./libngui/libngui/view.cpp:61-65` as the project's rule for hooks.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:1506-1524` → `:309-313` → `:521-529` → `:1240` (`delete_text` hook) → `set_text()` → `:1182-1184` (replaces `undo_`) → back at `:526-528`, `:312`. Second site: `:3566-3576` and `:3638-3639` dereference `inline_` after the `delete_text` hook while `:3645-3651` resets it.
    - Triggering condition & premises: only edge case; a `TextView` subclass whose text hooks replace the whole text during undo or during input-method handling; the library's own overrides do not re-enter.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free)
  - Fix strategy: Keep the record alive for the duration of its replay and re-check the composition state after each hook.

- [x] 19. [./libngui/libngui/platform/sdl3/sdl_platform.cpp:2613] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `SdlPlatform::set_clipboard()` hands the offer to `SDL_SetClipboardData()` for good (`offer.release()` goes straight into the call) and no longer frees it when the call fails; `ClipboardOffer::cleanup()`, which SDL calls, is the one place that frees an offer. SDL 3.4 owns the offer from the call on in both failure paths: where it cannot save the MIME types it has already run the cleanup callback, and where its backend refuses the data it keeps the pointer and runs the callback later. SDL leaves an offer untaken only without a video subsystem or without MIME types, neither of which the platform can reach (said in the comment). Test `SdlPlatformTest.AClipboardOfferSdlCannotKeepIsFreedOnce`, which replaces SDL's allocator by one that refuses the copy of the MIME type (without the fix: AddressSanitizer reports a heap-use-after-free in `~ClipboardOffer` called from `ClipboardOffer::cleanup`, the second free).
  - `set_clipboard()` frees the clipboard offer a second time when SDL fails after it took the offer → on failure the code calls `ClipboardOffer::cleanup(raw)`, but on most failure paths SDL has already called the cleanup callback or still holds the pointer and calls it later.
    - Violated contract/invariant: exactly one owner; the comment at `./libngui/libngui/platform/sdl3/sdl_platform.cpp:2449` ("taken back from SDL, which held it since set_clipboard()"); `./libngui/libngui/platform/sdl_platform.hpp:107-108` promises only `io_error`.
    - Feasible path: `./libngui/libngui/clipboard.cpp:193` → `./libngui/libngui/platform/sdl3/sdl_platform.cpp:2584` → `:2595-2614` → `SDL_SetClipboardData` (SDL 3.4.20, `src/video/SDL_clipboard.c`, read on disk outside the workdir): callback, cleanup and user data are stored; if the backend then fails, SDL returns `false` with the pointer still registered, and the next clipboard call or shutdown calls the cleanup on the freed offer; if saving the MIME types fails, `SDL_ClearClipboardData()` has already run the cleanup and `:2613` is an immediate double delete.
    - Triggering condition & premises: only edge case; more than one clipboard type or a type other than `text/plain`; a backend that cannot set the clipboard (reported for Wayland without a seat or data device; that backend file was not read by the lead) or an allocation failure inside SDL.
    - Evidence status: static argument
    - Impact: undefined behavior (double free or use-after-free), heap corruption at the next clipboard operation or at shutdown
  - Fix strategy: Give the offer one release path: after the call was made, let SDL's cleanup be the only one that frees it.

- [x] 20. [./libngui/libngui/platform/sdl3/dbus_notifications.cpp:100] {Medium} {Confidence: medium} {Runtime defect} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Notification::send()` replaces every byte that is no UTF-8 in the application, group, title, content and message id by U+FFFD before it builds the specification, and `Notification::set_icon()` refuses an icon of more than 4096 × 4096 pixels with `invalid_argument` (`max_icon_pixels`); both are documented in `notification.hpp`. The D-Bus side checks again where the message is built, because `Platform::show_notification()` can be called with a specification directly: `DbusNotifications::Impl::append_string()` appends well-formed text (the application id of the `desktop-entry` hint included) and the icon is left out when its bytes exceed `DBUS_MAXIMUM_ARRAY_LENGTH`. The check lives in the new private header `libngui/private/utf8_text.hpp` (`is_well_formed_utf8()`, `well_formed_utf8()`, `utf8_sequence_length()`), which is listed in `libngui/CMakeLists.txt`. Tests `NotificationTest.SendHandsTextOnAsWellFormedUtf8` (without the fix: the platform gets the raw bytes, e.g. `"M\xE4rz"`), `NotificationTest.AnIconWithTooManyPixelsIsRefused` (without the fix: `set_icon()` succeeds) and `DbusNotificationsTest.WhatDBusCannotCarryEndsNoProcess` against a notification server of the test on a session bus (without the fix: libdbus ends the process with the failed assertion `_dbus_check_is_valid_utf8`).
  - A notification text that is not valid UTF-8, or an icon above 64 MiB, aborts the process after `Notification::send()` returned success → the strings and the icon are appended to the D-Bus message unvalidated, and libdbus checks its arguments with a check that aborts by default.
    - Violated contract/invariant: `Notification::send()` returns `std::expected` (`./libngui/libngui/notification.cpp:204`); `./docs/adr/138-failure-contract.md:31-38` (a ruled-out call does nothing, malformed data is reported); "No exception crosses the API" (`./CONVENTION.md:270-271`). `./libngui/libngui/notification.hpp:50` says "Strings are UTF-8", which makes other bytes a ruled-out call that must do nothing.
    - Feasible path: `./libngui/libngui/notification.cpp:204-240` → `./libngui/libngui/platform/sdl3/sdl_platform.cpp:2573` → `./libngui/libngui/platform/sdl3/dbus_notifications.cpp:303` (queued, success returned) → thread `:80-81` → `:130`, `:138-139` → `:98-102` → libdbus `dbus_message_iter_append_basic`: `_dbus_return_val_if_fail (_dbus_check_is_valid_utf8 (*string_p), FALSE)` with fatal check failures (libdbus 1.16.4 `dbus/dbus-message.c:2793`, `dbus/dbus-internals.c:227`, read on disk outside the workdir). Icon: `./libngui/libngui/platform/sdl3/dbus_notifications.cpp:193-196` with the array limit of 67,108,864 bytes checked the same way.
    - Triggering condition & premises: only edge case; Linux with a session bus; a title, content, group or source name with invalid UTF-8 (for instance a file name), or an icon of more than 16,777,216 pixels; the installed `libdbus-1-3` 1.14.10 was not read and is assumed to be built with checks, the upstream default.
    - Evidence status: static argument
    - Impact: crash (process abort on the notifications thread)
  - Fix strategy: Validate or replace invalid UTF-8 and bound the icon size at the API boundary before the message is built.

- [x] 21. [./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:366] {Medium} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The error trap of `x11_drag_drop.cpp` (`PeerErrorTrap`, renamed from `WindowErrorTrap`) absorbs every X error of the requests made while it lives, not only `BadWindow`, and `on_drop()` asks for the names of the offered types inside one; a type whose name the server does not give is left out of the drop like a type without a MIME type. All seven places that already used the trap (reading `XdndAware` and `XdndTypeList`, `request_next()`, `request_of()`, sending client messages) get the wider trap with it. Test `SdlX11DragDropTest.ATypeThatIsNoAtomIsLeftOutOfTheDrop`, which drags with a type list and with inline types that hold a number that is no atom (without the fix: the process ends with "X Error of failed request: BadAtom … X_GetAtomName"). The test needs an X server and the XTest/Xfixes headers; it waits for the server's answers with a deadline like the other tests of the file.
  - An invalid atom from another X client ends the process → atoms taken from another client's XdndEnter or XdndTypeList are passed to `XGetAtomName` without an error trap, and the only trap in the file absorbs `BadWindow` alone.
    - Violated contract/invariant: the file's own rule that the peer may be faulty or gone (`./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:186-187` and every `WindowErrorTrap` scope).
    - Feasible path: XdndEnter with an unused atom: `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:491-494` (stored unchecked; type list `:462-467`) → XdndDrop: `:551-552` → `:366` → `BadAtom` → Xlib's default error handler ends the process. Same class at `:1031`, `:1047`, `:1052`.
    - Triggering condition & premises: only edge case; X11 session; every non-popup window accepts drops (`./libngui/libngui/platform/sdl3/sdl_platform.cpp:1967`); a faulty or hostile client on the same display; the behavior of Xlib's default handler is taken from its documentation (libX11 source not on disk).
    - Evidence status: static argument
    - Impact: crash (process exit without cleanup)
  - Fix strategy: Run every request that carries a foreign atom, window or property inside a trap that absorbs all X errors, and skip the type when one occurred.

- [x] 22. [./libngui/libngui/gfx/svg_export_backend.cpp:907] {Medium} {Confidence: high} {Runtime defect} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `SvgExportBackend::write()` (`libngui/libngui/gfx/svg_export_backend.cpp`) builds the document first and writes it to the caller's stream inside a `try`; whatever the stream or its buffer throws (a stream with `exceptions()` set) is reported as `ErrorCode::io_error`, like a stream that only sets its bad bit, as the PDF path does. Test: `SvgExportTest.AStreamThatThrowsIsAnErrorOfWrite` (without the fix: `write()` threw `std::ios_base::failure`, no error value).
  - An output stream with an exception mask lets `std::ios_base::failure` leave the SVG export → `out << writer.document(bounds)` has no catch. This is the sibling of finding 7 of 2026-12-19, which was fixed for the PDF document only.
    - Violated contract/invariant: "No exception crosses the API" (`./CONVENTION.md:270-271`); `./libngui/libngui/gfx/export_backend.hpp:56-58` ("io_error if out fails").
    - Feasible path: caller's `std::ostream` with `exceptions(badbit | failbit)` and a failing device → `./libngui/libngui/gfx/svg_export_backend.cpp:907` → exception leaves `write()`.
    - Triggering condition & premises: only edge case; the caller enabled stream exceptions and the write fails.
    - Evidence status: static argument
    - Impact: an exception where `std::expected` is promised; `std::terminate` on a looper thread, which catches nothing
  - Fix strategy: Treat the stream as the fixed PDF path does: catch the stream failure and report `io_error`.

- [x] 23. [./libngui/libngui/widgets/slider.cpp:811] {Medium} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Slider::draw_hash_marks()` asks the look for at most one mark for each pixel along the bar (the length of `hash_marks_frame()` in the slider's orientation, never more than 65536; `marks_along()`), and `Slider::set_hash_mark_count()` takes a negative number as 0. `hash_mark_count()` still returns the number that was set; `slider.hpp` documents both limits. The looks' hash mark functions are unchanged: within the library only the slider calls them, so the clamp makes them safe for every caller the library has (a program that calls a look's hash mark function itself is not bounded by this). Test: `SliderTest.HashMarksAreAtMostOnePerPixel` (without the fix: the look is asked for 2147483647 marks on a bar of 184 pixels, and -3 is kept as the count).
  - A huge hash mark count freezes the window thread or overflows `int32` → the count is stored unbounded and the looks loop once per mark and compute `count * 2`.
    - Violated contract/invariant: `./docs/adr/138-failure-contract.md:39-40` ("a count is clamped to its maximum"); `./libngui/libngui/widgets/slider.hpp:253-258` documents no domain.
    - Feasible path: `./libngui/libngui/widgets/slider.cpp:811-814` → `:464` → `./libngui/libngui/look/haiku/haiku_control_look.cpp:1690` → `:175` / `:209` (`count * 2`, signed overflow from 2^30) → `:179` (loop per mark); `./libngui/libngui/look/be/be_control_look.cpp:80`, `:84`, `:1493`; `./libngui/libngui/compat/compat_view.cpp:274-287` (allocation per mark; `std::bad_alloc` is not caught on a window thread).
    - Triggering condition & premises: only edge case; a count from a computation or a setting, for instance one mark per unit of a large range.
    - Evidence status: static argument
    - Impact: hang of the window thread, `std::terminate` on allocation failure, undefined behavior from 2^30
  - Fix strategy: Clamp the count to what can be drawn (at most one mark per pixel) and document the limit.

- [x] 24. [./libngui/libngui/widgets/text_view.cpp:469] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `TypingUndoBuffer` asks one question in all three typing paths, `continues_at()`: the caret is where the step's typing ended, and the step was not undone. `input_character()` and `backward_erase()` lacked the second half, which `forward_erase()` had, so they now reset the record after an undo as Delete always did. The strategy is the report's; the three copies of the condition became one function so that the paths cannot drift apart again. Test `TextViewApiTest.AKeyAfterAnUndoneStepBeginsAStepOfItsOwn` reproduces the report's sequence ("0123456789", caret at 5: Delete, undo, Backspace, undo, undo) and the same with a typed character (failed expectations without the fix: "0123789" after the first undo and "012345789" after the second instead of "0123456789" and "012356789"; for the typed character "0123456789" instead of "01234x56789" on the redo, and `undo_state()` reported a redo after the new key).
  - Delete, undo, Backspace, undo, undo loses a character that was never edited → `TypingUndoBuffer::input_character()` and `backward_erase()` lack the reset for an undone record that `forward_erase()` has (`./libngui/libngui/widgets/text_view.cpp:509`).
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:311-312` and `:320-324` (undo takes back the last change, a second undo restores it).
    - Feasible path: text "0123456789", caret at 5 → Delete (`./libngui/libngui/widgets/text_view.cpp:3071-3072`) → undo (`:521-529`) → Backspace (`:2788-2789` → `:480-499`, no reset; the record still counts as undone) → undo runs the redo branch (`:531-537`) and removes "56" → undo inserts "45": the text is "012345789", the untouched "6" is gone.
    - Triggering condition & premises: always for this key sequence in an editable view with undo; traced by hand through the code.
    - Evidence status: static argument
    - Impact: wrong result (loss of user text that undo cannot bring back)
  - Fix strategy: Start a fresh record in every typing path when the current one was undone, as `forward_erase()` does.

- [x] 25. [./libngui/libngui/widgets/list_view.cpp:1009] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. After the sort `ListView::sort_items()` takes the selection range from the items and sets the anchor to the first selected item, as `remove_items()` does, so items the hook selected on the deselect notice are found at their new places. Test `ListViewTest.SortingFollowsAnItemTheHookSelects`; without the fix failed expectations (`current_selection()` 0 instead of 1, the old place reported as selected).
  - After `sort_items()`, `current_selection()` and the index of the invocation message can name an item that is not selected, and a single-selection list can hold two selected items → `sort_items()` notifies the deselection and then sorts without deriving the selection range anew; `remove_items()` does that (`./libngui/libngui/widgets/list_view.cpp:726-728`).
    - Violated contract/invariant: `./libngui/libngui/widgets/list_view.hpp:306-310` ("The item's index in the list") and `:352-355` ("Hook: the selection changed. It may change the list"); the single-selection invariant asserted by `./libngui/tests/api/list_view_test.cpp:667`.
    - Feasible path: single-selection list, item 0 selected, a `selection_changed()` that selects item 0 when nothing is selected → `./libngui/libngui/widgets/list_view.cpp:1005-1006` (hook selects) → `:1238-1241` → `:1009` (the sort moves the item, the range stays) → `:933-935` and `:962-963` name the wrong item → `select(1)`: `:1224-1226` → `:1354-1356` finds nothing to deselect → two selected items.
    - Triggering condition & premises: only edge case; the selection hook selects during the notification of `sort_items()` and the sort moves that item; `OutlineListView` is not affected (`./libngui/libngui/widgets/outline_list_view.cpp:941-942`).
    - Evidence status: static argument
    - Impact: wrong result (the program is told the wrong selected item)
  - Fix strategy: After the sort, take the selection range from the items and reset the anchor, as `remove_items()` does.

- [x] 26. [./libngui/libngui/widgets/channel_control.cpp:286] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ChannelControl::set_channel_count()` now sets the control's value from the current channel whenever the control has channels after the call, not only when the current channel went and others remained; without channels the value stays. Test: `ChannelControlTest.TheValueFollowsTheChannelsThroughNone` (without the fix: `value()` is still 55 after the channels came back at 0).
  - After `set_channel_count(0)` followed by `set_channel_count(n)`, the control's value is not the current channel's → the value is synchronized only when the current channel went and channels remain; with zero channels it stays, and the later growth does not synchronize. This is a residue of finding 11 of 2026-12-19.
    - Violated contract/invariant: `./libngui/libngui/widgets/channel_control.hpp:30` ("The control's value is the current channel's").
    - Feasible path: three channels, current value 55 → `set_channel_count(0)`: `./libngui/libngui/widgets/channel_control.cpp:275-298` (value stays 55) → `set_channel_count(2)`: `:286` is false (0 < 2), no synchronization → `value()` is 55 while `value_for(0)` is 0; `set_value(0)` on the channel is a no-op (`:244`).
    - Triggering condition & premises: always for this call sequence.
    - Evidence status: static argument
    - Impact: wrong result (stale value reported and drawn)
  - Fix strategy: Synchronize the control's value with the current channel whenever the channel set changes, also when it grows from zero.

- [x] 27. [./libngui/libngui/widgets/text_view.cpp:3621] {Medium} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `handle_input_method_changed()` shows of a composition what the user could type: the composed string goes through `filter_disallowed_chars()` and the new `fitting_max_bytes()` (the cut at the start of a code point that `replace_accessible_text()` had inline and now shares), and the composition's length and its selected part follow what is left. Deviation from the strategy, which names the moment the text is "committed or kept": committed text already went through `key_down()` with filter and limit, and for kept text the filter is applied when the text goes in rather than when the composition is canceled, because `cancel_input_method()` runs at the start of `erase()` and `do_insert_text()` with offsets the caller computed, which a change of the text at that point would invalidate. The header says at the class, `set_max_bytes()` and `disallow_char()` that composed text is typed text. Test `TextViewTest.ComposedTextIsTypedUnderTheLimits` (failed expectations without the fix: "abcxyzw" and then "bcxyzw" in a view limited to 5 bytes, "ab\xC3\xA9" in one limited to 3, "axbx" with 'x' disallowed).
  - Text composed with an input method bypasses `set_max_bytes()` and `disallow_char()` and stays when the composition is canceled → the composition inserts through the raw `insert_text()` hook, and `cancel_input_method()` keeps the text.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:593-597` and `:604-611` (limit and filter apply to what the user enters).
    - Feasible path: `./libngui/libngui/platform/sdl3/sdl_events.cpp:284-286` → `./libngui/libngui/window.cpp:1926-1929` → `./libngui/libngui/widgets/text_view.cpp:1093-1103` → `:3621` (no limit, no filter) → cancel: `:3645-3659` ("the composed text stays") → the later stop event returns at `:3632`.
    - Triggering condition & premises: only edge case; an input method is active (CJK and dead-key composition) in a view with a byte limit or disallowed characters; `./docs/adr/077-clipboard-and-ime.md:57` records that this was not tried with a real input method.
    - Evidence status: static argument
    - Impact: wrong result (text beyond the limit or with disallowed characters reaches the application)
  - Fix strategy: Route composed text through the same limit and filter as typed text when it is committed or kept.

- [x] 28. [./libngui/libngui/platform/sdl3/sdl_events.cpp:396] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `details::translate()` turns `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` and `SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED` into a `msg_window_resized` with the window's size and the new `be:scale` (`rescaled_message()`), once per window and batch, and only if no resize of the window is in the same batch and the window does not know the scale yet. The platform tells what the window knows through the new `TranslationContext::rescaled`: `WindowState::told_scale` is set when the window is registered, in the resize follow-up of `SdlWindow::resize_to()` and in `track_window_message()` for each `msg_window_resized` delivered, and `translation_context()` gives the logical size of a window whose scale differs from it. So the message goes the same way as a resize and the window redraws at the new density. Test `SdlEventsTest.AChangeOfDensityAloneIsAResizeWithTheNewScale` (without the fix: no message for the two events, 0 instead of 1; the test needs the new context field to compile).
  - A change of pixel density without a change of logical size never reaches the window → the scale travels only with `msg_window_resized`, and SDL sends no resize event when the logical size is unchanged.
    - Violated contract/invariant: `./libngui/libngui/platform/extension/platform.hpp:270-272` (`scale()` is "Device pixels per logical pixel"); `./libngui/libngui/app_defs.hpp:130-132` (the resize message carries the scale); `./libngui/libngui/window.cpp:3894-3908` handles "scaled but not sized", which shows the intended channel.
    - Feasible path: window with `SDL_WINDOW_HIGH_PIXEL_DENSITY` (`./libngui/libngui/platform/sdl3/sdl_platform.cpp:1865`, `:1880`) moves to an output with another scale → SDL 3.4.20 `src/events/SDL_windowevents.c:133-136` drops the resize event for an unchanged size and reports a pixel-size change only → `./libngui/libngui/platform/sdl3/sdl_events.cpp:396-399` is the only producer of the message and no pixel-size or display-scale event is handled → `./libngui/libngui/platform/sdl3/sdl_platform.cpp:2133-2135` keeps the cached geometry; `Window` reads the scale once (`./libngui/libngui/window.cpp:597`).
    - Triggering condition & premises: only in a specific environment; native Wayland with outputs of different scales or a scale change in the settings; SDL's behavior is read from its source, not observed.
    - Evidence status: static argument
    - Impact: wrong result (rendering at the old scale, mismatch between drawing and input until the next resize)
  - Fix strategy: Treat a pixel-size or display-scale change of a window as a geometry change and send the window its size with the new scale.

### 🟢 Low

- [x] 29. [./libngui/libngui/view.cpp:1364] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. Of the two strategies the robust one: `View::detach()` notes that it runs (`detaching_`), and `View::remove_child()` only takes such a child out of the list; the running detach finishes with it, `all_detached()` included. A view destroyed inside one of its own detach hooks is forgotten by its window in `~View()` (`View::forget_window()`, with its subtree and without hooks), and the detach that called the hook does not touch it again. Test: `ViewTest.AViewMayTakeItselfOutWhileItIsDetached` (stack overflow under the address sanitizer without the fix).
  - A view that calls `remove_self()` in its own `detached_from_window()` or `all_detached()` re-enters `detach()` → `remove_child()` checks only `window_`, not "detach in progress".
    - Violated contract/invariant: `remove_self()` is valid on any view with a parent (`./libngui/libngui/view.hpp:312-314`); the detach hooks carry no limit (`./libngui/libngui/view.hpp:972-975`).
    - Feasible path: an ancestor is removed → child `./libngui/libngui/view.cpp:1344` hook → `:189` → `:171-173` (`detach()` again) → hook again; with a guard in the hook: nested `:1366` clears `window_`, outer `:1364` dereferences it.
    - Triggering condition & premises: only edge case; a view that takes itself out while its parent is being removed.
    - Evidence status: static argument
    - Impact: crash (unbounded recursion or null dereference)
  - Fix strategy: Make a removal during the view's own detach a plain removal without a second detach, or document the limit.

- [x] 30. [./libngui/libngui/widgets/menu_tracker.cpp:163] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `MenuTracker::start()` takes its alive token before it calls the window's `menus_beginning()` and afterwards checks three things: the tracker still exists, the hook did not start a tracking itself, and the bar is still in that window with no other tracking running. If no menu opens, the window still gets its `menus_ended()`, as the last call, since that hook may destroy the bar too; the tracker's state (`auto_invoke_`, `done_`, `click_end_`) is set only after the checks. Test: `MenuBarTest.MenusBeginningMayDestroyTheBar`, for a mouse press and for Command+Escape (without the fix: heap-use-after-free in `MenuTracker::start()`).
  - A `Window::menus_beginning()` that removes and destroys the menu bar makes `MenuTracker::start()` continue on the destroyed tracker and bar → the hook is called first and nothing after it checks the alive token that every caller of `stop()` checks.
    - Violated contract/invariant: `./libngui/libngui/window.hpp:804-805` documents no restriction; the project's precedent for `menus_ended()` (`./libngui/libngui/widgets/menu.test.cpp:646`).
    - Feasible path: `./libngui/libngui/widgets/menu_bar.cpp:136-146` or `./libngui/libngui/window.cpp:5319` → `./libngui/libngui/widgets/menu_tracker.cpp:151-164` (hook at `:163`, `begin()` at `:164`) → `:166-176` (uses `bar_`).
    - Triggering condition & premises: only edge case; the hook rebuilds the menus by destroying the bar.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free)
  - Fix strategy: Take the alive token before the hook and re-validate tracker, bar and window after it.

- [x] 31. [./libngui/libngui/widgets/tool_tip.cpp:285] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ToolTipPopup::close()` moves the tip and the popup view out of its members and clears its state before it closes the surface, gives the tip its view back and calls `detached_from_window()` as the last statement; `ToolTipPopup::show()` opens the popup surface first and calls `attached_to_window()` as the last statement, and after its own `close()` it returns if the closing tip's hook has already shown another tip. The hooks' documentation in `tool_tip.hpp` says that they may show a tip. Deviation: `attached_to_window()` now runs after the popup opened instead of before, which is what lets a hook that shows another tip close this one properly. Test: `ToolTipTest.ATipsHooksMayShowAnotherTip` (without the fix: null pointer member call in `ToolTipPopup::mouse_moved()` reported by UBSan for the detach hook; with only `close()` fixed, two popups open instead of one for the attach hook). Follow-up in the same pull request: since the hook may show a tip again, a window that closes its popups retires its tooltip popup (`ToolTipPopup::retire()`, called by `Window::close_popups()`) instead of destroying it, so that no tip returns into the closing window; test `ToolTipTest.AClosingWindowShowsNoTipFromATipsHook` (without the change the tip was attached and detached twice and kept a pointer to a destroyed view).
  - A `ToolTip::detached_from_window()` that shows a tip again leaves the popup with `view_` set and `tip_` empty; the next mouse move dereferences the empty pointer → `close()` calls the hook and resets `tip_` afterwards.
    - Violated contract/invariant: `./libngui/libngui/widgets/tool_tip.hpp:86-89` documents no restriction for the hooks.
    - Feasible path: `./libngui/libngui/widgets/tool_tip.cpp:272-285` → nested show `:222-253` → back at `:286` (`tip_.reset()`) → `./libngui/libngui/window.cpp:2769` → `./libngui/libngui/widgets/tool_tip.cpp:298-302`. Second site: `:252` calls `attached_to_window()` before `:253` opens the surface.
    - Triggering condition & premises: only edge case; a tool tip hook that re-enters the tool tip manager.
    - Evidence status: static argument
    - Impact: crash (null dereference)
  - Fix strategy: Finish the state change before the hook is called.

- [x] 32. [./libngui/libngui/widgets/menu_bar.cpp:244] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `MenuBar::detached_from_window()` calls `restore_overflow()` before `Menu::detached_from_window()`, so that the submenus lent to the overflow menu are back at their items when the bar's items are uninstalled; which items fit is decided anew when the bar is attached again. Test: `MenuItemTest.AnItemAddedWhileItsBarIsOutOfTheWindowIsNotInstalled` (without the fix: the shortcut of an item added while the bar was out is installed in the window the bar left).
  - An item added to a submenu while its menu bar is detached is installed on the window the bar was in before, if that submenu's title was in the overflow menu at detach time → the overflow stand-in copies `window_`, and detaching uninstalls the bar's items but not the stand-ins.
    - Violated contract/invariant: `./libngui/libngui/widgets/menu_item.hpp:89-91` ("installed in the window of the item's menu"); after a detach every item has no window (`./libngui/libngui/widgets/menu_item.cpp:476-489`).
    - Feasible path: `./libngui/libngui/widgets/menu_bar.cpp:240-244` → detach `:114-123` → `./libngui/libngui/widgets/menu.cpp:334-339` → `:1265-1269` → `submenu->add_item()`: `./libngui/libngui/widgets/menu.cpp:939-946` → `./libngui/libngui/widgets/menu_item.cpp:459-472` on the old window.
    - Triggering condition & premises: only edge case; overflow active when the bar is detached; the bar stays alive; an item is added before the bar is attached again.
    - Evidence status: static argument
    - Impact: shortcut and target on the wrong window; undefined behavior if that window is destroyed
  - Fix strategy: Give the lent submenus back, or clear the stand-ins' window, when the bar is detached.

- [x] 33. [./libngui/libngui/looper.cpp:283] {Low} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Looper::filtered_target()` looks a target up among the looper's handlers by its address (new private `Looper::has_handler()`) instead of reading the target's looper, and `Looper::apply_filters()` checks after each filter of a handler that the handler is still in the looper; if not, the remaining filters of that handler do not run and the message is dropped unless the filter chose another target. `message_filter.hpp` states that a filter may remove or destroy a handler, its own included. Tests: `LooperTest.AFilterThatRemovesItsHandlerDropsTheMessage` (without the fix: the removed handler receives the message) and `LooperTest.AFilterThatDestroysItsHandlerDropsTheMessage` (without the fix: heap-use-after-free in `Looper::apply_filters()`).
  - A filter of the target handler that removes that handler from the looper and returns "dispatch" still gets the message dispatched to it → `filtered_target()` returns the unchanged target without checking its looper again.
    - Violated contract/invariant: `./libngui/libngui/looper.hpp:105-107` and the comments at `./libngui/libngui/looper.cpp:275-276` and `:228-229` (a target that left the looper drops the message).
    - Feasible path: `./libngui/libngui/looper.cpp:273-290` (`:283-284`) → `:230-231` → `:385`.
    - Triggering condition & premises: only edge case; the handler's own filter removes the handler.
    - Evidence status: static argument
    - Impact: message delivered to a handler outside the looper; undefined behavior if the filter destroyed it
  - Fix strategy: Check the target's looper after the filters also when the target is unchanged.

- [x] 34. [./libngui/libngui/looper.cpp:374] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Looper::dispatch_message()` answers a waiting sender of `msg_quit_requested` only if the message is still the looper's current message after `quit_requested()`; a hook that took it with `detach_current_message()` answers it itself, and the documentation of `dispatch_message()` says so. Test: `LooperTest.QuitRequestedMayTakeTheMessage` (without the fix: heap-use-after-free in `Message::is_source_waiting()`).
  - The raw message pointer is used after the `quit_requested()` hook → a hook that detaches the current message and destroys or forwards it leaves the pointer dangling.
    - Violated contract/invariant: `Looper::detach_current_message()` hands the message to the caller (`./libngui/libngui/looper.hpp:223-229`).
    - Feasible path: `./libngui/libngui/looper.cpp:373-378`.
    - Triggering condition & premises: only edge case; `quit_requested()` detaches the message.
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free read)
  - Fix strategy: Read what is needed from the message before the hook, or look the current message up again after it.

- [x] 35. [./libngui/libngui/handler.cpp:200] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Looper::add_handler()` always sets the looper as the handler's next handler, which is what `add_handler()` and `Handler::next_handler()` document; a link set before, between two handlers in no looper, is replaced. Of the two strategies the report offers, this one was chosen because refusing a link without a common looper in `set_next_handler()` would break code that chains handlers before it adds them; `set_next_handler()` now documents who keeps the link valid. Test: `LooperTest.AddHandlerMakesTheLooperTheNextHandler` (without the fix: the next handler is the destroyed handler, not the looper).
  - A next-handler link between two handlers without a looper survives the destruction of the linked handler and the later `add_handler()` → `set_next_handler()` accepts the pair, `~Handler` repairs nothing without a looper, and `add_handler()` keeps a non-null link.
    - Violated contract/invariant: `./libngui/libngui/handler.hpp:93` and `./libngui/libngui/looper.hpp:164` (adding makes the looper the next handler).
    - Feasible path: `./libngui/libngui/handler.cpp:200-210` → `:41-45` → `./libngui/libngui/looper.cpp:502-514` (`:510-512`) → unhandled message → `./libngui/libngui/handler.cpp:111-112`.
    - Triggering condition & premises: only edge case; link set before either handler has a looper, linked handler destroyed first.
    - Evidence status: static argument
    - Impact: undefined behavior (call on a destroyed handler)
  - Fix strategy: Refuse a link without a common looper, as the documentation implies, or reset the link in `add_handler()`.

- [x] 36. [./libngui/libngui/locker.cpp:64] {Low} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Locker::unlock()` notifies the condition variable while it holds the mutex, so that no other thread can lock, unlock and destroy the locker between the release and the notification. No test: the window between the two statements cannot be hit deterministically, and there is no thread sanitizer preset.
  - `Locker::unlock()` notifies its condition variable after it released the mutex → another thread may lock, unlock and destroy the locker in between.
    - Violated contract/invariant: `./libngui/libngui/locker.hpp:40-41` rules out only the destruction of a locker that a thread holds or waits for, and the unlocking thread does neither after the release; the library notifies under the lock elsewhere on purpose (`./libngui/libngui/looper_port.cpp:381-383`, `./libngui/libngui/application.cpp:912-914`).
    - Feasible path: `./libngui/libngui/locker.cpp:52-65` (`:63` release, `:64` notify).
    - Triggering condition & premises: only concurrent; the last unlock races with the destruction of the locker.
    - Evidence status: static argument
    - Impact: undefined behavior (notify on a destroyed condition variable)
  - Fix strategy: Notify while the mutex is held.

- [x] 37. [./libngui/libngui/text/text_system.cpp:494] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `TextSystem::report_truncation()` (`libngui/libngui/text/text_system.cpp`) takes a copy of the thread's observer and calls the copy, so an observer that sets another observer or none from inside its call no longer destroys the running `std::function`; the header says at `set_truncation_observer()` that the observer may do so. Test: `TextSystemEdgesTest.ATruncationObserverMayReplaceItself` (without the fix: heap-use-after-free under AddressSanitizer).
  - A truncation observer that replaces itself from inside its callback destroys the running callable → the `thread_local` `std::function` is invoked in place.
    - Violated contract/invariant: `./libngui/libngui/text/text_system.hpp:468-471` is silent on re-entrance.
    - Feasible path: `./libngui/libngui/text/text_system.cpp:494-502`.
    - Triggering condition & premises: only edge case; the observer calls `set_truncation_observer()`.
    - Evidence status: static argument
    - Impact: undefined behavior (callable destroyed while it runs)
  - Fix strategy: Invoke a copy, or document that the observer must not replace itself.

- [x] 38. [./libngui/libngui/widgets/slider.cpp:331] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The five setters with two `std::string_view` parameters copy both arguments into strings before they assign either member: `Slider::set_limit_labels()`, `ChannelControl::set_limit_labels()`, `ChannelControl::set_limit_labels_for(channel, ...)`, `StatusBar::reset()` and `StatusBar::set_to()`. The range variant `set_limit_labels_for(from, count, ...)` has the same weakness across channels and copies in the commit of finding 41. Tests: `SliderTest.ItsOwnLimitLabelsCanBeSwapped` (without the fix: the minimum label reads "Hig" instead of "Low"), `ChannelControlTest.ItsOwnLimitLabelsCanBeSwapped` (wrong labels for the control and for channel 1), `StatusBarTest.ItsOwnTextsAndLabelsCanBeSwapped` (the texts and labels are not swapped, and one is cut).
  - Setters with two `std::string_view` parameters assign them one after the other; the second view may point into the member the first assignment replaced.
    - Violated contract/invariant: the project's rule for view arguments (`./libngui/libngui/widgets/status_bar.cpp:298`).
    - Feasible path: `s.set_limit_labels(s.max_limit_label(), s.min_limit_label())` → `./libngui/libngui/widgets/slider.cpp:331-332`; same at `./libngui/libngui/widgets/channel_control.cpp:473-474`, `:490-491`, `./libngui/libngui/widgets/status_bar.cpp:308-309`, `:323-324`.
    - Triggering condition & premises: only edge case; arguments taken from the object's own labels, crosswise.
    - Evidence status: static argument
    - Impact: wrong label; read of reallocated storage
  - Fix strategy: Copy both arguments before either member is assigned.

- [x] 39. [./libngui/libngui/widgets/picture_button.cpp:104] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `PictureButton::mouse_up()` and `ChannelSlider::mouse_up()` end the tracking on every release, whatever the enabled state. A picture button that was disabled since the press shows the value from before the press and sends nothing, as for a press that ended outside it; the channel sliders finish the drag as an enabled control does, with the message for the values the drag changed, as `Slider` does. Both headers say so. Tests: `PictureButtonTest.APressEndsWhenTheButtonIsDisabledMeanwhile` (without the fix: the button stays on after the release and follows the hovering mouse once enabled again), `ChannelSliderTest.ADragEndsWhenTheSlidersAreDisabledMeanwhile` (without the fix: no message at the release, and a later move without a button changes the value from 50 to 100).
  - A control disabled between press and release keeps tracking → `mouse_up()` is gated on `is_enabled()`, and `Control::set_enabled()` does not end the tracking.
    - Violated contract/invariant: `./libngui/libngui/widgets/picture_button.hpp:32-33`, `:41-42`; the sibling controls gate on tracking only (`./libngui/libngui/widgets/check_box.cpp:153`, `./libngui/libngui/widgets/switch.cpp:99`).
    - Feasible path: press → `set_enabled(false)` (`./libngui/libngui/widgets/control.cpp:134-153`) → release ignored (`./libngui/libngui/widgets/picture_button.cpp:103-106`, `./libngui/libngui/widgets/channel_slider.cpp:248-258`) → enable → hover changes the value (`./libngui/libngui/widgets/picture_button.cpp:122-130`, `./libngui/libngui/widgets/channel_slider.cpp:260-263`).
    - Triggering condition & premises: only edge case; disabled while pressed.
    - Evidence status: static argument
    - Impact: wrong result (value follows the unpressed mouse)
  - Fix strategy: End the tracking in `mouse_up()` regardless of the enabled state.

- [x] 40. [./libngui/libngui/widgets/list_view.cpp:363] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed (all three sites). `ListView`, `ScrollBar` and the two private views of `ColumnListView` (`ColumnTitleView`, `ColumnRowView`) end the press in `detached_from_window()`, as a release does, because the window drops the capture of a view that leaves and the release never arrives. Tests `ListViewTest.AListTakenOutOfItsWindowLetsGoOfThePress`, `ScrollBarTest.ABarTakenOutOfItsWindowLetsGoOfTheThumb`, `ColumnListViewTest.AListTakenOutOfItsWindowLetsGoOfThePress`; without the fix failed expectations (the selection follows the mouse, the value is 86 instead of 0, the column is 145 wide and the latch still held).
  - A list taken out of its window while the mouse button is down keeps tracking → the press state is cleared only in `mouse_up()`, the window drops the capture on detach, and no view of the list widgets overrides a detach hook.
    - Violated contract/invariant: `./libngui/libngui/widgets/list_view.hpp:108-110` ("the selection follows the pressed mouse").
    - Feasible path: `./libngui/libngui/widgets/list_view.cpp:363` → hook removes the list → `./libngui/libngui/window.cpp:2557-2558` → list added again: `./libngui/libngui/widgets/list_view.cpp:435-438`, `:477-488` select on hover; `:331-334` swallows the next press. Same shape: `./libngui/libngui/widgets/scroll_bar.cpp:665-667`, `./libngui/libngui/widgets/column_list_view_views.cpp:253-256`.
    - Triggering condition & premises: only edge case; detached between press and release.
    - Evidence status: static argument
    - Impact: wrong result (selection changes on hover)
  - Fix strategy: End the tracking when the view leaves its window.

- [x] 41. [./libngui/libngui/widgets/channel_control.cpp:500] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ChannelControl::set_limit_labels_for(from, count, ...)` cuts its range to the channels from 0 to `max_channel_count() - 1` and copies its two labels before the first channel is set; the variant for one channel refuses an index outside these channels (ADR-138: an index out of range is refused), so no entry is stored for a channel that can never exist. `channel_control.hpp` documents both. Test: `ChannelControlTest.LimitLabelsStayWithinTheChannelsItCanHave` (without the fix: the call from channel 30 for 2147483647 channels does not return; the test was stopped after 30 s with growing memory).
  - `set_limit_labels_for(from, count, ...)` loops up to 2^31 times and stores an entry per channel → the count is not clamped to `max_channel_count()`.
    - Violated contract/invariant: `./docs/adr/138-failure-contract.md:39-40` ("a count is clamped to its maximum"); `./libngui/libngui/widgets/channel_control.hpp:269-273`.
    - Feasible path: `./libngui/libngui/widgets/channel_control.cpp:496-506`.
    - Triggering condition & premises: only edge case; a huge count.
    - Evidence status: static argument
    - Impact: hang and memory exhaustion on the window thread
  - Fix strategy: Clamp the range to the channels the control can have.

- [x] 42. [./libngui/libngui/private/read_file.hpp:33] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Catalog::load()` reads at most 64 MiB (`largest_catalog_file`) and `Recording::load()` at most 1 GiB (`largest_recording_file`); a larger file is refused with the error `read_file()` gives for its limit, and both limits are documented in `catalog.hpp` and `recording.hpp`. Beyond the proposed strategy, `details::read_file()` itself refuses whatever is not a regular file (`std::filesystem::is_regular_file`): a limit alone still reads up to the limit from a device and blocks forever on a FIFO nobody writes to, and the check makes both cheap to test. This also holds for the two other callers of `read_file()`, the test kit's image and snapshot readers. Tests `CatalogTest.LoadReadsRegularFilesOfACatalogsSizeOnly` (a sparse file of 64 MiB + 1, `/dev/zero`, a FIFO) and `RecordingTest.WhatIsNoRegularFileIsNoRecording` (without the fix: both read `/dev/zero` until memory ends; run under a 2 GiB limit they are stopped by AddressSanitizer's hard RSS limit).
  - Two callers read a whole file without a size limit → an endless special file exhausts memory or blocks. This is a residue of finding 8 of 2026-12-19.
    - Violated contract/invariant: the callers promise `io_error` (`./libngui/libngui/remote/recording.hpp:90-93`); "No exception crosses the API" (`./CONVENTION.md:270-271`).
    - Feasible path: `./libngui/libngui/remote/recording.cpp:271` and `./libngui/libngui/locale/catalog.cpp:250` → `./libngui/libngui/private/read_file.hpp:31-58` (limit defaults to the maximum; `./libngui/libngui/gfx/icon_utils.cpp:144` passes one).
    - Triggering condition & premises: only edge case; path names a device or a FIFO.
    - Evidence status: static argument
    - Impact: `std::bad_alloc` through the API, or a blocked thread
  - Fix strategy: Give both callers a limit that fits their format.

- [x] 43. [./libngui/libngui/remote/remote_control.cpp:456] {Low} {Confidence: high} {Runtime defect} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The three places that start a thread catch `std::system_error`: `RemoteServer::start()` and `DbusNotifications::create()` return `out_of_memory` with the system's text, as `Looper::run()` does (the notifications' connection is closed and released first), and the constructor of the accent watcher in `dbus_accent.cpp`, whose callers return no error, keeps the color it read and does without the thread that hears changes (its destructor joins only a thread that runs). No test: a refused thread cannot be provoked without replacing `std::thread`. `application.cpp` needed no change. Follow-up in the same pull request: the three other starts of the same kind report a refused thread as well, the Windows watcher of the accent color (`win_accent.cpp`), `WinNotifications::create()` and the `std::async` of the window's snapshot functions in `window.cpp`, whose future is then ready with `out_of_memory`; the two Windows files are not compiled on Linux.
  - Three threads are started without catching `std::system_error` → the exception leaves a function that promises `std::expected`; the looper catches it (`./libngui/libngui/looper.cpp:128-147`).
    - Violated contract/invariant: `./CONVENTION.md:270-271`; `./libngui/libngui/application.hpp:451-463`.
    - Feasible path: `./libngui/libngui/application.cpp:1082` (also the constructor path `:386-387`) → `./libngui/libngui/remote/remote_control.cpp:456`; `./libngui/libngui/platform/sdl3/dbus_notifications.cpp:285`; `./libngui/libngui/platform/sdl3/dbus_accent.cpp:79`.
    - Triggering condition & premises: only edge case; the system refuses a new thread.
    - Evidence status: static argument
    - Impact: an exception across the API, `std::terminate` in a constructor path
  - Fix strategy: Catch the failure at the three sites and report it as the looper does.

- [x] 44. [./libngui/libngui/widgets/column_list_view.cpp:110] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Row::~Row()` moves the subrows into a vector and lets each die without children, so the depth of a tree is no longer the depth of the recursion. Test `ColumnListViewTest.ADeepTreeOfRowsIsTakenApartLevelByLevel` (100,000 levels; removed, emptied, destroyed with the list); without the fix a stack overflow in `Row::~Row()`.
  - Destroying a very deep row tree recurses once per level → `Row::~Row()` is defaulted over its children, while every traversal of the tree is iterative on purpose.
    - Violated contract/invariant: the stated intent at `./libngui/libngui/widgets/column_list_view.cpp:1659` ("deep trees must not exhaust the stack").
    - Feasible path: rows chained N levels deep → `make_empty()`, a dropped `remove_row()` result or the destructor → N nested destructor frames.
    - Triggering condition & premises: only edge case; the depth at which the stack runs out was not measured.
    - Evidence status: static argument
    - Impact: crash (stack exhaustion)
  - Fix strategy: Dismantle a subtree iteratively before its rows are destroyed.

- [x] 45. [./libngui/libngui/widgets/slider.cpp:406] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Slider::set_position()` returns for NaN before the position is compared and converted, so the value stays; `slider.hpp` says so. Test: `SliderTest.NotANumberKeepsThePosition` (without the fix: the value becomes 0 instead of staying 40, through the conversion of NaN to int32).
  - `Slider::set_position(NaN)` converts NaN to `int32` → NaN fails both range comparisons and passes `std::clamp`.
    - Violated contract/invariant: C++23 [conv.fpint] (the value must be representable); `./libngui/libngui/widgets/slider.hpp:160-162`.
    - Feasible path: `./libngui/libngui/widgets/slider.cpp:400-410`.
    - Triggering condition & premises: only edge case; NaN from a computation such as 0/0.
    - Evidence status: static argument
    - Impact: undefined behavior
  - Fix strategy: Ignore NaN before the conversion.

- [x] 46. [./libngui/libngui/look/palette.cpp:258] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. A new `gfx::Color::normalized()` (`libngui/libngui/gfx/color.hpp`) gives the color with its components clamped to [0, 1], or nothing if a component is NaN. `View::set_view_color(std::optional<gfx::Color>)` and `Palette::set()` store only the normalized color and ignore a color with NaN (ADR-138: outside the domain normalized, NaN keeps the old value); `View::set_view_color(look::ColorRole, float)` ignores a NaN tint; `Palette::with_accent()` derives nothing from a NaN accent; `look::tint_color()` treats a NaN tint as no tint. In addition the four conversions the finding names (`to_byte()`/`tint_color()` in `look/palette.cpp`, `to_rgb()` in `look/hsl.cpp`, `draw_disclosure()` in `look/control_look.cpp`, `to_rgb_color()` in `compat/private/interface_defs.hpp`) count a NaN as 0 instead of passing it through `std::clamp()` into the integer conversion, because a look can be handed a color directly. Deviation from the proposed strategy: both the entries and the conversions are closed, and `Color::normalized()` is a new public member function (an addition, no signature changed). Tests: `ColorTest.NormalizedBringsTheComponentsIntoTheirRange`, `PaletteTest.OnlyColorsEnterAPalette`, `ColorSchemeTest.AViewKeepsOutWhatIsNoColor` (without the fix: components not clamped, the NaN color stored, a NaN accent and tint changed colors, the UI color set with a NaN tint; the conversion itself is undefined behavior that UBSan of GCC does not report).
  - A color with a NaN component is converted to an integer in four places.
    - Violated contract/invariant: [conv.fpint]; `./libngui/libngui/gfx/color.hpp:20-39` gives the components' range, the entry `View::set_view_color()` does not check it (`./libngui/libngui/view.cpp:897-907`).
    - Feasible path: `./libngui/libngui/compat/private/interface_defs.hpp:72-74`, `./libngui/libngui/look/palette.cpp:258-259`, `./libngui/libngui/look/hsl.cpp:64`, `./libngui/libngui/look/control_look.cpp:215`.
    - Triggering condition & premises: only edge case; NaN color component.
    - Evidence status: static argument
    - Impact: undefined behavior
  - Fix strategy: Normalize the components where a color enters a view or a palette.

- [x] 47. [./libngui/libngui/layout/split_layout.cpp:852] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `SplitLayout::set_spacing()` and the constructor limit the spacing to the range from `-size_unlimited` to `size_unlimited` (`normalized_spacing()`; spacing constants lie inside it), and `set_splitter_size()` limits the size to 0 up to `size_unlimited`; NaN keeps the old value (ADR-138), in the constructor it counts as 0. Beyond the proposed strategy ("normalize both values when they are set"), which alone does not remove the undefined behavior: two sizes and two spacings of up to 2^30 each still left 32 bits in the sums of the drag, and the mouse distance was cast unchecked. The drag now converts with `layouter_spacing()` and `layouter_size()` and counts in `std::int64_t` (`ValueRange`, `SplitterLimits`, `SplitterSizes`, `splitter_value()`, `set_splitter_value()`, `dragging_start_value_`, `dragging_current_value_`). The documentation of `SplitView` (constructor, `set_spacing()`, `set_splitter_size()`) states the limits. Test: `SplitViewTest.SpacingAndSplitterSizeOutsideTheirRangeAreLimited` (without the fix: UBSan "signed integer overflow" at `split_layout.cpp:636`).
  - `SplitLayout` converts spacing and splitter size to `int32` unclamped → NaN or a value from 2^31 is stored as given and cast when a splitter is dragged.
    - Violated contract/invariant: [conv.fpint]; `./docs/adr/138-failure-contract.md:39-40`; group and grid layouts normalize the same values.
    - Feasible path: `./libngui/libngui/layout/split_layout.cpp:157-159` → `:523` → `:852` (also `:633`, `:636`, `:644`, `:646`, `:927`).
    - Triggering condition & premises: only edge case; NaN or huge spacing, then a drag.
    - Evidence status: static argument
    - Impact: undefined behavior; wrong drag results
  - Fix strategy: Normalize both values when they are set.

- [x] 48. [./libngui/libngui/layout/simple_layouter.cpp:316] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `SimpleLayouter::validate_min_max()` sums the minimums with `LayoutUtils::add_sizes_int32()` like the maximums and the preferred sizes; the spacing between all elements is multiplied in 64 bits and limited to the range of one spacing (`total_spacing()`), as `ComplexLayouter` does. The locations (`ElementLayoutInfo::location`), the additional space of `layout_max()` and the space, the assigned size and the remaining space of `layout_standard()` are counted in `std::int64_t`; each element's size is brought between its minimum and maximum before it is stored in 32 bits. Sizes within the range give the results they gave before. Test: `LayouterTest.SimpleLayouterKeepsHugeMinimumsAndSpacingsIn32Bits` (without the fix: UBSan "signed integer overflow: 1073741824 + 1073741824" at `simple_layouter.cpp:316`).
  - `SimpleLayouter` sums minimums and spacings in `int` without saturation → two minimums of 2^30 overflow; maximum and preferred size are saturated.
    - Violated contract/invariant: `./libngui/libngui/layout/layout_utils.hpp:37-38` ("Sums that reach it stay at it"); the fix in `./libngui/libngui/layout/complex_layouter.cpp:33-35`.
    - Feasible path: `./libngui/libngui/layout/simple_layouter.cpp:299`, `:316`, `:191-192`.
    - Triggering condition & premises: only edge case; two items of one row with a minimum of the unlimited size, or a spacing of that size with three items.
    - Evidence status: static argument
    - Impact: undefined behavior (signed overflow); a negative minimum size
  - Fix strategy: Sum as `ComplexLayouter` does.

- [x] 49. [./libngui/libngui/message.cpp:532] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. the flattener writes every count and length through `MessageFlattener::put_count()`, which returns `ErrorCode::out_of_range` when the value does not fit the 32 bits of the format; `Message::flatten()` then returns that error and leaves the output as it was (number of fields, number of items, length of a name, a text, a block of data or a nested message). `Message::flatten()` documents the limit. No runtime test: reaching the limit needs 4 GiB in one message; the conversion is the constexpr function `MessageFlattener::counted()`, whose limit four static assertions in `message.cpp` pin (0, 2^32-1, 2^32, 2^64-1).
  - `Message::flatten()` truncates sizes and counts to 32 bits without an error.
    - Violated contract/invariant: `./libngui/libngui/message.hpp:1602-1606` names errors for pointers and messengers only.
    - Feasible path: `./libngui/libngui/message.cpp:532`, `:314`, `:318`.
    - Triggering condition & premises: only edge case; a payload from 4 GiB.
    - Evidence status: static argument
    - Impact: a flattened message that does not unflatten to its source
  - Fix strategy: Report an error when a size does not fit the format.

- [x] 50. [./libngui/libngui/widgets/text_view.cpp:1506] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `TextView::undo()` returns while the state is `UndoState::unavailable`: the record that stands for "nothing to undo" holds no step, only the selection of the moment it was made. The header says so at `undo()`. Test `TextViewApiTest.UndoRightAfterItIsSwitchedOnChangesNothing` (failed expectation without the fix: "abcbcdef" instead of "abcdef", the selection collapsed, and `undo_state()` reported a redo).
  - `undo()` right after `set_does_undo(true)` with a selection inserts the selected text a second time → the placeholder record captures the selection and `undo()` does not check the undo state.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:65` (unavailable: nothing happens), `:320-328`.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:1530-1532` → `:292-301` → `:1506-1524` → `:324-328`.
    - Triggering condition & premises: only edge case; selection present when undo is switched on.
    - Evidence status: static argument
    - Impact: wrong result (duplicated text)
  - Fix strategy: Let `undo()` do nothing while the state is "unavailable".

- [x] 51. [./libngui/libngui/widgets/text_view.cpp:3312] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The undo records no longer replay through the view's public `select()`, `insert()` and `erase()` but through steps of their own (`UndoBuffer::select()`, `erase()`, `insert()`, `insert_styled()`), which put back what was there (one commit with 52 and 53, which are the same replay). `do_insert_text()` no longer checks `max_bytes()`; the public `insert()` overloads and `handle_alpha_key()` check it for what the user or the application enters (paste and drop checked before already), so undo and redo are exempt and the documented behavior of `insert()` is unchanged. The header states at `undo()` and `set_max_bytes()` that undo and redo put back what was there, also beyond the limit. Test `TextViewApiTest.UndoRestoresATextLongerThanTheLimit` (failed expectations without the fix: "" after undoing typing and after undoing a paste, "01" after undoing a cut, instead of "0123456789").
  - Undo cannot restore a text that exceeds `max_bytes` → `set_text()` is not limited, the undo re-inserts through the limited path.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:229`, `:596-597`, `:320-324`.
    - Feasible path: `set_max_bytes(5)`, `set_text("0123456789")`, select all, type, undo → `./libngui/libngui/widgets/text_view.cpp:3312-3315` refuses.
    - Triggering condition & premises: only edge case; text longer than the limit.
    - Evidence status: static argument
    - Impact: wrong result (text lost on undo)
  - Fix strategy: Exempt undo and redo from the limit.

- [x] 52. [./libngui/libngui/widgets/text_view.cpp:3273] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `handle_alpha_key()` reads the indent before it changes anything and gives the undo step (`TypingUndoBuffer::input_character()`) the bytes of the line break and the indent together; then it deletes the selection and inserts both. An indent that does not fit into `max_bytes()` is left out, as before, and then not recorded. The hook `insert_text()` is still called twice, for the line break and for the indent. Test `TextViewApiTest.UndoTakesTheIndentOfANewLineOutToo` (failed expectation without the fix: "  ab  " instead of "  ab" after the undo).
  - With autoindent, undo leaves the inserted indentation → the record counts the typed bytes, the insertion adds the indent.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:320-324`.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:3273` versus `:3295-3298`.
    - Triggering condition & premises: autoindent on, Enter in an indented line, undo.
    - Evidence status: static argument
    - Impact: wrong result (indentation remains)
  - Fix strategy: Record what was inserted.

- [x] 53. [./libngui/libngui/widgets/text_view.cpp:430] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. Every replayed insertion names its offset: the redo of a paste inserts at `start_`, the redo of a drop at `drop_location_`, the typing step at `typed_start_` (before, all three inserted "at the selection", which `select()` had not moved in a view that cannot be selected). The new private `TextView::restore_selection()` places the caret in such a view, where `select()` does nothing, so the caret follows undo and redo there too. The header says at `undo()` that both work in a view that cannot be selected. Test `TextViewKeysTest.ADropIsRedoneWhereItWentInAViewThatCannotSelect` (failed expectation without the fix: " worldHello" instead of "Hello world" after the redo).
  - Redo of a drop in a view that is not selectable inserts at the caret → the record selects the drop location first, and `select()` does nothing there.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:320-324`.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:430-441` → `:1558-1561`.
    - Triggering condition & premises: only edge case; editable but not selectable view.
    - Evidence status: static argument
    - Impact: wrong result (text at the wrong place)
  - Fix strategy: Insert at the recorded position without going through the selection.

- [x] 54. [./libngui/libngui/widgets/text_view.cpp:1324] {Low} {Confidence: high} {Runtime defect} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `cut()` erases only after the clipboard took the text. `copy()` stays the virtual function that `cut()` calls (a subclass may have replaced it) and keeps its signature; TextView's own `copy()` writes through the new `put_on_clipboard()` and records in the private member `copy_failed_` whether the clipboard took the text, which `cut()` reads before it records the undo step and erases. The sibling site is fixed with it: the redo of a cut (`CutUndoBuffer::redo_self()`) writes the clipboard first, and `undo_self()`/`redo_self()` return whether the step was done, so that a refused redo stays to be redone, as the redo without a clipboard already did. The header states both at `cut()` and `undo()`. Test `TextViewApiTest. ACutThatCannotReachTheClipboardKeepsTheText`, on a platform whose `set_clipboard()` fails (failed expectation without the fix: the text was "Hello " after the refused cut instead of "Hello world", and "" after the refused redo).
  - `cut()` erases the text although the clipboard commit failed → `copy()` discards the result.
    - Violated contract/invariant: `./libngui/libngui/widgets/text_view.hpp:286-290`; `./libngui/libngui/clipboard.hpp:81-86`.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:1290-1302` → `:1324`.
    - Triggering condition & premises: only edge case; the clipboard cannot be written.
    - Evidence status: static argument
    - Impact: text gone from the view and not in the clipboard (undo still holds it)
  - Fix strategy: Erase only after a successful commit.

- [x] 55. [./libngui/libngui/widgets/text_view.cpp:4439] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `run_pieces()` ends a character through the new `character_end()`: at the end of its grapheme, or, for a grapheme of more than 255 bytes, after as many whole code points as fit into 255 bytes. `accessible_run()` then needs no cap, and the character lengths of a run add up to the bytes of its value; positions, widths, the selection (`text_position()`) and `accessible_text_offset()` use the same pieces. Of the two proposed ways (split, or report consistently) this is the split, at code point starts so that every piece of the value is whole UTF-8. The header says so at `get_accessible_text()`. Test `TextViewApiTest. ACharacterOfManyBytesIsReportedInPieces`, with a text system that keeps combining accents with their base (failed expectation without the fix: lengths {255, 1} for a value of 402 bytes, and the offsets of the characters {0, 401, 402, -1} instead of {0, 255, 401, 402}). The test is in `text_view_api_test.cpp`, not in `accessibility_test.cpp`: the fixed text system of the tests makes a grapheme of every code point, so the case needs a text system of its own, which the window fixture of the accessibility tests does not take. `accessibility/accessibility.hpp` says at `character_lengths` that a grapheme of more than 255 bytes is given in pieces.
  - Accessible text runs cap a character's byte length at 255 while the value carries all bytes.
    - Violated contract/invariant: `./libngui/libngui/accessibility/accessibility.hpp:208-209` (the lengths describe the value); see also open question 81.
    - Feasible path: `./libngui/libngui/widgets/text_view.cpp:4439-4441` → `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp:268-270`.
    - Triggering condition & premises: only edge case; a grapheme cluster longer than 255 bytes.
    - Evidence status: static argument
    - Impact: inconsistent accessibility data
  - Fix strategy: Split or report such a cluster consistently in value and lengths.

- [x] 56. [./libngui/libngui/widgets/option_pop_up.cpp:200] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `OptionPopUp::set_value()` reads an item's value with `find_int32("be:value")`, as `option_at()` does, and passes items that have none; `option_pop_up.hpp` says so. Test: `OptionPopUpTest.AValueOfZeroPassesItemsWithoutAValue` (without the fix: `set_value(0)` marks the command item "Reset" instead of the option "Off").
  - `OptionPopUp::set_value(0)` marks a menu item without a value → the value is read with default 0, while the sibling functions treat such an item as no option.
    - Violated contract/invariant: `./libngui/libngui/widgets/option_control.cpp:66` ("an entry without a value is no option"); `./libngui/libngui/widgets/option_pop_up.hpp:112-113`.
    - Feasible path: `./libngui/libngui/widgets/option_control.cpp:63-70` → `./libngui/libngui/widgets/option_pop_up.cpp:189-204`.
    - Triggering condition & premises: only edge case; a command item with a message before the option with value 0.
    - Evidence status: static argument
    - Impact: wrong result (wrong item marked and shown)
  - Fix strategy: Read the value as `option_at()` does and skip items without one.

- [x] 57. [./libngui/libngui/widgets/color_control.cpp:699] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ColorControl::key_down()` handles the arrow keys only while the control is enabled; otherwise they go on to `View::key_down()` as any key the control does not use. Test: `ColorControlTest.ADisabledControlIgnoresKeys` (without the fix: the disabled control changes its color, moves the focused ramp and sends its message).
  - `ColorControl::key_down()` changes the value and invokes while the control is disabled → no `is_enabled()` check; mouse, drop and accessibility paths have it.
    - Violated contract/invariant: "Enabled: Whether it takes input" (`./libngui/libngui/widgets/control.cpp:238`); the siblings check (`./libngui/libngui/widgets/control.cpp:97`, `./libngui/libngui/widgets/slider.cpp:187`).
    - Feasible path: `./libngui/libngui/widgets/color_control.cpp:698-699` → `:731-732`, `:739-740`.
    - Triggering condition & premises: only edge case; the control has the focus when it is disabled.
    - Evidence status: static argument
    - Impact: wrong result (a disabled control changes and notifies)
  - Fix strategy: Return early when the control is disabled.

- [x] 58. [./libngui/libngui/platform/sdl3/sdl_platform.cpp:1707] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `AccessKitBridge::set_target()` (new, private header) replaces the bridge's copy of the target under its lock, and `SdlWindow::set_target()` calls it, so a screen reader's actions follow the window's events. Test: `DbusAccessKitTest.AssistiveTechnologyReadsTreesAndActsOnThem` gives the bridge a second looper as its target and asks the action again (with a `set_target()` that does nothing: the second action reaches the first target again, the new one gets none; without the function the test does not compile). The test needs a session bus without a running accessibility bus.
  - `SdlWindow::set_target()` leaves the accessibility bridge on the old target → the bridge copies the target once.
    - Violated contract/invariant: `./libngui/libngui/platform/extension/platform.hpp:276-278` ("Where its events go from now on") with `:317-322`.
    - Feasible path: `./libngui/libngui/platform/sdl3/sdl_platform.cpp:1707-1710`; `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp:443-444`, `:603`, `:627`.
    - Triggering condition & premises: only edge case; direct use of the platform extension interface; the library itself never calls `set_target()`.
    - Evidence status: static argument
    - Impact: accessibility requests reach the old target
  - Fix strategy: Pass the new target on to the bridge.

- [x] 59. [./libngui/libngui/drag_data.cpp:98] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `details::file_uri()` and `details::paths_of()` take the drive rule as a parameter that defaults to the system's (`details::paths_have_drives`, true on Windows): without drives a `:` and a `\` are encoded like any other byte and the leading slash of a path stays; with drives the rule needs a letter before the colon (`is_drive_letter()`). All callers use the default, so Windows behaves as before. Test `DragDataTest.ADriveIsReadOnlyWhereDrivesAre`, which covers both rules on either system (with the Windows rule everywhere: `/a:/x` comes back as the relative `a:/x` and `/tmp/a\b` as `/tmp/a/b`); `DragDataTest.PathsBecomeFileUrisAndComeBack` names the rule of each path, and `DragTest.DataFromOtherApplicationsIsDropped` (`libngui/tests/api/drag_test.cpp`) expects the drive to be read on Windows only, which the fix forces.
  - A POSIX path whose first component is one character plus ":" comes back relative → the Windows drive rule is applied on every system.
    - Violated contract/invariant: `./libngui/libngui/private/drag_data.hpp:17-23` (URI of a path and back).
    - Feasible path: `/a:/x` → `./libngui/libngui/drag_data.cpp:61-66` (`file:///a:/x`) → `:97-100` (`a:/x`).
    - Triggering condition & premises: only edge case; such a directory name.
    - Evidence status: static argument
    - Impact: wrong result (wrong path delivered)
  - Fix strategy: Apply the drive rule only where a drive letter can occur.

- [x] 60. [./libngui/libngui/remote/recorder.cpp:329] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `mask_typing()` decides whether a key event types something from its bytes (`has_character()`: any byte that is no control character), not from whether masking changes them, so a typed "•" loses its key code like every other character. The decision uses the bytes and not the key code as proposed, because text on its own arrives with key 0 and the bytes are what the mask replaces. Test `RecordingTest.ATypedBulletIsMaskedLikeAnyCharacter` (without the fix: the events of a typed bullet keep their key code, 38 instead of 0).
  - Typing the bullet character into a masked field is recorded with its key code → the mask replaces text by bullets, an input that equals its mask is taken for a control key and keeps the code.
    - Violated contract/invariant: `./libngui/libngui/remote/recording.hpp:53-58` and `./docs/adr/084-record-and-replay.md:44-47` (a key that types a character is recorded as a bullet with key code 0).
    - Feasible path: `./libngui/libngui/remote/recorder.cpp:157-168` → `:329-336` → `:344-348`.
    - Triggering condition & premises: only edge case; the typed character is "•".
    - Evidence status: static argument
    - Impact: one masked character is recoverable from a recording
  - Fix strategy: Decide "control key" from the key, not from the comparison with the mask.

- [x] 61. [./libngui/libngui/remote/recorder.cpp:185] {Low} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `start_recorder()` reads the serial of the next window first and the window list once after it, drops the windows whose serial is not below that mark, and takes both the serials it numbers and the titles the start frame tells from this one list; `Application::start_recording()` no longer reads the list a second time for the titles. A window made meanwhile has a serial from the mark on and is numbered as one made during the recording, whether the list already had it or not. This replaces the proposed common lock: the list and the serial counter are behind functions of `window.cpp`, and the cut at the serial gives the same guarantee without changing them. No test: the race needs a window made between two statements of another thread.
  - The start of a recording reads the window list in three separate lock acquisitions → a window created in between gets no number and its events are dropped.
    - Violated contract/invariant: `./libngui/libngui/remote/recording.hpp:39-40`, `:47-49` (windows open at the start are numbered).
    - Feasible path: `./libngui/libngui/application.cpp:1104` → `./libngui/libngui/remote/recorder.cpp:185-192` → `./libngui/libngui/window.cpp:3832-3847`; drop at `./libngui/libngui/remote/recorder.cpp:120-122`, `:271-273`, `:291-293`.
    - Triggering condition & premises: only concurrent; a window is constructed on another thread while the recording starts.
    - Evidence status: static argument
    - Impact: events of one window missing from the recording
  - Fix strategy: Take the snapshot under one lock.

- [x] 62. [./libngui/libngui/text/text_layout.cpp:747] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `TextLayout::break_inside_word()` (`libngui/libngui/text/text_layout.cpp`) measures the first grapheme with `metrics()` before it gives up when not even that grapheme fits, so the line that `layout()` then makes of it alone has the ascent and descent of its font instead of 0. Test: `TextLayoutTest.AGraphemeWiderThanTheLineKeepsItsFontsHeight` (without the fix: ascent 0 instead of 9, descent 0 instead of 4).
  - A wrapped line that holds one grapheme wider than the width gets ascent and descent 0 → the break search resets the metrics and leaves before it measures.
    - Violated contract/invariant: `./libngui/libngui/text/text_layout.hpp:75-78`, `:105-107` (line metrics of the fonts in the line).
    - Feasible path: `./libngui/libngui/text/text_layout.cpp:747-760` → `:563-568` → `:580-585` → `:599`.
    - Triggering condition & premises: only edge case; wrapping with a width up to about one glyph.
    - Evidence status: static argument
    - Impact: wrong result (lines one pixel high, overlapping text)
  - Fix strategy: Measure the forced grapheme before the line is closed.

- [x] 63. [./libngui/libngui/text/font_text_system.cpp:1131] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `FontTextSystem::visual_runs()` and `paragraph_direction()` (`libngui/libngui/text/font_text_system.cpp`) hand the paragraph to SheenBidi through the new helper `as_one_paragraph()`, which replaces U+001C to U+001E by U+001F (a segment separator: it takes the paragraph's level by rule L1 as they do, and ends no paragraph); the byte offsets stay as they are. That is the layout's own rule: a `TextLayout` ends a paragraph only where a line must end. The headers of `TextSystem::visual_runs()` and of the two `FontTextSystem` functions say so. Test: `BidiTest.InformationSeparatorsKeepARightToLeftParagraphInOrder` (without the fix: one left-to-right run instead of right to left, `paragraph_direction()` left to right, caret x 0 instead of 63).
  - A right-to-left paragraph that contains U+001C to U+001E is laid out left to right → the bidirectional run covers the first paragraph of the library only, which ends at such a character, and the fallback is one left-to-right run.
    - Violated contract/invariant: `./libngui/libngui/text/text_layout.hpp:83-88` (runs in visual order by the paragraph's direction).
    - Feasible path: `./libngui/libngui/text/font_text_system.cpp:1131-1144` → `./libngui/libngui/text/text_layout.cpp:939-945` (SheenBidi 3.0.0 paragraph rule read on disk outside the workdir).
    - Triggering condition & premises: only edge case; such a control character in right-to-left text.
    - Evidence status: static argument
    - Impact: wrong result (wrong visual order)
  - Fix strategy: Treat these separators inside a line as the layout's own paragraph rule does.

- [x] 64. [./libngui/libngui/text/text_layout.cpp:946] {Low} {Confidence: medium} {Runtime defect} {performance}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed (by reading the code; the cost was not measured, neither before nor after). In `libngui/libngui/text/font_text_system.cpp` the class `Bidi` is split into `BidiText` (the bidirectional types of a whole text, found once) and `Bidi` (one paragraph of it); `FontTextSystem::do_shape()` makes one `BidiText` for all paragraphs of the text instead of one analysis of the rest of the text per paragraph, and `visual_runs()` and `paragraph_direction()` keep the analysis of the paragraph they were asked about last in a `thread_local` `AnalyzedParagraph`, which holds a copy of the paragraph and compares it by its bytes. The results are unchanged. Deviation from the proposed strategy: the analysis is reused inside the text system, not handed to the layout, because `TextLayout` asks through `TextSystem::visual_runs(paragraph, line_start, line_end)` per line and an analysis object that the layout keeps would need a new virtual function of the public `TextSystem` interface; what stays per line is one comparison of the paragraph's bytes. Test: `BidiTest.ParagraphsAskedAboutInTurnsKeepTheirOwnOrder` (guards the results, also from a second thread; it cannot fail without the change and passed before it).
  - The bidirectional analysis of a whole paragraph is repeated for every line, and of the whole text for every paragraph.
    - Violated contract/invariant: the fix of finding 23 of 2026-12-06 at `./libngui/libngui/text/text_layout.cpp:935-938` ("asked once, not for each line") covers paragraphs that are one left-to-right run only; no budget is documented for other text.
    - Feasible path: `./libngui/libngui/text/text_layout.cpp:946-949` → `./libngui/libngui/text/font_text_system.cpp:1134-1136`; `./libngui/libngui/text/font_text_system.cpp:986-987`.
    - Triggering condition & premises: only under load; long right-to-left or mixed paragraphs; not measured.
    - Evidence status: static argument
    - Impact: quadratic layout cost for such text
  - Fix strategy: Compute the analysis once per paragraph and reuse it for its lines.

- [x] 65. [./libngui/libngui/gfx/svg_export_backend.cpp:72] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `escape_xml()` (`libngui/libngui/gfx/svg_export_backend.cpp`) walks the text by the new `xml_character_length()` (the XML 1.0 production Char over valid UTF-8): the markup characters become entities, tab, line feed and carriage return become character references (so that an attribute keeps them), and each byte that begins no allowed character becomes U+FFFD. `Writer::write_text_run()` returns false for a run whose text XML cannot hold (`is_xml_text()`), so in `TextMode::text` such a run is drawn as paths like a run whose glyphs do not map 1:1 to characters; `ExportOptions::TextMode::text` in `gfx/export_backend.hpp` says so. Test: `SvgExportTest.TextThatXmlCannotHoldStaysWellFormed` (without the fix: two `<text>` elements instead of none, raw control bytes and invalid UTF-8 in the document, no character references, the family not replaced).
  - SVG text output is not well-formed XML for control characters or invalid UTF-8 → the escape function handles four characters only.
    - Violated contract/invariant: the expectation stated at `./libngui/libngui/gfx/svg_export.test.cpp:647-649` ("well-formed XML whatever the characters").
    - Feasible path: `./libngui/libngui/gfx/svg_export_backend.cpp:72-93` → `:511`, `:517`; text is not validated on the way (`./libngui/libngui/gfx/canvas.cpp:79-97`).
    - Triggering condition & premises: only edge case; text mode "text"; such bytes in a string.
    - Evidence status: static argument
    - Impact: an SVG file that parsers refuse
  - Fix strategy: Replace or drop what XML 1.0 does not allow.

- [x] 66. [./libngui/libngui/look/look_registry.cpp:156] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The two error texts of `LookRegistry::find()` (`libngui/libngui/look/look_registry.cpp`) read "the look "x" cannot be made" and "the look "x" needs capabilities ..." again. Test: `LookCompatibilityTest.ALookThatCannotBeUsedIsNamedInTheError` (without the fix: "the made "empty" cannot be made", "the made "be" needs capabilities ...").
  - Two error messages are garbled ("the made ... cannot be made") → a rename replaced a word inside the literals.
    - Violated contract/invariant: error texts are read by people; the commit that renamed the function changed the literals.
    - Feasible path: `./libngui/libngui/look/look_registry.cpp:156`, `:160`.
    - Triggering condition & premises: a look that cannot be created.
    - Evidence status: static argument
    - Impact: misleading diagnostics
  - Fix strategy: Restore the wording.

- [x] 67. [./libngui/libngui/view.cpp:279] {Low} {Confidence: high} {Convention deviation} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. Geometry: a coordinate that would be no finite number keeps its value (ADR-138). `View::shift_frame()` and `View::grow_frame()`, which `move_by()`, `move_to()`, `resize_by()`, `resize_to()` and the scripting property "Frame" go through, ignore a difference that would make an edge NaN or infinite, each axis for itself; `View::scroll_to()` and `Window::move_to()` keep a non-finite coordinate; `Window::resize_to()` and `Window::set_size_limits()` keep the old value for NaN, and an infinite size is clamped by the size limits as before. The window's scripting property "Frame" goes through `move_to()` and `resize_to()`. Tests: `ViewTest.GeometryKeepsItsValueForOneThatIsNoNumber`, `WindowTest.TheFrameKeepsItsValueForOneThatIsNoNumber` and `WindowTest.AScriptedFrameKeepsItsValueForOneThatIsNoNumber` (the frames held NaN without the fix). Scrolling and lists: `ScrollBar::set_proportion()` keeps the old value for NaN and `set_steps()` keeps a step's old value when it is NaN or infinite; `ScrollView::frame_resized()` gives 1 as the proportion of a target without an extent instead of 0 / 0; `Row(float)` and `Column(...)` count NaN as 0 like a negative size; `Column::set_width()`, `ColumnListView::set_latch_width()` and the width in `load_state()` ignore NaN and infinity (ADR-138). Tests `ScrollBarTest.NaNLeavesStepsAndProportionAsTheyAre`, `ScrollViewTest.ATargetWithoutAnExtentShowsWhole`, `ColumnListViewTest.SizesThatAreNoNumbersChangeNothing`; without the fix failed expectations (the getters return NaN or infinity). Controls (`decimal_spinner.cpp`, `status_bar.cpp`, `slider.cpp`, `abstract_spinner.cpp`): NaN keeps what was there at `DecimalSpinner::set_value()` (`update_value()`), `set_min_value()`, `set_max_value()` and `set_step()` and at `StatusBar::set_to()` and `update()` (the texts are still set); `StatusBar::set_bar_height()`, `Slider::set_bar_thickness()` and `AbstractSpinner::set_divider()` ignore every number that is not finite. `round_to()` in `decimal_spinner.cpp` rounds typed text only where the scaled value is finite, so a precision beyond the digits of a double no longer makes the value NaN, and the precision is limited to an int before `NumberFormat::format()` gets it (`shown_digits()`); text that parses to NaN is not taken. The scripting properties ("Value", "Step", "MinValue", "MaxValue", "Precision", "Divider") go through the same setters. Infinite limits of a decimal spinner stay allowed, as "no limit". The headers document each case. Tests: `DecimalSpinnerTest.NotANumberKeepsItsNumbers` (without the fix: the value, both limits and the step are NaN and the field shows "nan"), `AbstractSpinnerTest.ScriptedNumbersOutsideTheirDomainChangeNothing` (the divider and the value are NaN), `StatusBarTest.NotANumberKeepsTheValueAndTheBarHeight` (the value is NaN, the bar height NaN and infinite), `SliderTest.ABarThicknessThatIsNoFiniteNumberIsIgnored` (the thickness is NaN, then infinite).
  - Float setters store NaN instead of keeping the old value → the clamps are written with comparisons, `std::max` or `std::clamp`, which let NaN through; geometry is changed by deltas, so a NaN frame never recovers.
    - Rule: `./docs/adr/138-failure-contract.md:39` ("a size is clamped at 0, NaN keeps the old value").
    - Deviation: geometry: `./libngui/libngui/view.cpp:279-280`, `./libngui/libngui/window.cpp:1005-1006`, `:1015-1016` (entry also through scripting "Frame", `./libngui/libngui/window.cpp:5418-5419`, `./libngui/libngui/view.cpp:441-442`). Values: `./libngui/libngui/widgets/decimal_spinner.cpp:284-305` (also through `round_to` with a precision from 309, `:80-82`, `:163-166`), `./libngui/libngui/widgets/status_bar.cpp:321-338`, `./libngui/libngui/widgets/scroll_bar.cpp:756-770`, `:807-814` (fed with 0/0 by `./libngui/libngui/widgets/scroll_view.cpp:230`, `:239`), `./libngui/libngui/widgets/column_list_view.cpp:108`, `:163-166`, `:174`, `:989`, `:1084-1085`, `./libngui/libngui/widgets/slider.cpp:884-896`, `./libngui/libngui/widgets/abstract_spinner.cpp:846-864`, `./libngui/libngui/widgets/status_bar.cpp:257-276`.
    - Evidence status: static argument
    - Impact: wrong result (a window or view that stays empty and deaf, NaN values reported); no undefined behavior was established on these paths
  - Fix strategy: Ignore non-finite values at these setters and where persisted or scripted values are read.

- [x] 68. [./libngui/libngui/widgets/color_control.cpp:669] {Low} {Confidence: high} {Convention deviation} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ColumnListView::set_color()` and `color()` assert on a value that is no enumerator and ignore it (`color()` gives transparent black) instead of throwing `std::out_of_range` from `at()`. Test `ColumnListViewTest.AColorOutsideTheEnumerationIsRefused`; without the fix the death test fails ("threw an exception" instead of the assertion text). Controls (`color_control.cpp`, `control_icon.cpp`, `abstract_spinner.cpp`): `ColorControl::set_layout()` asserts and ignores a layout that is no enumerator, and the constructors (`init_data()`) assert and take the default `cells32x8`, instead of dividing 256 by a number of columns that may be 0 (`is_layout()`). `ControlIcon::set_bitmap()` and `bitmap()` assert on an icon state that is no enumerator (`ControlIcon::has_state()`); `Control::set_icon_bitmap()` then returns `invalid_argument` and `Control::icon_bitmap()` nullptr, and a control keeps no empty icon after a refused bitmap. The scripting property "Align" of a spinner (`AbstractSpinner::script_alignment()`) answers `out_of_range` for a number that is no alignment, as "ButtonStyle" beside it does. The headers document the refused values. Tests: `ColorControlTest.ALayoutOutsideTheEnumerationIsRefused` (without the fix: UBSan reports a division by zero in `set_layout()` and in `init_data()` instead of the assertion), `ControlIconTest.AnIconStateOutsideTheEnumerationIsRefused` (`std::out_of_range` from `array::at()` crosses the API), `AbstractSpinnerTest.AScriptedAlignmentOutsideTheEnumerationIsRefused` (the number 99 is stored and read back). Paint (`gfx/paint.hpp`): `Paint::is_valid()` also requires `cap <= Cap::square` and `join <= Join::bevel`, so the Canvas discards and counts an operation with a cap or join that only a cast makes, as `DisplayList::deserialize()` refuses it; the header says so. Test: `PaintTest.CapsAndJoinsOutsideTheirEnumerationAreInvalid` (without the fix: `is_valid()` is true for such a paint, the three `EXPECT_FALSE` fail; checked against the unfixed header with a scratch program, the output of the test itself was cut off in the joint run).
  - An enumerator outside its enumeration is not ignored: it divides by zero, throws or is stored.
    - Rule: `./docs/adr/138-failure-contract.md:30-36` (asserts and does nothing in a release build); "No exception crosses the API" (`./CONVENTION.md:270-271`).
    - Deviation: `./libngui/libngui/widgets/color_control.cpp:668-673` and `:263-264` (`256 / columns_`); `./libngui/libngui/widgets/control_icon.cpp:181-184`, `:229` (`.at()` throws through `Control::set_icon_bitmap()`); `./libngui/libngui/widgets/column_list_view.cpp:946`, `:1797-1798` (`.at()` throws); `./libngui/libngui/widgets/abstract_spinner.cpp:758-768` (any `int32` from a scripting message stored as alignment; the sibling at `:771-784` validates); `./libngui/libngui/gfx/paint.hpp:69-72` (cap and join not validated, while `./libngui/libngui/gfx/display_list.cpp:101` rejects them on reading).
    - Evidence status: static argument
    - Impact: crash or exception on a ruled-out call instead of a no-op
  - Fix strategy: Check the enumerator at each site, assert and return.

- [x] 69. [./libngui/libngui/widgets/list_view.cpp:1012] {Low} {Confidence: high} {Convention deviation} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `ListView::sort_items()` and `do_for_each()`, `OutlineListView::sort_items_under()` (and with it `sort_items()` and `full_list_sort_items()`), `full_list_do_for_each()` and `each_item_under()` assert on an empty callable first and do nothing (ADR-138), before any deselection or notice. Tests `ListViewTest.AnEmptyCallableIsRefusedBeforeAnythingChanges`, `OutlineListViewTest.AnEmptyCallableIsRefusedBeforeAnythingChanges`; without the fix the death tests fail ("threw an exception", `std::bad_function_call`).
  - An empty `std::function` argument throws `std::bad_function_call` across the API; `sort_items()` has already notified the deselection by then.
    - Rule: `./CONVENTION.md:270-271`; `./docs/adr/138-failure-contract.md:31-36` ("never carries on half-done").
    - Deviation: `./libngui/libngui/widgets/list_view.cpp:1012`, `:865`; `./libngui/libngui/widgets/outline_list_view.cpp:380`, `:512`, `:860`.
    - Evidence status: static argument
    - Impact: an exception across the API
  - Fix strategy: Check the callable first, assert and return before any state changes.

- [x] 70. [./libngui/libngui/layout/layout_builder.hpp:638] {Low} {Confidence: high} {Convention deviation} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The constructors of `builder::Group`, `builder::Grid` and `builder::Cards` for a window and for a view assert that it is not null and otherwise make a builder without layout, the state the builders already have after a failed add. Sibling sites of the same kind, not listed in the finding: `get_layout()`, `get_view()` and `Split::get_split_view()` wrote through the destination pointer that their documentation rules out as null; they now assert and write nothing. `Grid::add_menu_field()` and `add_text_control()` return early for a null control without an assertion, and their documentation now says "nullptr adds nothing": every other add of the builders treats a null view, item or layout that way (the layouts refuse it), so an assertion for these two alone would be the exception. The header states the rule once at `builder::Base`. Test: `LayoutBuilderTest.ANullWindowViewOrDestinationIsAProgrammingError` (without the fix: UBSan "member access within null pointer of type MenuField" at `menu_field.cpp:549` for the null control; a first version of the test, with death tests only, showed the constructors dying of UBSan's "member call on null pointer" at `layout_builder.hpp:132`, `:42` and `:531` instead of an assertion).
  - Builders dereference required pointers instead of ignoring the call.
    - Rule: `./docs/adr/138-failure-contract.md:31-35`.
    - Deviation: `./libngui/libngui/layout/layout_builder.hpp:637-638`, `:685`, `:132`, `:146-148`, `:531`, `:543-545`, `:1428`, `:1433-1435`.
    - Evidence status: static argument
    - Impact: crash (null dereference) on a ruled-out call
  - Fix strategy: Return early for a null field or control and let a null window or view yield a builder without layout.

- [x] 71. [./libngui/libngui/window.cpp:846] {Low} {Confidence: high} {Convention deviation} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Window::set_default_button()` asserts that the button is in this window and ignores a button of no window or of another one (ADR-138: programming error, asserted, then ignored); the documentation of the function says so. The library's own callers (`Button::attached_to_window()`, `Button::make_default()`, `Alert`) pass buttons of the window. Test: `WindowTest.OnlyAButtonOfTheWindowBecomesItsDefaultButton` (the death test of the debug build: the two calls did not die without the fix).
  - `Window::set_default_button()` stores a button of no window or of another one; such a button never passes this window's detach handling, so the pointer dangles once it is destroyed.
    - Rule: `./libngui/libngui/window.hpp:342-346` ("a view of this window"); `./docs/adr/138-failure-contract.md:30-36`.
    - Deviation: `./libngui/libngui/window.cpp:832-852` (no assertion, no early return); use at `./libngui/libngui/window.cpp:3438`.
    - Evidence status: static argument
    - Impact: undefined behavior on a ruled-out call
  - Fix strategy: Refuse a button whose window is not this one.

- [x] 72. [./libngui/libngui/message.hpp:1312] {Low} {Confidence: high} {Convention deviation} {consistency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `Message::get_pointer()` carries `[[nodiscard]]` like the other get functions (ADR-137). No test: there is no path to test, as the report says; the build shows that no caller discards the result.
  - `Message::get_pointer()` lacks `[[nodiscard]]`.
    - Rule: `./CONVENTION.md:306-308`; `./docs/adr/137-nodiscard-on-results.md`.
    - Deviation: `./libngui/libngui/message.hpp:1312` (its siblings have the attribute, for instance `:680`, `:1424`).
    - Evidence status: static argument
    - Impact: maintainability
  - Fix strategy: Add the attribute.

- [x] 73. [./libngui/libngui/widgets/menu_item.hpp:86] {Low} {Confidence: high} {Maintainability risk} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed (the header was wrong, not the code). the documentation of `MenuItem::set_trigger()` now says what the code does: only 0 leaves the choice to the menu; with a character the label does not have, the item has no trigger and the menu gives that character to no other item. This is Haiku's behavior (`BMenuItem::SetTrigger()` and `BMenu::_CalcTriggers()`), the code's and what `MenuDrawingTest.TriggersUnderlineWholeCharacters` already pins, so the header was aligned and no code or test changed.
  - The documentation of `set_trigger()` contradicts the code and a test: the header says a character the label lacks leaves the choice to the menu; the code reserves it and the item gets no trigger.
    - Locations: `./libngui/libngui/widgets/menu_item.hpp:83-87`; `./libngui/libngui/widgets/menu_item.cpp:212-213`, `:274`; `./libngui/libngui/widgets/menu.cpp:1276-1279`, `:1285`; `./libngui/tests/api/menu_drawing_test.cpp:145` (`:159-160`).
    - Mechanism: two written expectations for one behavior; whichever is changed next breaks the other.
    - Evidence status: static argument
    - Impact: maintainability; an item unreachable by trigger where the header promises one
  - Fix strategy: Decide which is intended and align header, code and test.

- [x] 74. [./libngui/libngui/look/decorator.cpp:83] {Low} {Confidence: high} {Maintainability risk} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The constructor of `Decorator` (`libngui/libngui/look/decorator.cpp`, `look/private/decorator.hpp`) no longer calls `do_layout()`, whose virtual calls reached only the base class; `make_decorator()` (a friend now) lays the decorator out once it is whole. Test: `WindowFramesTest.ANewDecoratorIsLaidOutWithItsOwnButtons` (without the fix: tab, close and zoom rectangles of a new "be" decorator differ from those after a layout).
  - The `Decorator` constructor calls a layout function that calls a virtual function, so a subclass override is not used during construction.
    - Locations: `./libngui/libngui/look/decorator.cpp:83-89`, `:520`, `:356-368`; `./libngui/libngui/look/be/be_decorator.cpp:111`, `:686-697`; masked today by `./libngui/libngui/window.cpp:579-584`.
    - Mechanism: the first layout uses the base geometry; a decorator used without the four setters that the window calls right after creation starts with the wrong layout.
    - Evidence status: static argument
    - Impact: maintainability
  - Fix strategy: Lay out after construction, from the factory or the first use.

- [x] 75. [./libngui/libngui/gfx/int_rect.hpp:103] {Low} {Confidence: high} {Maintainability risk} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. `IntRect::width()` and `height()` (`libngui/libngui/gfx/int_rect.hpp`) compute the difference in 64 bits and limit it to `std::int32_t` (`details::limited_difference()`), so they saturate instead of overflowing; the comments of `rounded_from()`, `width()` and `height()` say what holds (the second alternative of the proposed strategy: the clamp of `rounded_from()` stays at ±2^30, the comment is corrected). Test: `IntRectTest.WidthAndHeightStayWithinInt32` (without the fix: UBSan "signed integer overflow: 1073741824 - -1073741824").
  - The documented reason for the ±2^30 clamp does not hold: the width of a rectangle from -2^30 to 2^30 is 2^31.
    - Locations: `./libngui/libngui/gfx/int_rect.hpp:34-36`, `:92-96`, `:103-105`; users `./libngui/libngui/platform/sdl3/sdl_platform.cpp:567`, `:577`.
    - Mechanism: code that relies on the comment computes a width that overflows; no reachable path was established today (dirty rectangles are clipped to the window).
    - Evidence status: static argument
    - Impact: maintainability
  - Fix strategy: Clamp so that the documented property holds, or correct the comment and make the width saturate.

- [x] 76. [./libngui/libngui/text/font_text_system.hpp:44] {Low} {Confidence: high} {Maintainability risk} {consistency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Finding confirmed. The class comment of `FontTextSystem` (`libngui/libngui/text/font_text_system.hpp`) names the six bundled fonts with their identifiers 1 to 6 and loaded fonts from 7 on; `FontTextSystem::create()` checks with a `static_assert` that the table of bundled fonts has `bundled_fonts` entries and asserts that `next_id_` is the identifier after them; the fuzz target `libngui/libngui/text/text.fuzz.cpp` takes the allowed fonts of a run from `styles()` of the text system instead of the literal bound 1 to 6. No test: comments, assertions and a fuzz check (the finding has no path to test).
  - The documentation of font identifiers is stale: it names identifiers from 4 for fallback fonts and three bundled fonts, while six fonts are bundled and the counter starts at 7.
    - Locations: `./libngui/libngui/text/font_text_system.hpp:38-50`, `:276`; `./libngui/libngui/text/font_text_system.cpp:95`, `:133-135`, `:151`; `./libngui/libngui/text/text.fuzz.cpp:156` hard-codes the bound.
    - Mechanism: readers and the fuzz target rely on numbers the code no longer uses.
    - Evidence status: static argument
    - Impact: maintainability
  - Fix strategy: Update the comments and derive the bound from the code.

### ❔ Open questions

Not confirmed and not counted in the statistics of confirmed findings. The header carries the potential severity.

- [x] 77. [./libngui/libngui/window.cpp:3449] {Potential: High} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: a hook may take the current message. `looper.hpp` allows `detach_current_message()` to any code on the looper's thread without excluding hooks ("owned by the caller now"), so the dispatch must not read the message after a hook. The window's dispatch reads what it needs before the first hook: `Window::key_event()` copies the kind of event, the typed text (as `std::string`), the modifiers and the key code, and `Window::key_to_views()` and `Window::handle_key_down()` get values instead of the message; `Window::mouse_event()` reads kind, position and buttons up front (`mouse_to_menus()`, `mouse_down_to_views()`, `mouse_up_to_views()` take values); `Window::drag_track()` reads offset and number before the views' hooks. A message for every view (`msg_colors_updated`, `msg_look_changed`; `Window::tell_views()`) reaches the views after the taker as a copy and is not passed on to the window's `message_received()`. A scripting request (`Window::message_received()`, `View::reply_to_property()`) and an accessibility action (`Window::accessible_action()`) get no reply from the library once a hook took their message; the reply is the taker's. `details::DispatchedMessage` (`libngui/private/view_private.hpp`) tells whether the looper still has the message. The `Window` class documentation states the rule. Tests: `WindowTest.AKeyHookMayTakeTheCurrentMessage`, `WindowTest.AViewMayTakeAMessageThatEveryViewHears`, `WindowTest.AHookMayTakeTheMessageOfAScriptingRequest` (each a heap use after free under the address sanitizer without the fix).
  - The window keeps the raw message pointer and a string view into it across hooks (`./libngui/libngui/window.cpp:3401`, `:3449-3473`, `:1969-1970`, `:1994-1995`, `:3816`, `:5500`, `./libngui/libngui/view.cpp:487-489`).
    - Missing premise: whether a hook called from the window's dispatch may detach the current message (`./libngui/libngui/looper.hpp:223-229`, "owned by the caller now") and destroy or forward it before the dispatch ends.
    - Missing evidence: a documented statement on how long dispatching code may use the message after a hook, or a test that detaches inside a view's `key_down()` or `message_received()`; `./libngui/tests/api/messenger_test.cpp:326` and `./libngui/libngui/looper.test.cpp:760` detach on a plain looper only.
    - Potential impact if confirmed: undefined behavior (use-after-free read) in about six places
  - Fix strategy: Decide the rule; if detaching is allowed, copy what the dispatch needs before the hook.

- [x] 78. [./libngui/libngui/handler.cpp:43] {Potential: High} {Confidence: low} {Open question} {concurrency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: destroying a handler on a foreign thread while its looper runs is a ruled-out call; documented. the class description of `Handler` and its destructor state the rule: a handler is destroyed on the thread of its looper, or after it was removed from the looper there; on another thread it is a programming error that cannot be ignored, since the looper keeps the handler and may be calling it (`Looper::remove_handler()` asserts it in a debug build). The robust variant was not cheap: a removal that works from any thread needs a lock around every dispatch, or a deferred removal that the destructor would have to wait for. No test: documentation only.
  - A handler destroyed on a foreign thread while its looper runs: the destructor discards the refusal of `remove_handler()` (`./libngui/libngui/looper.cpp:517-521`) and the looper keeps the pointer.
    - Missing premise: whether destroying a handler from a thread that does not own its looper is a ruled-out call (`./libngui/libngui/handler.hpp:31-32`, `:46` against `./libngui/libngui/looper.hpp:165`).
    - Missing evidence: a sentence in the header that states the thread rule for destruction, or a test of that order.
    - Potential impact if confirmed: undefined behavior (dispatch to a destroyed handler)
  - Fix strategy: Document the rule and, if the call is valid, make the removal work from any thread.

- [x] 79. [./libngui/libngui/layout/layout_optimizer.cpp:590] {Potential: High} {Confidence: low} {Open question} {robustness}
  - **Fix (partly):** PR #464 (`fix/defects-2026-12-19b`): Question decided: the loop can run forever, and a bound does not change any existing result; the cost near the grid limit is left open. `LayoutOptimizer::solve_active_set()` gives up after eight iterations per constraint and variable, 64 at least, and `solve()` returns `false`; `ComplexLayouter::layout_elements()` then keeps the weighted distribution it computed before, as for every failed solve (the fallback of the proposed strategy existed already). Premises settled: values that are not numbers keep the loop running, since neither exit condition can compare equal (shown by the test on the optimizer itself; through the layout API the sizes are normalized before they reach it); a cycle of the fuzzy comparisons is neither shown nor excluded, and the bound makes it harmless as well. Measured with a temporary counter over the whole test suite including the fuzz corpora: 31 solves, five iterations at most, with up to 13 constraints and 7 variables, so less than one iteration per constraint; the bound is far above that and the results are unchanged (1419 tests pass). Not changed: the last pivot in `solve_equations()` stays unchecked (no test and no corpus entry reaches a zero there, so a check could not be tested; whatever NaN it produces now ends at the bound as a failed solve), and the cubic cost for grids with spans near 1,024 rows or columns, which the bound does not limit because it grows with the constraints: that needs a measurement and a decision on an acceptable layout time. Test: `LayoutOptimizerTest.ASolveThatDoesNotConvergeGivesUp` (without the fix: the test never returns, killed by `timeout` after 20 s).
  - **Fix:** PR #489: measured: 512 columns with spans did not finish within 50 s. The subproblems are solved as a banded system; 1,024 columns take about 1.2 s at worst (test `LayouterTest.ComplexLayouterLaysOutHundredsOfElementsWithSpans`).
  - The active-set loop has no iteration cap (exits at `:601`, `:622`, `:639`; last pivot unchecked at `:252`), and for grids with spans the solver uses dense structures with cubic steps.
    - Missing premise: whether fuzzy comparisons can cycle between dropping and re-adding a constraint, whether intermediate values can become NaN, and what cost is acceptable near the grid limit of 1,024 rows or columns.
    - Missing evidence: a termination argument or a measurement; `./libngui/libngui/layout/complex_layouter.cpp:289-294` says neither tests nor corpus reach a solver failure, and the fuzz target uses at most eight elements.
    - Potential impact if confirmed: hang of the window thread; long layout times for large grids
  - Fix strategy: Bound the iterations and fall back to the simple distribution when the bound is hit.

- [x] 80. [./libngui/libngui/layout/collapsing_layouter.cpp:147] {Potential: High} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: reachable through the public interface, fixed. The missing premise holds for an application's own layout item: an `AbstractLayoutItem` whose minimum and maximum height are unset but which has a height for its width gives its grid row no vertical constraint until the heights for the width add one (the report found no such item among the library's own). `CollapsingLayouter::ProxyLayoutInfo::layout_target()` now creates the info of the wrapped layouter from the layouter that fills it, each time it is laid out, and `create_layout_info()` no longer creates it (second alternative of the proposed strategy: re-create it when the inner layouter may have changed; doing it at every layout needs no bookkeeping about which layouter an info belongs to and costs one small allocation per layout). Test: `GridLayoutTest.AHeightForWidthItemWithoutAHeightOfItsOwnIsLaidOut` (without the fix: UBSan "reference binding to null pointer of type LayoutInfo").
  - The layout info is created before the height-for-width constraints are added (`./libngui/libngui/layout/two_dimensional_layout.cpp:626-634`); a constraint that makes an invalid element valid replaces the inner layouter (`./libngui/libngui/layout/collapsing_layouter.cpp:147-149`), which is then laid out into the old inner info (`:201`, `./libngui/libngui/layout/simple_layouter.cpp:170`, `./libngui/libngui/layout/complex_layouter.cpp:266`).
    - Missing premise: a reachable case in which a row has no vertical constraint but gets a height-for-width one; not shown with the library's own items.
    - Missing evidence: such an item, or a statement that minimum and maximum height are never both unset.
    - Potential impact if confirmed: null dereference or out-of-bounds write
  - Fix strategy: Create the info after all constraints are known, or re-create it when the inner layouter changes.

- [x] 81. [./libngui/libngui/platform/sdl3/accesskit_bridge.cpp:218] {Potential: High} {Confidence: low} {Open question} {error handling}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the bridge makes the value and the lengths consistent before AccessKit sees them. `make_node()` builds the text of a text run once (`run_text()`): the value becomes well-formed UTF-8 without a NUL, which is what AccessKit's C bindings make of it anyway, and the node's character lengths are used only if they describe exactly that value (`describes()`: none empty, each ending at a code point, all of them the value); otherwise the lengths are one per code point, and positions, widths and word starts, which count the node's characters, are set only if they count the same characters (`set_text_runs()`). A node with character lengths is treated as a text run whatever its role says. AccessKit's consumer panics on lengths that do not fit the value, which ends the process, so the robust form is cheap and needs no new API. Test `AccessKitBridgeTest.ATextRunsLengthsDescribeTheValueAccessKitGets` (without the fix: the value `a\xFFb` reaches AccessKit as "a�b" with the lengths [1, 1, 1] for a character of three bytes).
  - The text value is handed over as a C string and converted lossily by the bindings, while the character lengths (`:269-270`) describe the original bytes; an embedded NUL shortens the value, invalid UTF-8 lengthens it, and finding 55 caps a length. The code notes that AccessKit panics on inconsistent text-run data (`:214-215`).
    - Missing premise: whether a text view can hold such bytes when a screen reader reads it, and how the consumer crate reacts to a mismatch (its source is not on disk).
    - Missing evidence: the crate's behavior, or a test with such text under a screen reader.
    - Potential impact if confirmed: process abort on AccessKit's thread
  - Fix strategy: Build value and lengths from one validated copy of the text.

- [x] 82. [./libngui/libngui/widgets/text_field.cpp:698] {Potential: High} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by a documented rule (together with finding 14), not asserted. The rule is one comment hunk at `View::remove_child()` / `remove_self()` in `view.hpp`: a child a widget was given for a role (target of a ScrollView, label view of a GroupBox or Separator) may leave and the widget goes on without it; the parts a widget builds itself (scroll bars of a ScrollView, text view of a TextField or spinner, text fields of a ColorControl, views of a ColumnListView, menu bar of a MenuField) must stay its children, a programming error the widget does not check. The same is said at `ScrollView` (class comment, `scroll_bar()`) and `ColumnListView::scroll_view()`. No test (documentation). The assertion the report proposes is not added: there is no one place for it without a marker on View or an override in each of the five widget families of four agents.
  - Composite widgets keep raw pointers to children they build themselves and hand them out through accessors: `./libngui/libngui/widgets/text_field.hpp:102-104` (used at `./libngui/libngui/widgets/text_field.cpp:337`, `:698`), `./libngui/libngui/widgets/abstract_spinner.hpp:260-262`, `./libngui/libngui/widgets/color_control.hpp:239-241`, `./libngui/libngui/widgets/column_list_view.hpp:989-993`, `./libngui/libngui/widgets/menu_field.hpp:246-247`.
    - Missing premise: whether removing a built-in part through the generic child interface is a valid call (finding 14 covers the application-supplied children).
    - Missing evidence: a sentence in `./libngui/libngui/view.hpp` or the widget headers on built-in children.
    - Potential impact if confirmed: undefined behavior (use-after-free)
  - Fix strategy: State that built-in parts must stay, and assert it.

- [x] 83. [./libngui/libngui/view.cpp:1198] {Potential: Medium} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the library survives it; `make_focus()` is a virtual hook, and the check is one comparison. `View::make_focus(true)` watches its view (`details::ViewWatch`) across the old focus view's `make_focus(false)` and returns without taking the focus if the view left its window or was destroyed meanwhile, also if the hook put it back into a window. Test: `WindowTest.AFocusHookMayRemoveTheViewThatGainsTheFocus` (UBSan: member call on a null window pointer without the fix).
  - `View::make_focus(true)` calls the old focus view's `make_focus(false)` hook and then `window_->set_focus(this)` without checking that this view is still attached (`./libngui/libngui/view.cpp:1188-1202`).
    - Missing premise: whether an override of `make_focus(false)` that removes the view gaining the focus is a case the library must survive.
    - Missing evidence: a path through a library widget, or a test.
    - Potential impact if confirmed: null dereference, or a focus pointer to a view outside the window
  - Fix strategy: Re-read the window after the hook.

- [x] 84. [./libngui/libngui/widgets/list_view.cpp:1406] {Potential: Medium} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by a documented rule. `ListView::selection_changed()` and `ColumnListView::selection_changed()` state that the hook may change the list and (ListView) take it out of its window but must not destroy it, since the list sends its selection message and goes on after the hook; a list that is to go on a choice is ended from the handler of that message. Making the hook the last use would touch some 25 call sites in three classes. Test `ListViewTest.TheSelectionHookMayTakeTheListOutOfItsWindow` covers the allowed half (`remove_self()` in the hook: message still sent once, press over); it fails without the fix of finding 40 (the selection follows the mouse after the list left).
  - After `selection_changed()`, the list reads its message (`:1406-1407`) and continues (`:379`); `./libngui/libngui/widgets/column_list_view.cpp:2099-2108` likewise.
    - Missing premise: whether a selection hook may end the list itself (a popup list that closes on selection); `./libngui/libngui/widgets/list_view.hpp:352-355` allows it to "change the list" only.
    - Missing evidence: a decision, and a test with `remove_self()` in the hook.
    - Potential impact if confirmed: undefined behavior (use-after-free)
  - Fix strategy: Decide the rule; if allowed, make the hook the last use of the object.

- [x] 85. [./libngui/libngui/widgets/list_view.cpp:119] {Potential: Medium} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by a documented rule. The drawing and measuring hooks state that they run while the list walks its items, rows or columns and must not add, remove or move them: `ListItem::draw_item()` and `update()`, `ListView::draw_item()`, `OutlineListView::draw_latch()`, `Column::draw_title()` and `draw_field()`, `ColumnListView::draw_latch()` and `draw_row_background()`. No test (documentation). The shape iterator is made robust instead: `ShapeIterator::iterate()` (`libngui/libngui/gfx/shape.cpp`) walks through the file-local `Walk`, which reads the steps and points from the shape anew after every hook, never past what it holds, and ends the walk when the counts of steps or points are no longer those it began with (`walk_step()`, `walk_arcs()`; marked `NewGUI:` as a deviation from Haiku's code); for an unchanged shape the hooks come as before. `ShapeIterator::iterate()` in `gfx/shape.hpp` says that a hook that changes the shape ends the walk. Test: `ShapeEdgesTest.AHookThatChangesTheShapeEndsTheWalk` (without the change: heap-use-after-free under AddressSanitizer).
  - Six loops hold a count, iterator or pointer across a virtual draw or update hook (`./libngui/libngui/widgets/list_view.cpp:119-143`, `:623-626`, `./libngui/libngui/widgets/column_list_view_views.cpp:107-143`, `:417-456`, `./libngui/libngui/widgets/outline_list_view.cpp:636-653`, `:935-937`); `./libngui/libngui/gfx/shape.cpp:175-210` iterates a shape across its iterator's hooks in the same way.
    - Missing premise: whether a draw or update hook may change the container it is called for.
    - Missing evidence: a rule in the headers.
    - Potential impact if confirmed: out-of-bounds access or use-after-free
  - Fix strategy: Document that these hooks must not change the container, or re-validate per step.

- [x] 86. [./libngui/libngui/print/skia_print_service.cpp:202] {Potential: Medium} {Confidence: medium} {Open question} {correctness}
  - **Fix (partly):** PR #464 (`fix/defects-2026-12-19b`): Question decided: a refused job or export leaves the target as it was; the failure of the write itself is left open. `SkiaPrintService::print()` renders the document into memory and opens (and truncates) the file only after every page was drawn and the document closed, and `PdfExportBackend::write()` renders into a stream of its own and copies it to the caller's stream on success, so a job or export refused while it is drawn destroys no earlier document; `skia_print_service.hpp` and `gfx/pdf_document.hpp` say so. Deviation from "temporary file and replace": a temporary file next to the target changes what a program sees in the directory and what happens to links and permissions, which is a behavior decision; rendering first covers the refusals the report names without it. Still open: a write that fails midway (a full disk) leaves a partial file. Tests `SkiaPrintTest.ARefusedJobLeavesTheFileAsItWas` (without the fix: the file holds the start of a PDF instead of the earlier document) and `PdfDocumentTest.ARefusedExportWritesNothing` (without the fix: the stream holds "before%PDF-1.4…").
  - **Fix:** PR #488: the document goes to a new file beside the target, which then takes its place (test `SkiaPrintTest.AWriteThatFailsLeavesTheFileAsItWas`).
  - A refused print to a file truncates the target before the pages are drawn (`:202`, `:210-211`); a failed PDF export still writes a document through the destructor (`./libngui/libngui/gfx/skia/pdf_document.cpp:217-225`, `:81`, `:150-151`).
    - Missing premise: the documented state of the target after a refused call; `./libngui/libngui/print/skia_print_service.hpp:79-88` names the errors only.
    - Missing evidence: a statement of the expected file state; `./libngui/tests/skia/skia_print_test.cpp:458` does not assert it.
    - Potential impact if confirmed: an existing file is replaced by an empty or blank document although the call failed
  - Fix strategy: Write to a temporary file and replace the target on success.

- [x] 87. [./libngui/libngui/window.cpp:3863] {Potential: Medium} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: masked. Rule T5 and the recording tests keep out of a recording what a private view can take for typed text; a private view that listens with `EventMask::keyboard` gets the same characters as the focus view. `details::WindowAccess::masks_input()` asks every receiver of a key, as `Window::key_to_views()` hands it out: the focus view, the view that captures the keys while the buttons are down (`set_mouse_event_mask()`) and the key listeners (`set_event_mask()`), each with the views it is in (`View::is_input_private()`, a text view that hides typing). `View::set_input_private()` documents it. Consequence: while a private view listens, the typing into any view of that window is recorded and replayed as bullets. Test: `RecordingTest.TypingThatAPrivateViewHearsIsMaskedToo` in `libngui/libngui/remote/recording.test.cpp` (the keys were recorded unmasked, as "a" and "b", without the fix).
  - Recording masks input by the focus view (`:3863-3875`), while keys also go to key listeners (`:3449-3474`).
    - Missing premise: whether a key that a private view receives as a listener, not as the focus, must be masked (`./libngui/libngui/view.hpp:796-799`, `./docs/adr/084-record-and-replay.md:35`).
    - Missing evidence: a rule for listeners in the decision record.
    - Potential impact if confirmed: typed characters of a private view in a recording
  - Fix strategy: Mask when any receiver of the key is private.

- [x] 88. [./libngui/libngui/widgets/text_input.cpp:49] {Potential: Medium} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the guard applies before the key handling of the text field and to the word shortcuts. The missing premise (whether an input method delivers these keys while it composes) cannot be settled without a desktop session, but the code already relies on the answer: `TextView::key_down()` leaves every control key alone while a composition is active, and ADR-077 records that as the rule. `TextInput::key_down()` now passes every key to `TextView::key_down()` while the view composes (the new private `TextView::is_composing()`, which `details::TextInput` reads as a friend; no new public or protected name), so Enter no longer invokes the field with uncommitted text and Tab no longer leaves it. The second half of the question holds only for one route: plain Backspace and Delete are stopped by the guard in `key_down()`, but with Command or Option they arrive as the shortcuts' message, and `on_remove_word()` now returns while the view composes. If an input method never delivers these keys, both changes are without effect. Tests: `TextViewTest.ATextFieldLeavesEnterToAnInputMethodThatComposes` (failed expectation without the change: the selection was 0 to 4, all of the text, instead of the caret at 4), `TextViewKeysTest. WordShortcutsAreLeftToAnInputMethodThatComposes` ("alpha beta" instead of "alpha xybeta": the shortcut deleted the composed text under the composition). The field of a spinner, which takes Enter, Space, Tab and the arrows before its text view, follows with the same guard (`AbstractSpinner::Field::key_down()`); test `SpinnerTest.StepKeysAreLeftToAnInputMethodThatComposes` (without the guard the value stepped to 2 while the input method composed).
  - Enter and Tab are handled before the composition guard (`:49-69`; the guard is in `./libngui/libngui/widgets/text_view.cpp:889-894`), and Backspace and Delete erase without ending the composition (`./libngui/libngui/widgets/text_view.cpp:2800`, `:3083`).
    - Missing premise: whether an input method delivers these keys to the view while a composition is active.
    - Missing evidence: a run with a real input method; `./docs/adr/077-clipboard-and-ime.md:57` says this was not tried.
    - Potential impact if confirmed: a field invoked or left with uncommitted text; inconsistent composition state
  - Fix strategy: Apply the guard before any key handling in the derived inputs.

- [x] 89. [./libngui/libngui/looper.cpp:223] {Potential: Medium} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the internal quit must not pass the filters; fixed. Scripting messages keep passing them (left as designed). `Looper::dispatch()` takes the internal quit message of the application's end (ADR-004) to the looper itself before the common filters and the looper's own filters run, so that no filter can swallow or retarget it; it still goes through the virtual `dispatch_message()`, so that a window quits as before. The class description of `Looper` states the rule. Scripting messages still pass the filters before their specifiers are resolved; that is a design matter (a filter may legitimately refuse scripting) and was not changed. Test: `LooperTest.TheQuitOfTheApplicationsEndPassesNoFilter` (without the fix: the filters see the quit message and the looper does not end within the wait).
  - The internal quit message and scripting messages pass the application's filters and the virtual dispatch before they are resolved (`:223-227`, `:266-268`, `:369`; `./libngui/libngui/application.cpp:543`; `./libngui/libngui/looper_port.cpp:457`).
    - Missing premise: whether a filter may swallow or retarget them.
    - Missing evidence: a rule in `./libngui/libngui/looper.hpp`; `./docs/adr/004-application-ends-all-looper-threads.md` does not name filters.
    - Potential impact if confirmed: a looper that cannot be quit; a ten-second wait at shutdown
  - Fix strategy: Handle the internal quit before the filters.

- [x] 90. [./libngui/libngui/widgets/tool_tip.cpp:238] {Potential: Medium} {Confidence: low} {Open question} {concurrency}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: sharing a tool tip between windows is supported; the two members are guarded. one mutex in `tool_tip.cpp` guards `ToolTip::shown_in_` and `ToolTip::owned_view_` where a popup takes the tip (`ToolTipPopup::show()`), gives it back (`ToolTipPopup::close()`) and where `ToolTip::content_changed()` reads the popup; it is never held while a hook or a view is called. The class description of `ToolTip` says that views of several windows may share a tooltip and that only one window shows it at a time. No test: the race cannot be hit deterministically, and there is no thread sanitizer preset.
  - One `ToolTip` shared by views of different windows: `shown_in_` and `owned_view_` are read (`:239-249`) and written (`:281-284`) without synchronization, and windows run on their own threads.
    - Missing premise: whether sharing a tip across windows is supported (`./libngui/libngui/widgets/tool_tip.hpp:40-43`, "shown in one window at a time").
    - Missing evidence: a statement in the header.
    - Potential impact if confirmed: data race on a `std::unique_ptr` and a raw pointer
  - Fix strategy: Rule it out in the header, or guard the two members.

- [x] 91. [./libngui/libngui/platform/sdl3/sdl_platform.cpp:2256] {Potential: Medium} {Confidence: low} {Open question} {lifetime & memory}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: confirmed, the text of an event can be freed before it is translated. `SdlPlatform::process_events()` copies the string of each text and drop event while it polls (`details::own_event_string()`, new: `SDL_EVENT_TEXT_EDITING`, `SDL_EVENT_TEXT_INPUT` and the `SDL_EVENT_DROP_*` events) into a `std::deque<std::string>` that lives until the events are translated. SDL frees the strings of its events the next time it pumps events, and `run_work()` runs between polling and translating; work queued for the main thread that pumps (a nested dialog, a clipboard wait) left the batch pointing at freed memory. Tests `SdlEventsTest.AnEventsTextIsCopiedForLater` (unit test of the new function) and `SdlWindowTest.TypedTextOutlivesTheWorkThatRunsBeforeItIsDelivered`, which overwrites the event's text from queued work (without the fix: the view gets "LATER" instead of "first").
  - SDL's temporary event memory (`text.text`, `drop.data`, `./libngui/libngui/platform/sdl3/sdl_events.cpp:308`) is read after queued work ran (`:2256-2270`).
    - Missing premise: whether a task given to the main thread may pump SDL events, which frees that memory.
    - Missing evidence: a rule for such tasks; no path was found today.
    - Potential impact if confirmed: use-after-free read
  - Fix strategy: Copy the event data before the queue runs.

- [x] 92. [./libngui/libngui/gfx/color_conversion.cpp:581] {Potential: Medium} {Confidence: low} {Open question} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: robust (a bitmap may import its own pixels). The two overloads of `Bitmap::import_bits()` for raw data (`libngui/libngui/gfx/bitmap.cpp`) copy a source that shares bytes with the bitmap's own bits first (`shares_bytes()`), so importing from the bitmap itself or from a part of its `bits()` moves the content in place; the header says that the data may be the bitmap's own. Test: `BitmapTest.ABitmapImportsFromItsOwnPixels` (without the change: memcpy-param-overlap under AddressSanitizer).
  - A bitmap that imports its own pixels reaches `memcpy` with overlapping ranges (`:581-582` through `./libngui/libngui/gfx/bitmap.cpp:227-251`).
    - Missing premise: whether importing from the bitmap's own buffer is a valid call; `./libngui/libngui/gfx/bitmap.hpp:172-191` is silent.
    - Missing evidence: a sentence in the header.
    - Potential impact if confirmed: undefined behavior; corrupted pixels
  - Fix strategy: Rule it out, or copy with overlap semantics.

- [x] 93. [./libngui/libngui/widgets/channel_slider.cpp:319] {Potential: Medium} {Confidence: low} {Open question} {undefined behavior}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: a subclass may raise `max_channel_count()` above 32 (it is virtual and the header rules nothing out), so the finding is confirmed and fixed. The flags that say which channel a key, an accessible action or a drag changed are made for as many channels as the sliders have (`only_changed()`, a `std::valarray<bool>` handed to `invoke_channel()` through `as_mask()`), in `ChannelSlider::key_down()`, `perform_accessible_item_action()` and `finish_change()`, instead of arrays of 32 entries indexed with `at()`. `channel_slider.hpp` says that a subclass may return another number from `max_channel_count()`. Test: `ChannelSliderTest.ASubclassMayHaveMoreThanThirtyTwoChannels` (without the fix: `std::out_of_range`, "array::at: __n (which is 35) >= _Nm (which is 32)", thrown through the accessible action).
  - `ChannelSlider` keeps per-channel flags in arrays of 32 entries (`:319-320`, `:614-619`, `:637-642`).
    - Missing premise: whether a subclass may raise `max_channel_count()` above 32.
    - Missing evidence: a limit in `./libngui/libngui/widgets/channel_slider.hpp`.
    - Potential impact if confirmed: out-of-bounds access
  - Fix strategy: Size the flags by the channel count.

- [x] 94. [./libngui/libngui/text/font_text_system.cpp:521] {Potential: Medium} {Confidence: low} {Open question} {performance}
  - **Decided (2026-12-22, PR #482):** measured and left as it is, see question 36 of `DEFECT_ANALYSIS-2026-12-21T19-00-10.md`.
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. Read at the code: `FontTextSystem` asks the `FontSource` once per distinct code point no font has, and caches the answer per (font, code point) in `fallbacks_` (`libngui/libngui/text/font_text_system.cpp`, around lines 617-638); with fontconfig each such question is one font-sort query (`fontconfig_source.cpp`). Whether that is slow enough to matter needs a measurement of the query on real systems and of the number of distinct missing code points in real text (the bench feature would be the place); a cache per script or per query result changes which font a code point gets when fonts cover a script only in part, so it is a decision, not a cheap change. Nothing changed.
  - One font-sort query per distinct missing code point (`:521-552`; `./libngui/libngui/text/fontconfig_source.cpp:188`, `:215`).
    - Missing premise: the cost of such a query on the user's systems and how many distinct missing code points real text has.
    - Missing evidence: a measurement.
    - Potential impact if confirmed: long first layout of text in scripts the bundled fonts lack
  - Fix strategy: Cache the result per script or per query.

The following open questions have a potential severity of Low. Fields are condensed.

- [x] 95. [./libngui/libngui/look/haiku/haiku_control_look.cpp:2114] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: robust. The six dot loops of `draw_splitter()` in `look/haiku/haiku_control_look.cpp`, `look/be/be_control_look.cpp` and `look/flat/flat_control_look.cpp` also end when adding 1 did not move the position (`while (dot.y <= stop.y && dot.y > drawn)`), which happens from 2^24 on; marked `NewGUI:` (ADR-012). Deviation from the proposed strategy: the float position is kept and not replaced by an integer count, because a start plus a count rounds differently from repeated additions for fractional positions and could move dots in snapshots; below 2^24 every dot is where it was. Test: `PortedLookPathsTest.ASplitterBeyondTheWholeNumbersOfAFloatEnds` (without the change: the call did not return; stopped by `timeout` after 5 s).
  - Splitter dots are drawn with float loops of the form "while position ≤ stop, add 1" (also `:2157`; `./libngui/libngui/look/be/be_control_look.cpp:2041`, `:2085`; `./libngui/libngui/look/flat/flat_control_look.cpp:1205`, `:1248`).
    - Missing premise: whether a splitter of 2^24 pixels or more can occur.
    - Missing evidence: a size limit for views.
    - Potential impact if confirmed: endless loop
  - Fix strategy: Count the dots with an integer.

- [x] 96. [./libngui/libngui/locale/formats.cpp:204] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the POSIX side replaces what is no UTF-8, so the formats always give well-formed text. The POSIX `SystemLocale::text()` and `SystemLocale::format()` in `locale/formats.cpp` pass what the C library gives through `well_formed_utf8()`; a named locale is still asked for in its UTF-8 form first, so only the user's own locale in another encoding (ISO 8859-1, say) is affected, whose bytes went on as if they were UTF-8. The sizes of digit groups (`info()` for `__GROUPING`) are numbers and stay raw. Replacing was chosen over converting: a conversion needs iconv and the locale's codeset, and over refusing: the functions return text, not errors. Test `FormatsTest.ALocaleInAnotherEncodingStillGivesUtf8` (without the fix: the month name and the separators are not well-formed; skipped where the system has no German or French locale in another encoding, which is the case on this machine and in the containers — it was run with `LOCPATH` pointing at locales compiled with localedef). The public headers `number_format.hpp` and `date_format.hpp` were not changed; one sentence there ("text is always well-formed UTF-8") would fit.
  - Strings from the C locale are passed on as UTF-8.
    - Missing premise: whether a non-UTF-8 locale is supported.
    - Missing evidence: a statement on supported locales.
    - Potential impact if confirmed: invalid UTF-8 in formatted numbers and dates
  - Fix strategy: Convert or refuse.

- [x] 97. [./libngui/libngui/print/print_panels.cpp:329] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: copies are clamped to 1…9999. `print::details::max_copies` (9999, CUPS' default `MaxCopies` and the value `gdi_printers.cpp` already clamps to) bounds the copies in `normalized()` of `print_job.cpp` (so `PrintJob::set_settings()` and every getter), in the print panel and in `cups_printers.cpp`, which a program can reach without a `PrintJob`; `print_job.hpp` documents the range at the field and at `set_settings()`. Tests `PrintJobTest.CopiesStayWithinWhatAPrinterTakes` (without the fix: 1,000,000 and 2,147,483,647 copies are kept) and `SkiaPrintTest.CupsGetsNoMoreCopiesThanItTakes` against the fake CUPS (without the fix: `copies=2000000000` reaches CUPS).
  - The number of copies is not bounded.
    - Missing premise: the intended maximum.
    - Missing evidence: a limit in the print job's documentation.
    - Potential impact if confirmed: a print job of absurd size
  - Fix strategy: Clamp to a documented maximum.

- [x] 98. [./libngui/libngui/gfx/blend2d/blend2d_backend.cpp:474] {Potential: Low} {Confidence: low} {Open question} {performance}
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. `DisplayList::max_drawn_op_count` is documented (`libngui/libngui/gfx/display_list.hpp`, around lines 369-380 and 443) as the bound of what drawing a list walks through, counted additively: operations with their items and the parts of their clips. The Blend2D backend draws the operations inside a clip once per box of the clip region (`blend2d_backend.cpp:474-481`) and nested lists multiply their boxes, so its work is the product, not the sum; the Skia backend clips once with a region or path. Counting the passes as a product would change which serialized lists `deserialize()` accepts (lists from outside that pass today would be refused), which is a decision about the format's limits; the alternative that keeps the limit is to draw a clip of many boxes in Blend2D through a mask instead of per box. Recommendation: decide whether the budget is a promise about backend work; if yes, change the Blend2D clipping rather than the count. Nothing changed (Skia code untouched, the `skia` preset was not configured).
  - **Decided (2026-12-22):** Deliberately left as it is, by the maintainer: the budget bounds what a list holds, not the work of a backend; counting passes as a product would refuse lists that are accepted today.
  - Clip passes repeat drawing (`:474-481`, `:208-221`) beyond the operation budget that the display list checks (`./libngui/libngui/gfx/display_list.cpp:629-637`).
    - Missing premise: whether the budget is meant to bound the backend's work.
    - Missing evidence: the budget's purpose.
    - Potential impact if confirmed: more work per frame than the budget allows
  - Fix strategy: Count the passes against the budget.

- [x] 99. [./libngui/libngui/gfx/display_list.cpp:811] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: robust (the image is held when it is recorded). `DisplayListBuilder::draw_image()` (`libngui/libngui/gfx/display_list_builder.cpp`) retains the image in the `ImageRegistry` at its first use in the list, and `finish()` no longer retains the images at the end (deserialization still does, in `display_list.cpp`); a canvas that is never finished gives the reference back with its list. `Canvas::draw_image()` in `gfx/canvas.hpp` says that the image is held from the call on. Test: `ImageRegistryTest.ACanvasHoldsAnImageFromTheDrawOn` (without the change: the reference count is empty instead of 1 while recording and after `finish()`).
  - An image is dropped from the list when its bitmap is gone before `Canvas::finish()` (`:811-820`).
    - Missing premise: whether callers must keep the bitmap until then; `./libngui/libngui/gfx/canvas.hpp:176-183` does not say so at the call.
    - Missing evidence: a sentence at `draw_image()`.
    - Potential impact if confirmed: a missing image without an error
  - Fix strategy: Document the lifetime, or hold the image when it is recorded.

- [x] 100. [./libngui/libngui/gfx/blend2d/blend2d_backend.cpp:768] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. Confirmed as described: the Blend2D backend rounds the source rectangle of `draw_image` to whole pixels (`std::lround` into a `BLRectI`, `blend2d_backend.cpp:768-771`), the Skia backend draws the fractional rectangle with `kStrict_SrcRectConstraint` (`skia_backend.cpp:796-798`). The specification says only "section src ... in image pixels" and gives no rule for fractions. Aligning them needs the rule first (round as Blend2D does, or sample fractions as Skia does, which Blend2D can only do through a pattern with a matrix) and changes pixels of one backend; no guess made, nothing changed.
  - **Fix:** PR #491 (`refactor/area-order-and-findings`): Decided: the rule of Skia for both. A source rectangle may begin and end between pixels, which are sampled; what lies outside the image is not drawn, and the destination shrinks accordingly (specification 6.1). Blend2D draws such a part with a pattern; whole pixels are drawn as before. Test, the same for both backends: `PartsOfAnImageMayBeginBetweenPixels`. The SVG export still rounds to whole pixels, as 19.3 now says.
  - The source rectangle of `draw_image` is rounded differently by the two backends (`:768-774`; `./libngui/libngui/gfx/skia/skia_backend.cpp:796-798`).
    - Missing premise: the intended rounding.
    - Missing evidence: a rule for fractional source rectangles.
    - Potential impact if confirmed: one-pixel differences between backends
  - Fix strategy: Decide and align.

- [x] 101. [./libngui/libngui/widgets/text_view.cpp:1070] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the composition ends, its text stays. `make_editable(false)` calls `cancel_input_method()` first. A read-only view drops the input method's messages (`on_input_method_event()`), so an active composition could neither change nor end; its text stayed marked as composed, and once the view was editable again the next message of the input method deleted it. The composed text stays, as at every other place that cancels a composition (a click, the loss of the focus, an insertion, a deletion); since the fix of finding 27 it holds nothing the user could not have typed. The header states the rule at `make_editable()`. Test `TextViewTest.AViewMadeReadOnlyEndsTheComposition` (failed expectation without the change: "abcd" instead of "abxycd" after the later stop).
  - `make_editable(false)` during a composition (`:1070-1072`, `:2207-2238`).
    - Missing premise: the intended fate of the composed text.
    - Missing evidence: a rule in `./libngui/libngui/widgets/text_view.hpp`.
    - Potential impact if confirmed: composed text in a read-only view
  - Fix strategy: End the composition first.

- [x] 102. [./libngui/libngui/widgets/text_view.cpp:999] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: Copy and Cut without a selection do nothing. `TextView::copy()`, `cut()` and `clear()` return when the selection is empty. The header said nothing about the case; emptying the clipboard was inherited from Haiku, not chosen, and the common toolkits (GTK, Qt, the Windows edit control) leave the clipboard alone. `cut()` and `clear()` of nothing also replaced the recorded undo step with an empty one, which is the same defect one step further and is closed with it. The header states the rule at all three functions. Test `TextViewApiTest.CopyAndCutWithoutASelectionChangeNothing` (failed expectations without the change: the clipboard held "" instead of "keep" after the copy and after the cut, and the text after `undo()` was "cdef" instead of "abcdef", because the empty cut had replaced the recorded step).
  - Copy or Cut with an empty selection clears the clipboard (`:999-1002`, `:1310-1324`).
    - Missing premise: whether that is intended.
    - Missing evidence: a sentence in the header.
    - Potential impact if confirmed: the user loses the clipboard content
  - Fix strategy: Do nothing without a selection.

- [x] 103. [./libngui/libngui/handler.cpp:32] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. The premise holds (a 32-bit atomic counter in `handler.cpp`; after 2^32 handlers in one process run a token repeats, and the value 0, which means "the preferred handler", is handed out too). Neither proposed strategy is cheap: 64-bit tokens change `Handler::token_`, `Messenger::token_`, the delivery record of the looper port and about ten uses in `window.cpp` (shortcut targets, accessibility ids, popup lookups); skipping tokens in use needs a process-wide registry of live tokens. At 1000 handlers per second the counter wraps after 49 days. Recommended: a separate change to 64-bit tokens after this pull request, or a sentence in `handler.hpp` that rules 2^32 handlers per process run out of scope.
  - **Fix:** PR #486: tokens have 64 bits; all tests pass with the counter crossing 2^32.
  - Handler tokens come from a 32-bit counter (`:32-35`; `./libngui/libngui/looper.cpp:243-245`).
    - Missing premise: whether 2^32 handlers in one process run are in scope.
    - Missing evidence: a statement on reuse.
    - Potential impact if confirmed: a message delivered to a later handler with the same token
  - Fix strategy: Use 64 bits or skip tokens in use.

- [x] 104. [./libngui/libngui/text/fontconfig_source.cpp:309] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. `fontconfig_source.cpp:309-314` masks the instance out of the font index (the upper 16 bits name an instance of a variable font), so every named instance of a variable font file arrives as the same face 0 of that file with the family and style fontconfig gives for the instance. Whether the style list should show one entry per file, one per named instance (which needs the instance applied when the font is opened, in HarfBuzz and FreeType), or the default instance only is the mapping decision the report asks for; nothing changed.
  - **Status (2026-12-22):** Still open, and visible with Ubuntu's own fonts: fontconfig lists each named instance of a variable font as a style, and NewGUI opens every one of them as the default instance.
  - **Fix (partly):** PR #485: under fontconfig each named instance is opened as itself (test `FontconfigSourceTest.TheInstancesOfAVariableFontAreFontsOfTheirOwn`); Blend2D draws the default one. Open: DirectWrite and CoreText, whose instances still share one file and index.
  - **Fix:** PR #499 (`feature/variable-fonts-native`): DirectWrite (Windows 10 1803 and later) and CoreText tell the values of a font's axes; `details::find_named_instance()` finds the named instance of the file with them. Tests: `NamedInstancesTest`, `DirectWriteSourceTest.TheInstancesOfAVariableFontAreFontsOfTheirOwn`, `CoreTextSourceTest.TheInstancesOfAVariableFontAreFontsOfTheirOwn`.
  - Variable fonts in the system list (`:309-314`; `./libngui/libngui/text/font_text_system.cpp:688-693`).
    - Missing premise: how one file with several instances must appear in the style list.
    - Missing evidence: the intended mapping.
    - Potential impact if confirmed: styles missing or doubled
  - Fix strategy: Decide the mapping.

- [x] 105. [./libngui/libngui/text/font.cpp:83] {Potential: Low} {Confidence: low} {Open question} {performance}
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. `Font::of_role()` (`libngui/libngui/text/font.cpp:83`) walks a copy of `text.styles()` per call, and `styles()` returns the list by value through a virtual function, so sharing the list is a change of the `TextSystem` interface or a cache with an invalidation rule for loaded and removed fonts. Whether the copy matters in a window with many views needs a measurement (the bench feature); nothing changed.
  - **Fix:** PR #486: `TextSystem::style_of()` finds the entry without a copy; with 498 styles about 10 us before, 0.03 us now.
  - `Font::of_role()` copies the whole style list per call (`./libngui/libngui/view.cpp:876` calls it per view).
    - Missing premise: the cost in a window with many views.
    - Missing evidence: a measurement.
    - Potential impact if confirmed: avoidable work per view
  - Fix strategy: Share the list.

- [x] 106. [./libngui/libngui/text/text_layout.cpp:522] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: robust at the places the library indexes, and the trust documented. `TextLayout::layout()` fits the answer of `TextSystem::boundaries()` to the text (`fit_boundaries()` in `libngui/libngui/text/text_layout.cpp`: an answer of another length is cut or filled with offsets that are no boundary and gets the boundary at both ends; an answer of the right length is taken as it is); `TextLayout::order_runs()` uses the visual runs only if all of them lie in the line, else the line stays one left-to-right run; `TextLayout::measure()` places bidirectional carets only if the line has a cluster; `TextSystem::carets_of()` (`text_system.cpp`) takes the carets from the clusters only if every glyph has a cluster and a position, else it measures as for a shape without clusters. The class comment of `TextSystem` says that an application's implementation is the program's own code, used as documented, and what happens to answers of another shape. Tests: `TextLayoutTest.BoundariesOfAnotherLengthAreCutOrFilled` (without the change: heap-buffer-overflow under AddressSanitizer), `TextLayoutTest.VisualRunsOutsideTheLineAreNotUsed` (without the change: the layout did not end; stopped by `timeout` after 120 s), `TextSystemEdgesTest.GlyphsWithoutAPositionEachAreMeasured` (without the change: heap-buffer-overflow in `place_cluster_carets()`).
  - Results of an application's own text system are indexed unchecked (`:522`, `:1067`, `:1090`, `:1169`; `./libngui/libngui/text/text_system.cpp:221`).
    - Missing premise: whether such a text system is trusted.
    - Missing evidence: a rule at the extension interface.
    - Potential impact if confirmed: out-of-bounds access with inconsistent results
  - Fix strategy: Validate at the boundary or document the trust.

- [x] 107. [./libngui/libngui/widgets/spinner.cpp:174] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: a single limit that passes the other one moves it along; it is not refused. `set_min_value()` and `set_max_value()` of `Spinner` and `DecimalSpinner` keep the pair ordered: a minimum above the maximum raises the maximum to it, a maximum below the minimum lowers the minimum. The rule of `set_range()` (assert and ignore) cannot be applied to a single limit without breaking correct programs: the first of two single calls that give a new range (from 0 .. 100, `set_min_value(200)` then `set_max_value(300)`) is a reversed pair for a moment and would assert, and the scripting properties "MinValue" and "MaxValue" bring such numbers from outside. With the other limit moved along that sequence gives the same range as before, without an inverted range in between; no signature changes. Both headers document the rule. Test: `SpinnerTest.ASingleLimitMovesTheOtherOneAlong` (without the fix: the ranges are 10 .. 5, 10 .. 4 and 0 .. -1).
  - The single-limit setters accept a minimum above the maximum (`:174-184`; `./libngui/libngui/widgets/decimal_spinner.cpp:236-246`); `./docs/adr/141-ranges.md` rules `set_range()` only.
    - Missing premise: the rule for single limits.
    - Missing evidence: an extension of the decision record.
    - Potential impact if confirmed: an inverted range
  - Fix strategy: Apply the range rule to the single setters.

- [x] 108. [./libngui/libngui/widgets/color_control.cpp:614] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the cell size has the domain 6 .. 1024 logical pixels, NaN keeps the size. `ColorControl::apply_cell_size()` keeps the scaled cell size between 6 and 1024, for `set_cell_size()` and the constructors, and `set_cell_size()` keeps the size for NaN (a control made with NaN gets the minimum). With 64 columns the largest control is 65536 pixels wide, so the preferred size stays finite. `color_control.hpp` documents the limits. Test: `ColorControlTest.ACellSizeHasAnUpperLimitAndNotANumberKeepsIt` (without the fix: infinity is stored and the preferred size is infinite; NaN falls back to 6 instead of keeping 8).
  - `set_cell_size()` accepts an infinite size (`:614-618`).
    - Missing premise: the domain of the cell size.
    - Missing evidence: a limit in the header.
    - Potential impact if confirmed: an infinite preferred size
  - Fix strategy: Clamp.

- [x] 109. [./libngui/libngui/window.cpp:594] {Potential: Low} {Confidence: low} {Open question} {error handling}
  - **Fix (partly):** PR #464 (`fix/defects-2026-12-19b`): Question decided in part: the fallback stays and the failure is reported on stderr; whether the application gets it through an API (a `Window::init_check()`, say) is left to the maintainer, since that would be new public API. `Window::Window()` and `Window::open_popup_surface()` no longer drop the error of `Platform::create_platform_window()`: the window goes on without a platform window as before (neither place can return an error), and the reason goes to stderr in the form `Application` uses for failures of its own constructor: `ngui: window "<title>": no platform window: <reason>` and `ngui: window "<title>": no platform window for a popup: <reason>`. The `Window` class documentation names it. Test: `WindowTest.APlatformWindowThatCannotBeMadeIsReported` (stderr was empty without the fix).
  - **Fix:** PR #491 (`refactor/area-order-and-findings`): The rest is decided: `Window::init_check()` gives the error of the platform window, from any thread; popups are not included. Test: `WindowTest.APlatformWindowThatCannotBeMadeIsReported`.
  - A failed creation of the platform window is dropped in the constructor (`:594-603`) and for popups (`:2422-2429`).
    - Missing premise: whether the silent fallback to a window without a platform (`./libngui/libngui/window.hpp:216-218`) is intended.
    - Missing evidence: a decision record.
    - Potential impact if confirmed: a window that can never be shown, without an error
  - Fix strategy: Make the failure visible to the application.

- [x] 110. [./libngui/libngui/widgets/alert.cpp:372] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: an alert that ends without a button pressed reports nothing; documented. both `Alert::go()` overloads document that an alert that ends without a button pressed (quit through its messenger, or with the application) reports nothing, as Haiku's asynchronous `Go()`. The robust variant ("no button" as -1) was not chosen: the callback and the invoker message are documented as "the pressed button's index, from 0", existing callers that treat every index other than the first as the second button would act on a button nobody pressed, and reporting at the alert's end needs an override of `quit()` or a destructor in the public header. Recommended, if a report is wanted: a maintainer decision on the value and a separate change. No test: documentation only.
  - An alert that ends without a button press reports nothing (`:372-399`, `:273`; `./libngui/libngui/widgets/alert.hpp:150`).
    - Missing premise: whether a waiting caller must always get an answer.
    - Missing evidence: a rule as for `PopUpMenu::go()`.
    - Potential impact if confirmed: a caller that never continues
  - Fix strategy: Report "no button" when the alert ends otherwise.

- [x] 111. [./libngui/libngui/widgets/tab_view.cpp:457] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: the user cannot select a disabled tab; the program can. `Tab::set_enabled(false)` now has one meaning on all three paths of the user: in `TabView::mouse_down()` a click on a disabled tab does nothing and the back and forward buttons go on to the next enabled tab (`enabled_tab_beside()`), in `TabView::key_down()` Enter and Space do not select a disabled focus tab, and assistive technology was refused already. The arrows still move the focus over a disabled tab, a tab stays selected when it is disabled, and `TabView::select()` called by the program shows the page as before. `tab_view.hpp` documents this at `Tab::set_enabled()`, `key_down()`, `mouse_down()` and `select()`. Test: `TabViewTest.TheUserCannotSelectADisabledTab` (without the fix: the click, the back button and Enter select the disabled tab).
  - Disabled tabs can be selected by mouse and keyboard (`:457-460`, `:487-493`), while accessibility refuses (`:1170-1172`).
    - Missing premise: the meaning of `Tab::set_enabled(false)` (`./libngui/libngui/widgets/tab_view.hpp:82-84`).
    - Missing evidence: a decision.
    - Potential impact if confirmed: a disabled page shown
  - Fix strategy: Decide and align the three paths.

- [x] 112. [./libngui/libngui/widgets/menu.cpp:432] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: a menu that changes while shown is laid out as a whole; fixed. `Menu::compute_column_layout()` always lays out all items from the first one, as the row layout does and as the comment in `Menu::compute_layout()` already said; it no longer continues from the frame of the item before the index, which holds the room for shortcuts and the submenu arrow already. Test: `MenuTrackingTest.ItemsAddedToAnOpenMenuAreLaidOutWithTheOthers` (without the fix: the open menu is 141 wide after an item was added and 114 when it is opened again).
  - An item added to a shown menu is laid out from the previous item's frame (`:432-435`, `:1117-1187`).
    - Missing premise: the expected layout of a menu that changes while shown.
    - Missing evidence: a documented expectation.
    - Potential impact if confirmed: cosmetic: widths grow, symbols shift until the menu is shown again
  - Fix strategy: Lay out the whole menu after a change.

- [x] 113. [./libngui/libngui/widgets/menu.cpp:1902] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question decided: a `Menu` as a plain view of a window is possible, and its items must not end other menus; fixed. `MenuTracking::choose()` (private interface) returns whether it took the item, and `MenuTracker::choose()` takes only an item of a menu this tracking has open (new `MenuTracker::has_open()`: the root or a shown menu opened from it); `Menu::perform_accessible_item_action()` returns `not_supported` ("the menu is not open") otherwise. Test: `MenuTrackingTest.AssistiveTechnologyClicksNoItemOutsideTheOpenMenus` (without the fix: the click on an item of a plain menu view succeeds and ends the open pop-up menu with that item).
  - The accessible item action checks "some menu is tracked", not "this menu is open" (`:1902-1906`; `./libngui/libngui/widgets/menu_tracker.cpp:378-388`; `./libngui/libngui/widgets/menu_bar.cpp:362-378`).
    - Missing premise: whether a `Menu` placed in a window as a plain view is an expected use.
    - Missing evidence: a statement in `./libngui/libngui/widgets/menu.hpp`.
    - Potential impact if confirmed: a popup ended with a foreign item
  - Fix strategy: Check the menu's own state.

- [x] 114. [./libngui/libngui/platform/sdl3/sdl_platform.cpp:2314] {Potential: Low} {Confidence: low} {Open question} {error handling}
  - **Decided (2026-12-22, PR #482):** ADR-151: allocation failure ends the program, and the C callbacks are `noexcept`.
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. The entry points exist as described (`sdl_platform.cpp:2314-2329`, `:2431`, `x11_drag_drop.cpp:1111`, `accesskit_bridge.cpp:592`, `:612`), and what can throw in them is `std::bad_alloc` only. Neither ADR-138 nor another document states the project's position on allocation failure, and the rest of the library does not handle it either, so a catch at these nine places alone would decide a policy (what a callback returns to SDL, X or AccessKit after a failed allocation) rather than fix a defect. Recommended: decide once whether `std::bad_alloc` ends the program (then mark these functions `noexcept`, which makes the end defined) or is reported, and apply it to all C boundaries in one change.
  - About nine C callback entry points run allocating C++ without a catch (`:2314-2329`, `:2431`; `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:1111`; `./libngui/libngui/platform/sdl3/accesskit_bridge.cpp:592`, `:612`; reached from `./libngui/libngui/widgets/file_panel.cpp:122-148`).
    - Missing premise: whether allocation failure is in scope.
    - Missing evidence: the project's position on `std::bad_alloc`.
    - Potential impact if confirmed: an exception through C frames
  - Fix strategy: Catch at the boundary.

- [x] 115. [./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:477] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Decided (2026-12-22, PR #482):** a silent peer is given up after 30 s, or 300 s once it has taken a drop, see question 37 of `DEFECT_ANALYSIS-2026-12-21T19-00-10.md`.
  - **Status:** PR #464 (`fix/defects-2026-12-19b`): Question left open. Confirmed at the code that a pending XDND transfer has no time limit (a peer that never answers keeps the drop feedback and the data), but a limit needs a timer on the platform's thread, a value, and a decision on what the target view hears when it runs out. That is a design, not a small robust form. Recommended: a limit of a few seconds per request, after which the drop ends as a leave (`msg_drag_exited` semantics), decided together with the same question for OLE and NSPasteboard.
  - The drag-and-drop protocol has no timeout for a peer that never answers (`:477-483`, `:957-963`, `:997-1000`, `:1244-1249`).
    - Missing premise: whether a time limit is required.
    - Missing evidence: the intended feedback while a drop is pending.
    - Potential impact if confirmed: stale drop feedback and retained data
  - Fix strategy: End a pending transfer after a limit.

- [x] 116. [./libngui/libngui/widgets/scroll_bar.cpp:1245] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by robust behavior. `ScrollBar::window_activated(false)` ends dragging and repeating, as a release does, so the bar does not depend on the platform delivering the release to a window that lost the activation. Test `ScrollBarTest.AHeldArrowStopsWhenTheWindowIsDeactivated`; without the fix failed expectations (the value rises from 5 to 9 in the inactive window and to 13 after reactivation).
  - A held arrow keeps stepping in a deactivated window (`:1245-1269`, `:702-705`, `:697-699`).
    - Missing premise: whether the platform always delivers the release to a window that lost activation.
    - Missing evidence: the platform's behavior.
    - Potential impact if confirmed: scrolling that does not stop
  - Fix strategy: Stop the repeater on deactivation.

- [x] 117. [./libngui/libngui/widgets/column_list_view_views.cpp:298] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by robust behavior. The items of the menu of columns carry the column pointer instead of its index; when the message arrives the pointer is only looked up among the list's columns, never followed otherwise, so a column moved meanwhile is still the one toggled and the item of a removed column does nothing. Test `ColumnListViewTest.TheMenuOfColumnsNamesColumnsNotPlaces`; without the fix failed expectation (Kind hidden instead of Size).
  - The column menu stores column indices (`:350-351`) and resolves them when an item is chosen (`:298`).
    - Missing premise: whether programs change columns while the popup is open.
    - Missing evidence: a rule.
    - Potential impact if confirmed: another column toggled
  - Fix strategy: Store the column, not its index.

- [x] 118. [./libngui/libngui/widgets/outline_list_view.cpp:367] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix:** PR #464 (`fix/defects-2026-12-19b`): Question settled by robust behavior. `OutlineListView::make_empty()` deselects once more, silently, what the hook selected on the first notice, clears both lists and then notifies last; `ListView::make_empty()` and `remove_items()` likewise notify once more at the end when the hook had selected an item that left (ADR-140: the notice comes last, on the final state). Tests `OutlineListViewTest.AHookThatSelectsWhileTheOutlineEmptiesSeesWholeLists` (without the fix the hook sees three visible items beside an empty full list) and `ListViewTest.ItemsTheHookSelectsWhileTheyLeaveAreNotifiedLast` (without the fix the last notice is missing).
  - If the hook called while the list is emptied selects again, a second notification runs with the full list already cleared (`:363-369`; `./libngui/libngui/widgets/list_view.cpp:841-843`).
    - Missing premise: what the hook may see then.
    - Missing evidence: a documented order.
    - Potential impact if confirmed: a hook that sees an inconsistent list
  - Fix strategy: Clear both lists before the last notification, or notify once.

- [x] 119. [./libngui/libngui/layout/two_dimensional_layout.cpp:525] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Fix (partly):** PR #464 (`fix/defects-2026-12-19b`): Question decided in part: the two cache keys are sound, the swallowed invalidation is real and fixed; what a hook invalidates during a pass is still dropped (left open). The comparison by context pointer (`CompoundLayouter::layout()`) and by width only (`SplitLayout::internal_get_height_for_width()`) skip only a computation whose inputs are unchanged: every invalidation resets the layouter and the cached size, the contexts that matter for heights for a width are left through their listeners, and a width change resets the vertical side; no wrong layout follows from them, so no generation counter is added. The third part is real: a nested layout that a frame hook invalidated after its turn in the pass of the layout it is nested in stayed marked as invalid while that layout ended its pass as valid, and since an invalid layout passes nothing on, every later invalidation ended at it and the view was never laid out again. `Layout::invalidate_layout()` now returns early for a layout that is invalid already only if the layout it is nested in is invalid too or is laying out; otherwise it tells it. Test: `GroupLayoutTest.ANestedGroupInvalidatedInALayoutTakesInvalidationsAgain` (without the fix: the view's layout stays valid after the change and the box keeps 160 instead of 200 pixels). Status of the rest: an invalidation that a hook raises while a layout or a view is laying out is still dropped (`Layout::invalidate_layout()` for a layout in progress, `View::invalidate_layout()` for `layout_in_progress_` and for a view that is invalid already), so the pass ends with sizes from before the hook's change until something invalidates again. Raising it again after the pass would fix that but lets a hook that changes a size at every layout keep the window laying out for ever; whether to do it, bounded how, is the maintainer's decision, and half of it is in `view.cpp`.
  - **Fix:** PR #491 (`refactor/area-order-and-findings`): The rest is decided: what a hook invalidates in vain while a layout runs is remembered and invalidated again after the pass, and exactly one further pass follows (`layout::details::LayoutPass`, ADR-062); what hooks change in that one is dropped. The window takes its size limits again when the pass changed them. Tests: `LayoutPassesTest`, `WindowTest.SizeLimitsFollowAHookThatChangesASize`.
  - Cached layout state is compared by a context pointer (`:525`) and by width only (`./libngui/libngui/layout/split_layout.cpp:1104-1105`); a nested layout invalidated during the parent's pass swallows later invalidations (`./libngui/libngui/layout/layout.cpp:271-273`).
    - Missing premise: a documented expected result to measure against.
    - Missing evidence: a case with a visible wrong layout.
    - Potential impact if confirmed: a skipped or stale layout
  - Fix strategy: Key the caches by a generation counter.

## 6. Systemic patterns

Twelve patterns. A pattern documents how a risk is distributed; only the findings referenced from it are confirmed. Counts are approximate and name their basis.

1. **An iterator, a cached pointer or the object itself is used after a synchronous hook that may invalidate it.** This is the dominant pattern of the code base. Counts: 4 range-for loops over `children_` in `./libngui/libngui/view.cpp` (grep for `for (const std::unique_ptr<View>& child : children_)`; 2 confirmed, 1 without a hook, 1 without an established path) and about 12 places in view and window where a view is used after its own hook (by reading; 5 confirmed); 6 raw item or layout containers plus the locals of the splitter drag in the layout (grep for `std::vector<LayoutItem*>` and `std::vector<Layout*>`); 2 hook call sites with 6 later uses in the spinners; about 8 call-out sites in menus and tool tips, of which only `MenuTracker::stop()` is guarded; 6 draw or update loops in the list widgets; 5 places with a raw message or handler pointer across a hook or filter in the core; about 6 in the window's key and message dispatch. Representative: `./libngui/libngui/view.cpp:1153`, `./libngui/libngui/layout/split_layout.cpp:839-845`, `./libngui/libngui/widgets/spinner.cpp:232-234`. Confirmed: findings 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 18, 29, 30, 31, 33, 34, 37; open questions 77, 83, 84, 85. The existing helper `for_each_child_still_there()` (`./libngui/libngui/view.cpp:66-91`) and the alive token of the menu tracker are the project's own remedies; they are applied walk by walk.
   - **Status after PR #464:** All entries named here are done: findings 1, 2, 3, 5 to 12, 18, 29, 30, 31, 33, 34 and 37 and questions 77 and 83 are fixed, the shape iterator of question 85 ends its walk, and for the drawing and measuring hooks of the lists (84, 85) the rule is documented. Two remedies are new: `details::ViewWatch` (`./libngui/libngui/private/view_private.hpp`), through which code that called a hook learns that its view was destroyed or left the window (`for_each_child_still_there()` takes one for the parent), and the change counters of the layouts (`item_changes_`). The remedies are still applied walk by walk: only the confirmed entries were changed, the other counted sites were not swept.
2. **Raw pointers between a widget and its parts, its owner or its peer, without a notification when the other side leaves.** Counts: 36 member declarations in the menu, popup, dialog and tab files (regular expression for raw pointer members over 31 files), 13 in the controls (9 child pointers, 4 back pointers), 8 in the list and scroll widgets, the two scroll-bar slots of every view. Representative: `./libngui/libngui/widgets/scroll_view.hpp:167-169`, `./libngui/libngui/widgets/tab_view.hpp:133`, `./libngui/libngui/widgets/menu_item.hpp:200`. Confirmed: findings 4, 13, 14, 15, 32, 35, 71; open question 82.
   - **Status after PR #464:** Findings 4, 13, 14, 15, 32, 35 and 71 are fixed. Question 82 is settled by a rule at `View::remove_child()` and `remove_self()`: the parts a widget builds for itself must stay; the target of a scroll view and the label views of a group box and a separator may leave, which the widgets notice. The counted raw pointer members remain.
3. **A `std::string_view` argument is read after the member it may alias was changed.** Counts: 5 setters with two view parameters assigned in sequence (by reading the controls), 1 clear-then-assign, 1 loop that reuses a name view. Representative: `./libngui/libngui/widgets/group_box.cpp:149-151`, `./libngui/libngui/message.cpp:1213-1222`. Confirmed: findings 16, 17, 38 (and findings 4, 14 and 15 of 2026-12-19, fixed).
   - **Status after PR #464:** Findings 16, 17 and 38 are fixed: the setters copy their arguments before they assign the first member.
4. **Floating-point values are taken unchecked.** Counts: 10 float or double setters in the controls with no `std::isnan` or `std::isfinite` in those files (grep); 7 sites in the list and scroll widgets against 2 checks; the geometry setters of view and window; 8 float-to-`int32` casts in `./libngui/libngui/layout/split_layout.cpp` (grep for `(std::int32_t)spacing()` and siblings); 4 color-to-integer conversions. Confirmed: findings 45, 46, 47, 67.
   - **Status after PR #464:** Findings 45, 46, 47 and 67 are fixed, as are questions 95 and 108, which are of the same kind. The undefined-behavior sanitizer of GCC still does not report the float casts; the tests check the stored values.
5. **An exception or a process end crosses a boundary that promises an error value.** Counts: 3 thread starts without a catch (grep for `= std::thread(`), 17 `.at()` calls on arrays indexed by an enumerator in the controls and the column list, 5 unchecked `std::function` calls, 1 stream write, about 9 C callback entry points that run allocating C++ without a catch, 27 discarded libdbus results (`(void)dbus.`), 6 X requests with foreign identifiers against 8 trap scopes that absorb one error only. Confirmed: findings 20, 21, 22, 43, 68, 69, 70; open question 114.
   - **Status after PR #464:** Findings 20, 21, 22, 43, 68, 69 and 70 are fixed, and the three other thread starts report a refused thread as well. Question 114 (the C callback entry points and `std::bad_alloc`) is open. The discarded libdbus results were not examined beyond finding 20.
6. **A correction is applied to one of several sibling paths.** Ten findings, found by comparing each fix comment with its siblings: findings 3, 5 and 7 (siblings of the layout and detach walks fixed earlier), 17 (`add_strings` next to the fixed `set_strings`), 22 (SVG next to the fixed PDF stream), 24 (two typing paths next to `forward_erase`), 25 (`sort_items` next to `remove_items`), 26 (channel count through zero), 42 (two callers of the fixed file reader), 56 (`set_value` next to `option_at`).
   - **Status after PR #464:** All ten findings are fixed.
7. **Change detection by count, and invalidations dropped during a running layout pass.** 2 loops compare `count_items()` only (4 lines by grep for `count_items() [!=]= item_count`), 2 guards drop invalidations while a pass runs and 1 statement clears the state afterwards (`./libngui/libngui/layout/layout.cpp:271-273`, `:360`; `./libngui/libngui/view.cpp:1668`). Confirmed: findings 9, 10; open question 119.
   - **Status after PR #464:** Findings 9 and 10 are fixed: the loops compare counters of changes, not counts. Question 119 is settled in part: a nested layout's invalidation that its parent missed is passed on; an invalidation that a hook raises during a running pass is still dropped.
8. **Press or tracking state is not ended when the view is disabled or leaves its window.** 4 views with press state and no detach hook override in the list and scroll widgets (grep for `detached_from_window|all_detached`: no hit); 2 of 9 `set_tracking(false)` sites in the controls are gated on the enabled state. Confirmed: findings 39, 40; open question 116.
   - **Status after PR #464:** Findings 39 and 40 and question 116 are fixed.
9. **Counts, sizes and depths from callers are unbounded.** Six confirmed places by reading: findings 23, 41, 42, 44, 48, 49; open questions 79, 97, 103.
   - **Status after PR #464:** Findings 23, 41, 42, 44, 48 and 49 are fixed. Question 97 is fixed, 79 is bounded (its cost is open) and 103 is open.
10. **Undo records replay through the view's public, limited and virtual interface.** 32 replay calls in `./libngui/libngui/widgets/text_view.cpp:290-557` (grep for `text_view_->(select|erase|insert|insert_styled)(`) and 9 sites that replace the undo record. Confirmed: findings 18, 24, 50, 51, 52, 53.
   - **Status after PR #464:** Findings 18, 24 and 50 to 53 are fixed.
11. **Results are discarded with a `(void)` cast.** About 58 in the menu files, 42 in the messaging core, 69 in the Blend2D backend, 27 for libdbus, 11 clipboard results in the text view (grep for `(void)` per file group). Most are deliberate; confirmed where the discarded result mattered: findings 15 (ignored `add_view`) and 54 (ignored clipboard commit).
   - **Status after PR #464:** Findings 15 and 54 are fixed. The other casts were not examined.
12. **State is cached or snapshotted and refreshed only at chosen points.** 5 call sites refresh the cached window geometry (grep for `update_geometry(`); the recorder's start snapshot spans three lock acquisitions; the accessibility bridge copies its target once. Confirmed: findings 28, 58, 61.
   - **Status after PR #464:** Findings 28, 58 and 61 are fixed.
