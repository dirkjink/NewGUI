# Architecture & Appropriateness Analysis: NewGUI (`libngui` and its programs)

1. Identification of the Codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `958793a5d23682acb3a72a94a8f09a25fe8e91e6` (commit date 2026-12-23 10:23:48 +0100)
   - **Reference (Branch/Tag):** `refs/heads/main`; `git describe`: `v0.1.0-876-g958793a5` (876 commits after tag `v0.1.0`)
   - **Working tree:** clean before this report was written (no uncommitted or untracked changes). No archived snapshot was created or needed: the analyzed state is the commit.
   - **Applied architectural rules:** `./docs/adr/` (ADR-001 to ADR-157 at the analyzed commit; ADR-010, 011, 130 and 135 superseded, ADR-146 "Proposed", all others accepted), `./CONVENTION.md`, `./docs/project-structure.md`, `./docs/threading-model.md`, `./docs/canvas-core-profile-specification.md`, `./docs/concepts/`; conformance checks `./.github/scripts/check-area-order.py`, `check-sdl-boundary.py`, `check-file-sizes.py` with `./.github/file-size-allowlist.txt`, `check-layout.cmake`, `check-nodiscard.py`, `./.clang-tidy` (all tracked and unmodified = clean). External rule source: the specification of the template `cmake-canonical` (`https://dirkjink.github.io/cmake-canonical/spec/`); it was cited only through `./CONVENTION.md` and not opened; its revision: [MISSING - please supply].
2. Scope of the Analysis
   - **Included:** `./libngui/` (library, CMake modules, fuzz scaffold), `./ngui_hey/`, `./ngui_replay/`, `./ngui_demo/`, `./ngui_bench/`, `./CMakeLists.txt`, `./CMakePresets.json`, `./vcpkg.json`, `./.github/workflows/build.yml`, `./.github/scripts/` (relative to the workdir)
   - **Excluded:** build trees and generated output (`./build/`, `./cmake-build-debug/`, `./vcpkg_installed/`, `./docs/project/`, `./docs/tests/`), data (`./libngui/data/`, snapshot images), the generated table `./libngui/libngui/private/foundation/mime_table.cpp`, `./vcpkg-ports/`, third-party code (none is vendored). The consumers outside the workdir (CapitalBe, Beezer, NewGUI-macOS-Liquid-Glass) were searched for uses only.
   - **Test code:** not an analysis subject in full depth. Testability of the production code and the shape, link footprint and build cost of the test suite are read as architecture signals; `./libngui/tests/support/` was read in full.
3. Analysis Environment & Tools
   - **Target Environment:** GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2) with libstdc++ 13, `-std=c++23 -O3 -DNDEBUG -fPIC -fvisibility=hidden -Wall -Wextra -Wpedantic -Wconversion -Werror`, x86_64 Linux; taken from the existing `./build/ci/compile_commands.json` (624 commands). That tree dates from 2026-12-21, 1.5 days before the analyzed commit, and was only read.
   - **Supported toolchain matrix (per target):** all targets including public headers: GCC 13/14, Clang 19/20, MSVC 2022 17.x, Apple Clang from Xcode 16 (source: `./docs/TOOLSET.md`, `./.github/workflows/build.yml`). Consumers: C++23 (`cxx_std_23`, `PUBLIC`). No C++ modules.
   - **Distribution model & compatibility promises:** `ngui::ngui` and the libraries `ngui::remote`, `ngui::text`, `ngui::svg`, `ngui::skia`, `ngui::blend2d`, `ngui::sdl3`, `ngui::testkit`, `ngui::testkit_main` as an installed CMake package, static by default, shared possible. In 0.x the minor version is the compatibility level (`SameMinorVersion`, `SOVERSION 0.<minor>`; ADR-142); no stable API yet (`./README.md`). Test support of the headless platform and exports of `private/` are outside the promise (ADR-087, ADR-142). Look plugins are C++ shared libraries accepted only with a matching build key and interface version (ADR-052, currently 25).
   - **Build system:** CMake 4.5.1 (minimum 3.28), Ninja 1.11.1, vcpkg in manifest mode
   - **Analysis tools used:** own scripts for the include graph, area sizes, friend and cast counts and duplicate text windows; `ninja -t deps` and `.ninja_log` of `./build/ci` for reach and compile effort; `git log`; `gh` (read-only) for CI evidence; three of the project's checks in check-only mode. No configure, build, install, consumer compile or `cmake --graphviz` was run (no go-ahead). **Tool evidence:** `check-area-order.py`, `check-sdl-boundary.py` and `check-file-sizes.py` were run by me on the analyzed commit: checked, no diagnostic (20 listed exceptions of the area order). The `Build` workflow for the analyzed commit was still pending: **execution unknown**. The nearest completed run is 51258528925 on `3941ef522fd22950667b15533e8edc57302e809c`: `Layout`, `Nodiscard on results`, `Preset tidy` (with `misc-header-include-cycle`), both jobs `Standalone against an installation` (the consumer compile check, C++23) and the required check `Build` succeeded; `macOS (apple-clang)` was canceled.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/ARCHITECTURE_REVIEW-2026-12-23T10-37-06.md` (relative to the workdir)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for findings:** `<path relative to the workdir>:<line>`; findings about whole units name the target or directory

**Missing information, please supply for complete documentation:** the revision of the template's specification; users, performance budgets and a roadmap to 1.0.

---

## 1. Executive Summary

The means fit the purpose. Since the review of 2026-12-19 the structure has improved clearly: the areas of the library have a checked order, remote control is a library of its own, the compatibility layer is gone, and the shutdown has one bounded wait. I found no critical and no high finding. The include graph has no cycle, no public header includes a private one, and literal duplication across files is very small (about 890 lines, summed over file pairs, in about 100,000 lines of code).

Over- and under-engineering are about balanced (9 and 10 of 22 findings). The main remaining risk has changed its form: large classes were split into files, but not into owners. `Window` still has 75 data members, `TextView` changes its selection at 79 places in 5 files, and the state of the SDL platform is one open structure. The second theme is rules that exist once as a helper and again as copies; some copies already behave differently. In the physical view, one check compiles every public header separately and takes about 14 % of the compile effort. In the runtime view, dropped data takes a different route on Windows than the decision record describes. Nothing here needs a rewrite; every Medium finding can be worked off in small steps.

**Test verdict**

