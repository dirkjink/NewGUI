# Architecture & Appropriateness Analysis: NewGUI (`libngui` and its programs)

1. Identification of the Codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `90cb9dca63e3f96d541db14b94b1ed46fbe49ba4` (commit date 2026-12-23 16:33:37 +0100)
   - **Reference (Branch/Tag):** `refs/heads/main`; `git describe`: `v0.1.0-920-g90cb9dca` (920 commits after tag `v0.1.0`)
   - **Working tree:** clean before this report was written (no uncommitted or untracked changes). No archived snapshot was created or needed: the analyzed state is the commit.
   - **Applied architectural rules:** `./docs/adr/` (157 ADRs at the analyzed commit: ADR-010, 011, 130 and 135 superseded, ADR-146 "Proposed", all others accepted), `./CONVENTION.md`, `./docs/project-structure.md`, `./docs/threading-model.md`, `./docs/canvas-core-profile-specification.md`; conformance checks `./.github/scripts/check-area-order.py`, `check-sdl-boundary.py`, `check-file-sizes.py` with `./.github/file-size-allowlist.txt`, `check-layout.cmake`, `check-nodiscard.py`, `./.clang-tidy` (all tracked and unmodified = clean). External rule source: the specification of the template `cmake-canonical`, cited only through `./CONVENTION.md` and not opened; its revision: [MISSING - please supply].
2. Scope of the Analysis
   - **Included:** `./libngui/` (library, CMake modules, fuzz scaffold), `./ngui_gallery/` (new), `./ngui_demo/` (parts), `./CMakeLists.txt`, `./CMakePresets.json`, `./.github/workflows/` (relative to the workdir)
   - **Excluded:** build trees and generated output (`./build/`, `./cmake-build-debug/`, `./vcpkg_installed/`, `./docs/project/`, `./docs/tests/`), data (`./libngui/data/`, snapshot images), the generated table `./libngui/libngui/private/foundation/mime_table.cpp`, `./vcpkg-ports/`, third-party code (none is vendored). The consumers outside the workdir (CapitalBe, Beezer, the macOS look) were searched for uses only.
   - **Test code:** not an analysis subject in full depth. Testability of the production code and the shape, link footprint and setup of the test suite are read as architecture signals; `./libngui/tests/support/` was read in full.
