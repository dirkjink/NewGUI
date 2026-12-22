# Code & Defect Analysis: NewGUI (library `ngui`, platform layers, tools)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (remote `origin`)
   - **Commit (full object ID, SHA-1 object format):** `e7dde8d91666c519ccc03a74e480f6b2f8d2a711` (merge of PR #327, committed 2026-12-06 01:13:24 +01:00)
   - **Reference (branch/tag):** `refs/heads/main` / no tag
   - **Working tree:** clean (no uncommitted or untracked changes within the scope; `git status --porcelain` was empty before this report was written). This report is the only file created afterwards, and it is outside the scope. The analyzed state can be fully reconstructed from the commit.
   - **Previous analyses (read-only history, not modified):** `./docs/assessment/DEFECT_ANALYSIS-2026-11-30T22-43-12.md` (commit `3c28827b514c2b061478e2b2f0d64f9d5c4af1f5`, called "the base report" below; its section 7 records the fixes) and `./docs/assessment/DEFECT_ANALYSIS-2026-12-01T07-05-28.md` (Phase-3 verification of the base report). 215 commits lie between `3c28827` and the analyzed commit (`git log --oneline 3c28827..e7dde8d | wc -l`).
2. Scope of the analysis
   - **Included:** `./src/` (all `*.cpp`, `*.h`, `*.mm`), `./include/ngui/` (public headers, including inline and template code), `./tools/hey/main.cpp`, `./tools/replay/main.cpp` (relative to the workdir). In total 434 files and about 141,300 lines.
   - **Excluded:**
     - vendored or installed third-party code (`./vcpkg_installed/`, `./ports/` overlay ports; only the patch files in `./ports/plutovg/` and `./ports/lunasvg/` were read, to judge NewGUI's own guards);
     - build output (`./build/`);
     - generated documentation and reports (`./docs/project/`, `./docs/api/`, `./snapshot-report/`);
     - data files (`./data/`), benchmarks (`./bench/`), examples (`./examples/`);
     - the generator script `./tools/mime/generate-mime-table.py`. `./src/MimeTable.cpp` is generated from it and was only skimmed.
   - **Test-scope variant:** (b). `./tests/` (206 `*.cpp`, including 38 libFuzzer targets in `./tests/fuzz/`) was consulted as coverage evidence only: per examined risk path, which test covers it, what it asserts, and where the search ended. Test quality was not assessed.
3. Analysis environment & tools
   - **Target environment (analyzed):** GCC 13.3.0 (`/usr/bin/c++`, Ubuntu 13.3.0-6ubuntu2~24.04.1) with libstdc++ 13 (`__GLIBCXX__ 20240904`), `-std=c++23` (`CXX_EXTENSIONS OFF`, no modules; `__cpp_range_based_for` = 202211L, so P2718 is implemented), x86_64 Linux (glibc 2.39), LP64 Itanium ABI.
   - **Other supported toolchains** (CI matrix `./.github/workflows/build.yml`, run 47586597711 on this commit, all 15 jobs green; not executed here):
     - GCC 13 and 14 and Clang 19 and 20 on ubuntu-24.04 (libstdc++);
     - MSVC 19.44.35230.0 (VS 2022), `/W4 /permissive- /utf-8 /Zc:__cplusplus` plus `cxx_std_23` from `./cmake/NguiCompilerOptions.cmake`. The exact language switch CMake derives from `cxx_std_23` does not appear in the CI log: [MISSING - please supply: MSVC compile command line, e.g. from a Windows `compile_commands.json`];
     - AppleClang on macos-15 arm64 (libc++).

     Findings that apply to only one of them are attributed to it.
   - **Build system:** CMake 3.28.3 + Ninja 1.11.1, presets from `./CMakePresets.json`. Package manager vcpkg (manifest `./vcpkg.json`, overlay ports `./ports/`).
   - **Analyzed build configuration:** preset `ci` = `RelWithDebInfo`:
     - Flags: `-O2 -g -DNDEBUG -std=c++23 -fPIC -Wall -Wextra -Wpedantic -Wdate-time -Werror -ffile-prefix-map=…`. Exceptions and RTTI are on. No sanitizers, no `-ffast-math`, no `-fno-strict-aliasing`/`-fwrapv`, no standard-library hardening (`_GLIBCXX_ASSERTIONS` not set), and no `_FORTIFY_SOURCE` set by the project.
     - Source of the flags: `./build/ci/compile_commands.json` (entry for `./src/Window.cpp`, written 2026-12-05 19:27) and `./build/ci/CMakeCache.txt`. `./cmake/NguiCompilerOptions.cmake` at the analyzed commit adds only `-ffile-prefix-map` entries and the Release strip option compared with the base report.
     - The SDL3, Skia, Blend2D and AccessKit code paths are built by preset `skia` (same compile flags, `./build/skia/compile_commands.json`).
     - **Every `assert` is compiled out in every configuration that CI tests or ships.**
   - **Analysis tools used:**
     - manual static review by eight parallel reviewers, one per subsystem, each following Phase 2 and Phase 3 of the method;
     - verification of every High and most Medium findings against the source by the lead reviewer (`sed -n`/`grep -n` at the cited lines);
     - `git grep` pattern counts; `gh` for CI evidence, including the nightly fuzz logs and the downloaded finding artifact of run 47513345822 (stored outside the workdir).
     - Read-only, outside the workdir: the sources of SDL 3.4.20 and accesskit-c in `~/vcpkg/buildtrees/`, for event-memory and adapter-drop semantics.
     - No `.clang-tidy` exists in the repository.
     - **Nothing was compiled or executed for this report** (Phase 3 needs the user's go-ahead).
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-06T09-48-07.md` (relative to the workdir; prefix + ISO 8601 timestamp)
   - **Scope root (relative to the workdir):** `./` (subdirectories as listed under "Included")
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>` (e.g. `./src/Window.cpp:2956`)

---

## 1. Executive summary

The 72 findings of the base report are fixed at this commit, with a few exceptions:
- 7 are only partly fixed: 3, 15, 17, 19, 26, 32 and Q13/Q17.
- 3 fixes introduced new defects:
  - #249 (finding 69) adds a null dereference when a drop handler quits its window;
  - c651b21 (finding 45) misplaces the caret at every CR LF line end;
  - the new Blend2D `ShapeRows` code reintroduces the unclamped casts that finding 51 removed.

The defensive layers stay strong: every parser of untrusted input that the base report checked still bounds its allocations, and the platform hand-off now serves main-thread work in its waits. **No Critical finding** was established. This review finds 39 new confirmed findings (5 High, 17 Medium, 17 Low) and 16 open questions, in four clusters:

1. **User hooks running in the middle of a mutation** (the base report's pattern 2, still the largest source of memory defects):
   - a layout use-after-free with horizontally aligned layouts;
   - a menu-bar use-after-free when an item is removed while the bar tracks with an overflow menu;
   - the drag/`Quit()` null dereference;
   - the skipped detach in `BView::_Detach`;
   - three selection-hook paths in the list views.
2. **Waits that cannot end.** These are all hangs:
   - the application never quits while a constructed but never-run `BWindow` exists;
   - Shift+Tab with the focus in a popup spins the window thread (a gap in the fix of finding 3);
   - the static `Snapshot`/`CaptureFrame` forms deadlock in message filters, and `CaptureFrame` deadlocks on the main thread with GPU rendering;
   - the macOS accent lock is held across `OnMain`;
   - `DisableRemoteControl()` on the application thread freezes the UI for 10 s.
3. **Work bounded by count, not by cost.** Three of the last four nightly fuzz runs failed with timeouts (TextStyle twice, SvgCursor once). For TextStyle the mechanism was established statically: text without break opportunities is re-measured from each line start to the end of the text, which is O(n²) per layout in production and O(n³) with the fuzz harness's placeholder text system. Related findings:
   - the display-list budget counts operations, not their payload;
   - `.mo` header entries escape the copy budget;
   - message unflattening is quadratic in the field count.
4. **Numeric edge cases:** an int64 overflow in `ConvertBits` that turns into an out-of-bounds read, and NaN layout weights, tab locations and clip shapes.

**Test verdict (variant b, test quality not assessed).** Each finding records its covering test, what that test asserts, and the search scope. For all 5 High findings, no test that exercises the triggering condition was found within the searched scope (`./tests/**`, including `./tests/fuzz/`). The existing tests cover neighbouring paths. For example:
- `./tests/WindowTest.cpp:801` covers Shift+Tab without any focus, not a focus in a popup;
- `./tests/layout/GroupGridTest.cpp:413` covers vertical alignment, not horizontal;
- `./tests/MenuTest.cpp:610` uses a menu bar without an overflow.

None of the list, outline, column or menu-bar fuzz targets overrides a hook or drives mouse tracking, so these defect classes are out of fuzz reach. No statement is made about the suite as a whole.

## 2. Scope & methodology

- **Analyzed:** `./src/**`, `./include/ngui/**`, `./tools/hey/`, `./tools/replay/`. **Not analyzed:** see the metadata block (third-party code, build output, data, benchmarks, examples, generated files).
- **Test-scope variant:** (b). Tests were read only to name the covering test, its assertion, and where the search ended.
- **Method:**
  - Eight reviewers worked one subsystem each: messaging/application core, window/view, platform layers, text, lists/menus, layout/controls, graphics/SVG, remote/I-O/locale/print.
  - Each reviewer first re-verified the base report's findings in its area against the analyzed commit, then reviewed the code changed since `3c28827`, then the rest at the depth in section 4.
  - The lead reviewer re-read the decisive lines of every High finding and of most Medium findings. Items that failed Phase 3 are listed per area in the reviewers' working notes and are not reported. Examples: lround out of range (unspecified, not UB), filter self-destruction (Haiku behaviour), and SDL event-string lifetime (checked against SDL 3.4.20).
- **Achieved review depth (summary of section 4):**
  - All score-5 and score-4 files were read `full`.
  - `./src/TextControl.cpp` and the four macOS files that were `not reviewed` last time (`CocoaMenuBar.mm`, `CocoaAccent.mm`, `CocoaStacking.mm`, `CocoaNotifications.mm`) are now `full`.
  - Score 2–3 controls and layout plumbing were read `targeted` or `full` as listed.
  - `./src/looks/**` and `./src/compat/**` (drawing ports, score 1–2) were `skimmed` via grep for integer conversions, divisions and indexing.
- **Detected stack:**
  - **Toolchain and build:** see the metadata block.
  - **C++23 usage:** C++23 without modules. `std::expected<T, ngui::Error>` is the error model (390 occurrences in `./include/`). Exceptions are enabled but are not supposed to cross the API (`./CONVENTIONS.md` §3.2).
  - **Concurrency:**
    - The main thread runs `BApplication::Run()` and the SDL event loop.
    - One detached `std::thread` per `BLooper`/`BWindow`.
    - Window threads reach SDL through `Queue` (asynchronous) or `OnMain` (synchronous, promise/future, `./src/platform/sdl3/SdlPlatform.cpp:601-625`).
    - Main-thread waits in `BLocker`, the reply waits, the looper-end wait and `QuitAll` serve the platform work queue (`./src/LooperPort.h:249-259`, ADR-002).
    - Other threads: the `SystemClock` timer thread, the remote-control server thread, D-Bus/WinRT notification and accent threads, and AccessKit's AT-SPI thread.
  - **Memory model:** `unique_ptr` ownership with Haiku-style raw back-pointers.
  - **I/O:** local sockets (remote control), `.mo` catalogs, font files, PNG/PDF/SVG export, recordings (written via temp file and rename since #237), CUPS/GDI printing, D-Bus via `dlopen`, X11 XDND/INCR, OLE, the Cocoa pasteboard, and macOS user notifications.
- **Existing static and dynamic analysis** (configured / demonstrably executed / result):
  - **Compiler warnings** `-Wall -Wextra -Wpedantic -Werror` (MSVC `/W4 /WX`): configured and executed. Build run 47586597711 on the analyzed commit passed all compile jobs, including MSVC, AppleClang and both reproducibility jobs.
  - **CodeQL:** configured and executed. Run on this commit: success. Its results were not read.
  - **libFuzzer + ASan + UBSan** (`-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined`, `./cmake/NguiCompilerOptions.cmake:41-48`): configured in `./.github/workflows/fuzz.yml` (`-timeout=25`) and executed nightly. Results of the last 10 runs (`gh run list --workflow fuzz.yml`): 6 success, 4 failure.
    - 2026-12-05, run 47513345822 on `fd5aafe`: `Fuzz (TextStyle)` timeout after 29 s, 38 of 39 jobs green.
    - 2026-12-03, run 47008813363 on `2679940`: `Fuzz (SvgCursor)` timeout after 32 s.
    - 2026-12-01, run 46732235885 on `1ec53b4`: `Fuzz (TextStyle)` timeout after 33 s.
    - 2026-11-27: `Fuzz (VectorIcon)`. This one is very likely fixed by c298f1d (`./ports/lunasvg/unclosed-style-comment.patch`).

    The sanitizers instrument only the paths the fuzz targets reach, and their reports are unsymbolized in CI ("invalid path to external symbolizer").
  - **TSan, MSan, Valgrind:** not configured in CI. Per the project memory, Valgrind runs are done locally.
  - **Coverage:** gcov via preset `docs`. Not evaluated for this report.
- **Local verification:** none (no go-ahead for Phase 3 yet). Every evidence status below is "static argument".
- **Known limitations:**
  - Linux/GCC view only; Windows- and macOS-only findings rest on reading the code.
  - The AccessKit Rust crate is not on the machine (Q3).
  - The fuzz timeouts were analyzed from the inputs and the code, not replayed.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---|---|---|---|---|
| Runtime defect | 0 | 5 | 17 | 15 | 37 |
| Maintainability risk | 0 | 0 | 0 | 2 | 2 |
| Build/link defect, Coverage gap, Convention deviation | 0 | 0 | 0 | 0 | 0 |
| **Total confirmed** | **0** | **5** | **17** | **17** | **39** |

- **Open questions:** 16 (not counted above). Two of them are carried over from the base report (Q2 → Q1, Q4 → Q2), one is re-assessed with new evidence (Q6 → Q3), and the base report's Q8 became finding 10.
- **Systemic patterns:** 10 (section 6).
- **Re-verification of the base report:**

  | Status | Findings |
  |---|---|
  | Verified fixed | 1, 2, 4–14, 16, 18, 20–25, 27–31, 33–44, 46–50, 52–72 (some of them with a fix that caused a new defect; see the next row) |
  | Partly fixed | 3, 15, 17, 19, 26, 32 |
  | Fixed, but the fix introduced a new defect | 45, 51, 69 |
  | Open questions answered | Q1, Q3, Q5, Q7, Q9–Q12, Q14–Q16, Q18–Q21 |
  | Open questions partly answered | Q13, Q17 |
  | Open questions still open | Q2, Q4, Q6 |
  | Open questions confirmed as defects | Q8 |

## 4. File-ranking table

The score reflects the likelihood of defects and determines the review depth only, never severity. Depth is the depth actually achieved.

| File | Score | Depth | Rationale |
|---|---|---|---|
| ./src/Window.cpp | 5 | full | 703 lines changed since the base; event dispatch, drag, popups, decorator/material/input shape, quit, static snapshot forms |
| ./src/View.cpp | 5 | full | view-tree mutation, attach/detach hooks, follow-mode resize |
| ./src/TextView.cpp | 5 | full | offsets, undo, IME, bidi caret logic; full relayout per edit |
| ./src/TextLayout.cpp | 5 | full | line breaking, `_Measure`, paragraphs (fix of 45), carets |
| ./src/Application.cpp, ./src/Looper.cpp, ./src/LooperPort.cpp, ./src/LooperPort.h, ./src/Locker.cpp | 5 | full | quit protocol, served waits, looper thread lifetime |
| ./src/platform/sdl3/SdlPlatform.cpp | 5 | full | `OnMain`/`Queue`, window state lifetime, accent and notification locks, GPU teardown |
| ./src/platform/sdl3/X11DragDrop.cpp | 5 | full | XDND/INCR parsing, per-drop state, event-hook globals |
| ./src/ListView.cpp, ./src/OutlineListView.cpp, ./src/ColumnListView.cpp | 5 | full | selection indices across hooks, ownership moves |
| ./src/Menu.cpp, ./src/MenuTracker.cpp, ./src/MenuTracker.h | 5 | full | tracking state machine, overflow lending, `Stop()` liveness |
| ./src/gfx/DisplayList.cpp, ./include/ngui/gfx/DisplayList.h | 5 | full | deserialize validation, op budget |
| ./src/svg/LunaSvgRenderer.cpp | 5 | full | far guard, SvgCursor timeout lead |
| ./src/remote/LocalSocket.cpp, ./src/remote/RemoteControl.cpp | 5 | full | framing, slice waits, server thread lifetime |
| ./src/record/Recording.cpp, ./src/locale/Catalog.cpp | 5 | full | write checks and atomic save; `.mo` bounds and copy budget |
| ./src/Message.cpp, ./src/Messenger.cpp, ./src/MessageRunner.cpp, ./src/Clock.cpp, ./src/Clipboard.cpp, ./src/ApplicationPrivate.h, ./src/FrameTrace.cpp/.h | 4 | full | unflatten, reply waits, timer races, PlatformUse; FrameTrace new |
| ./include/ngui/Window.h, ./include/ngui/View.h | 4 | full | contracts and member order |
| ./src/ToolTip.cpp | 4 | full | popup ownership, close ordering |
| ./src/TextSystem.cpp, ./src/TextStyleBuffer.cpp/.h, ./src/text/FontTextSystem.cpp, ./src/text/CoreTextSource.cpp (new), ./src/text/FontconfigSource.cpp, ./src/text/DirectWriteSource.cpp, ./src/text/FontSource.cpp | 4 | full | placeholder carets, runs, font caches and fallback, CF/COM ownership |
| ./src/ColumnListViewViews.cpp, ./src/ColumnListViewPrivate.h, ./src/MenuItem.cpp, ./src/MenuBar.cpp, ./src/PopUpMenu.cpp, ./src/MenuPrivate.h | 4 | full | raw row/column pointers, overflow proxies, `Go()` |
| ./src/platform/HeadlessPlatform.cpp, ./src/platform/sdl3/SdlEvents.cpp, ./src/platform/sdl3/OleDragDrop.cpp, ./src/platform/sdl3/AccessKitBridge.cpp | 4 | full | locks, drop payloads, COM refcounts, AccessKit callbacks |
| ./src/WindowDecorator.cpp + ./include/ngui/WindowDecorator.h (new), ./src/decor/Decorator.cpp/.h | 4 | full | decorator interface, tab location casts |
| ./include/ngui/platform/Platform.h, SdlPlatform.h, HeadlessPlatform.h | 4 | full (HeadlessPlatform.h declarations skimmed) | threading contracts |
| ./include/ngui/LayoutBuilder.h | 4 | full | failed-add paths (finding 9, #247) |
| ./src/TwoDimensionalLayout.cpp, ./src/SplitLayout.cpp/.h, ./src/layout/*.cpp/*.h | 4 | full | aligned layouts, height for width, solver casts |
| ./src/ColorWell.cpp/.h (new), ./src/Switch.cpp/.h (new), ./src/ControlLook.cpp + ./include/ngui/ControlLook.h | 4 | full | picker popup lifetime, new default look code |
| ./src/ScrollBar.cpp, ./src/Slider.cpp, ./src/AbstractSpinner.cpp, ./src/TabView.cpp | 4 | full | value/range math, tab bookkeeping |
| ./src/ColorConversion.cpp/.h, ./src/Bitmap.cpp, ./src/gfx/RegionSupport.cpp/.h, ./src/gfx/Region.cpp | 4 | full | offset arithmetic, realloc bookkeeping |
| ./src/gfx/blend2d/Blend2DBackend.cpp, ./src/gfx/skia/SkiaBackend.cpp | 4 | full | new `ShapeRows`, clip handling, device conversion |
| ./src/Cursor.cpp, ./src/IconUtils.cpp, ./src/gfx/ImageRegistry.cpp | 4 | full | SVG cursors, icon cache, registry lock order |
| ./src/remote/LocalSocket.h, ./src/remote/RemoteServer.h, ./src/RemoteSource.h, ./src/remote/Hey.cpp/.h, ./src/locale/PluralForms.cpp/.h, ./src/locale/Formats.cpp, ./src/Utf8Path.h (new) | 4 | full | contracts, parser bounds, path conversion |
| ./src/print/SkiaPrintService.cpp, ./src/print/CupsPrinters.cpp, ./src/print/GdiPrinters.cpp, ./src/print/SystemPrinters.h | 4 | full | print targets, dlopen handles |
| ./src/Handler.cpp, ./src/MessageFilter.cpp, ./src/ScriptingSupport.h | 3 | full | handler chain, filter matching, index overflow |
| ./src/ToolTipPopup.h, ./src/ViewPrivate.h, ./src/ViewText.h, ./src/WindowList.h, ./src/ScreenFrame.h, ./src/CursorState.h, ./src/PlatformEvent.h, ./src/Accessibility.cpp | 3 | full | small helpers |
| ./src/Font.cpp, ./src/TextInput.cpp/.h, ./src/TruncateString.cpp, ./src/TextControl.cpp | 3 | full | font wrappers, IME hooks; TextControl now completely |
| ./src/platform/sdl3/Dbus*.cpp/.h, WinNotifications.cpp, WinAccent.cpp, WinStacking.cpp, ./src/platform/CpuPresenter.cpp, ./src/platform/PlatformRegistry.cpp | 3 | full | worker threads, reconnect |
| ./src/platform/sdl3/CocoaInputShape.mm/.h, CocoaMaterials.mm/.h (new), CocoaDragDrop.mm, CocoaMenuBar.mm, CocoaAccent.mm, CocoaStacking.mm, CocoaNotifications.mm/.h | 3 | full | ARC (`./src/CMakeLists.txt:409-412`), main-thread rules |
| ./src/svg/MediaQueries.cpp, ./src/svg/IconGamma.cpp/.h, ./src/gfx/SvgExportBackend.cpp, ./src/gfx/Dump.cpp, ./src/gfx/Canvas.cpp, ./src/gfx/DisplayListBuilder.cpp/.h, ./src/ControlIcon.cpp, ./src/Shape.cpp, ./src/gfx/skia/PdfDocument.cpp | 3 | full | linear preprocessing, recursion caps, export |
| ./src/gfx/RRect.cpp, ./src/gfx/Path.cpp | 3 | targeted | `Normalized`/`_FitFactor` (`:43-69`); `Flatten` |
| ./ports/plutovg/*.patch, ./ports/lunasvg/*.patch | 3 | full | patches only, to judge the far-coordinate guard |
| ./src/LookPlugins.cpp, ./src/locale/LocaleRoster.cpp, ./src/FilePanel.cpp, ./src/PrintJob.cpp, ./src/PrintPanels.cpp/.h, ./include/ngui/RemoteControl.h | 3 | full | plugin lifetime (Q1), catalog registry, settings hand-off |
| ./src/GridLayout.cpp, ./src/GroupLayout.cpp, ./src/Layout.cpp | 3 | targeted | `ItemRemoved`, dimensions, weights, spacing; Layout.cpp lines 1–330 |
| ./src/ScrollView.cpp, ./src/ChannelSlider.cpp, ./src/ChannelControl.cpp, ./src/Spinner.cpp, ./src/ColorControl.cpp | 3 | targeted | diff since the base, prior findings 66–68, casts, hex parsing |
| ./src/MenuField.cpp | 3 | targeted | constructor, MouseDown, KeyDown, SetEnabled, `_InitMenuBar`, `_AddMenu`, layout items, diff |
| ./src/ColumnTypes.cpp, ./src/ListItem.cpp, ./src/StringItem.cpp, ./src/MenuFieldBar.cpp/.h, ./src/OptionPopUp.cpp, ./src/OptionControl.cpp | 2–3 | full | casts guarded by `AcceptsField`, thin logic |
| ./src/Invoker.cpp, ./src/PropertyInfo.cpp, ./src/Environment.cpp, ./src/ProcessInfo.cpp, ./src/DragData.cpp, ./src/locale/NumberGrouping.cpp/.h, ./src/locale/Languages.cpp/.h, ./src/gfx/BackendRegistry.cpp, ./src/Polygon.cpp, ./src/Picture.cpp, ./src/gfx/PngWriter.cpp, ./src/gfx/LinearGradient.cpp, ./src/platform/sdl3/FrameHit.h | 2 | full | thin logic |
| ./tools/hey/main.cpp, ./tools/replay/main.cpp, ./src/test/Snapshot.cpp, ./src/test/ImageCompare.cpp, ./src/test/Render.cpp, ./src/test/GTestMain.cpp | 2 | full | CLI front ends, test kit file I/O |
| ./src/test/Driver.cpp, ./src/test/Image.cpp, ./src/test/Lint.cpp, ./src/test/Report.cpp/.h | 2 | targeted | Driver :301-306 and :440-470; Image :244-295; Lint :190-210; Report :54-62 and :183-218 |
| ./src/Notification.cpp | 2 | targeted | `Send()` and PlatformUse only |
| ./src/CardLayout.cpp, ./src/LayoutItem.cpp, ./src/LayoutUtils.cpp, ./src/ViewLayoutItem.cpp, ./src/LayoutViews.cpp, ./src/SplitView.cpp, ./src/Box.cpp, ./src/DecimalSpinner.cpp, ./src/CheckBox.cpp, ./src/RadioButton.cpp, ./src/Button.cpp, ./src/SeparatorView.cpp, ./src/StatusBar.cpp, ./src/Alert.cpp, ./src/Hsl.cpp, ./src/Palette.cpp, ./src/LookRegistry.cpp, ./src/gfx/Backend.cpp, ./include/ngui/FilePanel.h | 2 | targeted | index guards, `SetLayout` overrides, diffs since the base, cast grep |
| ./src/MenuSymbols.cpp | 1–2 | targeted | enum vs. array size |
| ./src/MimeType.cpp, ./src/gfx/DumpBackend.cpp | 2 | skimmed | string scans, text formatting |
| ./src/Control.cpp, ./src/StringView.cpp, ./src/PictureButton.cpp, ./src/SpaceLayoutItem.cpp, ./src/AbstractLayoutItem.cpp, ./src/AbstractLayout.cpp, ./src/LayoutContext.cpp | 2 | skimmed | cast and index grep, no hits worth tracing |
| ./src/looks/** (haiku, be, flat, PortedLook.h) | 2 | skimmed | int-cast, division and index grep; PRs #325–#327 touched menu, window and list code, not the look math |
| ./src/compat/** | 1 | skimmed | cast grep |
| ./src/MimeTable.cpp | 1 | skimmed | generated data table |
| ./src/Version.cpp, ./src/Error.cpp, ./src/gfx/DumpNumber.h | 1 | full | trivial |
| remaining `./include/ngui/**` headers not named above | 1–3 | targeted / skimmed | declarations; inline code reviewed with the owning `.cpp` |

## 5. Findings

Every evidence status is a **static argument**: nothing was executed (see section 2). The covering-test field follows variant (b).

### 🔴 Critical

No finding met the Critical criteria. No undefined behavior on a path that every normal run takes was established: each High finding below needs a specific, though supported, usage pattern.

### 🟠 High

- [x] 1. [./src/Window.cpp:2956] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #337 (`fix/window-view-2`): `_DragTo` stops when a synchronous delivery to its own views ended or replaced the drag (checked by drag number); `_EndDrag` takes the drag over and closes its image before the views hear it is gone; `_DragTrack` clears `fDragView` before the Exited hook. Test `DragTest.AWindowMayQuitWhileItsDragEnds` (SIGSEGV without the fix).
  - A drop on the dragging window whose handler calls `Quit()` dereferences a null `fDrag`. `_DragTo` delivers the drop to its own window synchronously, and `Quit()` → `_ClosePopups()` → `_EndDrag()` resets `fDrag` (`:2985`). Back in `_DragTo`, `:2956-2957` write through the null `unique_ptr`. This regression comes from #249, the fix of finding 69, which made `Quit()` end the drag.
    - Violated contract/invariant: `Quit()` on the window's own thread inside `MessageReceived` is supported (`./include/ngui/Looper.h:71-74`, `./include/ngui/Window.h:582-586`, tests `./tests/WindowTest.cpp:987-1100`). `_DragTo` assumes `fDrag` survives the delivery.
    - Feasible path: a view's `MouseDown` calls `DragMessage()` → release over a view of the same window → `_MouseEvent` `./src/Window.cpp:3132` → `_DragTo` → `send(over, track)` `:2951` (synchronous for its own window, `:2922-2927`) → `_DragTrack` → `_DispatchNested` (`./src/Looper.cpp:273-274`) → `BWindow::DispatchMessage` → the target's `MessageReceived` calls `Quit()` → `./src/Window.cpp:564-568` → `_EndDrag` `:2985` → back at `:2956`: null dereference.
      - Second route: an Exited hook that quits during `send(fDrag->over, gone)` (`:2937`) faults at `:2939`.
    - Triggering condition & premises: a drag inside one window, dropped on a handler that closes the window directly (for example a "drop the file here, then close" dialog). Deterministic.
    - Covering test: no test found within the searched scope. `./tests/DragTest.cpp` (all TESTs) has no drop handler that quits, and `./tests/WindowTest.cpp:1093` tests `Quit()` with an open menu only. Searched `./tests/*.cpp` for `DragMessage` together with `Quit()`.
    - Impact: crash (undefined behavior, SIGSEGV); unsaved data is lost.
  - Fix strategy: after each synchronous `send`/hook in `_DragTo`, re-check `fDrag` (or a drag number captured before the call) and return if the drag is gone.

- [x] 2. [./src/Window.cpp:3377] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #337 (`fix/window-view-2`): keyboard navigation walks and wraps within the surface of the focus (the window's root view or the popup's root), so Shift+Tab ends and Tab never leaves a popup. Test `WindowTest.TabStaysInThePopupOfTheFocus` (hang without the fix).
  - Shift+Tab with the focus inside a popup spins the window thread for ever. `_FindPreviousNavigable` stops only when it returns to the focus or when there was no focus. From a focus in a popup, the walk climbs to the popup root, whose parent is `nullptr`, then jumps to `_LastViewChild(top)` (`:3379-3380`). It then cycles the main tree, where it can never meet the focus. This is the part of finding 3 that the fix did not cover; the no-focus case ends at `:3377-3378`.
    - Violated contract/invariant: navigation returns `nullptr` when no view qualifies (finding 3). Keys "go to the window's focus, also in the popup" (`./include/ngui/Window.h:547-548`, added in c15b7cb), so a focus in a popup is a supported state.
    - Feasible path, using library code only: a `BColorWell` opens its picker (`./src/ColorWell.cpp:226`) → click into a number field of the picker's `BColorControl` (the focus is now in the popup) → Option+Shift+Tab → `_KeyEvent` `./src/Window.cpp:3263-3266` → `_KeyboardNavigation` `:3318-3319` → `_FindPreviousNavigable(focus, NavigableJump)` → endless loop.
      - This needs a window without a `BBox` or `BTabView`, the only `NavigableJump` views (`./src/Box.cpp:94`, `./include/ngui/TabView.h:132`).
      - Second route: plain Shift+Tab from a text field in an application popup (`./src/TextInput.cpp:68-69` passes Tab on, `./src/View.cpp:1392`), when the main window has no visible navigable view.
    - Triggering condition & premises: one key press in the states above; deterministic.
    - Covering test: `./tests/WindowTest.cpp:755` (TabMovesTheFocus) and `:801` (ShiftTabWithoutANavigableViewEnds) cover only the main tree, the second without a focus. No test found within the searched scope (searched `./tests/*.cpp` for `"\t"` and `Tab(`; `./tests/ColorWellTest.cpp` has no Tab).
    - Impact: hang. The window thread runs at 100 % CPU, and the application's quit round then blocks on that window.
  - Fix strategy: end the walk when it reaches a parentless view other than `top` (stay within the focus's surface), or stop after wrapping at `top` a second time.

- [x] 3. [./src/Application.cpp:518] {High} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #336 (`fix/application-messaging-2`): `LooperPort` records whether its looper was started; `BApplication::QuitRequested()` skips windows that never ran (they count as agreeing), and the end of `Run()` neither quits nor waits for them; their owner destroys them. Test `ApplicationTest.AWindowThatNeverRanDoesNotHoldUpTheQuit` (no answer and no end of `Run()` within 5 s without the fix). The wait for windows that did run still has no time limit.
  - The application hangs for ever on quit while a `BWindow` exists that was constructed but never handed to `BLooper::Run()`.
    - Every `BWindow` registers in the window list in its constructor (`./src/Window.cpp:458`), and `_Windows()` returns all of them (`:3589-3593`).
    - `BApplication::QuitRequested()` sends `kQuitRequested` to each and waits for the reply with an infinite timeout (`./src/Application.cpp:516-518`, `./include/ngui/Messenger.h:75`).
    - The end of `Run()` sends `kQuitNow` and calls `WaitForLooperQuit()` with the infinite default (`./src/Application.cpp:368-371`, `./include/ngui/Messenger.h:90`).
    - A looper that never ran never pops its queue. Its port is finished only in `~BLooper` (`./src/Looper.cpp:71-75`).
    - The own-thread check in `SendMessage` (`./src/Messenger.cpp:130`) does not catch it, because an unrun port's thread id is `std::thread::id()`.
    - Violated contract/invariant:
      - Unrun loopers are a supported state: "one that … never ran is finished here" (`./src/Looper.cpp:71-75`), and windows are "made on any thread before it runs, then handed to its thread" (`./include/ngui/Window.h:162-163`).
      - "windows left when Run() ends are quit … and Run() waits for them" (`./include/ngui/Application.h:100-101`). Loopers that do not end in 10 s are to be reported (`:148-149`), but this window wait has no bound.
    - Feasible path: the application keeps a prebuilt `std::unique_ptr<MyWindow>` (a panel run on demand) → SIGTERM, logout or Cmd+Q → `SDL_EVENT_QUIT` → `kQuitRequested` (`./src/platform/sdl3/SdlEvents.cpp:394-398`) → `BApplication::QuitRequested` (`./src/Application.cpp:518`) → `./src/Messenger.cpp:141` → `./src/LooperPort.cpp:351`, which waits for ever.
      - `Quit()` from code reaches `./src/Application.cpp:370` → `./src/Messenger.cpp:157` → `./src/LooperPort.cpp:330` in the same way.
    - Triggering condition & premises: any unrun `BWindow` alive when the application quits. Once that holds, the hang is deterministic. Whether applications keep unrun windows depends on usage, hence medium confidence.
    - Covering test: no test found within the searched scope. `./tests/ApplicationTest.cpp:253` (QuittingAsksTheWindows) and `:360` (ItsEndWaitsForTheThreadsOfLoopers) run every window. Also searched for `kQuitRequested|WaitForLooperQuit` in `./tests/*.cpp`.
    - Impact: permanent hang of the main thread. The process must be killed on quit, logout or SIGTERM, and unsaved data may be lost.
  - Fix strategy: treat window ports that have no thread yet as consenting and skip them in `QuitRequested` and at the end of `Run()`, and bound the window wait as `QuitAll` is bounded; or document that windows must be run or destroyed before quitting.

- [x] 4. [./src/TwoDimensionalLayout.cpp:1157] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #331 (`fix/layout-controls-2`): `LocalLayouter::AddConstraints()` clears `fHeightForWidthItems` whenever the horizontal compound adds its constraints, so the list is rebuilt from the current items whichever aligned layout validates first. Test `GridLayoutTest.AHorizontallyAlignedGridForgetsARemovedHeightForWidthItem` (SIGSEGV; valgrind: invalid read at `:1157` without the fix).
  - A virtual call on a destroyed layout item when horizontally aligned layouts revalidate in a particular order.
    - `LocalLayouter::fHeightForWidthItems` (`:226`) is cleared only in `LocalLayouter::ValidateMinMax`, and only if the layouter's own horizontal compound is invalid (`:980-981`).
    - `LocalLayouter::AddConstraints` appends to that list (`:1080-1081`) whenever any member of a shared horizontal `CompoundLayouter` revalidates the compound (`:611-633` → `_AddConstraints` `:691-696`).
    - If another aligned layout validates first, this layouter's list is never cleared. It keeps removed and destroyed items, plus duplicates, and `AddHeightForWidthConstraints` calls `GetHeightForWidth` on each of them (`:1152-1160`).
    - This is the horizontal half of Q17, which the fix (`:767-771`) closed only for vertical alignment.
    - Violated contract/invariant: the list holds only the current items of this layout (fix comment `:767-769`). `BLayout::RemoveItem` hands ownership to the caller, who may destroy the item at once.
    - Feasible path:
      1. `B->AlignLayoutWith(A, BOrientation::Horizontal)`, where B holds a height-for-width item X (for example a read-only `BTextView`, `./src/ViewLayoutItem.cpp:126` → `./src/TextView.cpp:2424`), and both layouts have been laid out.
      2. `B->RemoveItem(X)`, then X is destroyed. This invalidates both compounds via `:944-948`.
      3. A is validated first. It clears only its own list, and the shared compound calls B's `AddConstraints`, which appends to the stale list.
      4. `B.Layout()` → `DoLayout` `:399`, `:405` → `ValidateMinMax`, which does not clear the list → `:952-956` → `DoHorizontalLayout` `:992-1001` → `CompoundLayouter::Layout` `:637-646` → `VerticalCompoundLayouter::DoLayout` `:821-835` → `HasHeightForWidth` is true because of the stale list (`:1129`) → `InternalGetHeightForWidth` `:785-787` → `:1157`, a virtual call on the freed X.
    - Triggering condition & premises: public horizontal `AlignLayoutWith`, a height-for-width item in the aligned layout that does not validate first, and removing and destroying that item. Even without destruction, the list grows by one copy of B's items per horizontal revalidation.
    - Covering test: `./tests/layout/GroupGridTest.cpp:413` (AnAlignedGridForgetsARemovedHeightForWidthItem) covers `AlignLayoutWith(Vertical)` only and asserts that `HasHeightForWidth` is false and min = 7. `:292` aligns horizontally but removes nothing. No test found within the searched scope (`grep -rn AlignLayoutWith tests/`: 2 hits).
    - Impact: use-after-free (a virtual call during layout, so a crash or heap corruption), plus unbounded growth of duplicate constraints.
  - Fix strategy: rebuild the list at each horizontal validation (clear it when the horizontal compound adds constraints), or prune it in `ItemRemoved`, so that the list does not depend on which aligned layout validates first.

- [x] 5. [./src/Menu.cpp:933] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): removing an item from a bar with an active overflow closes the menus through `BMenuBar::_RestoreOverflowForChange()`, which checks the tracker's liveness token, then looks the item up again by pointer (nullptr if `MenusEnded()` destroyed the bar or the item); `RemoveItems()` closes the menus before computing its range. Test `MenuBarTest.MenusEndedMayChangeTheBarWhileAnItemLeaves` (SIGSEGV; valgrind: invalid read in `_RestoreOverflow` without the fix).
  - Removing an item from a menu bar that has an overflow ("»") and is tracking can use the freed bar.
    - `_RemoveItemAt` calls `bar->fTracker->Stop(nullptr)`. `Stop()` calls `window->MenusEnded()` last and states that its callers must check liveness afterwards (`./src/MenuTracker.cpp:370-378`).
    - `_RemoveItemAt` does not check, and continues with `bar->_RestoreOverflow()` (`./src/Menu.cpp:934`) and `fItems[index]` (`:939-943`).
    - Violated contract/invariant: `MenusEnded()` may remove and destroy the bar (`./tests/MenuTest.cpp:589-600`: "rebuilding the menus there is natural"). A program may change its bar while the menus are open (`./tests/MenuTest.cpp:610-622`).
    - Feasible path: a window narrower than its bar (the overflow is active) → menus open → an application message handler calls `bar->RemoveItem(i)` → `./src/Menu.cpp:470` → `:933` → `./src/MenuTracker.cpp:378` → `MenusEnded()` calls `RemoveChild(fBar)` and destroys it → `./src/Menu.cpp:934` `_RestoreOverflow()` on the freed `this`. If `MenusEnded()` rebuilds the items instead, `index` is stale: the vector is indexed out of range at `:939-943`, or the wrong item is removed and returned.
    - Triggering condition & premises: overflow active, `RemoveItem` on the bar while it tracks, and a `MenusEnded()` that destroys or rebuilds the bar.
    - Covering test: no test found within the searched scope. `./tests/MenuTest.cpp:589` never removes during tracking, `:610` uses a 400-pixel bar without overflow, and `./tests/fuzz/MenuBarFuzz.cpp` never tracks.
    - Impact: heap use-after-free, or an out-of-range or wrong-item removal.
  - Fix strategy: hold a liveness token for the bar across `Stop()` and look the item up again by pointer afterwards, or stop the tracking after the removal instead of before it.

### 🟡 Medium

- [x] 6. [./src/TextLayout.cpp:666] {Medium} {Confidence: medium} {Runtime defect} {performance}
  - **Fix:** PR #335 (`fix/text-2`): `_FindLineBreak` measures an unbreakable chunk only in doubling, grapheme-aligned prefixes until the line width is reached; the placeholder text system computes its carets in linear time; undoing a styled insertion lays the text out once instead of twice. The CI inputs of the TextStyle fuzz timeouts went from 1.99 s and 1.14 s to 0.06 s and 0.07 s (ci build, no sanitizers) and are now in the corpus. Tests `TextLayoutTest.AWordWiderThanManyLinesIsNotMeasuredWholeForEachLine`, `TextLayoutTest.TheDefaultTextSystemMeasuresLongTextInLinearTime`, `TextViewTest.UndoingACutLaysTheTextOutOnce`.
  - Laying out text that has no break opportunity costs O(n²) per layout with the real text system, and O(n³) with the placeholder. This is the established mechanism behind the nightly `Fuzz (TextStyle)` timeouts; execution confirmation is pending.
    - For a word wider than the line, `_FindLineBreak` measures from the line start to the next break opportunity (`:650`, `:666-668`) before it falls back to the per-grapheme forced break (`:701-724`).
    - In the fuzz text there is no opportunity at all: `Insert` adds letters only (`./tests/fuzz/TextStyleFuzz.cpp:74-75`), and the default boundaries break only after space, tab or `\n` (`./src/TextSystem.cpp:172-175`). `NextBoundary` therefore falls through to the end of the text (`./src/TextLayout.cpp:420-424`). **Every line re-measures the whole rest of the text.**
    - The fuzz executable installs no text system, so the `PlaceholderTextSystem` is used. Its `Shape()` returns nothing (`./src/TextSystem.cpp:122-125`), and `CaretsOf` takes the fallback (`:259-264`). That fallback calls `StringWidth(prefix)` per code point and rebuilds `CodePointStarts(prefix)` each time (`:81-90`, `:109-112`), which is O(m²) per measurement.
    - `BTextView` lays out all text on every edit (`./src/TextView.cpp:2727-2731` → `:2715`). Paste lays out 1–2 times (`:1352-1353`, `:3259`), undoing a paste 1–3 times (`:296-299`), and `_InsertStyled` twice (`:3367-3370`).
    - Estimate for n = 2048 bytes at about 26 characters per line: about 5.5·10⁷ `push_back` calls and 0.85 M allocations per layout, roughly 0.3–0.7 s under ASan. 40–80 layouts exceed the 25 s limit. The timeout input of run 47513345822 is mostly Paste (`0x9d`) and Undo (`0xbc`) operations on about 2 KB, which fits this.
    - In production (FontTextSystem), `CaretsOf` shapes the rest of the unbreakable chunk once per line (`./src/text/FontTextSystem.cpp:985-1001`, `:1032-1047`), O(c²/L) per keystroke. A 50 KB base64 or hex blob at about 30 characters per line means about 40 MB of shaping per keystroke.
    - Violated contract/invariant: the fuzz harness bounds the text at 2048 bytes (`./tests/fuzz/TextStyleFuzz.cpp:28`, `:48`), and CI allows 25 s per input (`./.github/workflows/fuzz.yml:121`). The window thread is expected to stay responsive while typing.
    - Feasible path: `BTextView::Paste` → `Insert` (`./src/TextView.cpp:1355`) → `_DoInsertText` `:3259` → `_Refresh` `:2731` → `_Relayout` `:2715` → `TextLayout::_Layout` (`./src/TextLayout.cpp:564`) → `_FindLineBreak` `:666` → `_Measure` `:857` → `TextSystem::CaretPositions` (`./src/TextSystem.cpp:203`) → `CaretsOf` `:259-264`.
    - Triggering condition & premises: in the fuzz harness, about 2 KB without spaces and about 50 or more edits. In production, any text view holding a long unbreakable run (base64, hex dumps, long URLs) of tens of KB.
    - Covering test: none found within the searched scope. `./tests/TextLayoutTest.cpp:54` forces a break only in "abcdefghij". Also searched `./tests/TextViewTest.cpp`, `./tests/text/*` and `./bench/FrameBench.cpp`, which measures frames, not edits.
    - Impact: the nightly fuzz job fails intermittently, which can mask real findings (2 of the last 4 runs). In production the window thread stalls for seconds per keystroke on long unbreakable text.
  - Fix strategy: when a chunk is wider than the remaining width, measure only up to the line width, or shape the chunk once and reuse its carets across lines. Make the placeholder's caret fallback linear, and drop the second `_Refresh` in `_InsertStyled`.

- [x] 7. [./src/TextLayout.cpp:792] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #335 (`fix/text-2`): paragraphs end only at a UAX #9 separator (CR LF as one) after which a line must end, so U+001C–U+001E no longer cut a line; separator bytes are zero-width, their carets equal the caret after the paragraph's text, and `_ContentEnd` and the line widths leave out the whole separator. Tests `BidiTest.TheCaretBeforeALineEndingStaysAfterTheText`, `BidiTest.ControlsOfClassBInsideALineDoNotEndIt`.
  - The caret is misplaced at every CR LF or lone CR line end. This regression comes from c651b21, the fix of finding 45.
    - The runs of a drawn line stop at the first paragraph separator (`std::min(to, paragraphEnd)`, `:792`), while `:776` initialises every caret to the line start `x`. Bytes in [paragraphEnd, to) get no piece, so their carets stay at x = 0; only the caret at `to` is set (`:883-884`).
    - For "abc def\r\n", `_ContentEnd` removes only the `\n`, so the caret before the CR is drawn at the left edge. The same happens for a lone CR, NEL or U+2029 at the line end.
    - U+001C–U+001E are treated as paragraph ends (`:744`), although UAX #14 classes them CM and does not break there. The rest of such a line gets no pieces and is not drawn.
    - Violated contract/invariant: carets hold the "x of each offset from start to end" (`./include/ngui/TextLayout.h:229-230`). Paragraphs are cut only at LF, CR, NEL and U+2029 (`./include/ngui/TextLayout.h:89-90`).
    - Feasible path: `SetText("abc def\r\nxyz")` → End key → `_HandlePageKey` (`./src/TextView.cpp:3088`; `_PreviousInitialByte(9)` = 7) → `Draw` → `PointAt(7)` → `./src/TextLayout.cpp:198` `_X(0,7)` = `carets[7]` = 0. `GetTextRegion` for a range ending there gets x1 < x0 and highlights nothing (`./src/TextView.cpp:1989-1991`).
    - Triggering condition & premises: FontTextSystem and text with CR LF or CR line endings, which is common in Windows files and pasted text. Deterministic.
    - Covering test: `./tests/text/BidiTest.cpp:316` (ParagraphsEndAtEverySeparator) asserts only the line count and the positions on line 1. No test found within the searched scope that checks `PointAt` before a separator (grep `\r\n` in `./tests/*.cpp` and `./tests/text/`).
    - Impact: wrong result. The caret is drawn at the wrong place at every CR LF line end, selections that end there are invisible, and text after FS/GS/RS (for example GS1 barcode data) is not drawn.
  - Fix strategy: measure the separator bytes as a piece of their own, or set their carets to the end of the paragraph's runs. Do not end paragraphs at U+001C–U+001E in the middle of a line.

- [x] 8. [./src/Window.cpp:4323] {Medium} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #337 (`fix/window-view-2`): on a thread that serves platform work while it waits (the main thread), the static Snapshot/CaptureFrame/Record forms wait for the window through `RunOnLooper`'s served reply wait (ADR-002) and return a ready future, instead of blocking on a `std::async` future; documented in `Window.h`. Test `SdlGpuTest.TheMainThreadCapturesAGpuWindow` (deadlock without the fix).
  - `BWindow::CaptureFrame()` of a GPU window deadlocks when it is called, and waited for, on the main thread.
    - The static form runs `std::async` → `RunOnLooper` with an infinite timeout (`:4323-4331`).
    - The window thread runs `_CaptureFrame` → `ReadShownFrame` (`:4535`) → `OnMain` → `future::get()` (`./src/platform/sdl3/SdlPlatform.cpp:1225`, `:613-624`).
    - The main thread blocks in `future::get()`, or in the destructor of the discarded `std::async` future. That wait does not serve platform work, so the queued task never runs.
    - Violated contract/invariant: "From any thread while it lives" (`./include/ngui/Window.h:495-500`). The finding-1 invariant (ADR-002) says the main thread must not block on a window without serving its work.
    - Feasible path: an application handler on the main thread (`BApplication::MessageReceived`) → `BWindow::CaptureFrame(w).get()`, or the returned future is discarded → `./src/Window.cpp:4367-4371` → `:4323` → window thread → `./src/platform/sdl3/SdlPlatform.cpp:1225` → waits for the main thread.
    - Triggering condition & premises: SDL platform with GPU rendering enabled (opt-in, `./src/platform/sdl3/SdlPlatform.cpp:1195-1199`) and a caller on the main thread.
    - Covering test: `./tests/sdl3/SdlGpuTest.cpp:211-214` calls it from the test thread. No main-thread caller was found within the searched scope (grep `CaptureFrame` in `./tests`).
    - Impact: permanent hang.
  - Fix strategy: on the main thread, wait with a served wait (or refuse with an error), or make `ReadShownFrame` not depend on the main thread. Document the restriction in `Window.h`.

- [x] 9. [./src/Window.cpp:4321] {Medium} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #337 (`fix/window-view-2`): the static forms detect the window's own thread by a thread-local "looper of this thread" set for the whole loop (`LooperOfThisThread()`), not by `sDispatchingWindow`, so they also run at once from filters. Test `WindowSnapshotTest.TheStaticFormsWorkInTheWindowsFilters` (hang without the fix).
  - The static `Snapshot`, `CaptureFrame` and `Record(const BMessenger&)` forms deadlock when called from a message filter on the target window's own thread. This is the rest of finding 32.
    - They decide "own thread" from `sDispatchingWindow`, which only `BWindow::DispatchMessage` sets (`:1895-1905`).
    - Message filters and specifier resolution run on the window thread before that (`./src/Looper.cpp:191-195`). There the call takes the `std::async` + `RunOnLooper` path with an infinite timeout, waiting for the thread it blocks.
    - Violated contract/invariant: "On that window's own thread the result is ready at once" (`./include/ngui/Window.h:491-492`).
    - Feasible path: `AddCommonFilter` with a screenshot-hotkey filter → `BWindow::Snapshot(BMessenger(window))` → `:4351` → `:4323` → `.get()`, or the discarded future's destructor, blocks.
    - Triggering condition & premises: the static form called from a `BMessageFilter`, `ResolveSpecifier`, or `RunOnLooper` work on the target window's thread.
    - Covering test: `./tests/WindowSnapshotTest.cpp:167` (TheStaticFormsWorkOnTheWindowsOwnThread) covers `MessageReceived` only. No filter case was found within the searched scope.
    - Impact: permanent deadlock of the window thread.
  - Fix strategy: decide by thread identity (`std::this_thread::get_id()` against the target looper's thread), as the instance forms do (`:4342`).

- [x] 10. [./src/platform/sdl3/SdlPlatform.cpp:2178] {Medium} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #333 (`fix/platform-2`): `AccentColor()` creates the system accent outside `accentLock` and publishes it under the lock with a re-check (an accent created too late is discarded); on macOS the create-and-publish step runs on the main thread, so no thread waits on the lock while waiting for the main thread. Test `DbusAccentTest.AThreadAskingForTheAccentDoesNotWaitForAnother` (Linux: the second thread waited 1 s without the fix); the macOS path runs only in the macOS CI job.
  - On macOS, `AccentColor()` can deadlock. It holds the plain `std::mutex accentLock` (declared at `:517`, taken at `:2166`) across `OnMain(create)` (`:2178`), which waits for the main thread. If the main thread calls `AccentColor()` meanwhile, it blocks on that mutex; that wait serves no platform work. This was the base report's Q8, now confirmed.
    - Violated contract/invariant: a lock the main thread may take must not be held while waiting for the main thread (findings 1, 10, 36; ADR-002). `SetColorScheme` may be called "from any thread, at any time" (`./include/ngui/Application.h:218-225`, `./include/ngui/platform/Platform.h:580`).
    - Feasible path:
      1. The application starts with Light or Dark, so `Run()`'s `ApplyColorScheme` (`./src/Application.cpp:362`) skips `AccentColor` (`:659`) and the first ask is deferred.
      2. A window thread calls `SetColorScheme(System)` (`:606-611`) → `ApplyColorScheme` → `AccentColor` (`:663`) → lock → `OnMain`, which waits.
      3. At the same time the main thread runs `ApplyColorScheme`: from `kSystemColorsChanged` (`:465-467`, sent by SDL's theme change at `./src/platform/sdl3/SdlEvents.cpp:400-404`), from `LookRegistry::SetCurrent` (`./src/LookRegistry.cpp:199`), or from its own `SetColorScheme`. It blocks at `./src/platform/sdl3/SdlPlatform.cpp:2166`.
    - Triggering condition & premises: macOS only (`#ifdef __APPLE__`, `:2176-2178`). The process's first accent request comes from a window thread while the main thread is inside `ApplyColorScheme`. This is timing-dependent and narrow.
    - On Linux and Windows the same lock is held across the blocking D-Bus connect, `AddMatch` and a 1 s read (`./src/platform/sdl3/DbusAccent.cpp:186-196`, `:114-115`), which only stalls the main thread for a bounded time.
    - Covering test: no test found within the searched scope (`./tests/ColorSchemeTest.cpp`, `./tests/sdl3/*Accent*`). `SdlCocoaAccentTest` creates the accent on the main thread only.
    - Impact: permanent hang of the UI and of that window thread.
  - Fix strategy: create the accent outside `accentLock`, then publish it under the lock with a re-check; or make the main thread's wait one that serves platform work.

- [x] 11. [./src/remote/RemoteControl.cpp:527] {Medium} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #332 (`fix/io-remote-2`): the remote thread waits for the application's reply on its own `ReplyWaiter` in 200 ms slices that check the stop flag, so `DisableRemoteControl()`/`EnableRemoteControl()` on the application thread returns within about 200 ms. Test `RemoteControlTest.DisablingInAHandlerDoesNotWaitForARequest` (10 s without the fix).
  - `DisableRemoteControl()`, or a repeated `EnableRemoteControl()`, called on the application thread (the main thread) freezes the UI for up to 10 s while a remote request is in flight.
    - The remote thread waits up to `kReplyTimeout` (10 s) for the application looper to answer (`:527`, `./src/Messenger.cpp:141`).
    - Meanwhile the application thread is blocked in `~RemoteServer` → `fThread.join()` (`./src/remote/RemoteControl.cpp:449-453`, reached from `./src/Application.cpp:1117` and `:1131`). It serves nothing, not even the SDL loop.
    - Violated contract/invariant: waits on the main thread must not wait for work that the main thread itself has to do (`./docs/adr/002-locker-waits-serve-main-thread-work.md`, `./docs/adr/020-application-on-main-thread.md`). The intent comment at `./src/remote/RemoteControl.cpp:533-534` ("a client … must not keep the application from quitting") shows the same goal.
    - Feasible path: a client request reaches `_Serve` → `fApplication.SendMessage(*request, &reply, kReplyTimeout)` (`:527`). Meanwhile the application's `MessageReceived` (for example a menu item "Allow remote control") calls `DisableRemoteControl()` → `fRemote.reset()` → `join()`. Only after the 10 s timeout does the remote thread see `fStop` and end.
    - Triggering condition & premises: remote control enabled, a request in flight (for example a polling test client), and the application thread toggling remote control. `~BApplication` is not affected: the closed port answers with kNoReply (`./src/Looper.cpp:155-168`, `./src/LooperPort.cpp:529-536`).
    - Covering test: no test found within the searched scope. `./tests/RemoteControlTest.cpp` calls Enable and Disable only from the test thread (lines 187, 266, 432, 502, 611, 648, 755, 867).
    - Impact: the UI hangs for up to 10 s (the OS may flag the application as not responding), and the in-flight request gets an error.
  - Fix strategy: make the remote thread's reply wait cancellable on stop (a waiter it can wake, or stop-aware slices like the socket waits), or detach the server on the looper thread and join it later.

- [x] 12. [./src/View.cpp:1465] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #337 (`fix/window-view-2`): `_Detach` walks the children by index and starts over (past already detached ones) when a hook removed an earlier sibling. Test `ViewTest.RemovingAParentDetachesEveryChild`.
  - `_Detach` can skip a child, which keeps its window back-pointers and can later be used after free.
    - `_Detach` iterates `fChildren` by index after each child's hooks.
    - If a child's `DetachedFromWindow` removes an earlier sibling that is already detached, `RemoveChild` skips its detach (`:142`) and erases it. The elements shift, so the next sibling is never visited.
    - That sibling keeps `fWindow`, its handler registration, and the window's raw pointers to it (`fFocus`, `fMouseView`, default button, shortcuts), because `_ViewDetached` never runs for it.
    - Violated contract/invariant: each view is detached once, together with its subtree. The comment at `:1463-1464` allows hooks to change the children, and `./tests/ViewTest.cpp:205-240` makes "`DetachedFromWindow` removes a sibling" a supported pattern.
    - Feasible path: children S, C (whose hook removes S) and T under P. `RemoveChild(P)` (`:144`) → `P->_Detach()` (`:1465-1469`): S is detached; C's hook removes S; the size drops to 2 and the loop ends, so T is skipped. If T had the focus and the returned subtree is dropped, the next key press calls `fFocus->KeyDown` on freed memory (`./src/Window.cpp:3294`). Re-adding P to another window leaves T with the old `fWindow` (`./src/View.cpp:1452` skips it).
    - Triggering condition & premises: a detach hook that removes an earlier sibling, while an ancestor is removed.
    - Covering test: the ViewTest case at `./tests/ViewTest.cpp:205-240` removes C itself, not the parent. No test found within the searched scope.
    - Impact: use-after-free (a virtual call), or a view attached to a stale window.
  - Fix strategy: iterate over a snapshot of the child pointers, and detach each child that is still in the list and still attached.

- [x] 13. [./src/View.cpp:296] {Medium} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #337 (`fix/window-view-2`): `ResizeBy` without a layout iterates a snapshot of the child pointers and resizes only children still present. Test `ViewTest.AFrameHookMayChangeTheSiblingsThatFollow` (valgrind: invalid read at `:297` without the fix).
  - `ResizeBy` of a view without a layout runs a range-for over `fChildren` and calls `_ParentResized` (`:296-297`). That reaches `MoveTo`/`ResizeTo` and the synchronous `FrameMoved`/`FrameResized` hooks (`./include/ngui/View.h:199`; Haiku delivers them later as messages). A hook that adds a sibling (`push_back` may reallocate) or removes one (erase) invalidates the loop's iterators.
    - Violated contract/invariant: a container must not be mutated during a range-for over it. Finding 24 showed such frame hooks to be reachable, and #241 allowed sibling changes for layouts only (`./include/ngui/View.h:199-203`).
    - Feasible path: the user resizes a window without a layout → `kWindowResized` (`./src/Window.cpp:2036`) → `_Resized` (`:3673`) → `fRoot->ResizeTo` → `./src/View.cpp:296-297` → child `_ParentResized` (`:673-674`) → its `FrameResized` hook calls `Parent()->AddChild/RemoveChild` → undefined behavior.
    - Triggering condition & premises: a `FrameEvents` view in a follow-mode (non-layout) parent whose frame hook changes its siblings.
    - Covering test: the frame hooks in `./tests/ViewTest.cpp:58-64` and `./tests/WindowTest.cpp:123` only record. `./tests/layout/GroupGridTest.cpp:509` and `./tests/ContainerTest.cpp:892` cover the layout path. No follow-mode test was found within the searched scope.
    - Impact: heap use-after-free or iteration out of bounds.
  - Fix strategy: iterate over a snapshot of the child pointers and skip children that are no longer in `fChildren`, as `_ToListeners` does.

- [x] 14. [./src/ListView.cpp:649] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): if `SelectionChanged()` reselects the item being removed, `RemoveItem()` deselects it, recomputes the selection range from the items and notifies once more at the end; documented in `ListView.h`. Test `ListViewTest.TheSelectionHookMaySelectTheItemBeingRemoved` (SIGSEGV without the fix).
  - `RemoveItem(index)` of a selected item calls `Deselect` (`:638`), which runs `SelectionChanged()`. If the hook selects the very item being removed, `fFirstSelected`/`fLastSelected` include `index`. The item is then erased (`:646-647`), but the range is shifted only for `index < first/last` (`:649-656`). It now points at an unselected item or past the end. This is the rest of Q13.
    - Violated contract/invariant: the hook "may change the list" (`./include/ngui/ListView.h:218-221`). First and last must be selected items within [0, `CountItems()`). `CurrentSelection` (`:973-974`) and `Invoke` (`:1002-1003`) dereference `ItemAt(i)` without a null check.
    - Feasible path: a multiple-selection list [A] with A selected; a hook that keeps a selection (`if (CurrentSelection() < 0 && CountItems() > 0) Select(0);`) → `RemoveItem(0)` → `:638` → hook → `Select(0)` → erase → first = last = 0 on an empty list → Enter → `KeyDown` (`:312`) → `Invoke` (`:1002-1003`) → `ItemAt(0)->IsSelected()` on a null pointer.
      - `MakeEmpty` returns early on an empty list (`:857`), and `_DeselectAll` finds nothing (`:1407`), so the stale range stays.
      - A later `AddItem` shifts it out of range (`:553-557`).
      - `BOutlineListView::_RemoveItem` (`./src/OutlineListView.cpp:1009`, `:1016`) takes the same route.
    - Triggering condition & premises: a selection hook that re-selects the removed item.
    - Covering test: `./tests/ListViewTest.cpp:567` (TheSelectionHookMayChangeTheList) covers hooks that remove another item, select another item or empty the list, but never one that re-selects. `./tests/fuzz/ListViewFuzz.cpp` overrides no hook. No test found within the searched scope (grep `SelectionChanged` in `./tests/`).
    - Impact: the wrong selection is reported and sent; null-dereference crash.
  - Fix strategy: after the hook, recompute the selection range from the items, or deselect the item again just before erasing it.

- [x] 15. [./src/OutlineListView.cpp:1008] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): `_RemoveItem()` deselects the subtree silently, removes it whole, recomputes the selection range and calls `SelectionChanged()` once at the end. Test `OutlineListViewTest.TheSelectionHookMayChangeTheOutlineWhileASubtreeLeaves` (`std::out_of_range` and valgrind invalid read without the fix).
  - `_RemoveItem` keeps raw pointers to `subItems` (`:994`) and `item` across `BListView::RemoveItem(*subItem)` (`:1009`), which runs `SelectionChanged()` for a selected subitem.
    - If the hook calls `MakeEmpty()` (`:382-386`), every item is destroyed. The loop then reads `(*subItem)->IsItemVisible()` (`:1008`) and `item->IsItemVisible()` (`:1015`) from freed memory.
    - If the hook restructures the outline instead (sorting, or adding under a deeper item), `place.at()` throws `std::out_of_range` inside the `std::stable_sort` of `_OrderVisibleItems` (`:975`). The exception crosses the API (`./CONVENTIONS.md` §3.2).
    - This is the part of finding 7 that the fix left open: the fix covered hooks that only read.
    - Violated contract/invariant: hooks may change the list (`./include/ngui/ListView.h:218`), and `MakeEmpty` in the hook is a supported pattern (`./tests/ListViewTest.cpp:595-597`).
    - Feasible path: an outline whose hook empties the list → the user selects a visible child of an expanded folder → `RemoveItem(folder)` (`:283`) → `:996` → `:1009` → `./src/ListView.cpp:668` → `:638` → hook → `MakeEmpty` → `./src/ListView.cpp:641` returns nullptr → `./src/OutlineListView.cpp:1008` or `:1015` reads freed memory.
    - Triggering condition & premises: the selected item is a visible subitem of the removed item, and the hook empties or restructures the outline.
    - Covering test: `./tests/OutlineListViewTest.cpp:337` covers a hook that only reads. No mutating outline hook was found within the searched scope (`./tests/OutlineListViewTest.cpp`, `./tests/fuzz/OutlineListViewFuzz.cpp`).
    - Impact: use-after-free reads; an exception through the API, and items lost from the list.
  - Fix strategy: move every removed item out of the lists into a local holder first, and notify once at the end, as `ColumnListView` does.

- [x] 16. [./src/OutlineListView.cpp:624] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): the Replace branch puts the replacement into `fFullList` before the base runs `SelectionChanged()` and restores the old entry if the base fails. Test `OutlineListViewTest.TheSelectionHookMayChangeTheOutlineWhileAnItemIsReplaced`.
  - The Replace branch computes `fullListIndex` (`:616`), then calls the base `DoMiscellaneous` (`:621`). The base runs `SelectionChanged()` when the old and the new item differ in selection (`./src/ListView.cpp:1586-1589`). Only afterwards does the branch write `fFullList[fullListIndex] = replacement` (`:624`), without re-checking the index.
    - Violated contract/invariant: the hook may change the list (`./include/ngui/ListView.h:218`). Every entry of `fFullList` must be owned by `fList` or `fHidden` (`./src/OutlineListView.cpp:10-11`).
    - Feasible path: `ReplaceItem(i, newItem)` on the selected item → `:621` → `./src/ListView.cpp:1588` → the hook removes an earlier item → `./src/OutlineListView.cpp:624` overwrites the next item's slot, or writes past the end → `old` stays in `fFullList` and is returned to the caller, who destroys it → the next full-list access (`FullListItemAt`, `Superitem`, `Expand`, sorting) uses freed memory.
    - Triggering condition & premises: replacing an item whose selection state differs from the new one, plus a hook that removes or adds items.
    - Covering test: `./tests/fuzz/OutlineListViewFuzz.cpp:151` replaces items but has no hook. There is no `ReplaceItem` in `./tests/OutlineListViewTest.cpp`. No test found within the searched scope.
    - Impact: a dangling pointer in the full list (use-after-free), or an out-of-bounds vector write.
  - Fix strategy: update the `fFullList` entry before calling the base, or look `old` up again after the call.

- [x] 17. [./src/ColorConversion.cpp:443] {Medium} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #338 (`fix/gfx-2`): `ConvertBits()` returns without copying when the first row lies past the source or destination buffer, checked before the start offset is multiplied. Test `BitmapTest.RowsFarPastTheDataImportNothing` (valgrind: invalid read at `:463` without the fix).
  - `srcStart = (srcOffsetY * srcBitsPerRow + …) >> 3` is computed in `int64_t` without a bound (`srcBitsPerRow` = bpr·8, `:432`; `srcOffsetY` ≤ about 2³¹). The product can overflow, which is UB.
    - In practice it wraps to a negative value. The check at `:447` only rejects `srcStart >= size`, so the negative value passes.
    - In the copy case, `size - src` (`:459`) is huge, so `count` becomes `copyCount`, and the `memcpy` at `:463` reads far below the buffer.
    - `dstStart` (`:445`) has the same flaw.
    - Violated contract/invariant: "Clipped to both buffers; never reads or writes outside them" (`./src/ColorConversion.h:31`); "clipped to both" (`./include/ngui/Bitmap.h:124`).
    - Feasible path: `BBitmap::ImportBits(data, bytesPerRow, space, from, to, size)` (`./src/Bitmap.cpp:197`) → the point clamp at `:216-220` keeps from.y = 2e9 → `detail::ConvertBits` (`:222`) → `./src/ColorConversion.cpp:443` → the check at `:447` passes → `memcpy` at `:463`.
    - Triggering condition & premises:
      - bytesPerRow ≥ about 5.4·10⁸ (any positive int32 is accepted, and the span need not be that large);
      - a from.y that makes y·bpr·8 exceed 2⁶³;
      - the same color space on both sides, so the copy branch runs.

      Tuned values give a small negative offset, which is a heap over-read just before the buffer. The in-tree callers pass a bitmap's own bytes per row and are not affected.
    - Covering test: none found within the searched scope (`./tests/BitmapTest.cpp`; `./tests/fuzz/BitmapFuzz.cpp` uses rows shorter than 200 and coordinates from `bytes.Coordinate()`, `:118-121`).
    - Impact: crash (SIGSEGV), or an out-of-bounds read whose bytes are copied into the bitmap. That is an information leak; its exploitability belongs to the security audit.
  - Fix strategy: before multiplying, reject offsets that lie past the buffer (for both source and destination) and negative starts, or compute with checked or 128-bit arithmetic.

- [x] 18. [./src/gfx/DisplayList.cpp:820] {Medium} {Confidence: high (mechanism), medium (magnitude)} {Runtime defect} {robustness}
  - **Fix:** PR #338 (`fix/gfx-2`): `Deserialize()` budgets drawn units: each operation counts 1 plus every further payload item (points, path verbs and points, lines, glyphs, text bytes) and every further clip rectangle or rounded rectangle, with the existing per-draw multiplicity of child lists; `kMaxDrawnOpCount` keeps its name (doc updated). Test `DisplayListTest.ItemsAndClipPartsCountAsOperations`.
  - The deserialize budget counts the operations drawn (`:820-826`; `kMaxDrawnOpCount`, `./include/ngui/gfx/DisplayList.h:313`), not the work they cause. One operation can carry any number of lines, points, glyphs, clip rectangles or shapes, and every consumer walks that payload on every visit: Skia (`./src/gfx/skia/SkiaBackend.cpp:630`), SVG export (`./src/gfx/SvgExportBackend.cpp:680`) and Dump (`./src/gfx/Dump.cpp:353`, `:541`). This is the rest of finding 19 and of the base report's pattern 9.
    - Violated contract/invariant: "draws at most #kMaxDrawnOpCount operations" (`./include/ngui/gfx/DisplayList.h:350`), which is meant to bound the cost of a deserialized list.
    - Feasible path: `DisplayList::Deserialize(bytes)` → `./src/gfx/DisplayList.cpp:651`, accepted → backend render, SVG export or text dump → `DrawList` recursion (`./src/gfx/SvgExportBackend.cpp:748`, `./src/gfx/Dump.cpp:233`).
    - Triggering condition & premises: 18 nested lists that each draw their child twice (about 2.3 KB), around a leaf with 80 lines, give 2¹⁸ visits × 80 ≈ 21 M line draws; SVG or dump text grows to several GB. This assumes untrusted input reaches `Deserialize`. There is no in-tree caller; it is public API and a fuzz target.
    - Covering test: `./tests/gfx/DisplayListTest.cpp:376-430` (ChildListsCountAsOftenAsTheyAreDrawn) asserts operation counts only (1024 accepted, 1025 refused). No payload test found within the searched scope (`./tests/gfx`, `./tests/fuzz`).
    - Impact: CPU and memory exhaustion (hang or OOM) from a few KB of input.
  - Fix strategy: budget the drawn payload units (lines, points, glyphs, clip rectangles, shapes, weighted per operation) with the same multiplicity as the current check.

- [x] 19. [./src/platform/sdl3/X11DragDrop.cpp:485] {Medium} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #333 (`fix/platform-2`): a new `XdndEnter` abandons a drop whose data has not fully arrived (`SDL_EVENT_DROP_COMPLETE`, state forgotten), and `XdndDrop` resets the complete per-drop state (`ForgetData()`). Test `SdlX11DragDropTest.ADropWhoseSourceStopsKeepsNoLaterDrop` (Xvfb; the second drop was refused without the fix).
  - One drop whose data stops coming breaks drag and drop on the target window until the window is recreated.
    - The per-drop state is reset only when a transfer ends normally (`PieceOf` `:664`, `:670-671`; `Finish` `:399-402`).
    - A new XdndEnter resets only `source`, `offered` and `begun` (`:427-429`); a new XdndDrop resets only `time`, `items` and `pending` (`:493-495`). Neither resets `incremental`, `refused` or `incoming`.
    - Since f41d11c, XdndLeave is ignored while `pending` is not empty (`:485-486`).
    - So after an INCR source dies mid-transfer:
      - (a) later drags that leave without dropping send no `SDL_EVENT_DROP_COMPLETE`, and the view keeps its drag-over state (`./src/Window.cpp:2794-2800` never runs);
      - (b) later drops lose their data. `PropertyOf` still sees `incremental` (`./src/platform/sdl3/X11DragDrop.cpp:996-998`), so `PieceOf` reads and deletes the new source's property (`:640-642`). The drop arrives empty, and the source gets "not accepted".
    - Violated contract/invariant: the state belongs to "the drop it is taking" (comment at `:263-272`). ADR-008 (`./docs/adr/008-same-user-peers-are-bounded.md:58`) accepts a stuck INCR only for that one transfer.
    - Feasible path: another program drags more than 256 KiB of text onto a NewGUI X11 window → XdndDrop → `SelectionOf` sets `incremental` (`:541`) → the source is killed before its last, empty piece → any later drag: the leave is ignored (`:485`), or the drop's data is consumed in `PropertyOf`/`PieceOf` (`:999`).
    - Triggering condition & premises: the X11 video driver with XDND support, and a source that stops in the middle of an INCR transfer (crash, kill, buggy toolkit). For (a) alone, a source that never answers the selection request is enough.
    - Covering test: no test found within the searched scope. `./tests/sdl3/SdlX11DragDropTest.cpp` has 8 TESTs; `:455` and `:1219` cover a leave right after a drop and the 64 MiB cap, not a stalled source.
    - Impact: data loss. Later drops on that window arrive empty, and the drag-over feedback goes stale.
  - Fix strategy: reset `incremental`, `refused`, `incoming` and any pending request when a new XdndEnter or XdndDrop starts.

- [x] 20. [./src/locale/Catalog.cpp:201] {Medium} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #332 (`fix/io-remote-2`): header entries count toward the copy budget, so a catalog with many headers over the same bytes is BadData (a 1 MiB file took 45 s to load before). Test `CatalogTest.SharedHeadersCannotMultiplyTheWork`; corpus file `tests/fuzz/corpus/Catalog/aliased-headers.mo`.
  - A small crafted `.mo` file makes loading quadratic in its size. Every entry with an empty msgid is treated as the header, and each one rescans its translation with two `HeaderField` scans plus `PluralForms::Parse` (`:201-209`). These entries are not counted in the copy budget (`:213-215`), and many of them may point at the same large region. This is the CPU half of finding 17; the memory half is fixed.
    - Violated contract/invariant: "Catalogs are files on disk that may be damaged or made to attack" (`./tests/fuzz/CatalogFuzz.cpp:23-24`); a broken file must give BadData (`./include/ngui/Catalog.h:43-44`).
    - Feasible path: `BLocaleRoster::LoadCatalog` (`./src/locale/LocaleRoster.cpp:97`) → `BCatalog::Load` (`./src/locale/Catalog.cpp:223-233`) → loop `:196` → `:201-209`.
    - Triggering condition & premises: N entries with empty originals, all pointing to one H-byte region of short lines; the work is about N·H line steps. For example, a 2 MiB file with N = 65,536 and H = 1 MiB of `"\n"` gives about 1.4·10¹¹ iterations. This is estimated from the arithmetic, not measured. The fuzzer's small inputs cannot reach it.
    - Covering test: `./tests/CatalogTest.cpp:243` (SharedStringsCannotMultiplyTheMemory) covers aliased non-empty msgids only. No test found within the searched scope (`./tests/CatalogTest.cpp`, `./tests/fuzz/CatalogFuzz.cpp`).
    - Impact: the application hangs at start-up or when the language changes.
  - Fix strategy: take only the first empty-msgid entry as the header, or count the header bytes into the copy budget.

- [x] 21. [./src/remote/RemoteControl.cpp:279] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #332 (`fix/io-remote-2`): `Client::Send()` closes the connection after any error, so later Sends fail with NotFound instead of reading a stale reply; documented in `RemoteControl.h`. Test `RemoteControlTest.AClientIsClosedAfterAnError`.
  - After `Client::Send` returns TimedOut, the connection stays open with the late reply, or half of it, still in the socket. The next `Send` reads that stale frame as its own reply, or reads a desynchronised stream. The protocol has no request IDs (`./docs/adr/083-remote-control.md`: every request gets one reply frame).
    - Violated contract/invariant: `Send` "Sends message and waits for the reply" (`./include/ngui/RemoteControl.h:207-212`).
    - Feasible path: `Client::Send(m1, 100ms)` → `:279-283` → `ReadFrame` times out while the application is busy → the caller retries with `Send(m2)` → `ReadFrame` returns m1's reply.
    - Triggering condition & premises: a client timeout shorter than the application's answer. The server's own 10 s `kReplyTimeout` races the client's default 10 s, so it can happen with the defaults too. `ngui-hey` is not affected, because it sends one request per connection.
    - Covering test: no test found within the searched scope. `./tests/RemoteControlTest.cpp:252-256`, `:390`, `:499`, `:607` and `:861` send only on fresh connections that never timed out.
    - Impact: wrong scripting results in test automation, without any error.
  - Fix strategy: invalidate the connection on any `Send` error, or add request IDs and discard stale frames.

- [x] 22. [./src/record/Recording.cpp:209] {Medium} {Confidence: medium} {Runtime defect} {build & portability}
  - **Fix:** PR #332 (`fix/io-remote-2`): paths in remote control and recording become UTF-8 through the new internal `detail::Utf8FromPath()` (`u8string`, no exception), on success paths and in error messages. Tests `RemoteControlTest.ItListensInADirectoryWithAnyName`, `RecordingTest.ARecordingMayHaveAnyName` (they fail only on MSVC without the fix). Remaining `.string()` sites outside this area: `./src/LookPlugins.cpp`, `./src/test/Image.cpp`, `./src/test/Snapshot.cpp`.
  - On MSVC, `std::filesystem::path::string()` converts to the ANSI code page and throws `std::system_error` for characters that code page cannot represent. `StartRecorder` calls it on the success path (`recorder->path = path.string()`), so `BApplication::StartRecording()` throws instead of returning `std::expected`. Other success-path sites are `AddressOf` (`./src/remote/LocalSocket.cpp:133`) and `ListApplications` (`./src/remote/RemoteControl.cpp:192`). About 30 more sites build error messages with it, for example `./src/record/Recording.cpp:439`.
    - Violated contract/invariant: no exceptions across the API (`./CONVENTIONS.md` §3.2). Paths are UTF-8 (`./docs/adr/076-file-dialogs-and-paths.md:27-29`). `./src/Utf8Path.h:19-23` records that MSVC path conversions throw; that is the converse direction, confirmed in CI for the base report's Q1.
    - Feasible path: a `BFilePanel` result → `PathFromUtf8` → `StartRecording(path)` (`./src/Application.cpp:1152`) → `./src/record/Recording.cpp:209`.
    - Triggering condition & premises: an MSVC build, a process code page that is not UTF-8 (the repository ships no manifest), and a path with a character outside that code page (CJK on a Western system, or an emoji). The throwing behaviour comes from the MSVC STL source (`WC_NO_BEST_FIT_CHARS`), which is not in the repository.
    - Covering test: no test found within the searched scope (`./tests/RecordingTest.cpp`, `./tests/RemoteControlTest.cpp`).
    - Impact: an uncaught exception (`std::terminate`), or a recording or remote start that fails.
  - Fix strategy: convert with `u8string()` wherever a path becomes a `std::string`, as `Utf8()` in `./src/FilePanel.cpp:83-88` does, including in error messages.

### 🟢 Low

- [x] 23. [./src/TextLayout.cpp:783] {Low} {Confidence: high} {Runtime defect} {performance}
  - **Fix (partly):** PR #335 (`fix/text-2`): `_Layout` finds each paragraph's bounds once, asks `VisualRuns` once whether the paragraph is a single left-to-right run (then no line is reordered) and caches the paragraph direction (50 KB: 509 ms → 44 ms). Test `TextLayoutTest.ALongLeftToRightParagraphIsOrderedOnce`. Paragraphs that contain right-to-left text are still ordered per line; that needs a new text-system API and an ADR.
  - **Status (2026-12-22):** Done (PR #484). A layout analyzes a paragraph once and keeps the order for all of its lines, also with right-to-left text.
  - Laying out a long paragraph costs O(P²/L), even for prose with spaces. For every drawn line, `_Measure`:
    - scans byte by byte to both paragraph ends (`:783-788`);
    - passes the whole paragraph to `VisualRuns` (`:791-792`), which scans it in `HasRightToLeft` and, if the paragraph has RTL text, runs SheenBidi over all of it (`./src/text/FontTextSystem.cpp:126-149`, `:1094-1095`);
    - runs a second SheenBidi pass for `ParagraphDirection` (`./src/TextLayout.cpp:802-803` → `./src/text/FontTextSystem.cpp:1106`).
    - Violated contract/invariant: none documented. The cost grows quadratically with the paragraph length on every edit.
    - Feasible path: any edit → `_Refresh` (`./src/TextView.cpp:2731`) → `_Layout` (`./src/TextLayout.cpp:576`) → `_Measure` `:783-803`.
    - Triggering condition & premises: a single paragraph of tens of KB (a log line, JSON); much worse with RTL text.
    - Covering test: none found within the searched scope (`./tests/text/BidiTest.cpp`, `./tests/TextLayoutTest.cpp`, `./bench/`).
    - Impact: lag per keystroke in long paragraphs.
  - Fix strategy: compute the paragraph bounds and one bidi analysis per paragraph once in `_Layout`, and pass them to `_Measure`.

- [x] 24. [./src/TextLayout.cpp:279] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #335 (`fix/text-2`): `OffsetAt` right of a line ending in a paragraph separator returns the offset before the whole separator. Test `BidiTest.TheCaretBeforeALineEndingStaysAfterTheText`.
  - Clicking right of a CR LF-terminated line places the caret between CR and LF. `OffsetAt` returns `offset - 1` when the line ends in `\n`, which is the offset between CR and LF, inside one grapheme (UAX #29 GB3). Typing there splits the line ending. The logic is inherited from Haiku and predates the analyzed range.
    - Violated contract/invariant: the caret moves by graphemes (`./src/TextView.cpp:15-17`). Offsets from `OffsetAt` should lie on grapheme boundaries, which `_OnBoundary` exists for (`:342-348`).
    - Feasible path: `MouseDown` (`./src/TextView.cpp:657`, `OffsetAt`) → `TextLayout::OffsetAt` (`./src/TextLayout.cpp:262-280`) → caret 8 in "abc def\r\nxyz" → typing → `_HandleAlphaKey` (`./src/TextView.cpp:3234`).
    - Triggering condition & premises: FontTextSystem, CR LF text, and a click past the line end.
    - Covering test: none found within the searched scope (grep `\r\n` in `./tests`).
    - Impact: the user's line ending is split, and the typed text appears on a new line.
  - Fix strategy: return the content end on a grapheme boundary (`PreviousBoundary(line.end, Grapheme)`).

- [x] 25. [./src/TextView.cpp:604] {Low} {Confidence: medium} {Runtime defect} {performance}
  - **Fix:** PR #335 (`fix/text-2`): `BTextView::Draw` redraws over each selection or input-method rectangle only the lines under it plus one above and below (`_LinesUnder()`). Test `BidiTest.ASelectionRedrawsOnlyTheLinesUnderIt` (10614 glyph runs instead of 174 without the fix).
  - `Draw` repaints the selection once per rectangle of its region, and each time draws **all** lines (`:604-618` → `./src/TextLayout.cpp:504-521`). With an RTL run anywhere, `GetTextRegion` uses one or more rectangles per line (`./src/TextView.cpp:1968-1978`, `./src/TextLayout.cpp:458-489`). A selection over S lines therefore costs about S × all lines per frame.
    - Violated contract/invariant: none documented; the cost is quadratic in the selected lines.
    - Feasible path: Select All in a document of several thousand lines that contains one Hebrew or Arabic word → `Draw` (`./src/TextView.cpp:602-618`) on every invalidate.
    - Triggering condition & premises: a large selection plus an RTL run. Whether the canvas culls clipped glyph runs cheaply is unverified, hence medium confidence.
    - Covering test: none found within the searched scope (`./tests/text/BidiTest.cpp`, `./tests/TextViewTest.cpp`, `./bench/`).
    - Impact: multi-second frames while the selection exists.
  - Fix strategy: draw only the lines that intersect each rectangle (the `firstLine`/`lastLine` parameters exist).

- [x] 26. [./src/MessageRunner.cpp:124] {Low} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #336 (`fix/application-messaging-2`): every scheduled runner action carries a generation number; `Fire()` ignores actions made stale by `SetInterval()`/`SetCount()`. Test `MessageRunnerTest.AChangeWhileItFiresKeepsOneChain` (deterministic, with a test clock).
  - A check-then-act race can make a runner send at double rate for ever.
    - The clock thread removes the due timer and runs it unlocked (`./src/Clock.cpp:147-150`); the action then waits for `state->lock` (`./src/MessageRunner.cpp:66`).
    - Meanwhile `SetInterval` holds that lock. Its `Cancel(old)` fails, because the timer is already gone, and it schedules a new timer (`:124-126`).
    - When the waiting `Fire` continues, it schedules its own successor (`:76-77`). Two self-perpetuating chains now exist.
    - `SetCount(0)` followed by `SetCount(n)` behaves the same (`:141-146`).
    - Violated contract/invariant: "A new interval, counted from now" (`./include/ngui/MessageRunner.h:50-51`), i.e. one message per interval.
    - Feasible path: `BWindow::SetPulseRate(rate)` (`./src/Window.cpp:1812`) → `SetInterval`, while the clock thread is between the erase (`./src/Clock.cpp:148`) and the lock (`./src/MessageRunner.cpp:66`).
    - Triggering condition & premises: a runner on the system clock changed while it fires. The window is microseconds per interval, but the effect is permanent.
    - Covering test: `./tests/MessageRunnerTest.cpp:107` (DestructionAndChangesTakeEffect) uses a single-threaded ManualClock. No concurrent test found within the searched scope.
    - Impact: wrong result: `Pulse()` and runner messages arrive at twice (or n times) the rate.
  - Fix strategy: give each scheduled action a generation number captured in its closure, and let `Fire` ignore stale ones.

- [x] 27. [./src/Message.cpp:254] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #336 (`fix/application-messaging-2`): unflattening detects repeated field names with a hash set of views into the input; repeats stay BadData. Test `MessageTest.ManyFieldsUnflattenInLinearTime` (200,000 fields: 217 s → about 0.5 s).
  - Unflattening checks each field name for duplicates with a linear `_FindField` scan (`:733-737`), so it is O(n²) in the field count. A 16 MiB frame (`./src/remote/LocalSocket.h:41`) can hold about 1 M fields, which is about 5·10¹¹ string compares.
    - Violated contract/invariant: forged counts must not cost without bound (`./tests/fuzz/MessageFuzz.cpp:24-27` only bounds allocation).
    - Feasible path: an authenticated same-user client → `RemoteServer::_Serve` → `ReadFrame` (`./src/remote/RemoteControl.cpp:509`) → `DecodeFrame` (`./src/remote/LocalSocket.cpp:573` → `:545`) → `BMessage::FromFlattened` (`./src/Message.cpp:1175`) → loop `:245-254`.
    - Triggering condition & premises: remote control enabled and a client holding the token.
    - Covering test: `./tests/MessageTest.cpp:277` refuses a repeated name in a tiny message only. No large-field-count test found within the searched scope.
    - Impact: the remote thread is stuck for minutes. `~BApplication` joins it (`./src/Application.cpp:253`, `./src/remote/RemoteControl.cpp:453`), so the process cannot exit in the meantime.
  - Fix strategy: detect duplicates with a hash set, and optionally cap the number of fields per message.

- [x] 28. [./src/decor/Decorator.cpp:194] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #331 (`fix/layout-controls-2`): `Decorator::SetTabLocation()` ignores NaN (returns false); infinities were already clamped. Test `WindowFramesTest.ATabLocationOfNaNLeavesTheTab`.
  - `SetTabLocation(NaN)` passes both clamps (`:179`, `:186`); `delta` is NaN, so the `delta == 0` check at `:190` fails, and `static_cast<std::uint32_t>(location)` (`:194`) converts NaN, which is UB. The code is unchanged since `3c28827`, but the base report did not raise it.
    - Violated contract/invariant: [conv.fpint]. Findings of this kind were fixed as defects (base findings 47, 49, 51–54).
    - Feasible path: public `BWindow::SetDecoratorSettings(msg)` with a NaN "tab location" (for example from a damaged settings file) → `./src/Window.cpp:1167-1168` → `Decorator::SetTabLocation` → `./src/decor/Decorator.cpp:194`.
    - Triggering condition & premises: a ported look ("be", "haiku", "flat") and a NaN input.
    - Covering test: `./tests/WindowFramesTest.cpp:816` covers the value 30 only. No NaN case found within the searched scope.
    - Impact: UB at -O2. In practice, a garbage tab offset that is reused at every layout.
  - Fix strategy: reject non-finite locations at the start of `SetTabLocation` or in `SetDecoratorSettings`.

- [x] 29. [./src/platform/sdl3/CocoaNotifications.mm:205] {Low} {Confidence: medium} {Runtime defect} {resources}
  - **Fix:** PR #333 (`fix/platform-2`): a click message is forgotten once delivered, at most 256 are kept (oldest evicted), and the icon's temporary PNG is deleted whenever the notification center does not take the request. Test `SdlCocoaNotificationsTest.ClicksAreForgottenOnceDeliveredOrOld` (macOS only; verified only by the macOS CI job).
  - The macOS notification code grows memory and leaves temporary files behind.
    - `Remember()` inserts one entry into `sClicks` per notification with `onClick` (`:202-205`). Notifications without an id get a new UUID key every time (`:142-143`).
    - Entries are erased only when the instance is destroyed (`:172-176`); there is no counterpart to D-Bus's NotificationClosed (`./src/platform/sdl3/DbusNotifications.cpp:236-242`).
    - `IconFile` writes a PNG to the temporary directory per notification with an icon (`:57-62`) and never removes it.
    - Violated contract/invariant: the Linux implementation removes click entries when a notification closes; the macOS one keeps them for the process lifetime.
    - Feasible path: repeated `BNotification::Send` with `onClick` and no id → `SdlPlatform::ShowNotification` (`./src/platform/sdl3/SdlPlatform.cpp:2255`) → `CocoaNotifications::Show` → `Remember`.
    - Triggering condition & premises: a macOS application bundle that sends periodic notifications.
    - Covering test: `./tests/sdl3/SdlCocoaNotificationsTest.mm:113` asserts click delivery only. No eviction test found within the searched scope.
    - Impact: memory grows without bound (one `BMessage` per notification), and temporary files accumulate.
  - Fix strategy: drop an entry once its click is delivered, or cap the map; delete the temporary file when no attachment was made.

- [x] 30. [./src/Window.cpp:1413] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #337 (`fix/window-view-2`): `SetLook(NoBorder)` drops the frame's tracking and resize cursor with the decorator and shows the views' cursor. Test `WindowFramesTest.AWindowWithoutBorderLeavesItsFrameBehind`.
  - `SetLook(NoBorder)` drops `fDecorator` but leaves `fFrameCursor` and `fFrameTracking` set. `_FrameMouse` is never called again (`:1971`), so `_UpdateCursor` (`:3061-3062`) shows the resize cursor permanently. A later `SetLook(Titled)` resumes a stale frame drag.
    - Violated contract/invariant: without a decorator there is no frame interaction.
    - Feasible path: the mouse rests on a resize border → the application switches the window to NoBorder (a borderless toggle) → the cursor stays.
    - Triggering condition & premises: as above.
    - Covering test: `./tests/WindowPlacementTest.cpp:430` switches to NoBorder without checking the cursor or the tracking state. No other test found within the searched scope.
    - Impact: wrong cursor; a stale resize drag.
  - Fix strategy: reset `fFrameCursor` and `fFrameTracking` where the decorator is dropped.

- [x] 31. [./src/ListView.cpp:245] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #334 (`fix/menus-lists-2`): Shift+Up/Down re-read the item count and check the anchor after `Deselect()` runs the hook. Test `ListViewTest.ShrinkingTheSelectionByKeyMayChangeTheList` (SIGSEGV without the fix).
  - Shift+Down that shrinks a selection calls `Deselect(fAnchorIndex)` (`:242`), which runs the hook. It then loops with `lastItem` taken before the hook (`:231`) and calls `ItemAt(fAnchorIndex)->IsEnabled()` (`:244-245`).
    - Violated contract/invariant: the hook may change the list (`./include/ngui/ListView.h:218`).
    - Feasible path: items a–f, with b–e selected and the anchor at b → Shift+Down → `:242` → the hook removes the items after b → `ItemAt(2)` is null → `->IsEnabled()`.
    - Triggering condition & premises: a hook that removes several items on deselection (contrived).
    - Covering test: `./tests/fuzz/ListViewFuzz.cpp:157-162` presses keys but has no hook. No test found within the searched scope.
    - Impact: crash (null dereference).
  - Fix strategy: re-read `CountItems()` after the hook.

- [x] 32. [./src/layout/SimpleLayouter.cpp:314] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #331 (`fix/layout-controls-2`): the layouters sanitize weights (negative or NaN → 0, infinity → `FLT_MAX`) and spacings (NaN → 0, clamped to ±`kSizeUnlimited`) via `LayouterWeight()`/`LayouterSpacing()`, and `ComposeSpacing()` converts only values in the constant range; the domains are documented in `GridLayout.h`/`GroupLayout.h`. Test `GroupLayoutTest.WeightsAndSpacingsOutsideTheirRangeAreLimited`.
  - Layout weights are never validated.
    - `SetColumnWeight`/`SetRowWeight` (`./src/GridLayout.cpp:126-129`), `SetItemWeight` (`./src/GroupLayout.cpp:91-99`) and the builder's `Add(view, weight)` (`./include/ngui/LayoutBuilder.h:159-176`) store any float. `std::max(weight, 0.0f)` passes NaN (`./src/layout/ComplexLayouter.cpp:245`).
    - With a NaN or infinite weight, `scale` becomes NaN or 0, and `(int64)(weight * scale)` at `./src/layout/SimpleLayouter.cpp:314` converts an out-of-range value.
    - Spacing has the same flaw: `(int32)spacing` at `:119` and `./src/layout/ComplexLayouter.cpp:167`.
    - Violated contract/invariant: [conv.fpint]. Finding 26 hardened sizes, but not weights and spacing (`./include/ngui/GridLayout.h:55-57`, `./include/ngui/GroupLayout.h:43-45` state no domain).
    - Feasible path: `grid->SetColumnWeight(0, NAN)` → `Layout()` → `./src/TwoDimensionalLayout.cpp:399` → `CompoundLayouter::ValidateMinMax` → `SimpleLayouter::Layout` → `_CalculateSumWeight` → `./src/layout/SimpleLayouter.cpp:314`.
    - Triggering condition & premises: the caller passes a computed weight that is NaN or infinite (for example 0/0).
    - Covering test: none found within the searched scope (`grep -rnE "Weight\(.*(NAN|nan|infinity)" tests`); `./tests/layout/GroupGridTest.cpp:537` covers sizes only.
    - Impact: UB at -O2. In practice, garbage element sizes.
  - Fix strategy: treat non-finite or negative weights as 0, and clamp spacing at the setters, as `LayouterSize` does for sizes.

- [x] 33. [./src/gfx/blend2d/Blend2DBackend.cpp:409] {Low} {Confidence: high} {Runtime defect} {performance}
  - **Fix:** PR #338 (`fix/gfx-2`): the Blend2D backend renders a nested list once, within its clip intersected with the enclosing boxes passed down from the frame, instead of once per enclosing box; pixels are unchanged (`CrossBackendTest`). Test `Blend2DBackendTest.NestedClipsAreAppliedOnce` (did not finish in 10 s without the fix).
  - The Blend2D backend draws every operation once per clip box, including nested `DrawList` (`:409`, `:738`). Rounded clips become one box per device row (`ShapeRows`, `:407`), so the work of nested lists multiplies with the number of boxes per level. A chain of 64 lists, each with a two-rectangle clip, gives 2⁶⁴ leaf passes at about 65 drawn operations; the depth cap of 256 (`:38`) does not bound this. Skia applies each clip once per clip index (`./src/gfx/skia/SkiaBackend.cpp:425-455`).
    - Violated contract/invariant: the operation budget (`./include/ngui/gfx/DisplayList.h:350`) is meant to bound rendering.
    - Feasible path: `Deserialize` (finding 18) or Canvas lists with nested clips → Blend2D `Render` → `RenderList` `:407`, `:409` → `:738`.
    - Triggering condition & premises: the Blend2D backend is selected (`NGUI_WITH_BLEND2D`, off by default, a proof backend). The severity would be Medium if Blend2D shipped beyond opt-in.
    - Covering test: none found within the searched scope (`./tests/gfx`).
    - Impact: frame hang; high frame cost with rounded clips.
  - Fix strategy: apply each clip once, as a mask or path per clip index.

- [x] 34. [./src/gfx/blend2d/Blend2DBackend.cpp:158] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #338 (`fix/gfx-2`): `ShapeRows()` limits its rows and spans to the bounding box of the clipped boxes and converts edges with `DeviceInt()`. Test `Blend2DBackendTest.FarReachingRoundedClipsVisitTheSurfaceOnly`.
  - `ShapeRows`, new since the base report, casts `floor(r.y0)`, `ceil(r.y1)` (`:158-159`) and the row edges (`:168-169`) to `int` without clamping; that is UB beyond ±2³¹ or for NaN. Within range, the loop at `:160` iterates over the whole unclipped height. This reintroduces what finding 51 fixed (`DeviceInt`, `:208-215`).
    - Violated contract/invariant: [conv.fpint], and the device-integer discipline of finding 51.
    - Feasible path: `Canvas::ClipRRect({{0,-1e9,10,1e9}, radii})` (stored unclipped, `./src/gfx/Canvas.cpp:163-172`) + `FillRect` → Blend2D `Render` → `./src/gfx/blend2d/Blend2DBackend.cpp:407` → `:158`.
    - Triggering condition & premises: Blend2D selected, and a huge or far-away clip rectangle. In-tree callers pass window-sized rectangles (`./src/Window.cpp:369`, `:3794`).
    - Covering test: none found within the searched scope.
    - Impact: UB, or a hang of the window thread.
  - Fix strategy: intersect the shape rectangle with the surface or clip bounds before iterating, and convert with `DeviceInt`.

- [x] 35. [./src/remote/LocalSocket.cpp:497] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #332 (`fix/io-remote-2`): `Socket::ReadExact()`/`WriteAll()` and `ReadFrame()` enforce one deadline per call (`DeadlineAfter()`/`Left()`), so a hello must arrive whole within 5 s; the server's request and write timeouts are now totals too. Test `RemoteControlTest.AHelloMustComeWithinItsTimeInAll` (still open after 12 s without the fix).
  - `ReadExact` resets its timer after every received chunk (`:497`; `WriteAll` `:459`), so `kHelloTimeout` is an idle limit, not a total one. An unauthenticated peer that sends one byte every 5 s holds the single-connection server for up to about 64 KiB × 5 s.
    - Violated contract/invariant: "How long a new connection has to send its kRemoteHello" (`./src/remote/RemoteControl.cpp:65-66`). ADR-008 states the exposure as "up to 5 s".
    - Feasible path: connect → `_Welcome` → `ReadFrame(…, kHelloTimeout, …)` (`./src/remote/RemoteControl.cpp:496`) → `./src/remote/LocalSocket.cpp:466-500`.
    - Triggering condition & premises: a same-user peer. Its impact equals that of an authenticated peer, since one connection at a time is by design.
    - Covering test: `./tests/RemoteControlTest.cpp:459` covers an oversize announced length only. No slow-hello test found within the searched scope.
    - Impact: remote control blocked for other clients. The stop flag still works, so shutdown does not hang.
  - Fix strategy: use an absolute deadline for the hello and for `Client::Connect`.

- [x] 36. [./src/record/Recording.cpp:107] {Low} {Confidence: medium} {Runtime defect} {error handling}
  - **Fix:** PR #332 (`fix/io-remote-2`): a frame that cannot be encoded (an event over 16 MiB) becomes the recorder's IoError, so `StopRecording()` reports it. Test `RecordingTest.AnEventTooLargeToRecordIsReported`.
  - An event whose frame exceeds 16 MiB makes `EncodeFrame` fail, and `Write` returns without setting `recorder.error`. The event is silently missing, later events are still written, and `StopRecording()` reports success.
    - Violated contract/invariant: a recording holds "the events, in the order they were dispatched" (`./include/ngui/Recording.h:78-79`). `StopRecorder` reports the first write error (`./src/record/Recorder.h:49-51`).
    - Feasible path: a Windows OLE drop of more than 16 MiB → `kDropData` marked as a platform event (`./src/platform/sdl3/OleDragDrop.cpp:431-435`, `:445`) → `./src/Looper.cpp:188-189` → `RecordPlatformEvent` → `Write` → `./src/record/Recording.cpp:107-109`.
    - Triggering condition & premises: a recording is running, and something large is dropped.
    - Covering test: `./tests/RecordingTest.cpp:331` (WriteErrorsAreReported) covers RLIMIT_FSIZE only. No test found within the searched scope.
    - Impact: a replay that diverges silently.
  - Fix strategy: record the encode failure as the recorder's error, or write a placeholder event that marks the drop.

- [x] 37. [./src/print/GdiPrinters.cpp:181] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Resolution:** PR #332 (`fix/io-remote-2`): no defect. The file is meant for GDI printers that write files: it lets "Microsoft Print to PDF" print without a dialog (`SkiaPrintTest.WindowsPrintsThroughGdi`), and the print panel already empties it for paper printers (`./src/PrintPanels.cpp:315`). A first fix that dropped it made that test hang in the Windows CI; it was taken back, and the documentation of `BPrintSettings::file` now says what GDI does with it.
  - `GdiPrint` passes any non-empty `settings.file` as the output file, for every printer. This is the rest of finding 15: the panel now clears `file` (`./src/PrintPanels.cpp:313-316`), but settings set in code still reach it.
    - Violated contract/invariant: `file` applies only "For a printer that writes files" (`./include/ngui/PrintJob.h:85-87`).
    - Feasible path: `auto s = job.Settings(); s.printer = "HP"; job.SetSettings(s)` after an earlier PDF job set `file` (`./src/PrintJob.cpp:313-320`) → `CommitJob` (`:284`) → `./src/print/SkiaPrintService.cpp:152` → `./src/print/GdiPrinters.cpp:181-185`.
    - Triggering condition & premises: Windows, with settings set in code.
    - Covering test: none found within the searched scope (`./tests/PrintJobTest.cpp`, `./tests/skia/SkiaPrintTest.cpp`).
    - Impact: the spool data overwrites a user file, and nothing is printed.
  - Fix strategy: ignore `file` for printers that do not write files.

- [x] 38. [./src/Window.cpp:4040] {Low} {Confidence: medium} {Maintainability risk} {maintainability}
  - **Fix:** PR #337 (`fix/window-view-2`): the loops over `fPopups` that call user hooks use index iteration; `_Record` reads its arguments into locals first. Maintainability item, no test.
  - Locations: range-for loops over `fPopups` that call user hooks (Layout/DoLayout, Draw, LayoutInvalidated, MessageReceived), at `./src/Window.cpp:4040`, `:4144`, `:740`, `:2057`, `:2086` and `:4422`.
  - Mechanism:
    - A hook that opens a popup (`push_back`) or closes one (erase, for example through the tooltip owner's detach) invalidates the iteration.
    - The rest of the file already uses safe forms: index loops (`:1956`) or `while`/`back()` (`:587`).
    - The divergence makes a future UB likely. No concrete library path was established.
  - Fix strategy: use index loops, or iterate over a snapshot, as in the rest of the file.

- [x] 39. [./src/gfx/Dump.cpp:233] {Low} {Confidence: medium} {Maintainability risk} {maintainability}
  - **Fix:** PR #338 (`fix/gfx-2`): `DumpText()`/`DumpJson()` stop at the backends' depth cap of 256 and write a marker; documented in `Dump.h`. Test `DumpTest.DeepNestingEndsInAMarker`.
  - Locations: `TextWriter` (`./src/gfx/Dump.cpp:233`) and `JsonWriter` (`:583`).
  - Mechanism:
    - Both recurse into `DrawList` children without a depth cap, while the renderers cap the depth (SVG export at 64, Blend2D at 256; Skia's comment at `./src/gfx/skia/SkiaBackend.cpp:62-63` notes that Canvas lists can nest deeper than 64).
    - The runtime user is `DumpBackend` (`./src/gfx/DumpBackend.cpp:150`, for test and debug use).
    - Deep application-built lists can overflow the stack there.
  - Fix strategy: share the renderers' depth cap and emit a marker beyond it.

### ❔ Open questions

- [x] Q1. [./src/LookPlugins.cpp:162-167] {potential Low} {Open question} {lifetime & memory}. Base Q2, unchanged.
  - **Status:** PR #331 (`fix/layout-controls-2`): premise confirmed with an ASan program: glibc runs the plugin's static destructors before the registry deletes the look. No look in the repository uses statics in its destructor. Needs a plugin-contract decision; recommended: document in `LookPlugin.h`/ADR-052 that a look's destructor must not use the plugin's statics. No code change.
  - **Fix:** PR #486: the contract is documented in `look_plugin.hpp` and ADR-052: a look's destructor must not use the plugin's static objects.
  - Missing premise: whether a plugin look's destructor uses the plugin's own static objects. Those are destroyed before the registry (a function-local static, `./src/LookRegistry.cpp:51`, `:156`) deletes the look at exit.
  - Missing evidence: a plugin contract, or an ASan run of `./tests/plugin` with a look that owns a static.
  - Potential impact if confirmed: use after destruction at exit.
- [x] Q2. [./src/text/FontTextSystem.cpp:471, :488-515 with ./src/text/FontconfigSource.cpp:202] {potential Medium} {Open question} {performance}. Base Q4, the code is unchanged.
  - **Status:** PR #335 (`fix/text-2`): confirmed by timing: the first layout of 3,000 distinct CJK characters takes 3–6 s, again for bold and for mono. Needs a decision because it changes which fallback font is chosen; recommended: try already loaded fallback fonts first and share the cache across roles. No code change.
  - **Status (2026-12-22):** Answered. The measured cost was accepted (PR #482).
  - Missing premise: the real cost of one `FcFontSort` per distinct (font, missing code point). Results are cached. Fallback fonts that are already loaded are not tried first, and the plain, bold and mono fonts each pay the cost separately.
  - Missing evidence: a timing of the first layout of a CJK document with about 3,000 distinct characters.
  - Potential impact if confirmed: the window thread stalls for seconds.
- [x] Q3. [./src/platform/sdl3/AccessKitBridge.cpp:409] {potential Medium} {Open question} {lifetime & memory}. Base Q6, with new evidence.
  - **Fix:** PR #333 (`fix/platform-2`): settled from the `accesskit_unix` 0.24.1 source: `Adapter::drop` only queues the removal, and AccessKit's thread may still call the handlers (valgrind: invalid read in `_Activated`). The handlers now get a per-bridge number and look the bridge up under `sBridgesLock`; `~AccessKitBridge` unregisters first. Test `DbusAccessKitTest.AnAdapterFreedBeforeAccessKitTookItCallsNoHandler`.
  - New evidence: accesskit-c's free is a plain `drop(box_from_ptr(adapter))` (accesskit-c `src/unix.rs:48-49`). The handler userdata is a raw pointer that is merely marked `Send` (`src/common.rs:1137-1139`). On Linux, the handlers "will always be called from another thread" (`accesskit.h:2994-2996`). The C layer therefore adds no synchronisation. A deadlock is ruled out, because no callback takes `state->lock` (`./src/platform/sdl3/SdlPlatform.cpp:994`, `:1003`).
  - Missing premise: whether `accesskit_unix` 0.24's `Adapter::drop` waits for a callback that is already running (`_Activated`/`_Action`, `./src/platform/sdl3/AccessKitBridge.cpp:501-536`).
  - Missing evidence: the crate's Drop implementation, which is not on the machine, or an ASan run that closes a window during AT-SPI activity.
  - Potential impact if confirmed: use-after-free of the bridge.
- [x] Q4. [./src/LooperPort.cpp:474-478] {potential Low} {Open question} {undefined behavior}
  - **Fix:** PR #336 (`fix/application-messaging-2`): a defect: `now + kInfiniteTimeout` overflowed and `QuitAll` gave up at once. The deadline now saturates as in `WaitServingWork()`. Test `LooperTest.QuittingAllLoopersMayWaitWithoutLimit`.
  - Missing premise: whether `QuitAll` is meant to take arbitrary timeouts. It computes `now + timeout` unguarded, and its only caller passes 10 s (`./src/Application.cpp:377`).
  - Missing evidence: the intended contract of this internal API.
  - Potential impact if confirmed: signed overflow if it is ever called with `kInfiniteTimeout`.
- [x] Q5. [./src/Window.cpp:1916-1930 with :2412-2471] {potential Low} {Open question} {correctness}
  - **Fix:** PR #337 (`fix/window-view-2`): treated as a defect against the documented rule (`Window.h` ModalApp, ADR-061, ADR-057): while a modal window blocks a window, input to that window's popups is blocked too. Test `WindowStateTest.AModalWindowTakesTheInputOfThePopupsItBlocks`.
  - Missing premise: whether a ModalApp window must also block the popups of the windows it blocks (the ColorWell picker, application popups). Popup events bypass `_BlockedByModal`. Menus cancel on deactivation (`:2133-2134`); other popups stay clickable.
  - Missing evidence: Haiku's behaviour or a spec rule.
  - Potential impact if confirmed: input reaches a window that a modal dialog should block.
- [x] Q6. [./src/ColorWell.cpp:160-163] {potential High} {Open question} {lifetime & memory}
  - **Fix:** PR #331 (`fix/layout-controls-2`): the path is real (valgrind: invalid write in `_PickerGone` on the freed well). `ClosePicker()` without a window makes the still-open picker forget the well; the destructor goes through it. Test `ColorWellTest.AWellGoneWithItsPickerOpenIsNotToldWhenThePickerCloses`.
  - Missing premise: whether overrides of `DetachedFromWindow` must chain to the base. The `fPicker->Forget()` in `~BColorWell` is dead code, because `ClosePicker` (`:239-250`) always clears `fPicker`. A subclass that overrides `DetachedFromWindow` without chaining (`:388-392`) leaves the picker popup alive, and `_PickerGone` then writes to the freed well when the window closes.
  - Missing evidence: a convention or ADR on chaining hook overrides. `./tests/ColorWellTest.cpp:178-383` does not cover subclassing.
  - Potential impact if confirmed: use-after-free.
- [x] Q7. [./src/svg/LunaSvgRenderer.cpp:149-207 via ./src/Cursor.cpp:99, :112, :115] {potential Medium} {Open question} {robustness}
  - **Fix (partly):** PR #338 (`fix/gfx-2`): the SvgCursor timeout came from nightly run 46732235885 (2026-12-01), not 47008813363. Its input took 110 s: lunasvg sizes the viewport of a nested `<svg>` without viewBox separately for width and height, doubling the work per level. `LunaSvgRenderer` now refuses SVGs with more than 8 `<svg>` elements (BadData); the input is in the corpus. Test `SvgCursorTest.NestedSvgElementsAreLimited`. Still open: lunasvg's `<use>` expansion is exponential too (8 chained groups: 32 s); recommended: cap the expansion in the overlay port `./ports/lunasvg`.
  - **Fix:** PR #486: the `lunasvg` port limits the copies of all `<use>` elements of a document to 100,000 elements (test `SvgCursorTest.UseElementsThatMultiplyAreLimited`).
  - Missing premise: which path made `Fuzz (SvgCursor)` time out (run 47008813363). NewGUI's own preprocessing is linear. The candidates are:
    - exponential `<use>` expansion in lunasvg (only a cycle check, and no element budget set by NewGUI);
    - compositing layers sized at up to 512×512 for cursors (`./include/ngui/Cursor.h:109`), 64 times the VectorIcon maximum;
    - mask and pattern canvases sized by unclipped boxes, which the far guard (`./src/svg/LunaSvgRenderer.cpp:191-202`) does not measure;
    - four parses and renders per input.
  - Missing evidence: the artifact `fuzz-finding-SvgCursor` of that run, replayed with `-runs=1` and profiled.
  - Potential impact if confirmed: a window thread freezes while loading a cursor or icon from an untrusted theme.
- [x] Q8. [./src/gfx/RRect.cpp:43-69] {potential Low} {Open question} {correctness}
  - **Resolution:** PR #338 (`fix/gfx-2`): no defect: `Normalized()` is idempotent (after the first pass every radius fits, so the second pass's factor is 1), checked with 21 million random inputs; `RectFuzz` now checks the property.
  - Missing premise: whether `Normalized()` is idempotent. Canvas stores `Normalized()` (`./src/gfx/Canvas.cpp:171`), and `Deserialize` requires `shape == shape.Normalized()`. A one-ulp difference would make the round trip of a valid list fail with BadData.
  - Missing evidence: a property check `Normalized(Normalized(x)) == Normalized(x)`. `./tests/fuzz/RectFuzz.cpp:107-114` does not check this.
  - Potential impact if confirmed: valid lists are refused.
- [x] Q9. [./src/gfx/DisplayList.cpp:656-835] {potential Low} {Open question} {performance}
  - **Fix:** PR #338 (`fix/gfx-2`): confirmed quadratic (200,000 images: 30 s). `Deserialize()` tracks images, fonts and child lists in hash sets (0.1 s). Test `DisplayListTest.ManyImagesDeserializeInLinearTime`.
  - Missing premise: whether multi-MB untrusted lists are fed to `Deserialize`. The validation is quadratic (linear finds per operation).
  - Missing evidence: a timing run with a large input.
  - Potential impact if confirmed: slow validation.
- [x] Q10. [./src/TextView.cpp:3532 and :3559-3574] {potential Low} {Open question} {correctness}
  - **Status:** PR #335 (`fix/text-2`): needs a decision; no code change. Options: keep the composed text but treat it as typed (MaxBytes, disallowed characters, undo step), remove it on cancel, or document the current behaviour. Recommended: treat it as typed.
  - **Status (2026-12-22):** Done (PR #464). Composed text counts as typed text: `max_bytes()` and `disallow_char()` apply to it before it is confirmed.
  - Missing premise: whether composed text that is left in place counts as typed (`./include/ngui/TextView.h:386-399`). An unconfirmed IME composition is inserted without the byte limit, the disallowed-character filter and undo (`:3532`). `_CancelInputMethod` keeps it (reached from `:636`, `:4024`, `:1093`, `:3244`, `:1028`, `:1626`). Haiku behaves the same.
  - Missing evidence: a spec or ADR decision, plus an SDL trace of whether `SDL_ClearComposition` (`./src/platform/sdl3/SdlPlatform.cpp:1294`) commits or cancels on each platform.
  - Potential impact if confirmed: the MaxBytes invariant is broken, and the text cannot be undone. If the platform commits as well, the text appears twice.
- [x] Q11. [./src/Menu.cpp:1456 with ./src/Window.cpp:581-588] {potential High} {Open question} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): a real double free. `BWindow::_ClosePopups()` cancels menu tracking until none is left, so a menu that a done callback opens during `Quit()` is closed with its tracking. Test `PopUpMenuTest.AMenuOpenedWhileTheWindowQuitsIsDestroyedOnce`.
  - Missing premise: whether `Go()` from a done callback or `MenusEnded` is supported while `_ClosePopups` runs during `Quit` or `~BWindow`. A popup opened there would be closed by `_ClosePopup`, which destroys its frame and, with it, a stand-alone `BPopUpMenu` that the frame owns while it is shown (`unique_ptr<BMenu>(this)`). The owning `Go()` would then delete it again through `_DisposeLater`.
  - Missing evidence: a contract statement, or a test that calls `Go()` from a done callback during `Quit`.
  - Potential impact if confirmed: double free.
- [x] Q12. [./src/MenuBar.cpp:126] {potential Medium} {Open question} {lifetime & memory}
  - **Fix:** PR #334 (`fix/menus-lists-2`): a real use-after-free. `BMenuBar::DetachedFromWindow()` posts `MenusEnded()` as the next message (as Haiku's `_MENUS_DONE_`) instead of calling it during the detach. Test `MenuBarTest.MenusEndedMayRemoveTheBarThatIsBeingRemoved`.
  - Missing premise: whether `BView::RemoveChild` may be re-entered for a view that is being detached. `DetachedFromWindow` calls `Stop`, which calls `MenusEnded`, where the supported hook `RemoveChild(fBar)` would run during the bar's own detach. `Window()->KeyMenuBar()` is used afterwards.
  - Missing evidence: a test that removes the bar from `MenusEnded` while the bar is detached.
  - Potential impact if confirmed: use-after-free, or a double detach.
- [x] Q13. [./src/MenuBar.cpp:234] {potential Medium} {Open question} {lifetime & memory}
  - **Resolution:** PR #334 (`fix/menus-lists-2`): a real hazard (valgrind: invalid read after removing a stand-in). The overflow item's submenu is documented as read-only in `MenuBar.h`; no code change.
  - Missing premise: whether applications may change `OverflowItem()->Submenu()`. Removing a proxy leaves `fProxied` (`:302`, `:315-325`) out of step, so `_RestoreOverflow` hands submenus to the wrong items.
  - Missing evidence: a contract in `./include/ngui/MenuBar.h:107-109` (read-only or not).
  - Potential impact if confirmed: wrong ownership, or use-after-free.
- [x] Q14. [./src/remote/LocalSocket.cpp:133] {potential Medium} {Open question} {build & portability}
  - **Fix:** PR #332 (`fix/io-remote-2`): settled from Microsoft's AF_UNIX announcement ("a Win32 UTF-8 file system path"): `AddressOf()` passes UTF-8, and `DefaultDirectory()` reads `LOCALAPPDATA` wide on Windows. Verified only by Windows CI.
  - Missing premise: whether Windows AF_UNIX interprets `sun_path` as the ANSI code page or as UTF-8. `AddressOf` passes `path.string()`, which is ANSI on MSVC.
  - Missing evidence: the afunix documentation, or a Windows run with a non-ASCII `LOCALAPPDATA` (a user name like "Jürgen").
  - Potential impact if confirmed: remote control fails for users with non-ASCII profile paths.
- [x] Q15. [./src/record/Recording.cpp:476] {potential Low} {Open question} {robustness; security overlap}
  - **Fix:** PR #332 (`fix/io-remote-2`): `Recording::Save()` writes its `.part` file owner-only, as `StartRecording()` does; documented in `Recording.h`. Test `RecordingTest.ASavedRecordingIsPrivate`.
  - Missing premise: whether `Recording::Save` must keep the file private. It writes `.part` with default permissions and renames it over the target. Saving over a recording that `StartRecording` made 0600 (`:134-138`) turns it into a file that others can read, and it contains typed text.
  - Missing evidence: a documented contract for the file mode of `Save`.
  - Potential impact if confirmed: typed text is disclosed (to be assessed by the security audit).
- [x] Q16. [./src/print/CupsPrinters.cpp:159-169] {potential Low} {Open question} {correctness}
  - **Status:** PR #332 (`fix/io-remote-2`): needs a decision; no code change. Options: apply the instance's options from `cupsGetNamedDest` as `lp` does (recommended), stop listing instances, or document that an instance prints as its base printer.
  - **Fix:** PR #486: a job has the options saved for the printer or its instance, as with `lp` (test `SkiaPrintTest.CupsGetsTheDocument`). Not tried on a real printer.
  - Missing premise: whether printing to a CUPS instance ("Lab/duplex") must apply the instance's options. The code strips the instance and sends only `copies`, although the comment at `:139` says "an instance is a set of options". This is a business question.
  - Missing evidence: the intended behaviour. `./tests/skia/SkiaPrintTest.cpp:247-248` uses an instance without options.
  - Potential impact if confirmed: "duplex" prints simplex.

## 6. Systemic patterns

A pattern documents how a risk is distributed. Only the referenced findings are confirmed defects.

1. **User hooks invoked mid-mutation, with pre-hook state reused afterwards** (continues base pattern 2). This is the dominant source of memory defects. The counts below come from reading each listed site after the grep named:
   - selection-hook sites: `ListView.cpp` 12, `OutlineListView.cpp` 2, `ColumnListView.cpp` 15 (`grep -c "SelectionChanged();\|_NotifySelection();"`), plus 37 internal calls of the notifying `Select`/`Deselect` wrappers in `ListView.cpp`;
   - range-for loops over `fChildren` that call hooks: 4 of 7 (`grep -n "for (.*: fChildren)" ./src/View.cpp`);
   - range-for loops over `fPopups` that call hooks: 6 of 12;
   - callers of `MenuTracker::Stop()` outside the tracker that go on without a liveness check: 3 (`./src/Menu.cpp:933`, `./src/MenuBar.cpp:86`, `:126`). The 10 callers inside the tracker are safe.
   - `ColumnListView` notifies at the end of each operation and is clean.
   - Findings: 1, 4, 5, 12, 13, 14, 15, 16, 31, 38; Q6, Q11, Q12.
2. **Waits that can never be satisfied.** Main-thread waits that do not serve platform work, plus unbounded waits for loopers:
   - 6 served waits (`grep -n "WaitServingWork("`: `./src/Locker.cpp:52`, `./src/LooperPort.cpp:330`, `:351`, `:511`, `./src/Application.cpp:393`, `:396`);
   - unserved waits reachable on the main thread: `std::async` futures of `OnWindowThread` (`./src/Window.cpp:4323`) and plain mutexes held across `OnMain` (1 of 7 `OnMain` sites);
   - locks held across blocking IPC or platform creation: 2;
   - unbounded quit waits: 3 (`./src/Application.cpp:370`, `:518`, `:396`), against 2 bounded ones (`:377`, `:393`);
   - a thread join that waits for its joiner's looper: 1.
   - Findings: 2, 3, 8, 9, 10, 11.
3. **Fixes that covered the reported trigger but not its siblings.** Counting basis: the re-verification of the base report's 72 findings and 21 open questions. 11 items are partly fixed or fixed with a new defect:
   - 3 → finding 2;
   - 15 → finding 37;
   - 17 → finding 20;
   - 19 → findings 18, 33;
   - 26 → finding 32;
   - 32 → finding 9;
   - 45 → finding 7;
   - 51 → finding 34;
   - 69 → finding 1;
   - Q13 and Q17 → findings 14 and 4.

   Each fix came with a regression test for the reported input only.
4. **Work bounded by count or depth, but not by cost** (continues base pattern 9). Sites:
   - text layout per edit: about 21 full-relayout call sites (`grep -c "_Refresh(" ./src/TextView.cpp` = 22), and 3 whole-paragraph SheenBidi calls per measurement (`./src/text/FontTextSystem.cpp:962`, `:1095`, `:1106`);
   - 5 display-list consumers without a payload budget (`grep -rn "case OpCode::DrawList" src/gfx`: 7 hits, including validation and a name table);
   - `.mo` headers; message field lookup; Blend2D clip boxes.
   - Findings: 6, 18, 20, 23, 25, 27, 33; Q2, Q7, Q9. 3 of the last 4 nightly fuzz runs failed on this class.
5. **Unchecked floating-point → integer conversions and int64 products** (continues base pattern 6):
   - 47 hits of `static_cast<int|int32|int32_t>(floor|ceil|round|lround…` in `./src/`;
   - about 7 clamp-then-cast sites where `std::clamp` lets NaN through (`./src/ControlLook.cpp:253`, `./src/Hsl.cpp:74`, `./src/Palette.cpp:129`, `./src/ColorControl.cpp:144`, `./src/Slider.cpp:443`, `:455`, `./src/ChannelSlider.cpp:685`);
   - 4 new unclamped casts in `ShapeRows`;
   - 2 unchecked int64 offset products (`./src/ColorConversion.cpp:443`, `:445`).
   - Findings: 17, 28, 32, 34.
6. **Narrow `std::filesystem::path::string()`** (it throws on MSVC for characters outside the ANSI code page; continues base pattern 11):
   - about 40 sites in `./src/` (`grep -rn "\.string()" src | grep -v "u8string\|std::string()"`);
   - 3 on success paths.
   - Finding: 22; Q14.
7. **File writes without a final close/flush check, or without atomic replace** (continues base pattern 10):
   - 6 writers remain (`./src/test/Snapshot.cpp:59-61`, `./src/test/Image.cpp:289-293`, `./src/test/Report.cpp:57-61`, `:194-195`, `./src/print/SkiaPrintService.cpp:168`, `./src/remote/RemoteControl.cpp:387`);
   - 1 of 7 writers uses temp file + rename (`Recording::Save`).
   - The recorder's writes are now checked. No single runtime finding is attributed to this pattern; Q15 is related.
8. **Idle timeouts where a total deadline is documented:**
   - 2 primitives (`./src/remote/LocalSocket.cpp:459`, `:497`);
   - 4 callers with total semantics (hello, `Client::Connect`, `Client::Send`, welcome).
   - Findings: 21, 35.
9. **No `[[nodiscard]]` on `std::expected`- or `unique_ptr`-returning APIs** (base pattern 13, unchanged):
   - 390 `std::expected<` occurrences in `./include/`, but only 8 `[[nodiscard]]` in the whole include tree (`git grep -c nodiscard -- include`).
   - This is a maintainability risk; no single runtime finding is attributed to it.
10. **Hook-driven and interactive paths outside fuzz reach:**
    - none of the 4 list, outline, column and menu-bar fuzz targets overrides a hook, drives the mouse, or tracks menus;
    - the TextStyle target exercises only the placeholder text system.
    - Findings 4, 5 and 14–16 lie in this gap.

## 7. Next steps (not part of the analysis)

A Phase-3 verification by execution (out-of-source build in a temporary directory, ASan/UBSan, the downloaded fuzz artifacts replayed with `-runs=1`) would be most informative for:
- the High findings 1–5;
- the fuzz-timeout mechanisms (finding 6 and Q7);
- finding 17 under ASan.

It needs the user's go-ahead.

## 8. Fix status (added 2026-12-06)

This section, the tick boxes and the **Fix**, **Status** and **Resolution** lines were added after publication on the user's request; the findings themselves are unchanged.

Every finding was first confirmed by execution: a regression test that fails, crashes or hangs without the fix (exceptions are noted per finding: 37 turned out to be no defect, 38 has no test, 22 and 29 and Q14 fail only on MSVC or macOS). Memory-safety findings were also confirmed under valgrind. The fixes are in one pull request per area. A ticked box (`- [x]`) marks a finding or open question whose fix or resolution is in the named pull request; an unticked box with a **Fix (partly)** or **Status** line marks what remains open.

Merge state (2026-12-06): all eight pull requests, #331 to #338, are merged.

| Pull request | Branch | Findings | Open questions |
|---|---|---|---|
| #337 | `fix/window-view-2` | 1, 2, 8, 9, 12, 13, 30, 38 | Q5 |
| #336 | `fix/application-messaging-2` | 3, 26, 27 | Q4 |
| #331 | `fix/layout-controls-2` | 4, 28, 32 | Q6 (Q1: decision) |
| #334 | `fix/menus-lists-2` | 5, 14, 15, 16, 31 | Q11, Q12, Q13 |
| #335 | `fix/text-2` | 6, 7, 23 (partly), 24, 25 | (Q2, Q10: decisions) |
| #338 | `fix/gfx-2` | 17, 18, 33, 34, 39 | Q7 (partly), Q8, Q9 |
| #333 | `fix/platform-2` | 10, 19, 29 | Q3 |
| #332 | `fix/io-remote-2` | 11, 20, 21, 22, 35, 36 (37: no defect) | Q14, Q15 (Q16: decision) |

- **Findings:** 37 of 39 fixed; finding 23 only for left-to-right paragraphs; finding 37 is no defect (documentation clarified).
- **Open questions:**
  - Fixed as defects: 10 (Q3, Q4, Q5, Q6, Q9, Q11, Q12, Q14, Q15, plus Q7 partly).
  - Resolved without a code fix: Q8 (no defect) and Q13 (contract documented).
  - Waiting for a maintainer decision: Q1, Q2, Q10 and Q16, plus the rest of Q7 (`<use>` expansion in lunasvg).
- **Correction to Q7:** the SvgCursor fuzz finding came from run 46732235885, not 47008813363; the artifact of 47008813363 named in Q7 is the TextStyle finding.
- **Base report:** the follow-ups to its partly fixed items (pattern 3 in section 6) are the findings fixed here (2, 37, 20, 18, 33, 32, 9, 7, 34, 1, 14, 4); its section 8 records that.