- **Testability of the architecture: good.** Clock, text system, backend, surface, platform, look and print service are replaceable, and tests use doubles for all of them. No preprocessor seam exists. A test shows that a program with messaging only links nothing of the toolkit.
- **Utilization and pyramid: used, heavy on public-API tests by design.** 1,453 functional test cases in 13 groups (947 of them in `api`), 367 unit test cases in 55 files, 41 fuzz targets with regression replay. They run in-process and headless. Functional tests take 46 % of the summed compile effort.
- **Most significant gaps and anomalies:**
  - The main-thread queue and cursor cache of the SDL platform are tested only through the whole platform (finding 4).
  - The Windows drop protocol has a second producer, which only Windows CI can check (finding 5).
  - The full static analysis delays the evidence for `main`: more runs are canceled than completed (finding 19).
  - Not assessable: run times of single tests (not evaluated).

## 2. Problem Baseline & Methodology

**Core domain.** A cross-platform UI toolkit in the shape of Haiku's Interface Kit: one looper thread per window, messages, a retained view tree, a layout engine, exchangeable looks, and a recording canvas rendered by a backend (source: `./README.md`).

**Requirements, scale, team.**
- One maintainer: 2,120 of 2,152 commits under one name, the rest Dependabot and an AI assistant (`git shortlog`).
- About 150,900 lines of production sources, about 100,200 without comments and blank lines (own count); 28,500 lines of unit tests and fuzz targets next to the code, 103,800 in `./libngui/tests/`. Largest areas: widgets 47,200, core 15,600, gfx 15,200, platform 13,800, look 13,300, layout 12,400.
- Version 0.1.0 is tagged. Known consumers: CapitalBe and Beezer (both pinned to an older commit) and the macOS look, which is built as a look plugin.
- **Assumption:** the consumers belong to the maintainer; no third-party user is documented.

**Forces that still hold:** Haiku's public shape (ADR-017, ADR-074); a core without dependencies (ADR-094); libc++ without floating-point `from_chars`; the macOS look for the 41 look hooks with defaults, 40 of which no look in this repository overrides; shortage of hosted macOS runners (canceled in 2 of the 4 runs inspected). **Forces that have expired:** unchanged Haiku drawing code in the decorators (finding 13), recovery from failed allocations in `Region` (finding 12), the renaming of the API (finding 18).

**Physical structure.**
- Targets: the core, `remote`, and one library per third-party dependency.
- Include graph: 574 translation units, 0 cycles, 154 public headers, 0 edges to `private/`.
- Rebuild reach in `./build/ci` (translation units of 624 / share of 3,127 s summed compile effort): `gfx/display_list.hpp` 403 / 80 %, `message.hpp` 347 / 71 %, `look/control_look.hpp` 324 / 69 %, `view.hpp` 281 / 64 %, `window.hpp` 180 / 47 %.
- The effort figures are an estimate: the log mixes several builds under load, and some entries are compiler-cache hits.

**Runtime flows traced.**
- *Shutdown:* `Application::run()` ends → every window gets `quit_now` and is waited for → the remaining loopers end, all within one shared patience, stragglers named on stderr → the platform is withdrawn once unused → the remote server is joined. Every step has an owner; the unbounded wait of the previous finding 6 is fixed.
- *Window to SDL:* window thread → `PlatformState::queue()` → one coalesced wake event → `run_work()` on the main thread → SDL; events come back through a pure translation to the window's messenger.
- *Failure:* no thread for a looper, no platform window, no remote thread: each is reported and cleaned up by its owner.
- *Drop of data:* see finding 5.

**State of the previous review.** Its 26 entries were checked where a unit touched them. Really done: the area order, the remote library, the end of the compatibility layer, the shutdown, the shared label and field items, the split of the native features. Done only in part: finding 1 (files, not state), 4 (one file counted, not the group; finding 17), 12 (the SVG export; finding 8), 13 (one loader; finding 17). Decided by the maintainer and not raised again: the display-list format, the plugin loader, the constraint solver, SDL hiding, forward declarations in `view.hpp`.

**Method and review depth.** I read the rules, build descriptors, checks and CI evidence and measured graph and build cost myself. The source reading was split over six read-only sub-agents, one per unit. I re-checked against the code the locations and counts that the findings rest on, and dropped what did not hold: a reported finding on foreign writes to the menu selection was wrong, all 39 accesses in the tracker are reads.

**Known blind spots.**
- Not read, or only in part: some layout sources (`layout_views`, `layouter`, `layout_pass`, `layout_context`, `space_layout_item`), `remote/details/hey.*`, the second half of `test/snapshot.cpp`, a third of `gfx/private/region_support.cpp`, and the documentation comments of large headers.
- Windows and macOS behavior is inferred from source.
- No run-time measurement was made for the review; statements about run-time cost were open questions. They were measured afterwards (questions 24 to 27).

## 3. Statistics

| Severity | Findings | Over-engineering | Under-engineering | Drift |
|---|---|---|---|---|
| 🔴 Critical | 0 | 0 | 0 | 0 |
| 🟠 High | 0 | 0 | 0 | 0 |
| 🟡 Medium | 6 | 2 | 3 | 1 |
| 🟢 Low | 16 | 7 | 7 | 2 |
| **Total** | **22** | **9** | **10** | **3** |

- Open questions (not counted above): 7, all answered on 2026-12-23
- Systemic patterns: 4

## 4. Ranking Table

| Unit | Score | Rationale | Review depth |
|---|---|---|---|
| `Window`, `View`, `Application`, `./libngui/libngui/private/` | 5 | Center of friend graph and change history | full (documentation comments partly skipped) |
| Text and list widgets (`TextView`, lists, scroll bars) | 5 | Largest classes, not read last time | full |
| Menus and controls | 4 | Friend cluster, repeated control logic | full, small gaps in `alert.cpp`, `color_control.cpp`, `control_icon.cpp`, `menu_symbols.cpp` |
| `./libngui/libngui/look/` with decorators | 4 | Interface with 96 virtuals, three ports | full (runs of override declarations skimmed) |
| `./libngui/libngui/platform/` including native files | 4 | Threads, native code, split shortly before | full |
| `./libngui/libngui/gfx/` | 4 | Central abstraction, two raster backends | full, except parts of `region_support.cpp`, `color_conversion.cpp` and `picture.*` |
| Messaging core | 4 | Concurrency, home-grown lock and clock | full (typed accessors as declarations; replacement decided) |
| Build topology and CI | 4 | Target cut, options, evidence | full for library and test descriptors; targeted for the workflow (triggers, job list, matrix jobs, required check) |
| `./libngui/libngui/layout/` | 3 | Four layouters and the builder | targeted (solvers and builder read, see blind spots) |
| `./libngui/libngui/text/`, `svg/`, `print/`, `locale/` | 3 | Seams to third-party and system libraries | full (`unicode_block.hpp` in part) |
| `./libngui/libngui/remote/` | 3 | New library boundary | full, except `details/hey.*` |
| Test kit, `./libngui/tests/` | 3 | Shipped test support | targeted (`support/` full, rest by structure) |
| `./.github/scripts/` | 2 | Home-grown tooling | targeted |
| Programs `./ngui_*/` | 1 | Small programs | not reviewed (sizes only) |
| Generated tables, data | 1 | Generated or data | not reviewed |