3. Analysis Environment & Tools
   - **Target Environment:** GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2) with libstdc++ 13, `-std=c++23 -O3 -DNDEBUG -fPIC -fvisibility=hidden -Wall -Wextra -Wpedantic -Wconversion -Werror`, x86_64 Linux; taken from the existing `./build/ci/compile_commands.json` (502 commands, configured 2026-12-23 14:11, before the merge of PR #519). The tree was only read.
   - **Supported toolchain matrix (per target):** all targets including public headers: GCC 13/14, Clang 19/20, MSVC 2022 17.x, Apple Clang from Xcode 16 (source: `./docs/TOOLSET.md`, `./.github/workflows/build.yml`). Consumers: C++23 (`cxx_std_23`, `PUBLIC`). No C++ modules.
   - **Distribution model & compatibility promises:** the core `ngui::ngui` and optional libraries (`remote`, `text`, `svg`, `skia`, `blend2d`, `sdl3`, `testkit`, `testkit_main`) as an installed CMake package, static by default, shared possible. In 0.x the minor version is the compatibility level (`SameMinorVersion`, `SOVERSION 0.<minor>`; ADR-142); there is no stable API yet (`./README.md`). Look plugins are C++ shared libraries accepted only with a matching build key and interface version (ADR-052, currently 26).
   - **Build system:** CMake 4.5.1 (minimum 3.28), Ninja 1.11.1, vcpkg in manifest mode
   - **Analysis tools used:** own scripts for include graph, sizes and copied test harnesses; `ninja -t deps` and `.ninja_log` of `./build/ci`; Pillow with raqm (HarfBuzz) for text widths in the bundled fonts; `git log`; `gh` (read-only). No configure, build, test, install, consumer compile or `cmake --graphviz` was run (no go-ahead). **Tool evidence:** `check-area-order.py` (20 listed exceptions), `check-sdl-boundary.py` and `check-file-sizes.py` were run by me on the analyzed commit: checked, no diagnostic. CI for the analyzed commit was pending: **execution unknown**. The nearest evidence is run 51367099444 on `48bc50201ac70befcdc89645c0a3966435f15501`, which does not contain PR #519: all jobs that had finished succeeded, among them both `Standalone against an installation` jobs (the consumer compile check, C++23), except `macOS (apple-clang)` (canceled); `Preset tidy` and `Windows (skia, msvc-2022)` were still running.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T16-48-19.md` (relative to the workdir)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for findings:** `<path relative to the workdir>:<line>`; findings about whole units name the target or directory

**Missing information, please supply for complete documentation:** the revision of the template's specification; users, performance budgets and a roadmap to 1.0.

---

## 1. Executive Summary

The means fit the purpose. This is the second review of the day; it covers the merge of PR #519, which worked off this morning's 22 findings, and the new program `ngui-gallery`. The fixes hold: I found none that was claimed and missing, and the new types for the window's drag and frame, the text selection and the SDL platform's state are real owners, not forwarders. I found no critical and no high finding. The include graph has no cycle, and no public header includes a private one.

The tendency is now toward under-engineering: 11 of 19 findings are a rule or a building block that is missing once and therefore written several times. The three Medium ones have that in common. The text system measures a text one way and truncates it another way, so three places work around the difference and labels are cut although they fit. Icons are vectors, but no control can draw one at the screen's scale, so every program writes its own cache. A pressed control has no rule for what ends the press when it leaves its window. The gallery was a good test: as the first program built like an application, it showed two of the three. The largest risk in the runtime view is not in the code but in the evidence: PR #519 changed about 200 files and was merged before CI had checked its last commit (question 22).

**Test verdict**

- **Testability of the architecture: good.** Clock, text system, backend, surface, platform, look and print service are replaceable, and tests use doubles for all of them. Layouters are tested without application or window. No preprocessor seam exists.
- **Utilization and pyramid: used, heavy on public-API tests by design.** 1,488 functional test cases in 11 groups (953 in `api`), 376 unit test cases in 59 files (counted by `grep`), 38 fuzz targets. They run in-process and headless; each group is one executable that links the library, the test kit and the optional libraries. Tests take about 70 % of the summed compile effort.
- **Most significant gaps and anomalies:**
  - 32 test classes write the same window harness (finding 6).
  - No test checks that a label fits a control laid out at its preferred width with the real fonts (finding 1).
  - The notification rules of Windows and macOS can be tested only there (finding 7).
  - Not assessable: run times of single tests (not evaluated).

## 2. Problem Baseline & Methodology

**Core domain.** A cross-platform UI toolkit in the shape of Haiku's Interface Kit: one looper thread per window, messages, a retained view tree, a layout engine, exchangeable looks, and a recording canvas rendered by a backend (source: `./README.md`).

**Requirements, scale, team.**
- One maintainer: 2,159 of 2,196 commits under one name, the rest Dependabot and an AI assistant (`git log`).
- About 150,700 lines of production sources, about 99,800 without comments and blank lines (own count); 28,900 lines of unit tests and fuzz targets next to the code, 103,900 in `./libngui/tests/`; the programs have about 4,100 lines, 1,900 of them the gallery.
- Known consumers: CapitalBe and Beezer (pinned to older commits) and the macOS look, a look plugin.
- **Assumption:** the consumers belong to the maintainer; no third-party user is documented.

**Forces that still hold:** Haiku's public shape (ADR-017, ADR-074); a core without dependencies (ADR-094); libc++ without floating-point `from_chars`; the external macOS look for many look hooks; shortage of hosted macOS runners. **Force that has expired:** a target of a platform window that can change (finding 11).

**Physical structure.**
- Include graph: 0 cycles, 154 public headers, 0 edges to `private/`.
- Rebuild reach in `./build/ci` (translation units of 502 / share of 2,267 s summed compile effort): `gfx/display_list.hpp` 340 / 83 %, `message.hpp` 277 / 88 %, `look/control_look.hpp` 283 / 76 %, `view.hpp` 227 / 75 %, `window.hpp` 166 / 62 %. The effort is an estimate, since the log mixes builds under load; the maintainer has already decided on the look header and `view.hpp`.

**Runtime flows traced.**
- *Shutdown:* `Application::run()` ends → windows, then the other loopers, end within one shared patience, stragglers named on stderr → the platform pointer is withdrawn → `run()` waits for platform calls still running (without a limit, but reported) → `~SdlPlatform` runs queued work and calls `SDL_Quit()` → the service threads (D-Bus, tray) are joined; they use no SDL. Every step has an owner.
- *Late mouse moves:* the SDL platform marks a move → the looper drops it if it waited over 20 ms and a newer one is next. Every step has an owner.
- *Drop of data:* X11 and macOS through SDL's queue, Windows directly, as ADR-078 now explains; one place builds the messages.

**State of the previous review** (`./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T10-37-06.md`). All 22 findings were checked against the code. Findings 1 to 22 hold, with small leftovers in 4 and 16 (finding 11 here), 8 (finding 10), 13 (finding 12) and 12, 9 and 23 (comments, finding 19). `Window` has 67 data members and 8 friends, as stated there. The effect of finding 19 (clang-tidy in its own workflow) cannot be seen yet: the first runs were still pending.

**Method and review depth.** I read the rules, build descriptors, CI evidence and the whole gallery myself and measured the graph. The library was read by five read-only sub-agents, one per unit. I re-checked in the code the locations and counts the findings rest on.

**Known blind spots.**
- Widgets not read, or only searched: `text_view_settings`, `text_view_navigation`, `text_view_run_array`, `text_style_buffer`, `list_view_scripting`, `control_icon`, `menu_symbols`, `group_box`, `separator`, `status_bar`, `pop_up_menu`, `menu`, `menu_frame`, `menu_bar`, `scroll_view`, `alert`, `file_panel`, `tool_tip` and the `column_list_view` tree. The previous review read most of them in full this morning.
- `text/font.hpp`, `look/palette.hpp` and some small private headers were not read.
- Windows and macOS behavior is inferred from source; effects described as "by reading" were not reproduced.

## 3. Statistics

| Severity | Findings | Over-engineering | Under-engineering | Drift |
|---|---|---|---|---|
| 🔴 Critical | 0 | 0 | 0 | 0 |
| 🟠 High | 0 | 0 | 0 | 0 |
| 🟡 Medium | 3 | 0 | 3 | 0 |
| 🟢 Low | 16 | 5 | 8 | 3 |
| **Total** | **19** | **5** | **11** | **3** |

- Open questions (not counted above): 3
- Systemic patterns: 3

## 4. Ranking Table

| Unit | Score | Rationale | Review depth |
|---|---|---|---|
| `Window`, `View`, `Application`, messaging, `./libngui/libngui/private/` | 5 | Center of friend graph and change history, rebuilt in PR #519 | full (`message.hpp`: typed accessors skipped, replacement decided) |
| Text and list widgets | 5 | Largest classes, state moved in PR #519 | targeted: selection, undo, lists, scrolling and column views full; the rest see blind spots |
| Menus and controls | 4 | Friend cluster, repeated control logic | targeted: tracker, fields, spinners, sliders and press code; the rest see blind spots |
| `./libngui/libngui/platform/` with the SDL build files | 4 | Threads, native code, state regrouped | full |
| `./libngui/libngui/look/`, `gfx/` | 4 | Central interface, two backends, `Region` rewritten | full except parts of `control_look.cpp` and some public headers |
| `./libngui/libngui/text/` | 4 | Every control measures through it | full sources; headers in part |
| Build topology and CI | 3 | Evidence for `main` | targeted (jobs, options, runs) |
| `./libngui/libngui/layout/` | 3 | Units not read this morning | full |
| `./libngui/libngui/remote/`, `svg/`, `print/`, `locale/` | 3 | Library boundaries | full |
| `./ngui_gallery/` | 3 | New, first program built like an application | full |
| Test kit, `./libngui/tests/`, fuzz scaffold | 3 | Shipped test support | targeted (test kit and `support/` full, tests by structure) |
| `./ngui_demo/` | 2 | Compared with the gallery | targeted (icon code) |
| `./ngui_hey/`, `./ngui_replay/`, `./ngui_bench/`, `./.github/scripts/` | 1 | Small programs and tools | not reviewed |

Two units with score 4 or 5 did not reach the depth `full`; the absence of findings there covers only what was read.

## 5. Findings

### 🔴 Critical

None.

### 🟠 High

None.

### 🟡 Medium

- [x] 1. [Text width and truncation — ./libngui/libngui/text/font_text_system_shaping.cpp:539-579, ./libngui/libngui/text/truncate_string.cpp, ./libngui/libngui/look/shared_parts.cpp:366-377, ./libngui/libngui/look/decorator.cpp:729-748, ./ngui_gallery/ngui_gallery/gallery_window.cpp:423-429] {Medium} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `truncate()` returns a text whole if its shaped width fits, so a control that takes the width `string_width()` gave it is never cut. The search in `Decorator::title_width()`, the comparisons in the text columns and the workaround of the gallery's two check boxes are gone.
  - The text system answers "how wide is this text" in two ways, and its callers have to know it.
    - Actual structure: `string_width()` gives the shaped width, with kerning. `truncate()` adds up the advances of the single characters, without kerning. A text whose sum is larger is cut although it fits.
    - Solved problem / justifying force: the summed advances are Haiku's algorithm, where measuring and cutting use the same advances. ADR-053:66 records the difference, but only as a consequence for the tab of a window; no ADR decides it for controls.
    - Cost: 21 widget sources measure text. Three kinds of workaround exist: `Decorator::title_width()` tries widths in a loop until the title survives; `Label`, and `column_types.cpp` in two places, compare the width themselves before they cut; the gallery gives two check boxes the whole width of the page. Labels drawn by the looks, menu items and the status bar cut without a check.
    - Evidence: computed with HarfBuzz for 20 usual labels at 12 px, comparing the sum with the shaped width rounded up: 4 are cut in Noto Sans, 2 in Liberation Sans, 3 each in the bold faces. The two check boxes of the gallery's workaround are among them in Noto ("Show hidden files": 98.99 against 99.23) and not in Liberation, which matches its comment that only the looks `haiku` and `flat` are affected. "Tab width" and "Word wrap" are cut in both.
    - Proportionate alternative: one rule in the text system: a text whose shaped width fits is returned whole, and only then is it cut. The loop, the separate comparisons and the gallery's workaround can go. Additional cost: one shaping per call, which most callers do anyway.
    - Reversibility: good; no interface changes. Some reference images may change.

- [x] 2. [Icons at the screen's scale — ./libngui/libngui/widgets/control.hpp:140-166, ./libngui/libngui/widgets/private/control_icon.hpp, ./libngui/libngui/widgets/column_types.cpp:428-442, ./libngui/libngui/widgets/alert.cpp:209-229, ./ngui_gallery/ngui_gallery/gallery_views.cpp:83-108, ./ngui_demo/ngui_demo/ngui_demo.cpp:260-275] {Medium} {Confidence: high for the structure, medium for the weight} {Under-engineering} {Boundaries & Responsibilities}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `gfx::Icon` (`gfx/icon.hpp`) draws itself at the scale of the window. Controls, `BitmapField`, `Alert`, the demo and the gallery take it; the gallery's `IconCache` is gone. ADR-068 has an addendum.
  - Icons are vectors, but a control can only take a bitmap of a fixed size.
    - Actual structure: `Control::set_icon()` and `BitmapColumn` take a `Bitmap` whose pixels count as logical pixels. On a screen with scale 2 such an icon is enlarged. Whoever wants it sharp draws it in a class of its own, for the scale of the current drawing.
    - Solved problem / justifying force: ADR-068 chose SVG, ADR-031 supports any scale. The bitmap interface is Haiku's (ADR-017), which carries the existing functions, not the lack of a second way. No ADR names the gap.
    - Cost: the same "bitmap by name, size and scale" is written three times (`Alert`, demo, gallery). The gallery needs three classes only to show an icon in a button, a list item and a column (`ToolButton`, `IconItem`, `NameColumn`); its README says why. CapitalBe's `IconMenuItem` and Beezer's bitmap pool draw at the logical size.
    - Evidence: the three implementations at the lines named; `icon->bounds().width()` is used as the logical width in `./libngui/libngui/widgets/check_box.cpp:276`.
    - Proportionate alternative: one small value in the library that names an icon (system name or SVG data) with its logical size and gives the bitmap for a scale, cached; controls and the column accept it beside the bitmap. No icon theme, no registry. Additional cost: one public type and one overload each; benefit: sharp icons in every program without own classes.
    - Reversibility: good; an addition to the API.

- [x] 3. [End of a press — ./libngui/libngui/widgets/control.cpp:143, ./libngui/libngui/window.cpp:979-992, ./libngui/libngui/widgets/slider.cpp:314-329, ./libngui/libngui/widgets/color_control.cpp:867-872] {Medium} {Confidence: high for the structure, medium for the effect} {Under-engineering} {Runtime Responsibility}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): A press ends when its control leaves the window, for every control in the same way.
  - Nobody in `Control` ends a press when the control leaves its window.
    - Actual structure: `Control` holds the tracking state but only offers a setter. When a view leaves the window, `Window::view_detached()` drops the capture, so the release never arrives. Six other views end their press themselves in `detached_from_window()`. The nine controls that track do not (`Button`, `CheckBox`, `RadioButton`, `Switch`, `PictureButton`, `Slider`, `ChannelSlider`, `ColorControl`, `ColorWell`).
    - Solved problem / justifying force: ADR-060 requires asynchronous tracking and says nothing about its end.
    - Cost: the rule has been fixed per class twice: findings 39 and 40 of `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T20-52-47.md`, whose pattern 8 names the general rule, and this morning's finding 7, which covers disabling in five controls. `Slider` and `ColorControl` still follow the mouse while disabled; `ChannelSlider` does not.
    - Evidence: `grep` for `set_tracking(true)` (nine files) and `detached_from_window` (none of them but `ColorWell`, which only closes its picker). By reading: a slider taken out during a drag and added again follows the mouse with no button pressed; a `TabView` without a layout removes and adds views this way (`./libngui/libngui/widgets/tab_view.cpp:176-187`).
    - Proportionate alternative: `Control::detached_from_window()` ends the tracking, with a small private hook for the control's own pressed state; the two sliders check the enabled state on moves. No new class.
    - Reversibility: good. A subclass outside the library that overrides `detached_from_window()` must call the base, as elsewhere.

### 🟢 Low

- [x] 4. [Label and divider — ./libngui/libngui/widgets/text_field.cpp:404-450, :602, :637, ./libngui/libngui/widgets/menu_field.cpp:398-446, :652, :701, ./libngui/libngui/widgets/abstract_spinner.cpp:406-456, :556, :716, :756] {Low} {Confidence: high for the copies, medium for the value} {Under-engineering} {Coupling & Cohesion}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `FieldLabel` (`widgets/private/field_label.hpp`) measures label and divider for the three views. The spinner takes the sizes of the other two: it had not rounded the width up, had added the leading to the height and had let a centered label run into its field.
  - The layout of "label, divider, field" is still written three times.
    - Evidence: `is_valid_frame()` is defined three times, and each control has its own `validate_layout_data()`. The copies differ: `TextField` and `MenuField` react to a change of look, the spinner does not; the spinner places its label itself, and a centered label then lies across the divider. The review of 2026-12-19 (finding 14) named this logic; PR #478 shared only the layout items.
    - Justifying force: only the method-by-method port. Cost: three places per correction, about 60 lines each (estimate).
    - Proportionate alternative: one private function for the label's size and one for the divider. No common base class. Reversibility: good, private.

- [x] 5. [Invariant of the text selection — ./libngui/libngui/widgets/private/text_selection.hpp:23-26, ./libngui/libngui/widgets/text_view.cpp:699, ./libngui/libngui/widgets/text_view/text_view_accessibility.cpp:341] {Low} {Confidence: high for the comment, medium for the effect} {Drift} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `TextSelection::set_range()` keeps the caret at one of the ends. A selection made by assistive technology moves the caret to its focus.
  - The new type states a rule that its main caller does not keep.
    - Evidence: the comment says that the caret is at one end of a selection. `TextView::select(a, b)` sets the range and leaves the caret where it was; only `select_all()` and the key and mouse handlers move it first. A selection made by a program or a screen reader therefore extends from the old caret (by reading). The behavior is older than PR #519; the comment is new.
    - Justifying force: none found. Cost: a reader relies on a rule that does not hold.
    - Proportionate alternative: one transition that sets range and caret together, used by `select()`; otherwise correct the comment. Reversibility: good, private.

- [x] 6. [Window harness in tests — ./libngui/tests/api/spinner_test.cpp:112-176, ./libngui/tests/api/color_control_test.cpp:121-180, ./libngui/libngui/widgets/pop_up_menu.test.cpp:194-250] {Low} {Confidence: high for the count, medium for how much can be shared} {Under-engineering} {Testability & Test Architecture}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `test::RunningWindow` (`tests/support/running_window.hpp`) starts and ends the window and sends mouse and keys; ten test classes use it. Those with an application, a platform or a backend of their own stay as they are and move when they are touched.
  - 32 test classes in 31 files start a window, send it input and check that it ends.
    - Evidence: count by script (destructor that waits for a looper, outside `tests/support/`); `mouse()` is identical in six files, `key()` in four. `tests/support/control_window.hpp` serves this purpose but always creates an application and a platform; six files use it.
    - Justifying force: none found. Cost: a changed rule reaches them all: `f0b0fbb8` ("Fail a test whose looper does not end") touched 62 files, 27 of the 31 among them.
    - Proportionate alternative: a small class in `tests/support/` with messenger, checked end, and mouse and key input; what a test asks stays in the test. Move files when they are touched. Reversibility: trivial.

- [x] 7. [Rules for notifications — ./libngui/libngui/platform/sdl3/linux/dbus_notifications.cpp:209-219, ./libngui/libngui/platform/sdl3/windows/win_notifications.cpp:69-76, :125-131, ./libngui/libngui/platform/sdl3/macos/cocoa_notifications.mm:58-63, :139-143] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `platform/private/notification_parts.hpp` reads a notification for the three systems, with unit tests.
  - What the systems have in common is written per system.
    - Evidence: the check of the icon's size and "group, else application" three times, the progress as text twice; only two of three clamp the progress. This morning's pattern P2 named the icon check, but no finding covered it.
    - Justifying force: ADR-079 justifies three mechanisms, not three copies. Cost: two of the copies can be tested only on Windows and macOS.
    - Proportionate alternative: two or three private functions beside the interface, tested on Linux. Reversibility: good.

- [x] 8. [MIME names of foreign data — ./libngui/libngui/platform/sdl3/linux/private/xdnd_data.hpp:59-70, ./libngui/libngui/platform/sdl3/windows/ole_drag_drop.cpp:532-539, ./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:206-210] {Low} {Confidence: medium} {Under-engineering} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `mime_of()` in `platform/private/mime_type_names.hpp` serves XDND, the clipboard and OLE. On Windows a type loses its parameters now, too. ADR-078 has an addendum.
  - Three rules turn a foreign type name into the name of a message field.
    - Evidence: X11 drops parameters (`text/html;charset=x` becomes `text/html`), Windows and the clipboard keep them, except for spellings of plain text they know. By the code, the same data arrives under different names. No observed case.
    - Justifying force: ADR-078 promises one field per MIME type and gives no reason for a difference. Cost: a program that accepts drops has to know the system.
    - Proportionate alternative: move X11's function to `platform/private/` and use it for all three. Reversibility: good.

- [x] 9. [Weight of a font — ./libngui/libngui/text/font_text_system.cpp:105-125, ./libngui/libngui/text/fontconfig_source.cpp:278-284, ./libngui/libngui/text/directwrite_source.cpp:383-389, ./libngui/libngui/text/core_text_source.cpp:426-433] {Low} {Confidence: high for the difference, medium for the effect} {Under-engineering} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `face_of_weight()` (`text/private/font_weight.hpp`) decides for all four sources. A font loaded by the program is bold from 700 and heavy from 900, like an installed one. ADR-048 has an addendum.
  - Four rules say when a font counts as bold, and one differs.
    - Evidence: `face_of()` for fonts a program loads takes 600 and 800 as limits, DirectWrite 700 and 900, the other two sources their system's bold and heavy. Its comment says "as the font sources tell it". A semibold font is bold when loaded and regular when the system lists it.
    - Justifying force: ADR-044, 045 and 048 name no limits. Cost: a font found under different faces, depending on its way in.
    - Proportionate alternative: one private function from the CSS weight to the face; each source converts its scale first. Reversibility: good.

- [x] 10. [Paths as text — ./libngui/libngui/look/look_plugins.cpp:82-204, ./libngui/libngui/test/snapshot.cpp:126-305, ./libngui/libngui/test/image.cpp:233, :272] {Low} {Confidence: high for the code, medium for the effect} {Under-engineering} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `utf8_from_path()` writes the paths in the messages of the look plugins, the snapshots and the images.
  - The shared helper for paths is not used in two areas.
    - Evidence: eight calls of `path.string()` in the plugin loader, eight in the test kit. `./libngui/libngui/private/foundation/utf8_path.hpp:30-34` says why not: MSVC throws for characters the code page lacks. The loader applies it to the extension of every file in the plugin directory (`look_plugins.cpp:197`), while the application starts.
    - Justifying force: none found. Leftover of this morning's finding 8. Whether it throws in practice belongs to a defect analysis.
    - Proportionate alternative: call the helper; compare extensions as paths. Reversibility: trivial.

- [x] 11. [Target of a platform window — ./libngui/libngui/platform/sdl3/private/sdl_window_state.hpp:78, ./libngui/libngui/platform/sdl3/accesskit_bridge.cpp:685, :709, ./libngui/libngui/platform/headless_platform.hpp:281] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): The target is a constant of the platform window (`WindowState::fixed.target`), read without a lock; the same in the AccessKit bridge and `HeadlessWindow`.
  - The target can no longer change, but it is still guarded as if it could.
    - Evidence: `guarded.target` is written once, before the window is published (`sdl_platform.cpp:297`), and read in six places. The header says that each field is in the part whose rule it follows. The bridge and the headless window lock for it too.
    - Justifying force: `set_target()`, removed in PR #519. Cost: locks without a purpose and a wrong statement in the header that was written to make the rules visible.
    - Proportionate alternative: move it to `fixed`, make the others constant. Reversibility: trivial, private.

