# Architecture & Appropriateness Analysis: NewGUI (`libngui` and its programs)

1. Identification of the Codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `2402e2ec56ef4d67ecc22d9aa1226ccc36d8ebc0` (commit date 2026-12-23 19:31:13 +0100)
   - **Reference (Branch/Tag):** `refs/heads/feat/gallery-window-frames` (draft PR #524); `git describe`: `v0.1.0-949-g2402e2ec`
   - **Working tree:** clean before this report was written (no uncommitted or untracked changes). No archived snapshot was created or needed: the analyzed state is the commit.
   - **Applied architectural rules:** `./docs/adr/` (ADR-001 to ADR-157 at the analyzed commit), `./CONVENTION.md`, `./docs/threading-model.md`, `./docs/canvas-core-profile-specification.md`; conformance checks `./.github/scripts/check-area-order.py`, `check-sdl-boundary.py`, `check-file-sizes.py`, `check-layout.cmake`, `check-nodiscard.py`, `./.clang-tidy` (all tracked and unmodified = clean). External rule source: the specification of the template `cmake-canonical`, cited only through `./CONVENTION.md` and not opened; its revision: [MISSING - please supply].
2. Scope of the Analysis
   - **Included:** `./libngui/`, `./ngui_gallery/`, `./ngui_demo/` (parts), `./CMakeLists.txt`, `./CMakePresets.json`, `./.github/workflows/`, `./.github/scripts/` (parts), relative to the workdir
   - **Excluded:** build trees and generated output (`./build/`, `./cmake-build-debug/`, `./vcpkg_installed/`, `./docs/project/`, `./docs/tests/`), data (`./libngui/data/`, snapshot images), the generated `mime_table.cpp`, third-party code (none is vendored). The consumers outside the workdir (CapitalBe, Beezer, the macOS look) were searched for uses only.
   - **Test code:** not an analysis subject in full depth. Testability of the production code and the shape, link footprint and setup of the test suite are read as architecture signals.
3. Analysis Environment & Tools
   - **Target Environment:** x86_64 Linux, GCC 13.3.0 with libstdc++ 13, `-std=c++23`; compiler and build type from the CMake caches of the existing trees in `./build/`, which were only read.
   - **Supported toolchain matrix (per target):** all targets including public headers: GCC 13/14, Clang 19/20, MSVC 2022, Apple Clang (source: `./.github/workflows/build.yml`, `./docs/TOOLSET.md`). Consumers: C++23 (`cxx_std_23`, `PUBLIC`). No C++ modules.
   - **Distribution model & compatibility promises:** the core `ngui::ngui` and optional libraries as an installed CMake package, static by default, shared possible (ADR-131). In 0.x the minor version is the compatibility level (ADR-142); no stable API yet. Look plugins are C++ shared libraries accepted only with a matching build key and interface version (ADR-052, currently 26).
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg in manifest mode
   - **Analysis tools used:** own script for the include graph (text search over `#include`; no module exists), `grep`, `git log`, `gh` (read-only) for job results and times. No configure, build, test, install, consumer compile, `cmake --graphviz` or conformance check was run by me (no go-ahead).
   - **Tool evidence:** CI run 51407547475 on the analyzed commit was still running at 19:47 +0100. Finished by then, all with success: file size, layout, order of the areas, nodiscard, SDL boundary, format, `Linux (gcc-13, gcc-14, clang-20)`, `Linux (skia, gcc-13)`, `Windows (msvc-2022)` static and DLLs, default options. **Execution unknown** (unfinished) for `tidy`, `asan`, `multi`, `shared`, both `Standalone against an installation` jobs (the consumer compile check, C++23), `Windows (skia)` and macOS. The nearest complete runs: 51398601344 on `0c9a35f6` (`main`, two commits earlier): every job except the two for macOS succeeded, those were canceled; 51370159292 on `90cb9dca`: success, macOS included.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T19-51-02.md` (relative to the workdir)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for findings:** `<path relative to the workdir>:<line>`; findings about whole units name the target or directory. `W/` stands for `./libngui/libngui/`.

**Missing information, please supply for complete documentation:** the revision of the template's specification; users, performance budgets and a roadmap to 1.0.

---

## 1. Executive Summary

The means fit the purpose. This is the third review of the day. It covers PR #523, which fixed the 19 findings of the second one, the two new commits of the branch, and the parts that the second review had not read. The 19 fixes are in the code; two left a small rest (findings 3 and 13). I found no critical and no high finding. The include graph has no cycle, and no public header includes a private one.

The two Medium findings are about evidence, not about code. The library gives every window a thread of its own, but no automatic check looks for data races, although the specification expects a clean ThreadSanitizer run. And the only job that compiles the SDL3 platform with MSVC does not count for the required check, for a reason from November that its results have since answered.

In the code, the tendency is still slightly toward under-engineering: small rules written several times. The rest are leftovers of ported Haiku code, such as parameters that nothing reads. In the build, some CI jobs compile the same library again without a new result. None of this needs a rewrite. After three reviews in one day, the library itself yields only Low findings; a fourth pass over the same code would bring little.

**Test verdict**

- **Testability of the architecture: good.** Clock, text system, backend, platform, look and print service are replaceable, and tests use doubles for all of them. The new Xwayland check follows this: its decision takes the table of Xlib functions as a parameter and is tested without an X server.
- **Utilization and pyramid: used, heavy on public-API tests by design.** About 380 unit test cases in 61 files, about 1,500 functional test cases in 11 groups (960 in `api`), 39 fuzz targets replayed in every test run (counted by `grep` over `TEST` macros). The same functional tests run static, shared and against an installation.
- **Most significant gaps and anomalies:**
  - No race detector, although 34 test files start threads (finding 1).
  - The SDL3 platform on Windows is tested outside the required check (finding 2).
  - The width of a `GraphColumn` is not tested and, by reading, wrong (finding 6).
  - Not assessable: run times of single tests (not evaluated).

## 2. Problem Baseline & Methodology

**Core domain.** A cross-platform UI toolkit in the shape of Haiku's Interface Kit: one looper thread per window, messages, a retained view tree, a layout engine, exchangeable looks, and a recording canvas rendered by a backend (source: `./README.md`).

**Requirements, scale, team.**
- One maintainer (source: `git log`).
- 151,135 lines of production sources in the library, 28,937 of unit tests and fuzz targets beside the code, 104,239 in `./libngui/tests/`, 3,953 in the programs (own count, comments and blank lines included).
- Known consumers: CapitalBe and Beezer (both pinned to `9eb0ea4e`, older than this API) and the macOS look.
- **Assumption:** the consumers belong to the maintainer; no third-party user is documented.

**Forces that still hold:** Haiku's public shape (ADR-009, ADR-017); a core without dependencies (ADR-094); no pointer to a view across hooks that may destroy it (ADR-150); the shortage of hosted macOS runners: in 30 completed Build runs, `macOS (apple-clang)` succeeded 6 times and was canceled 19 times. **Force that has expired:** "until its build time and stability are known" for the Windows job with Skia (finding 2).

**Physical structure.**
- Include graph over 942 files: 7,936 edges, 0 cycles, 155 public headers, 0 edges from them to `private/`.
- Reach (translation units of 586 that include a header, directly or not): `gfx/display_list.hpp` 413, `message.hpp` 341, `look/control_look.hpp` 311, `gfx/bitmap.hpp` 287, `view.hpp` 256, `window.hpp` 191. The new `gfx/icon.hpp` reaches 22. This counts all tracked sources, so it is not comparable with the numbers of the last review, which came from one build tree. Rebuild cost was not measured.

**Runtime flows traced.**
- *Message to a looper that quits:* sends succeed until the loop ends and the port closes; queued messages are destroyed, waiting senders get `msg_no_reply`, later sends `not_found`; `Application::run()` waits for the thread within a limit. Every step has an owner.
- *Window closed with a menu, popup or drag open:* `Window::quit()` cancels menus, retires the tooltip, ends the drag and closes the popups; the destructor does the same for a window that never ran. Every step has an owner. The same case for a window that is only hidden: question 18.
- *Invalidate to present:* one pending update message at a time, then look, layout, drawing, popups, accessibility. Matches ADR-035.

**State of the previous review** (`./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T16-48-19.md`). The fixes of findings 1 to 19 were checked in the diff of PR #523: present. Finding 2 is solved for controls and bitmap columns, not for rows and menus (finding 3 here). The fix for question 20 left a comment behind (finding 13). Question 22, merging before CI has finished, stays open (question 22).

**Method and review depth.** I read the complete change since `90cb9dca` (production code, build files, shared test support) and measured the include graph. Four read-only sub-agents read the menus and containers, the text and list widgets, the core with the windows, and the build with CI. I re-checked in the code, or through GitHub's job data, the locations and numbers the findings rest on; where that was not possible, the finding says so.

**Known blind spots.**
- `./libngui/libngui/text/`, `gfx/`, `look/`, `layout/`, `remote/`, `svg/`, `print/`, `locale/` and most of `platform/` were read only where they changed. The two earlier reviews of today cover them.
- `message.hpp`, `message.cpp` and `message_flatten.cpp` (their typed accessors are to be replaced in 0.2.0), `private/foundation/`, the layout checker and its fixtures, and the patches of the vcpkg ports were not read.
- Controls (`button`, `slider`, `color_control` and others) were read only where they changed.
- Windows and macOS behavior is inferred from source; effects described as "by reading" were not reproduced.

## 3. Statistics

| Severity | Findings | Over-engineering | Under-engineering | Drift |
|---|---|---|---|---|
| 🔴 Critical | 0 | 0 | 0 | 0 |
| 🟠 High | 0 | 0 | 0 | 0 |
| 🟡 Medium | 2 | 0 | 2 | 0 |
| 🟢 Low | 15 | 6 | 7 | 2 |
| **Total** | **17** | **6** | **9** | **2** |

- Open questions (not counted above): 6
- Systemic patterns: 3

## 4. Ranking Table

| Unit | Score | Rationale | Review depth |
|---|---|---|---|
| `Window`, `View`, `Application`, messaging, `W/private/` | 5 | Center of the friend graph and of the threads | targeted: all read except the message class and `private/foundation/` |
| Text and list widgets | 5 | Largest classes; parts unread so far | full (`list_view_scripting.cpp` and three headers in part) |
| Menus, containers, alerts, scroll and tab views | 4 | Unread so far; much ported state | full (`menu_tracker` by search only) |
| Change since the last review | 4 | 153 files, new public type `gfx::Icon` | full for production code and test support |
| `W/platform/` with the SDL build files | 4 | Threads, native code | targeted: the change, all of the X11 entry points |
| `W/look/`, `gfx/`, `text/` | 4 | Central interfaces | targeted: the change, icons and images |
| Build topology and CI | 4 | Evidence for `main`; partly unread so far | full for workflows, presets and CMake files; scripts in part |
| `./ngui_gallery/` | 3 | Template for other programs | targeted: views, `main()`, the change |
| Test kit, `./libngui/tests/`, fuzz scaffold | 3 | Shipped test support | targeted (shape, support headers) |
| `W/layout/`, `remote/`, `svg/`, `print/`, `locale/` | 3 | Library boundaries | targeted: the change |
| `./ngui_demo/` | 2 | Compared with the gallery | targeted (icon code) |
| `./ngui_hey/`, `./ngui_replay/`, `./ngui_bench/` | 1 | Small programs | skimmed |

Five units with score 4 or 5 did not reach the depth `full`; the absence of findings there covers only what was read.

## 5. Findings

### 🔴 Critical

None.

### 🟠 High

None.

### 🟡 Medium

- [x] 1. [Check for data races — ./CMakePresets.json (preset `asan`), ./.github/workflows/build.yml, ./docs/threading-model.md:192] {Medium} {Confidence: high for the gap, medium for the cost of the remedy} {Under-engineering} {Testability & Test Architecture}
  - **Fix:** Branch `fix/architecture-review-3`: the preset `tsan` runs every test under ThreadSanitizer (text and SVG, without Skia, Blend2D and SDL3). The job `presets` runs it for each push to `main` and weekly, not for a pull request. The first runs found nothing: 1,679 tests once, and the 433 of loopers, messengers, windows, the clipboard, the looks and the remote control six times; a race added on purpose was found.
  - A toolkit built on one thread per window is never run under a race detector.
    - Actual structure: the only sanitizers are address and undefined behavior. The preset `asan` also leaves out Skia, Blend2D and SDL3.
    - Solved problem / justifying force: none for the gap. `./docs/canvas-core-profile-specification.md:728` expects "no ThreadSanitizer errors" when looks switch while windows draw; ADR-050 records one run by hand. The comment audit of 2026-12-20 (finding 64) made the comments honest and left preset and job to the maintainer; no decision is recorded.
    - Cost: whatever only a race detector shows stays unseen, in every change to loopers, messengers, registries and caches. `W/looper.test.cpp:223-227` says so itself: a race need not disturb what the test asserts.
    - Evidence: `grep` for `tsan` and `ThreadSanitizer` over presets, workflows, scripts and docs finds only the sentences named here. 34 test files use `std::thread` or `std::jthread`.
    - Proportionate alternative: one preset with text and SVG only, run weekly or on `main`, not per pull request; begin with the tests of loopers, messengers, the clipboard and the look switch. Additional cost: one job, by the time of `asan` about 17 minutes (estimate), and perhaps suppressions for libraries that are not instrumented (not tried).
    - Reversibility: free.

- [x] 2. [Required check on Windows — ./.github/workflows/build.yml:762-764 (`skia-windows`), job `build`] {Medium} {Confidence: high} {Under-engineering} {Physical Design & Build Topology}
  - **Fix:** Branch `fix/architecture-review-3`: `skia-windows` is one of the jobs `Build` needs.
  - The only job that compiles the SDL3 platform with MSVC cannot stop a merge.
    - Actual structure: `skia-windows` is not in the list of jobs that the required check `Build` needs. The other two Windows jobs build without SDL3 and Skia.
    - Solved problem / justifying force: the comment "Outside the required check until its build time and stability are known". Both are known now, so the force has expired.
    - Cost: a broken Windows platform can reach `main`, and Windows cannot be built locally. The files under `W/platform/sdl3/windows/`, 1,881 lines, have no other compiler run.
    - Evidence: in 30 completed runs the job succeeded 12 times at 17.1 minutes on average, as long as the required `Preset asan` (17.1) and `Preset multi` (16.8). It failed twice in the last 60 runs (`cfd03baa`, `8a27d361`), both times on pull request branches because of real MSVC warnings. No failure of the runner was seen.
    - Proportionate alternative: add the job to the needs of `Build` and remove the comment. No other cost, since it runs anyway.
    - Reversibility: free.

### 🟢 Low

- [x] 3. [Icons in rows, menus and by file type — W/gfx/icon.hpp:33-47, W/mime_type.cpp:154, ./ngui_gallery/ngui_gallery/gallery_views.cpp:88-123, :198-216, ./ngui_demo/ngui_demo/ngui_demo.cpp:151-196] {Low} {Confidence: high for the structure, medium for the weight} {Under-engineering} {Boundaries & Responsibilities}
  - **Fix:** Branch `fix/architecture-review-3`: `StringItem` and `StringField` take a `gfx::Icon`, which the row and `StringColumn` draw before the text; `gfx::Icon::of_type()` gives a file type's icon with the fallback to its supertype. The classes of the gallery and the demo for rows and columns are gone. Menu items still take none; ADR-068 has an addendum.
  - `gfx::Icon` reaches controls and bitmap columns; everything that shows an icon before a text still needs a class of its own.
    - Evidence: `IconItem` (list) and `NameColumn` (table) in the gallery, `IconNameColumn` in the demo, `IconMenuItem` in CapitalBe. `IconItem` has to repeat how a row's background is chosen. The icon of a file type (ADR-070) comes only as a bitmap of fixed size, so the demo's file icons are still blurred at scale 2, and the gallery names each file's icon by hand.
    - Justifying force: ADR-068 rules out an icon theme and a registry, not these uses. Cost: one class per program and kind of row.
    - Proportionate alternative: an `Icon` for a MIME type first, since it only looks up the name in a table that exists. Then an optional icon for `StringItem` and `StringField`; for menu items when a second program needs it. Reversibility: good, additions only.

- [x] 4. [X11 windows in the drag-and-drop files — W/platform/sdl3/linux/x11_drag_drop.cpp:276-333, W/platform/sdl3/linux/private/x11_drag_drop.hpp:42-51, W/platform/sdl3/linux/private/x11_drag_drop_state.hpp:81-163] {Low} {Confidence: high} {Under-engineering} {Coupling & Cohesion}
  - **Fix:** Branch `fix/architecture-review-3`: the loader of Xlib is `xlib.hpp`, the compositor and the stacking are `x11_windows.hpp` and `x11_windows.cpp`. The code only moved.
  - Restacking windows and the question for a compositor live in the files for XDND, and so does the loader of Xlib.
    - Evidence: `stack_behind()`, `can_restack()`, `is_composited()` and `x11_has_compositor()` have nothing to do with drag and drop. The header says "Main thread only" and then explains in several lines why one of its functions is an exception. The test of the window frames now includes the state of the drag for the table of Xlib functions.
    - Justifying force: none. The review of 2026-12-19 (finding 4, step 1) proposed the split; stacking and accent color got interfaces of their own, the X11 code stayed. The newest commit added to it.
    - Cost: a reader looks for window code in the wrong place; the rule about threads has to be explained around it.
    - Proportionate alternative: move the loader and the four functions into a pair of files for X11 windows. A pure move. Reversibility: free, private.

- [x] 5. [Pixels as RGBA — W/cursor.cpp:54-95, W/notification.cpp:92-119, W/gfx/bitmap.cpp:301-328, :338-369, W/test/image.cpp:138-163] {Low} {Confidence: high for the copies, medium for the effect} {Under-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: `gfx/private/rgba_pixels.hpp` turns a bitmap into RGBA bytes for all five.
  - "The bitmap as packed RGBA bytes" is written five times.
    - Evidence: each converts to `rgba32` and swaps red and blue. They differ: `test/image.cpp` takes the pixel counts, because `bounds().width()` "can lose a pixel away from 0, 0", as its comment says; `notification.cpp` still computes its size from the bounds.
    - Justifying force: none found. Cost: a correction has already missed one place.
    - Proportionate alternative: one function in `gfx/private/` that gives bytes, width and height. No new public color space. Reversibility: good, private.

- [x] 6. [Width of a text field — W/widgets/column_types.cpp:186-192, :237-246, :294-301, :354-361] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: one function measures the text columns' fields; `GraphColumn` now measures the percentage it draws.
  - Four column types compute their preferred width in the same way, and a fifth inherits the wrong one.
    - Evidence: each formats the text again that its `get_field_text()` already gives. `GraphColumn` draws "50%" but inherits the width of `IntegerColumn`, measured for "50"; it overrides only `draw_field()` and `get_field_text()`. By reading, fitting the column to its content leaves too little room unless the title is wider. No test covers it.
    - Justifying force: none found in ADR-066. Cost: one rule in four places, one wrong subclass.
    - Proportionate alternative: one helper in the file that measures `get_field_text()`; `GraphColumn` is then right without code of its own. Reversibility: trivial.

- [x] 7. [Shared rules without a shared place — W/widgets/control.cpp:270 and 8 more, W/widgets/list_view_selection.cpp:265-277, W/widgets/column_list_view.cpp:113-125, W/widgets/menu_item.cpp:397-410, W/widgets/control.cpp (`invoke()`), W/private/foundation/utf8_text.hpp:62] {Low} {Confidence: high for the counts, medium for the value} {Under-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: `is_utf8_continuation()`, `has_active_focus()` and `invocation_of()` stand for the copies.
  - Three small rules are written out wherever they are needed.
    - Evidence: "has the focus in an active window" 9 times in 9 widget sources; "default message, error without one, copy, add `when` and `source`" 4 times; the test for a continuation byte of UTF-8 17 times by hand outside the test kit, although `utf8_text.hpp` has the decoder. All copies are equal today.
    - Justifying force: none found. Cost: small now; the next change to a focus rule or to the fields of an invocation has 9 or 4 places.
    - Proportionate alternative: three private functions, taken on where a file is changed anyway. For the invocation, the source must be passed as a pointer, since widget and `Invoker` can have different addresses. Reversibility: trivial.

- [x] 8. [Screen of a point — W/widgets/alert.cpp:87-109, W/widgets/private/screen_frame.hpp:20-39, W/window/window_geometry.cpp:413-438] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: `private/screen_at.hpp` chooses the screen for alerts, windows, menus and tooltips: the one at the point, else the primary, else the first. Windows, menus and tooltips took the first one before.
  - Three functions find the screen at a point.
    - Evidence: the alert falls back to the primary screen, the other two to the first; the window counts without the system's panels, alerts and menus with them. Without a platform they give 640 × 480, 65536 × 65536 and nothing.
    - Justifying force: the different fallbacks without a platform are needed. None found for three searches, nor for ignoring the panels.
    - Cost: a menu or alert may lie under a panel, and changing that means two more places.
    - Proportionate alternative: one private function that gives the screen for a point; callers keep their fallback and choose the area. Reversibility: good.

- [x] 9. [Properties by position — W/looper.cpp:54, W/application.cpp:965, W/window/window_scripting.cpp:52-58, W/view/view_scripting.cpp:50-56, :171, :174, W/widgets/list_view_scripting.cpp:49-63] {Low} {Confidence: medium} {Under-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: the tables give the properties names of their own (`extra_data`), and the code asks for those, not for positions.
  - Handlers recognize a property by its place in a table.
    - Evidence: 18 constants in five files "have to follow the order of the table"; `view_scripting.cpp` also compares with the bare numbers 3 and 4. `PropertyInfoEntry::extra_data` exists for this purpose and is used only in part.
    - Justifying force: none found in ADR-082. Cost: potential, not recurring: the tables follow Haiku and seldom change, but the compiler does not notice an entry inserted in between.
    - Proportionate alternative: name the entry in `extra_data` when a table is next changed. No framework. Reversibility: good, file by file.

- [x] 10. [`do_miscellaneous()` — W/widgets/list_view.hpp:443-467, W/widgets/list_view_selection.cpp:345-401, W/widgets/outline_list_view.cpp:586-626] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** Branch `fix/architecture-review-3`: `do_miscellaneous()`, `MiscCode` and `MiscData` are gone; `do_swap_items()`, `do_move_item()` and `do_replace_item()` are virtual instead. A break of the protected API, for 0.2.0.
  - Three typed functions pack their arguments into a structure with a code, and one virtual function unpacks them again.
    - Evidence: the fields `a` and `b` mean something else for each code; `no_op` is never passed. The only override is `OutlineListView`; none in tests, programs, CapitalBe or Beezer (`grep`).
    - Justifying force: the outline list really changes swap, move and replace. That carries three virtual functions, not the code and the structure, which are Haiku's (ADR-009 keeps the shape without a promise).
    - Cost: four steps from `swap_items()` to the work, and two protected types in the API.
    - Proportionate alternative: three protected virtual functions with typed parameters, with the other breaks of 0.2.0. Reversibility: source break for an override outside; none known.

- [x] 11. [Leftovers of ported code — W/widgets/menu.hpp:443-452, W/widgets/menu_layout.cpp:190, :222, :291, :365, W/widgets/tab_view.cpp:345, :694, :1032-1066, W/widgets/outline_list_view.hpp:361-364, W/widgets/list_view_selection.cpp:432, W/widgets/text_view/text_view_settings.cpp:286] {Low} {Confidence: high} {Over-engineering} {Over-Engineering}
  - **Fix:** Branch `fix/architecture-review-3`: the private parts are gone. The parameters of the public hooks (`Tab::draw_tab()`, `TabView::draw_box()`, `OutlineListView::draw_latch()`) and `TextView::highlight()` stay as Haiku has them.
  - Parameters, branches and members that no longer decide anything.
    - Evidence:
      - An `index` runs through six private functions of `Menu`, computed at about 15 call sites; "The whole layout is computed every time, whatever index says".
      - `Tab::draw_tab()` ignores two parameters and `TabView::draw_box()` one, all computed for every drawing. `init_container_view()` checks for a container that its only caller has just set to none.
      - `OutlineListView::draw_latch()` ignores two parameters. `ListItem::set_expanded()` and `set_outline_level()` have no caller.
      - `ListView::invalidate_from(index)` and `TextView::highlight(start, end)` redraw the whole view.
      - `MenuItem::cached_width_` is used in one function only; `MenuSymbol::menu` only by a test.
    - Justifying force: Haiku's shape for the public hooks (ADR-009, ADR-017); none for the private parts.
    - Cost: a reader assumes an incremental layout and a partial redraw that do not exist.
    - Proportionate alternative: remove the private parts in one pass; the parameters of public hooks with 0.2.0, or not at all. Reversibility: trivial for the private parts.

- [x] 12. [Threads in the threading model — ./docs/threading-model.md:12, :28, :79, :175-183, W/window/window_surface.cpp:169] {Low} {Confidence: high} {Drift} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: the page names the thread of `std::async`, and the list of `thread_local` values is complete. The sentence on the cursor was already right.
  - The document says "There is no thread pool and no `std::async`", and the library calls `std::async`.
    - Evidence: `Window::snapshot()`, `capture_frame()` and `record()` through a `Messenger` start a thread with it unless the caller has waiting work of its own to serve; `window.hpp:628-631` describes it rightly. The document also names the cursor as a call that waits for the main thread, while `SdlPlatform::set_cursor()` only queues, and it leaves two `thread_local` values out (`view.cpp:65`, `layout/layout_pass.cpp:23`).
    - Justifying force: ADR-090 and ADR-002 carry the thread; only the page is wrong. Cost: readers judge locks by this page.
    - Proportionate alternative: a line in the table and two corrected sentences. Reversibility: free.

- [x] 13. [Statements that no longer hold — W/widgets/tab_view.hpp:376-377, ./docs/adr/131-export-macros-and-hidden-visibility.md:78] {Low} {Confidence: high} {Drift} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: the comment is deleted; ADR-131 says which libraries the preset `shared` builds.
  - A comment without its member, and a check that covers less than its ADR says.
    - Evidence: the comment on the removed `tab_height_set_` now stands above `selection_` (a rest of PR #523). ADR-131 says the preset `shared` "builds every library shared"; it enables only text and SVG. No job of this repository builds Skia, Blend2D or SDL3 support as a shared library; the macOS look's own workflow does for Skia and Blend2D, according to the sub-agent that read it.
    - Justifying force: none found. Cost: small; the second one hides that a missing export mark in those libraries goes unnoticed here.
    - Proportionate alternative: delete the comment; correct the ADR, or let the job `standalone-programs` (4 minutes) build shared. Reversibility: free.

- [x] 14. [Nightly fuzzing — ./.github/workflows/fuzz.yml, job `fuzz`] {Low} {Confidence: high for the times, medium for the saving} {Over-engineering} {Physical Design & Build Topology}
  - **Fix:** Branch `fix/architecture-review-3`: one job per preset builds all targets and hands the programs over; ADR-091 has an addendum. The nightly run has not shown the saving yet.
  - Each of 38 jobs builds the library for its one target.
    - Evidence: run 51023783582: 204.8 minutes of building against 380.9 minutes of fuzzing.
    - Justifying force: ADR-091 decides one job per target, so that a finding stays with its target. It says nothing on building in each. Cost: about a third of the machine time of the night; nobody waits for it.
    - Proportionate alternative: one build job per preset hands the executables to the jobs. Additional cost: passing artifacts. Or spend nothing and leave it: the time is cheap at night. Reversibility: good.

- [x] 15. [Repeated builds in CI — ./.github/workflows/build.yml:608-620 (`reproducible`), preset `multi`, ./.github/workflows/docs.yml:160] {Low} {Confidence: high for the times, medium for the saving} {Over-engineering} {Physical Design & Build Topology}
  - **Fix:** Branch `fix/architecture-review-3`: `reproducible` compares the tools of the build it already has (ADR-098, addendum); `multi` builds both configurations and tests Debug; the preset `bench` builds the gallery, and the docs workflow draws the pictures with it.
  - Three jobs compile or run the same thing again without a new statement.
    - Evidence:
      - "Build the tools twice" takes 4.5 and 4.9 minutes per job, almost all for the library, to compare two programs of 313 lines.
      - `Preset multi` builds and tests Debug and Release (16.8 minutes on average); Release repeats `Linux (gcc-13)`, Debug resembles `asan` and `shared`.
      - The gallery's screenshots are drawn by the program instrumented for coverage: 5.4 and 5.9 minutes in two runs. The same job builds a Release tree for the benchmarks.
    - Justifying force: ADR-098 explains other flags for the tools, not another library; the preset list comes from the template, the double test run does not. None found for the instrumented pictures.
    - Cost: about 10 minutes of machine time per pull request for the first, about 5 of waiting for the required job "Build site". `Preset tidy` (81 minutes on average) decides the total time, so nothing else gets faster.
    - Proportionate alternative: draw the pictures with the Release tree first; test only one configuration in `multi`; build the tools against the library already built. Reversibility: free.

- [x] 16. [Check of the SDL boundary — ./.github/scripts/check-sdl-boundary.py:14-19, ./libngui/cmake/libngui-unit-tests.cmake:160, ./libngui/cmake/libngui-sdl3.cmake:122] {Low} {Confidence: high} {Over-engineering} {Consistency}
  - **Fix:** Branch `fix/architecture-review-3`: the check searches the CMake files for the name and lists the three files that may contain it (ADR-072, addendum).
  - The check parses CMake calls by hand and still misses uses.
    - Evidence: it promises that only one target links SDL3, and looks at the literal arguments of `target_link_libraries`. Two uses, one through a variable and one through a property, pass unseen. Both are legitimate; a wrong one of that kind would pass too.
    - Justifying force: ADR-072 and ADR-120 carry the check, not its method. Cost: small; a green check says more than it knows.
    - Proportionate alternative: search the CMake files for `SDL3::` and list the allowed files. Shorter and stricter. Reversibility: free.

- [x] 17. [Script of the renaming — ./.github/scripts/api-names.py] {Low} {Confidence: high} {Over-engineering} {Over-Engineering}
  - **Fix:** Branch `fix/architecture-review-3`: deleted; ADR-134 names its last commit.
  - 556 lines that work only on a checkout from before the renaming.
    - Evidence: its description says so; no workflow calls it.
    - Justifying force: ADR-134 needs its result, `docs/naming/api-names.json`, which the consumers' migration still reads. ADR-146 mentions reading headers in the same way only as a possibility. Cost: one more script to lint and to understand.
    - Proportionate alternative: delete it and name the last commit in ADR-134, as was done for three other files. Reversibility: free, through Git.

### ❔ Open Questions

- [x] 18. [Hiding a window with something open — W/window/window_geometry.cpp:189-203, W/window/window_registry.cpp:130-143] {Potential severity: Low to Medium} {Open question}
  - Affected unit/scope: `Window::hide()` closes the tooltip, but no menu, popup or drag; `minimize()` closes nothing.
  - Unresolved premise: whether the window system always reports the window as inactive then, which ends the menus. No rule was found in ADR-057, ADR-058 or the threading model, and no test.
  - Needed evidence: the intended rule, and a run with SDL3 on each system.
  - Potential impact: a menu that stays on the screen without its window.
  - **Decision and fix (2026-12-24):** Branch `fix/architecture-review-3-questions`: `hide()` and `minimize()` end the window's menus, tooltip and drag at once, whatever the window system reports.

- [x] 19. [Cache of an icon — W/gfx/icon.cpp:29-78, ./ngui_gallery/ngui_gallery/gallery_views.cpp:198-200] {Potential severity: Low} {Open question}
  - Affected unit/scope: what an `Icon` has drawn belongs to the object and its copies. Two icons made from the same name draw twice. The gallery makes one per row, so its 18 files draw several icons more than once; the cache it had before PR #523 went by name.
  - Unresolved premise: whether that costs anything in a list of thousands of rows. ADR-068 decides against a registry without naming this case.
  - Needed evidence: the time to draw a list of 1,000 rows of few icons, with one `Icon` per row and with shared copies.
  - Potential impact: slow first scrolling and one image per row in the registry. If so, a sentence in `icon.hpp` and shared copies in the gallery may be enough.
  - **Decision and fix (2026-12-24):** Branch `fix/architecture-review-3-questions`: no cache by name (ADR-068). Measured with 1,000 icons of five names: about 100 to 130 ms with an `Icon` each, about 0.5 ms with shared copies; a list draws only its visible rows. `icon.hpp` says to share copies, and the gallery does.

- [x] 20. [Margins of menus after a change of look — W/widgets/menu.cpp:692, ADR-122] {Potential severity: Low} {Open question}
  - Affected unit/scope: a menu takes the look's margins once, when it is made.
  - Unresolved premise: whether ADR-122, which accepts this, should still hold. Today's addendum to ADR-110 removed the same behavior from `StatusBar` and `TabView`.
  - Needed evidence: the maintainer's decision; a menu bar before and after a change between two looks with different margins.
  - Potential impact: menus that look different from those of a new window.
  - **Decision and fix (2026-12-24):** Branch `fix/architecture-review-3-questions`: a menu takes the look's margins whenever it lays out or draws, unless `set_item_margins()` set them (addendum to ADR-122).

- [x] 21. [Mouse events of columns — W/widgets/column_list_view.hpp:80-81, W/widgets/column_list_view/column_list_view_views.cpp:567-690] {Potential severity: Low} {Open question}
  - Affected unit/scope: `Column::mouse_down()` and its neighbors, `set_wants_events()`, `set_mouse_tracking_enabled()` and two colors for editing. Only tests use the events; the colors are never drawn with.
  - Unresolved premise: whether ADR-066, which follows Haiku's shape, is meant to cover parts that no program uses.
  - Needed evidence: a decision before 0.2.0.
  - Potential impact: state and checks for re-entry that serve nobody.
  - **Decision and fix (2026-12-24):** Branch `fix/architecture-review-3-questions`: the mouse events stay, being the only way to interactive cells; `edit_background` and `edit_text` are gone.

- [x] 22. [Evidence before a merge — ./.github/workflows/build.yml] {Potential severity: Medium} {Open question}
  - Affected unit/scope: the state of `main`. Continues question 22 of the last review.
  - What is known now: the runs named there have finished. The merge commit `90cb9dca` is green on all systems, macOS included. But PR #523 (about 150 files) was merged at 17:47:47 UTC, six minutes after the `Build` run of its last commit had been created. At 18:47 UTC that run's `Preset tidy` was still running; its other jobs had succeeded, except `macOS (apple-clang)`, which was canceled. The run on `main` after the merge has since ended without a failure outside macOS, so this merge did no harm.
  - Unresolved premise: whether the exception for administrators is still wanted, now that the large refactoring is merged.
  - Needed evidence: the maintainer's decision; whether `main` should wait for `tidy`, which decides the time.
  - Potential impact: a change that fails on Windows or in `tidy` is found only on `main`.
  - **Decision (2026-12-24):** the exception for administrators stays, since waiting for `tidy` takes too long for each merge.

- [x] 23. [Shared package and its dependencies — ./libngui/cmake/libngui-config.cmake.in:12-40] {Potential severity: Low} {Open question}
  - Affected unit/scope: `find_package(libngui)` asks for HarfBuzz, lunasvg, Skia and others, also when the libraries are shared. The comment gives the static libraries as the reason.
  - Unresolved premise: whether a program that links the shared libraries needs these packages. CI does not show it, because its shared job has them installed.
  - Needed evidence: a small program built against a shared installation without those packages.
  - Potential impact: users of shared libraries have to install packages for nothing.
  - **Decision and fix (2026-12-24):** Branch `fix/architecture-review-3-questions`: tested, a program that links a shared installation needs none of the packages if they are static. The package asks for a dependency only if the library is static or the dependency is itself shared, which the linker does look for; GoogleTest (for `testkit_main`) and what the static SDL3 platform needs stay. The CI job for the shared installation builds the tools without vcpkg's packages.

## 6. Systemic Patterns

- **P1 - A rule written out where it is needed.** About 45 places, by `grep` and reading: findings 5, 6, 7 and 8. Two of the rules already have a copy that behaves differently (`notification.cpp`, `GraphColumn`). The same pattern was P2 this morning and P1 this afternoon. It shrinks with each pass, but the copies found now are small enough that a separate campaign is not worth it.
- **P2 - Ported parts that no longer decide anything.** About 10 occurrences: findings 10 and 11, and possibly question 21. Release 0.2.0 breaks the API anyway and is the cheap moment for the public ones.
- **P3 - A document or check that claims more than is true.** 4 occurrences: findings 12, 13 (twice) and 16. Finding 1 is the honest counterpart: there the documents state the gap.

**Not findings - heavy but load-bearing** (checked and found justified): `Control::prepare_icon()`, since a control learns the scale only when it draws; the two overloads of `set_icon()` per control, which add the control's own flags; the proxies of the menu bar's overflow menu (ADR-063); serial numbers and repeated checks for life in menus and lists (ADR-150); `ListView` and `ColumnListView` as separate implementations (ADR-066); the full and the visible list of `OutlineListView`, with one owner since PR #519; the second thread-safe route to the display in `x11_has_compositor()`, because SDL's connection belongs to the main thread; the frame of the look as default in the gallery, which its README explains together with drawing on the CPU; the overlay ports, which differ from vcpkg's only as documented; macOS outside the required check, given the numbers in section 2; `docs` checking the site with a second generator until the date in ADR-156. The three overrides of `invalidate_layout()` that notice a removed child (`separator`, `group_box`, `scroll_view`) are documented at `View::remove_child()`; the comment audit of 2026-12-20 has already left a hook for this to the maintainer.