## 5. Findings

### 🔴 Critical

None.

### 🟠 High

None.

### 🟡 Medium

- [x] 1. [`Window` — ./libngui/libngui/window.hpp:836-1128, ./libngui/libngui/window/] {Medium} {Confidence: medium} {Under-engineering} {Boundaries & Responsibilities}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The two clusters have owners in `window/private/`: `WindowDrag` (the drag started in the window, the one over it, the drop from another application) and `LookFrame` (the decorator with its look, the mouse on it, its cursor, its geometry and whether it needs drawing). `Window` has 67 data members instead of 75, and eleven private functions fewer while two came in. It has 8 friends instead of 7, since `WindowDrag` reaches into the window's views and popups. "Hidden by its feel" is one function, `is_away_by_feel()`. Focus, capture and rendering stay as they are, as recommended.
  - The class was split into files; most of its state still has one flat owner.
    - Actual structure: 75 data members (77 before), 111 private member functions (about 125 before), 39 dispatch cases, 7 friends (14 before). Real owners now are the window registry, `ShortcutTable`, `ExternalDrop` and, in part, `PopupSurfaces`. `FrameMouse` and `WindowPictures` are friends with static functions on `Window&` and own nothing. The drag state (`drag_`, `drag_over_`, `drag_view_`, `drop_`), which the previous review recommended to extract first, is still in `Window`, although `window_drag.cpp` holds its code.
    - Solved problem / justifying force: ADR-149 and ADR-157 justify the files, ADR-057 the single dispatch, ADR-074 the public shape. None of the ADRs opened decides that the state is flat. The previous finding is marked "Done as far as decided", without saying who decided the rest.
    - Cost: every private signature stands in a header that 180 of 624 translation units include (47 % of the summed compile effort). 32 of 75 members are used in three or more files. The condition for "hidden by its feel" is written twice (`./libngui/libngui/window/window_frame.cpp:325-328`, `./libngui/libngui/window/window_geometry.cpp:179-182`).
    - Evidence: counts by script over the class body and the 12 sources; `ninja -t deps`. In favor of the split: `window.hpp` changed in 10 % of the library commits since the last extraction, against 14 % before (small sample).
    - Proportionate alternative: give the two cohesive clusters an owner, as was done for the shortcuts: the drag, and the frame the look draws (`decorator_`, `decorator_look_`, `frame_tracking_`, `frame_cursor_`, `frame_dirty_`, `look_frames_`). Leave focus, capture and rendering as they are. Cost: one indirection each; benefit: about ten members and their functions leave the header.
    - Reversibility: good; all private, one cluster at a time.

- [x] 2. [`TextView` — ./libngui/libngui/widgets/text_view.hpp:990-1035, ./libngui/libngui/widgets/text_view/, ./libngui/libngui/widgets/private/text_undo_buffer.hpp] {Medium} {Confidence: medium} {Under-engineering} {Coupling & Cohesion}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `TextSelection` (`widgets/private/text_selection.hpp`) holds the three offsets and is changed only through named transitions: `collapse_to()`, `set_range()`, `move_caret()`, `text_inserted()`, `text_removed()`. None of the direct assignments is left. `TextComposition` does the same for the input method's text. Both have unit tests. One rule moved: the caret now follows removed text in `text_removed()` itself, not only in `erase()`, so it no longer stays behind when a subclass calls `delete_text()` directly. The undo classes still hold the view and read the selection through it; that was not part of the alternative.
  - Layout and styles are real collaborators; selection, input-method composition and undo are not.
    - Actual structure: the selection (`sel_start_`, `sel_end_`, `caret_offset_`) is assigned at 79 places in 5 files (`text_view.cpp` 33, keys 31, editing 9, mouse 3, accessibility 3). The undo classes hold a `TextView*` and read its members. The composition is plain data whose rules are member functions.
    - Solved problem / justifying force: Haiku's virtual hooks require edits to pass through the view (ADR-017); ADR-149 justifies the files. No reason for the flat selection was found.
    - Cost: any new edit or key path has to keep three offsets consistent by hand. At least ten defects fixed on 2026-12-19 and 2026-12-21 concerned the consistency of selection, undo or composition (for example 18, 24, 27 and 50 to 53 in `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T20-52-47.md`). Some of them came from overridden hooks and would have occurred anyway.
    - Evidence: assignment count by `grep`; member list of the class; the defect reports.
    - Proportionate alternative: a small value type for the selection with a few named transitions (collapse, set, text inserted, text removed), then the same for the composition. No document or controller framework. Cost: one internal type and stepwise conversion of the assignments; benefit: one place for the rule.
    - Reversibility: high; private.

- [x] 3. [`OutlineListView` — ./libngui/libngui/widgets/outline_list_view.hpp:406-407, ./libngui/libngui/widgets/outline_list_view.cpp:10-11, :659-733, :948-1024, :1044-1128] {Medium} {Confidence: medium} {Over-engineering} {Boundaries & Responsibilities}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `ListView` owns every item, the hidden ones too, in one pool. Its order, like the full list of the outline, consists of pointers, so expanding, collapsing and sorting only change that order. `hidden_`, `take_hidden()` and the sort that restored the order are gone. The pool is in the base class, not in the full list as proposed, because the base adds and removes items itself. `ListView::items()` returns `std::span<ListItem* const>`: a source break, for 0.2.0.
  - Whether an item is visible is expressed by which container owns it.
    - Actual structure: `full_list_` holds the order as raw pointers. The visible items are owned by the base class, the hidden ones by the map `hidden_`. Expanding, collapsing, adding, removing and sorting move the ownership between them.
    - Solved problem / justifying force: Haiku's API needs two index spaces, not two owners. The file header states the split without a reason; no ADR decides it. The likely cause is `ListView::items()`, which returns a span of `unique_ptr`; the only use found in library, tests and programs is one test.
    - Cost: ten places that move or drop items of the map, and a sort to restore an order that `full_list_` already has. Two fixed lifetime defects name exactly this invariant (`./docs/assessment/DEFECT_ANALYSIS-2026-11-30T22-43-12.md` number 7, `DEFECT_ANALYSIS-2026-12-06T09-48-07.md` number 16).
    - Evidence: `grep` for `hidden_` and `take_hidden`. The counter-example is in the same directory: `ColumnListView` owns one tree and derives its visible rows (`./libngui/libngui/widgets/column_list_view/column_list_view_tree.cpp:318-353`).
    - Proportionate alternative: the full list owns every item; the visible list is a derived list of pointers. The public index functions stay the same. Cost: `ListView`'s storage and the type of `items()` change.
    - Reversibility: medium. One public return type changes, which is cheap in 0.x and fits the break planned for 0.2.0.