- [x] 12. [Leftovers in `Decorator` — ./libngui/libngui/look/private/decorator.hpp:58, :228-235, ./libngui/libngui/look/decorator.cpp:100, :142] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): The members that `Decorator` kept twice or no longer read are gone.
  - Three members still repeat what is known elsewhere.
    - Evidence: the text system is also in the base class, `title_bar_rect_` is a copy of the tab's rectangle, and `frame_` follows from `content_size()`. `truncated_title()` and `tab_location()` are called only by `window_frames.test.cpp`.
    - Justifying force: none found; the rest of the copied state went with this morning's finding 13. Cost: small; three values to keep in step.
    - Proportionate alternative: use the originals; let the tests ask through the public interface. Reversibility: free, private.

- [x] 13. [Stand-ins of the print systems — ./libngui/libngui/print/cups_printers.cpp:238-250, ./libngui/libngui/print/gdi_printers.cpp:130-142, ./libngui/libngui/print/cups_printers.test.cpp:52-75] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): Only the print system of the platform is built; the stand-ins are gone.
  - The other system's functions are stubbed, and the caller leaves them out by `#if` as well.
    - Evidence: CMake compiles one of the two files (`./libngui/cmake/libngui-optional-libraries.cmake:27-30`); `skia_print_service.cpp` also chooses by `#if`. Of five stubs only `cups_print` is needed to link on Windows. One test checks only the GDI stubs.
    - Justifying force: ADR-086 explains two print systems, not both mechanisms. Cost: five functions and one test.
    - Proportionate alternative: keep one of the two mechanisms. Reversibility: trivial.