- [x] 4. [State of the SDL platform — ./libngui/libngui/platform/sdl3/private/sdl_platform_state.hpp:55-374, ./libngui/libngui/platform/sdl3/private/sdl_window_state.hpp:39-147] {Medium} {Confidence: medium} {Under-engineering} {Boundaries & Responsibilities}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `PlatformState` consists of owners with their own lock or thread: `MainThreadQueue`, `WindowTable`, `CursorCache`, `GpuRenderer`, `NotificationService` and `AccentService`. The fields of `WindowState` stand in one nested structure per access rule (`fixed`, `guarded`, `main`, `hits`). The queue needs no SDL and has unit tests; the cursor cache is still tested through the platform only. The compiler still does not check the rules; the name at each use states them.
  - The split by system sorted the functions; the state remained one open structure.
    - Actual structure: `PlatformState` makes every member public and joins the main-thread queue, the window map, the cursor cache, the GPU backend, notifications, accent color and the macOS menu owner. `WindowState` is one flat structure with four access rules: its lock, a frame lock, main thread only, and fixed after publication.
    - Solved problem / justifying force: ADR-002, ADR-003 and ADR-072 justify the queue and the shared lifetime. ADR-157 only sorts directories. The comment gives "grouped by their use" as the reason for the flat form.
    - Cost: whoever uses a field has to find its rule in a comment of 27 lines, which itself says that nothing checks it (`sdl_window_state.hpp:39`). The queue cannot be tested without the platform.
    - Evidence: most groups have exactly one user file (by `grep`): notifications and accent `sdl_platform_services.cpp`, GPU backend and fonts `sdl_gpu.cpp`, menu owner `sdl_window.cpp`.
    - Proportionate alternative: small owners as members (queue, cursor cache, GPU renderer), and the fields of `WindowState` in nested structures, one per access rule. No new virtual functions. Cost: more names; benefit: the access rule stands in the code.
    - Reversibility: good; private to the SDL library.

- [x] 5. [Drops on Windows — ./libngui/libngui/platform/sdl3/windows/ole_drag_drop.cpp:366-403, :549-559] {Medium} {Confidence: high for the structure, medium for the weight} {Drift} {Consistency}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The second alternative, since the first is not possible: `DoDragDrop()` runs its own loop on the main thread, inside the processing of SDL's events, so a drop pushed into SDL's queue would arrive only after a drag of our own has ended. ADR-078 gives that reason now, and the messages of a drop are made in one place for every system (`drop_message()`, `drop_data_message()` in `sdl_events.cpp`). The drop messages on Windows have their "when", and so has the mouse release after a system drag on Windows and macOS.
  - On Windows, dropped data does not take the route that ADR-078 describes.
    - Actual structure: X11 (`./libngui/libngui/platform/sdl3/linux/x11_drop_target.cpp:83-90`) and macOS push a `DropPayload` into SDL's queue, which `append_drop_payload()` turns into messages (`./libngui/libngui/platform/sdl3/sdl_events.cpp:188-202`). The Windows target builds the messages itself and sends them directly to the window.
    - Solved problem / justifying force: ADR-078 (accepted), line 47: "Drop data travels as a `DropPayload` event through SDL's queue, so it stays in order with SDL's begin and position events." The table in that ADR says that Windows uses a drop target of its own; no text says that it skips the queue. `./libngui/libngui/platform/sdl3/private/system_drag_drop.hpp` states the difference without a reason.
    - Cost: the internal message protocol has two producers, one of which only Windows CI can check. They already differ: `./libngui/libngui/app_defs.hpp` promises a "when" on every platform event, and the Windows drop messages have none.
    - Evidence: the code at the lines named; `send()` adds "where" only.
    - Proportionate alternative: the Windows target pushes the same events as the other two. If the modal loop of OLE forbids that, add the reason to ADR-078 and share the code that builds the messages.
    - Reversibility: good; private. Can only be verified in Windows CI.

- [x] 6. [Check of the public headers — ./libngui/tests/platform_macros/CMakeLists.txt:44-67, target `ngui_platform_macro_check`] {Medium} {Confidence: medium} {Over-engineering} {Physical Design & Build Topology}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): One source includes all public headers after the system's, one more the GoogleTest header. One source per header remains behind the option `LIBNGUI_CHECK_EACH_HEADER`, which the CI job "Default options" turns on. The two sources build in 1.7 s in `./build/ci`; a clash put in for a trial was reported with the header's line. ADR-129 has the reason.
  - One translation unit per public header, in almost every build configuration, to find clashes with macros.
    - Actual structure: 151 generated sources, each with the system's headers and one public header, built with the tests on Linux and Windows.
    - Solved problem / justifying force: ADR-129 justifies the check. It says "one translation unit each" but gives no reason for that form. A clash with a macro shows just as well when all headers follow the system's headers in one source. What only the separate form shows is a header that does not compile on its own.
    - Cost: 441 s of 3,127 s summed compile effort in `./build/ci` (14 %), median 2.9 s per source. It also widens every rebuild: 66 of the 347 units that depend on `message.hpp` belong to this check.
    - Evidence: `.ninja_log` of `./build/ci`, `./build/skia` (403 s) and `./build/ci-gcc14` (445 s). The logs mix several builds, so the share is an estimate.
    - Proportionate alternative: one source with all headers in every configuration (plus one for the GoogleTest header), and the separate form in a single CI job. Both properties stay checked; a clash is reported with the header's line as before.
    - Reversibility: trivial; a test build script and one sentence in ADR-129.

### 🟢 Low

- [x] 7. [Press and release of controls — ./libngui/libngui/widgets/check_box.cpp:139-187, ./libngui/libngui/widgets/radio_button.cpp:208-238, ./libngui/libngui/widgets/switch.cpp:88-122, ./libngui/libngui/widgets/button.cpp:294-332, ./libngui/libngui/widgets/picture_button.cpp:86-135] {Low} {Confidence: high} {Under-engineering} {Coupling & Cohesion}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `widgets/private/press.hpp` decides for all five controls whether a press goes on and what the mouse shows meanwhile. They behave alike now: a control disabled during the press does not fire, which the check box and others did before. A test covers it.
  - The rule "press, track, release" is written five times, and the copies differ.
    - Evidence: 198 lines of code in five controls, three of them nearly equal (38, 35 and 33 lines). `PictureButton` does not invoke when it was disabled during the press; the other four check only `is_tracking()`, and `Control::set_enabled()` does not end the tracking. The defect analysis of 2026-12-19 lists this as "Seen, not changed".
    - Justifying force: ADR-060 requires asynchronous tracking, not one copy per class. Cost: every correction of the rule has to be made five times, and one was made once.
    - Proportionate alternative: one private helper for check box, radio button and switch; the two buttons share at least the rule for the release. Reversibility: good, private.

- [x] 8. [Helpers that exist, and their copies — ./libngui/libngui/private/foundation/utf8_text.hpp:31, ./libngui/libngui/gfx/private/hex_color.hpp, ./libngui/libngui/private/foundation/utf8_path.hpp, ./libngui/libngui/gfx/private/device_box.hpp:75-82] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The copies are gone. `append_utf8()` joined `utf8_text.hpp`, and the new `private/foundation/decimal_text.hpp` replaces the number parsers; both have unit tests. Two results changed: a byte that is no UTF-8 is no trigger of a menu item any more, and the color control reads `#rrggbb` as the color well does.
  - Small rules exist as an internal helper and are written again elsewhere.
    - Evidence: decoding UTF-8 in `menu_tracker.cpp:105-136`, `menu_layout.cpp:74-100` and `menu_item.cpp:121-135` (the copies accept malformed sequences, the helper does not); encoding UTF-8 in `menu_item.cpp:100-118` and `gfx/dump/dump.cpp:120-136`; "#rrggbb" in `color_control.cpp:947-962` and `color_well.cpp:436-457`; paths in `file_panel.cpp:83-86` (without the helper's protection against invalid names on Windows); the inset of a rounded frame in `gfx/svg_export/svg_export_backend.cpp:636-644`; decimal numbers in `svg/media_queries.cpp:66`, `svg/lunasvg_renderer.cpp:134`, `svg/icon_gamma.cpp:105` and `print/print_panels.cpp:73`, with no shared helper yet. All paths are below `./libngui/libngui/` (the first five files in `widgets/`).
    - Justifying force: libc++ without floating-point `from_chars` justifies one hand-written number parser, not four. ADR-157 gives `private/foundation/` exactly this role. Cost: about 12 places with different rules for bad input.
    - Proportionate alternative: call the existing helpers; add one UTF-8 encoder and one decimal reader to `private/foundation/`. Reversibility: trivial.

- [x] 9. [Capabilities in the look registry — ./libngui/libngui/look/look_registry.cpp:94, :118, :167, ./libngui/libngui/window/window_frame.cpp:96-99, :110-116] {Low} {Confidence: high for the missing caller, medium for the effect} {Drift} {Boundaries & Responsibilities}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `LookRegistry::backend_caps()` asks the preferred backend unless a program called `set_backend_caps()`, so a look is checked against what the windows draw with. A test covers it.
  - The registry never learns what the active backend can do.
    - Evidence: specification 18.4, L9 requires the check "against the `Caps` of the active backend". `set_backend_caps()` is called by one test only, so `set_current()` always checks against the defaults, while `Window::set_control_look()` uses the capabilities of the window's backend. By reading: a look that needs `bezier_paths` is accepted for one window and refused for the application, even with Skia.
    - Cost: one rule with two answers. No look in this repository is affected; an external look with extended needs would be.
    - Proportionate alternative: set the capabilities where the backend is chosen, or have `set_current()` ask the preferred backend. Reversibility: good.

- [x] 10. [Overloads with radii in `ControlLook` — ./libngui/libngui/look/control_look.hpp:419-663, :1126-1174] {Low} {Confidence: high} {Over-engineering} {Library & ABI Boundaries}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The overloads are ordinary functions that call six protected virtual ones with optional radii (`do_draw_button_frame()` and its neighbors). 45 pure virtual functions remain of 55. ADR-050 has an addendum; interface version 26. External looks must be adapted.
  - Ten of 55 pure virtual functions are variants with corner radii that no control calls.
    - Evidence: `draw_button_frame`, `draw_button_background`, `draw_button_with_pop_up_background`, `draw_menu_field_frame` and `draw_menu_field_background`, each with one and with four radii. Outside the looks only the test kit calls them; CapitalBe and Beezer do not. The look Be ignores the radii and forwards (`./libngui/libngui/look/be/be_control_look_button.cpp:158-233`); the external macOS look forwards as well.
    - Justifying force: ADR-050 keeps Haiku's 55 methods with their overloads. That carries the callable shape, not one virtual function per overload. Cost: ten forwarding functions in each of four looks.
    - Proportionate alternative: keep the overloads as ordinary functions that forward to one virtual function with optional radii. Needs a short amendment of ADR-050. Reversibility: breaks external looks once; combine it with 0.2.0.

- [x] 11. [Order of bidirectional text — ./libngui/libngui/text/text_system.hpp:422-439, ./libngui/libngui/text/text_system.cpp:337-363, ./libngui/libngui/text/font_text_system_shaping.cpp:263-286] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `order_paragraph()` is the only virtual function; `visual_runs()` and `paragraph_direction()` are ordinary functions on top of it. The cache per thread is gone. External text systems override `order_paragraph()`.
  - Three virtual functions answer one question.
    - Evidence: `TextLayout` calls only `order_paragraph()` (`./libngui/libngui/text/text_layout.cpp:961`). `visual_runs()` and `paragraph_direction()` are called in production only by the default adapter of `order_paragraph()`. The versions in `FontTextSystem`, with a cache per thread, are reached only by tests and a fuzz target.
    - Justifying force: the cache served calls line by line, which the change of 2026-12-22 ended. Cost: about 65 lines, one cached paragraph per thread, three functions to keep consistent.
    - Proportionate alternative: `order_paragraph()` stays the only virtual function; the other two become ordinary functions on top of it; the cache goes. Reversibility: source break for external text systems, cheap in 0.x.

- [x] 12. [Memory of `Region` — ./libngui/libngui/gfx/region.cpp:99, :182, :340, :368-392, ./libngui/libngui/gfx/private/region_support.cpp:128-162, :308] {Low} {Confidence: high} {Over-engineering} {Home-grown Standard Facility}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The rectangles are in a `std::vector`; the only rectangle of a region stays in the object. The `bool` results, the exceptions from the static analysis and the two tests of a failed allocation are gone; the set operations return their region. ADR-032 and ADR-015 say so.
  - `Region` manages its memory by hand to survive a failed allocation, which the library no longer promises.
    - Evidence: ADR-032 and ADR-015 keep `malloc`/`realloc` because a vector throws and to keep the difference to Haiku small. ADR-151 (2026-12) decides: "Running out of memory ends the program." None of the three refers to this contradiction. The second reason is weak by now, since the file was renamed and restructured.
    - Cost: ten allocation and release sites, `bool` results passed through the band functions, exceptions from the static analysis, two tests for this case only.
    - Proportionate alternative: a `std::vector` for the rectangles with the single rectangle kept inline; the algorithm stays. Update ADR-032 and ADR-015. If a benchmark shows a need for the present form, record that instead. Reversibility: good, internal.

- [x] 13. [`Decorator` — ./libngui/libngui/look/decorator.cpp:69-139, :795-814, ./libngui/libngui/look/private/decorator.hpp:56-66] {Low} {Confidence: high} {Over-engineering} {Unnecessary Indirection}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `Decorator` reads the state through its base's getters and uses `WindowLook`; the second enumeration is gone. Each look makes its own frame with `make_decorator<>()`, so the base's source no longer includes its subclasses.
  - The base of the three window frames copies the state its own base class already holds.
    - Evidence: `WindowDecorator` holds look, flags, title, size and the pressed part. `Decorator` copies them into fields of its own, with a second enumeration of the same six looks and a function that maps one to the other. `make_decorator()` picks one of three subclasses by a string, so the base's source includes its subclasses.
    - Justifying force: the copy kept Haiku's drawing code unchanged (ADR-106); that code has since been rewritten (ADR-153). Cost: about 60 lines; every new state value is entered twice.
    - Proportionate alternative: use the base's getters and `WindowLook`. Reversibility: free, private.

- [x] 14. [`ListView` and its subclass — ./libngui/libngui/widgets/list_view.cpp:63, :804-811, :861] {Low} {Confidence: high} {Structural violation: under-engineering} {Layering & Dependencies}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `ListView` asks the private virtual function `is_outline()`, and `ListItem::accessible_name()` is virtual. An application's own items name themselves to screen readers; a test covers it.
  - The base class asks whether it is an `OutlineListView`, and only one item type has an accessible name.
    - Evidence: `look_kind()` does `dynamic_cast<const OutlineListView*>(this)`, so `list_view.cpp` includes the derived class's header, against the principle that a base does not know its subclasses. `get_accessible_items()` takes a name only from `StringItem`. `ColumnListView` has a hook for it (`Column::get_field_text`).
    - Justifying force: ADR-125 needs the kinds, not the cast. Cost: an application with its own items must override the whole method so that a screen reader can name them.
    - Proportionate alternative: a private virtual function for the kind; one virtual function on `ListItem` for its text. Reversibility: good; the second is an addition to the API.

- [x] 15. [Scroll range — ./libngui/libngui/widgets/list_view_selection.cpp:403-446, ./libngui/libngui/widgets/column_list_view/column_list_view_layout.cpp:302-326, ./libngui/libngui/widgets/text_view/text_view_mouse.cpp:522-554, ./libngui/libngui/widgets/scroll_view.cpp:197-229] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `widgets/private/scroll_extent.hpp` sets range and proportion for all of them, and the lists fill their bar again when everything fits (tested). The time of a double click is one constant.
  - Range and proportion of a scroll bar are computed in four places, per axis.
    - Evidence: eight blocks, about 130 lines; they differ in resetting the value and the proportion when everything fits. The double-click time of 500 ms is defined four times in `./libngui/libngui/widgets/`.
    - Justifying force: three copies come from the port, the fourth is new code. Cost: small, but each correction has four places.
    - Proportionate alternative: one internal function for range and proportion, one constant for the click time. No common base class for the lists: their selection, drag and paging rules really differ. Reversibility: good.

- [x] 16. [`PlatformWindow::set_target()` — ./libngui/libngui/platform/extension/platform.hpp:283] {Low} {Confidence: high} {Over-engineering} {Premature Abstraction}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): Removed; `WindowSpec::target` is the target for the window's life. External platforms drop the function.
  - A pure virtual function that only tests call.
    - Evidence: call sites of all 48 virtual functions of the platform interface were searched; this is the only one without a production caller. The Windows drop target keeps the messenger from the window's creation and ignores a change (finding 5).
    - Justifying force: none found in the ADRs. Cost: every platform and test double must implement it.
    - Proportionate alternative: remove it and fix the target at creation, or name the consumer. Reversibility: public extension interface; cheap in 0.x.