- [x] 14. [Hooks for spanning items — ./libngui/libngui/layout/two_dimensional_layout.hpp:153-156, ./libngui/libngui/layout/grid_layout.cpp:290-293, :321-324, :357-359] {Low} {Confidence: high} {Over-engineering} {Speculative Generality}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `has_multi_column_items()` and `has_multi_row_items()` are removed.
  - Two virtual functions and two counters that nobody asks.
    - Evidence: no caller in library, tests, programs, CapitalBe or Beezer (`grep`). The layouter finds spans itself.
    - Justifying force: the shape is Haiku's (ADR-017), whose layouter calls one of them; that use is gone here. Cost: two functions with overrides, two members, four updates.
    - Proportionate alternative: remove them with the other breaks of 0.2.0. Reversibility: source break for a subclass that overrides them.

- [x] 15. [Spacing that is no number — ./libngui/libngui/layout/split_layout.cpp:138-143, ./libngui/libngui/layout/group_layout.cpp:40-46, ./libngui/libngui/layout/grid_layout.cpp:96-119] {Low} {Confidence: high} {Drift} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `layout/private/spacing.hpp` decides for the three layouts: a spacing that is no number keeps the old one, any other is limited to what a layout can hold.
  - `SplitLayout` follows ADR-138, group and grid do not.
    - Evidence: ADR-138 says "NaN keeps the old value". Group and grid store it and count it as 0, which their headers document and tests cover. By reading, `spacing()` then returns NaN, and each repeated call lays out anew.
    - Justifying force: documented behavior, but no reason for the difference. Cost: two rules for one parameter.
    - Proportionate alternative: use `SplitLayout`'s function in all three, or name the exception in ADR-138. Reversibility: changes documented behavior; fits 0.2.0.

- [x] 16. [Description of the gallery's window — ./ngui_gallery/ngui_gallery/gallery_window.ngui, ./ngui_gallery/docs/ui-description.md, ADR-146] {Low} {Confidence: medium} {Over-engineering} {Speculative Generality}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): The file and its page say that they describe the window as of commit `90cb9dca` and need not follow it until `ngui_uic` exists.
  - The window is described a second time, in a language without a compiler, and must be kept in step by hand.
    - Evidence: 363 lines beside the C++ that builds the same tree, plus 107 lines on how the two compare. No CI job reads the file; the grammar check is a script in the document, and the program that compared the trees is not in the repository.
    - Justifying force: ADR-146 (Proposed) names the window as its acceptance test, and writing the file found 13 points and three more questions for the ADR. That carries the work done, not the promise that both stay equal until a compiler exists.
    - Cost: every change to the gallery has to be made twice, or the document becomes wrong unnoticed.
    - Proportionate alternative: declare the file the state of one commit until `ngui_uic` exists; or, if it should stay current, run the grammar check and the comparison in CI. Reversibility: free.

- [x] 17. [Small duties in `Window` — ./libngui/libngui/window/window_frame.cpp:125-130, :210-214, ./libngui/libngui/window/window_drag.cpp:448-462] {Low} {Confidence: medium} {Under-engineering} {Boundaries & Responsibilities}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `Window::fit_platform_window()` fits the platform window in one place; publishing the place of a window belongs to the window registry.
  - The split of the window left two loose ends.
    - Evidence: "move and resize the platform's window around the content, then set the limits" is written twice. A changed frame must be announced with `frame_changed()`, by hand after each of 11 changes; no missing call was found. `publish_place()` writes the window's registry record but stands in the drag source, which never calls it.
    - Justifying force: none found for the duplicate; the announcement needs the window's own state. Cost: small.
    - Proportionate alternative: one private function for the block; move `publish_place()` to `window_registry.cpp`. No new class. Reversibility: trivial.

- [x] 18. [Reader of fuzz input — ./libngui/libngui/layout/grid_layout.fuzz.cpp, ./libngui/libngui/layout/layouter.fuzz.cpp, ./libngui/libngui/widgets/tool_tip.fuzz.cpp, ./libngui/libngui/gfx/shape.fuzz.cpp, ./libngui/libngui/gfx/bitmap.fuzz.cpp] {Low} {Confidence: high} {Under-engineering} {Testability & Test Architecture}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): `test::FuzzBytes` (`fuzz/fuzz_target.hpp`) reads the input of the fuzz targets.
  - The class `Bytes` is written in 5 of 38 fuzz targets.
    - Evidence: the two in `layout/` are identical; all five share constructor, end and next byte.
    - Justifying force: none found. Cost: small.
    - Proportionate alternative: put the common part into `./libngui/fuzz/fuzz_target.hpp`. Reversibility: trivial.