- [x] 17. [Leftovers in the SDL platform — ./libngui/libngui/platform/sdl3/sdl_window.cpp, ./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:257, ./libngui/libngui/platform/sdl3/linux/linux_input_shape.cpp:102-137, :326-341] {Low} {Confidence: high} {Under-engineering} {Consistency}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `null/null_accesskit_bridge.cpp` stands in for the bridge, chosen in the source list, so the SDL sources have no condition for AccessKit left. `linux_input_shape.cpp` uses `SymbolBinder` in both places. The question for a compositor under X11 has the macro `LIBNGUI_WITH_XLIB`.
  - Two consolidations marked as done stop short.
    - Evidence: `sdl_platform.cpp` has 6 conditional blocks, as recorded, but its group of common SDL files has 28; 11 of them serve AccessKit, the only optional feature without a stand-in. `SymbolBinder` was made for binding library functions, yet `linux_input_shape.cpp` binds 15 by hand. The question whether X11 has a compositor still depends on the macro for drag and drop.
    - Justifying force: ADR-080 explains the macOS blocks, which should stay. Nothing found for the rest. Cost: about 35 lines and four files with conditions for one member.
    - Proportionate alternative: a stand-in for the AccessKit bridge chosen in the source list, `SymbolBinder` in both places, a macro of its own for Xlib. Reversibility: good.

- [x] 18. [Tool of the renaming — ./.github/scripts/rename-area.py, ./.github/scripts/rename-overrides.json, ./.github/scripts/rename-report.yaml] {Low} {Confidence: medium} {Over-engineering} {Speculative Generality}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The three files are removed; ADR-134 names `f1cb158a` as the last commit that has them.
  - The tool for a finished migration is still kept and maintained.
    - Evidence: 1,017 lines for step 4 of ADR-134, which ended on 2026-12-12. Only the ADR refers to them; two later commits had to adapt them (2026-12-19 and 2026-12-22). CapitalBe and Beezer already use the new names; the old ones remain there in a few files, those inspected being comments.
    - Justifying force: none found for further runs; the planned change of the message fields needs a script that goes by the type of the object. Category note: this is speculative generality, counted as over-engineering. Cost: small, on each change of the conventions.
    - Proportionate alternative: remove the three files and name the last commit that has them in ADR-134. Reversibility: free, Git keeps them.