- [x] 19. [Comments behind the code — ./libngui/libngui/locker.hpp:28, ./docs/threading-model.md:190, ./libngui/libngui/gfx/region.hpp:28, :67] {Low} {Confidence: high} {Drift} {Consistency}
  - **Fix:** PR #523 (`refactor/assessment-2026-12-23-b`): The comments and the threading model say what the code does.
  - Sentences that PR #519 made wrong.
    - Evidence:
      - `locker.hpp:28` (public): "Loopers and windows build on it." The looper's lock is gone.
      - `threading-model.md:190` and `private/looper_port.hpp:296` still speak of a locked looper; line 170 of the same document says there is no lock.
      - `region.hpp:28` and `:67` speak of unchanged banding code and `malloc()`.
      - `look/look_registry.hpp:85` calls a new registry one "for a backend with the core profile"; it asks the preferred backend.
      - `window.cpp:897` names `frame_tracking_released()`, `private/window_list.hpp` the wrong file, `test/look_calls.hpp:300` version 24 instead of 26.
    - Cost: the first one misleads users of the library. Proportionate alternative: correct them in one pass. Reversibility: free.

### ❔ Open Questions

- [x] 20. [Layout after a change of look — ./ngui_gallery/ngui_gallery/gallery_window.cpp:577-582, :611-622, ./libngui/libngui/window/window_popup.cpp:66-78] {Potential severity: Low to Medium} {Open question}
  - **Answer:** PR #523 (`refactor/assessment-2026-12-23-b`): The message was superfluous: between all pairs of the looks `be`, `haiku` and `flat`, the layout is the same with and without it, and it is gone. The comparison with a new window found a gap in the library instead: `StatusBar` and `TabView` kept the height measured with the first font and were 3 pixels off. Both measure each time now (ADR-110, addendum). What still differs are text fields on pages of a `TabView` that are hidden and have no size yet; they are laid out when their page is shown.
  - Affected unit/scope: the gallery sends itself a message after each change of look and lays the window out again.
  - Unresolved premise: whether that is needed. The window already does it (`invalidate_all_views()`, rule L11 of the specification), but before the views hear of the change, and some views take new sizes only then.
  - Needed evidence: the gallery without the message, switched between all looks.
  - Potential impact: either five superfluous lines in the program that people will copy from, or a gap in the library that every program with a look switch meets.

- [x] 21. [Notifications on Windows — ./libngui/libngui/platform/sdl3/windows/win_notifications.cpp:367] {Potential severity: Low} {Open question}
  - **Answer:** PR #523 (`refactor/assessment-2026-12-23-b`): The queue has the limit of the one for D-Bus, 100; a notification beyond it is reported as `timed_out`. Not measured on Windows.
  - Affected unit/scope: the queue to the tray's thread has no limit; the one for D-Bus stops at 100.
  - Unresolved premise: whether a program can fill it faster than the system shows balloons. This morning's question 26 left it unmeasured.
  - Needed evidence: a measurement on Windows, or the decision to use the same limit.
  - Potential impact: memory and late notifications.

- [ ] 22. [Evidence before a merge — ./.github/workflows/build.yml, ./.github/workflows/tidy.yml] {Potential severity: Medium} {Open question}
  - Affected unit/scope: the state of `main`.
  - Unresolved premise: whether merging before CI has finished is meant to stay. PR #519 was merged at 15:24:49 UTC; the run for its last commit had been queued at 15:22:48 and was still waiting at the time of this review. The last completed run of that pull request had failed in `Preset tidy`. On `main`, the next push canceled the `Build` run of the merge.
  - Needed evidence: the runs 51367793494 (last commit of PR #519) and 51370159292 (the analyzed commit), and the maintainer's intention.
  - Potential impact: a large change on Windows and macOS, which cannot be checked locally, stays unproven until a run on `main` completes.

## 6. Systemic Patterns

- **P1 - A shared rule that some places do not use.** About 25 places, by `grep` and reading: findings 4, 7, 8, 9, 10, 15 and 18. This was pattern P2 this morning; PR #519 removed the copies that had been named, and the reading of today found others of the same kind. At least five of them behave differently. A new helper should come with a search for its copies in every area, not only in the one at hand.
- **P2 - A gap in the library that programs close.** 3 occurrences: findings 1 and 2, and possibly question 20. All three stand in the gallery, one with a comment that names the library's version. Such comments are the cheapest list of what the library lacks; a gap should become a finding when the workaround is written.
- **P3 - What a change makes unnecessary stays behind.** 5 occurrences: findings 11, 12, 14 and 19, and in part 13. Small each time, but the same as this morning's P3.

**Not findings - heavy but load-bearing** (checked and found justified): `TextUndoBuffer` reaching into `TextView`, because a replay has to run the virtual hooks; the pool of items in `ListView`; `MenuTracker` as a friend of the menu classes; the platform interface, whose functions all have production callers; the stand-ins in `platform/sdl3/null/`, which are compiled on Linux; the hooks of `ControlLook` that the macOS look overrides; four layouters and the layout pass (ADR-062); `RemoteServices` and `PlatformEventObserver` with one implementation each (ADR-152, ADR-154); the gallery's `DesktopFrame` and its two pictures on black and white, which are the simplest way to a transparent background; the number parser of the gallery, since the library's is internal and libc++ lacks the function.