- [x] 19. [Evidence for `main` — ./.github/workflows/build.yml:44-46, :313-340] {Low} {Confidence: high for the numbers, medium for the remedy} {Under-engineering} {Physical Design & Build Topology}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The full clang-tidy run is a workflow of its own, `.github/workflows/tidy.yml`, with its own concurrency group; `build.yml` runs clang-tidy only for pull requests. The effect shows after the merge.
  - One long job holds the place of all others, so most states of `main` are never checked as a whole.
    - Evidence: of 91 `Build` runs for pushes to `main` since 2026-12-19, 24 succeeded, 10 failed, 55 were canceled and 2 are open. The full clang-tidy run takes 92 to 129 minutes; every other job in the four runs inspected took 25 minutes or less. All share one concurrency group, in which a waiting run is replaced by the next push. The analyzed commit had no completed run; 382 files changed since the last completed run (`git diff --stat`).
    - Justifying force: the group saves runners, and pull requests are checked separately, with clang-tidy on the affected files only. That limits the risk to what appears after merging. Cost: a failure on `main` surfaces hours and many merges later.
    - Proportionate alternative: the full clang-tidy run in a workflow and group of its own; the other jobs then finish per push within about half an hour. Reversibility: trivial.

- [x] 20. [State without a reader — ./libngui/libngui/widgets/menu.hpp:494, ./libngui/libngui/widgets/text_view.hpp:807, ./libngui/libngui/widgets/scroll_bar.cpp:160, :175-176] {Low} {Confidence: high} {Over-engineering} {Premature Abstraction}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `superbounds_`, the scroll bar's pointer to itself and the state of its arrows are removed; the `clauses` went with finding 2.
  - Members left from the port are written and never used.
    - Evidence: `Menu::superbounds_`, the `clauses` of the input method and `ScrollBar::Private::scroll_bar` are only written; `up_arrows_enabled` and `down_arrows_enabled` only trigger a redraw that looks the same (each by `grep`).
    - Justifying force: none found. Cost: a reader looks for a meaning that is not there.
    - Proportionate alternative: remove them, or draw the clauses if that is planned. Reversibility: trivial.

- [x] 21. [Copied test doubles — ./libngui/tests/layout/layout_core_test.cpp:83, ./libngui/tests/look/look_defaults_test.cpp:37, ./libngui/tests/api/window_test.cpp:248, ./libngui/tests/gfx/dump_backend_test.cpp:238] {Low} {Confidence: medium} {Under-engineering} {Testability & Test Architecture}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): The shared doubles are in `tests/support/` (`foreign_surface.hpp`, `look_drawing.hpp`, `refusing_clipboard.hpp`, `wrap_item.hpp`). Two platforms that refuse and one item that wraps stay where they are, since they refuse or compute something else.
  - A few doubles are copied into three or four files instead of `./libngui/tests/support/`.
    - Evidence: `WrapItem` (4 files, 124 lines), `Drawing` (4 files, 83 lines), `RefusingPlatform` and `ForeignSurface` (3 files each). Setup is otherwise shared well: 111 files include `fixed_text_system.hpp`.
    - Cost: about 340 lines of about 104,000; a change of the platform or layout interface has to be repeated.
    - Proportionate alternative: move them when one of the files is next touched. Reversibility: trivial.

- [x] 22. [Decision records and comments — ./docs/adr/, ./libngui/libngui/look/] {Low} {Confidence: high} {Drift} {Consistency}
  - **Fix:** PR #519 (`refactor/assessment-2026-12-23`): ADR-047, 048, 051, 075, 127 and 150 and the comments of the decorators and `control_look.hpp` follow the code. ADR-127 follows ADR-140.
  - Several accepted records describe something the code no longer does.
    - Evidence:
      - ADR-127:36 lets the color well invoke its message on every change; the code invokes the modification message until the picker closes (`./libngui/libngui/widgets/color_well.cpp:324-325`, after ADR-140).
      - ADR-048:28 names the errors `InvalidArgument` and `NotFound`; the code returns `already_exists` and `io_error`.
      - ADR-051:21 and three decorator headers say "ported line by line"; ADR-051 itself says further down that this has ended.
      - ADR-075 lists the libraries loaded at run time without `libwayland-client` and `libXext`.
      - ADR-150:86-88 names a function `Window::view_with_token()` that does not exist and two that it "replaces" but that remain.
      - ADR-047:26 still refers to the dissolved compatibility layer, and `control_look.hpp:272` to the removed `flags()`.
    - Cost: ADRs are the source of justifying forces here; a reader has to check each against the code.
    - Proportionate alternative: correct them in one pass. For ADR-127 the maintainer decides whether the record or the code is right. Reversibility: free.

### ❔ Open Questions

- [x] 23. [Lock of the looper — ./libngui/libngui/looper.cpp:229, :643-651] {Potential severity: Low} {Open question}
  - **Answer:** Nothing can wait for it, and no program calls the functions (searched: NewGUI, demo, CapitalBe, Beezer, the macOS look). **Fix:** PR #519 (`refactor/assessment-2026-12-23`): `lock()`, `unlock()` and `is_locked()` are gone, with the lock itself (the maintainer's decision; ADR-019, addendum).
  - Affected unit/scope: `Looper::lock()`, `unlock()`, `is_locked()` and the lock taken for every message.
  - Unresolved premise: whether anything can ever wait for this lock. ADR-019 forbids locking from outside, and `lock()` refuses any other thread. `./docs/threading-model.md` documents the lock but names no purpose.
  - Needed evidence: a program that calls these functions, or the maintainer's reason to keep them as Haiku's API.
  - Potential impact: three public functions and one lock cycle per message without effect.

- [x] 24. [Includes of the look interface — ./libngui/libngui/look/control_look.hpp] {Potential severity: Medium} {Open question}
  - **Answer:** Too little to act on. Alone, the header costs 0.53 s more than the standard headers it needs anyway (1.09 s against 0.56 s, GCC 13, `-O3`), `view.hpp` 1.34 s. In `./build/ci` 283 of 598 translation units include it now. 227 of them get the text system, the display list and the backend through `view.hpp` in any case. Forward declarations could help the other 56: at most 56 × 0.53 s = 30 s of 5,682 s summed compile time (0.5 %). No change.
  - Affected unit/scope: 324 of 624 translation units, 69 % of the summed compile effort.
  - Unresolved premise: how much the full includes of text system, canvas and backend cost, which are used mostly by reference. For `view.hpp` the maintainer declined the change as unmeasured.
  - Needed evidence: a build outside the workdir with forward declarations, or `-ftime-trace`.
  - Potential impact: if large, the most expensive header for daily work after the drawing types.

- [x] 25. [Long text without wrapping — ./libngui/libngui/widgets/text_view.cpp:1076, :1109] {Potential severity: Low to Medium} {Open question}
  - **Answer:** Yes. One typed character took 67 ms in 200 KB of unwrapped text with lines of 80 bytes (20 KB: 6.3 ms). **Fix:** PR #519 (`refactor/assessment-2026-12-23`): the text is laid out once, and `TextLayout::set_width()` aligns the lines afterwards: 34 ms and 3.1 ms, old and new code measured side by side. Wrapped text was always laid out once per edit and takes 84 ms at 200 KB; laying out only the changed paragraph would be a separate change (ADR-042, addendum).
  - Affected unit/scope: `TextView::refresh_layout()`, every text field included.
  - Unresolved premise: whether laying out the whole text twice on each edit matters.
  - Needed evidence: a benchmark of typing into long unwrapped text. The last one measured 15.7 ms for one layout of 200 KB.
  - Potential impact: visible delay in large texts.

- [x] 26. [Queues without a limit — ./libngui/libngui/looper.hpp:64, ./libngui/libngui/platform/sdl3/private/sdl_platform_state.hpp:84] {Potential severity: Low to Medium} {Open question}
  - **Answer:** Slow drawing is harmless, a slow `mouse_moved()` is not. At 1,000 moves a second, at most 200 messages waited with 200 ms for each frame, but 2,413 after 3 s with 5 ms for each move; the window then lagged by 12 s. **Fix:** PR #519 (`refactor/assessment-2026-12-23`): a mouse move that waited longer than 20 ms gives way to a newer one right behind it, as in Haiku (the maintainer's decision; ADR-072, addendum): at most 29 messages waited in the same measurement, and the window caught up in 28 ms. The other messages keep having no limit. The work for the main thread is combined for frames and, since question 27, for accessibility. The notifications on Windows were not measured.
  - Affected unit/scope: messages of a looper, work for the main thread, notifications on Windows (those over D-Bus stop at 100).
  - Unresolved premise: whether a blocked window can collect events without bound. Updates are combined; no combining of mouse moves was found.
  - Needed evidence: queue length and memory with a view that draws slowly.
  - Potential impact: a window that catches up on old input after a pause.

- [x] 27. [Accessibility updates — ./libngui/libngui/platform/sdl3/sdl_window.cpp:297] {Potential severity: Low} {Open question}
  - **Answer:** It matters for large trees. One push takes 0.2 ms for 100 nodes, 1.9 ms for 1,000 and 10.5 ms for 5,000 on the main thread (median, Linux, assistive technology listening on a bus of the test's own, no real screen reader), and each queued one passed on the same newest tree. **Fix:** PR #519 (`refactor/assessment-2026-12-23`): one push is pending per window (ADR-081, addendum).
  - Affected unit/scope: one update with the whole tree per change, not combined as frames are.
  - Unresolved premise: whether this matters with a screen reader and a window that changes quickly.
  - Needed evidence: a measurement in that situation.
  - Potential impact: load on the main thread.

- [x] 28. [Keyboard in lists — ./libngui/libngui/widgets/list_view_selection.cpp, ./libngui/libngui/widgets/column_list_view/column_list_view_views.cpp] {Potential severity: Low} {Open question}
  - **Answer:** The difference is intended (the maintainer's decision): `ListView` follows Haiku, `ColumnListView` has a focus row of its own. **Fix:** PR #519 (`refactor/assessment-2026-12-23`): ADR-066 (addendum) and both class descriptions name the differences; the behavior stays.
  - Affected unit/scope: Shift, Page and Space in `ListView` and `ColumnListView`.
  - Unresolved premise: whether the different behavior is intended. ADR-066 does not list it.
  - Needed evidence: a decision by the maintainer.
  - Potential impact: two behaviors for the same keys in one program.

- [x] 29. [Spacing with a look per window — ./libngui/libngui/layout/layout_utils.cpp] {Potential severity: Low} {Open question}
  - **Answer:** No such program was found: `Window::set_control_look()` is called only in tests (searched: NewGUI, demo, CapitalBe, Beezer). No change; ADR-062 keeps recording the limit.
  - Affected unit/scope: `compose_spacing()` uses the application's look, controls use that of their window. ADR-062 records this.
  - Unresolved premise: whether programs combine looks with different spacing.
  - Needed evidence: such a program.
  - Potential impact: spacing that does not fit the window's look.

## 6. Systemic Patterns

- **P1 - Split into files, not into owners.** 3 occurrences, by member and assignment counts: `Window` (finding 1), `TextView` (2), the SDL platform (4). The file size limit (ADR-149) and the directories (ADR-157) made the code easier to find, but a rule on file length cannot tell whether state has an owner. The good examples are in the same code: `ShortcutTable`, `TextStyleBuffer`, `MenuTracker`.
- **P2 - A rule written again next to its helper.** About 30 places, by `grep` and reading: findings 5, 7, 8, 15 and 17, and small ones in the platform (three rules for the name of the text type, three copies of the size check of notification icons). At least four copies behave differently from the original. Literal duplication is not the problem; the text differs, the rule is the same.
- **P3 - Structures that outlived their reason.** 6 occurrences: findings 11, 12, 13, 16, 18 and 20. In the first three and in 18 a later decision or change removed the reason. A line "what this makes unnecessary" in a new ADR would catch most of them.
- **P4 - Records and status lines ahead of or behind the code.** About 10 occurrences: finding 22, and four entries of the previous review that are marked done but hold only for part of their subject (findings 1, 8 and 17).

**Not findings - heavy but load-bearing** (checked and found justified): the recording canvas with immutable display lists (ADR-025); the split into backend and surface with two raster backends and test doubles; the platform interface, 47 of whose 48 functions have production callers; `ControlLook` as one responsibility, where 40 hooks serve the external macOS look; `PlatformEventObserver` and `RemoteServices` with one implementation each, which keep the toolkit out of programs that only send messages (ADR-152, ADR-154); `WidgetWindowAccess`, which narrows ten widget sources to a list of operations; `Locker`, which serves the main thread while it waits; the own PNG writer, catalog reader and region algorithm in a core without dependencies; the four layouters, all in use; a `ColumnListView` of its own for reasons of license (ADR-066); the stand-ins for missing native features, which are compiled so that they do not decay.
