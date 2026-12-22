# Code & Defect Analysis: NewGUI (library `ngui`, platform layers, tools)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (remote `origin`)
   - **Commit (full object ID, SHA-1 object format):** `3c28827b514c2b061478e2b2f0d64f9d5c4af1f5`
   - **Reference (branch/tag):** `refs/heads/ci/vcpkg-tools-cache` / no tag. The commit is contained in `main` (`git log main..HEAD` is empty; `main` was at `83284a1c9a48b7083fc1b016ad96f40fb84b2fc4` at analysis time)
   - **Working tree:** clean (no uncommitted or untracked changes within the scope; `git status --porcelain` empty before the report was written). The only file created afterwards is this report, which is outside the scope.
2. Scope of the analysis
   - **Included:** `./src/` (all `*.cpp`, `*.h`, `*.mm`), `./include/ngui/` (public headers, incl. inline/template code), `./tools/hey/main.cpp`, `./tools/replay/main.cpp` (relative to the workdir). Total ≈ 109,300 lines in `./src/` + 24,300 lines in `./include/`.
   - **Excluded:** vendored/installed third-party code (`./vcpkg_installed/`, `./ports/` overlay ports), build output (`./build/`), generated docs and reports (`./docs/project/`, `./docs/api/`, `./snapshot-report/`), data files (`./data/`), benchmarks (`./bench/`), examples (`./examples/`), the generator script `./tools/mime/generate-mime-table.py`. `./src/MimeTable.cpp` is generated from it and was only skimmed.
   - **Test-scope variant:** (b). `./tests/` (192 `*.cpp`, including 38 libFuzzer targets in `./tests/fuzz/`) was consulted as coverage evidence only. Test quality was not assessed.
3. Analysis environment & tools
   - **Target environment (analyzed):** GCC 13.3.0 (`/usr/bin/c++` → `x86_64-linux-gnu-g++-13`, Ubuntu 13.3.0-6ubuntu2~24.04.1) with libstdc++ 13 (`__GLIBCXX__ 20240904`), `-std=c++23` (`CXX_EXTENSIONS OFF`, no modules), x86_64 Linux (glibc 2.39), LP64 Itanium ABI.
   - **Other supported toolchains (CI matrix `./.github/workflows/build.yml`, not executed here):** GCC 13 and 14 and Clang 19 and 20 on ubuntu-24.04 (libstdc++); MSVC 2022 (`/W4 /permissive- /utf-8 /Zc:__cplusplus`, `/std:c++latest` via `cxx_std_23`; exact switch [MISSING - please supply: MSVC compile command line]); AppleClang on macos-15 arm64 (libc++). Findings that apply only to one of them are attributed to it.
   - **Build system:** CMake 3.28.3 + Ninja 1.11.1, presets from `./CMakePresets.json`, package manager vcpkg (manifest `./vcpkg.json`, overlay ports `./ports/`). Dependencies in the analyzed configuration: SDL3, Skia, Blend2D, HarfBuzz, FreeType, SheenBidi, libunibreak, lunasvg/plutovg, AccessKit-C.
   - **Analyzed build configuration:** preset `ci` = `RelWithDebInfo` (`-O2 -g -DNDEBUG -std=c++23 -fPIC -Wall -Wextra -Wpedantic -Wdate-time -Werror -ffile-prefix-map=…`). Exceptions and RTTI on, no sanitizers, no `-ffast-math`, no `-fno-strict-aliasing`/`-fwrapv`, no standard-library hardening (`_GLIBCXX_ASSERTIONS` not set), no `_FORTIFY_SOURCE` set by the project. Flags taken from `./build/ci/compile_commands.json` (entry for `./src/Window.cpp`) and `./build/ci/CMakeCache.txt`. The SDL3/Skia/Blend2D/AccessKit code paths use preset `skia` (same flags, `./build/skia/CMakeCache.txt`). Preset `release` (`-O3 -DNDEBUG`) is used for the reproducibility check. **Every `assert` is compiled out in every configuration that CI tests or ships.**
   - **Analysis tools used:** manual static review (10 parallel reviewers, one per subsystem, plus verification of the critical and high findings against the source by the lead reviewer), `git grep` pattern counts, `gh` for CI evidence. No clang-tidy/cppcheck configuration exists in the repo (`./.clang-tidy` absent). Nothing was compiled or executed for this report.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-11-30T22-43-12.md` (relative to the workdir; prefix + ISO 8601 timestamp)
   - **Scope root (relative to the workdir):** `./` (subdirectories as listed under "Included")
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>` (e.g. `./src/Window.cpp:3069`)

---

## 1. Executive summary

NewGUI is a large, carefully engineered C++23 port of Haiku's Interface Kit onto SDL3 with Skia/Blend2D backends. Its defensive layers are notably strong: the parsers of untrusted data (BMessage unflatten, display-list deserialize, `.mo` catalogs, plural-form expressions, X11/OLE drop data, remote-control frames) check bounds consistently, locking in the shared caches is disciplined, and 37 libFuzzer targets run nightly under ASan+UBSan. The defects sit elsewhere, in four clusters.

1. **Hangs (3 Critical).** The application deadlocks on quit when a window's `QuitRequested()` creates a window or alert or touches the clipboard on the SDL platform. The cause is that `BApplication` blocks the main thread on window replies while `SdlPlatform::OnMain` makes window threads wait for that same main thread. The TextView hangs forever on word navigation or double-click in text that starts with a right-to-left paragraph, because a *visual* caret step is used as a *logical* one. The window hangs on Shift+Tab when nothing has focus and no view is navigable.
2. **Lifetime defects around user hooks.** Use-after-free on reachable public-API paths where a virtual hook or callback runs in the middle of a mutation and stale pointers or indices are used afterwards. Examples: OutlineListView removal, ColumnListView column hooks, MenuTracker's done callback, mouse-enter hooks, detach hooks, layout frame hooks, and the Grid `LayoutBuilder` after a failed add.
3. **RTL text editing is broken.** Besides the hang, Backspace and Delete remove the wrong range in lines with RTL runs, and undo records are corrupted with them.
4. **A long tail of input-range UB.** Unchecked float→int casts and int32 range arithmetic, mostly reachable only with extreme arguments.

Most defects were introduced by NewGUI-specific changes, not inherited from Haiku: the ownership model, the bidi caret and the asynchronous platform hop. Of the 72 confirmed findings, 3 are Critical, 6 High, 23 Medium and 40 Low, plus 21 open questions.

**Test verdict (variant b, test quality not assessed).** Per examined risk path the covering test, its asserted result and the search scope are recorded in each finding. For all 3 Critical and all 6 High findings, no test that exercises the triggering condition was found within the searched scope (`./tests/**`, including `./tests/fuzz/`). The existing tests cover the corresponding happy paths, for example `./tests/text/BidiTest.cpp:262` (arrows without modifiers), `./tests/WindowTest.cpp:753` (Tab with a focus set) and `./tests/ListViewTest.cpp:446` (AddList before the selection). The fuzz targets exclude the triggering inputs (ASCII-only text, no hooks, small sizes). No statement is made about the suite as a whole.

## 2. Scope & methodology

- **Analyzed:** `./src/**`, `./include/ngui/**`, `./tools/hey/`, `./tools/replay/`. **Not analyzed:** see metadata block (third-party, build output, data, benchmarks, examples, generated files).
- **Test-scope variant:** (b). Tests were read only to name the covering test, its assertion, and where the search ended.
- **Achieved review depth (summary of the table in section 4):**
  - All score-5 and nearly all score-4 files were read `full`.
  - Exceptions to `full` at score 3: `./src/TextControl.cpp` was read `targeted` (lines 300–1085). The controls in the layout cluster (ScrollBar, Slider, Spinners, ChannelSlider, ColorControl, TabView, SplitView) were read `targeted` at their value, index and drag logic.
  - `./src/looks/**`, `./src/decor/**` and `./src/compat/**` (≈ 12,000 lines of drawing ports, score 1–2) were `skimmed` via grep for integer conversions.
  - `./src/platform/sdl3/CocoaMenuBar.mm`, `CocoaAccent.mm` and `CocoaStacking.mm` were `not reviewed`.
- **Detected stack:**
  - **Toolchain and build:** see the metadata block; C++23 without modules, `std::expected<T, ngui::Error>` as the error model, exceptions enabled but meant never to cross the API (`./CONVENTIONS.md` §3.2).
  - **Concurrency model:**
    - The main thread runs `BApplication::Run()` and the SDL event loop.
    - One detached `std::thread` per `BLooper`/`BWindow` owns its looper and destroys it when the loop ends (`./src/Looper.cpp:76-98`).
    - Communication goes through `LooperPort` queues; `BMessenger` holds a `weak_ptr`, and synchronous replies use `ReplyWaiter` (`./src/LooperPort.cpp`).
    - Window threads reach SDL through `SdlPlatformData::Queue` (asynchronous) or `OnMain` (**synchronous**, `packaged_task` + `future::get()`, `./src/platform/sdl3/SdlPlatform.cpp:513-521`). That work runs only inside `ProcessEvents()` on the main thread.
    - Further threads: a `SystemClock` timer thread for `BMessageRunner` and pulses, the remote-control server thread (`./src/remote/RemoteControl.cpp`), and platform helper threads (D-Bus/Win notifications and accent, the AccessKit thread on Linux).
  - **Memory model:** `unique_ptr` ownership throughout (`./CONVENTIONS.md` §3.3) with Haiku-style raw back-pointers (parent, window, superitem, focus, mouse view).
  - **I/O:** local sockets (remote control), `.mo` catalogs, font files (mmap via HarfBuzz), PNG/PDF/SVG export, recordings, CUPS/GDI printing, D-Bus via `dlopen`, X11 XDND, OLE, the Cocoa pasteboard.
- **Existing static and dynamic analysis (configured / demonstrably executed / result):**
  - **Compiler warnings** `-Wall -Wextra -Wpedantic -Werror` (MSVC `/W4 /WX`). Configured; executed in CI (`build.yml`). On `main` run 46508871535 (2026-11-30) every compile job passed; only the macOS Skia job was *cancelled* (runner capacity, documented workaround).
  - **libFuzzer + ASan + UBSan** (`-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined`, `./cmake/NguiCompilerOptions.cmake:41-48`). Configured in `./.github/workflows/fuzz.yml`, `-timeout=25 -rss_limit_mb=2048`. Executed nightly: run 46418184938 (2026-11-30) passed all 37 fuzz jobs; run 45990539725 (2026-11-27) failed in `Fuzz (VectorIcon)` (not analyzed further). These sanitizers instrument only the paths the fuzz targets reach.
  - **TSan:** not configured anywhere (`grep -r "fsanitize=thread\|tsan"` over `.github`, `cmake`, `CMakeLists.txt`, `CMakePresets.json`: no hit). None of the data-race or deadlock findings below can have been caught by the existing tooling.
  - **Valgrind:** mentioned in project notes as a local practice; not configured in CI.
  - **CodeQL and OpenSSF Scorecard:** configured (`codeql.yml`, `scorecard.yml`); results not inspected.
  - **clang-tidy and cppcheck:** not configured.
- **Local verification:** none. Phase-3 confirmation by execution (reproducers under ASan/UBSan, the RTL hang, the quit deadlock) requires the user's go-ahead and was not performed. Every finding's evidence status is therefore "static argument". The three Critical findings, the High findings H3, H4 and H6, and the MessageFilter finding were re-read against the source by the lead reviewer.
- **Known limitations and blind spots:**
  - The Windows (MSVC) and macOS (libc++, Objective-C++) paths were reviewed statically only. Several open questions depend on MSVC STL or vcpkg build details.
  - The Haiku-derived drawing code (`./src/looks/**`) received no depth.
  - Third-party behaviour (lunasvg/plutovg, SheenBidi, libunibreak, AccessKit) was taken from headers and vcpkg buildtrees where cited, otherwise left as an open question.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---|---|---|---|---|
| Runtime defect | 3 | 6 | 23 | 38 | 70 |
| Build/link defect | 0 | 0 | 0 | 0 | 0 |
| Coverage gap (recorded per finding, not counted separately) | – | – | – | – | – |
| Maintainability risk | 0 | 0 | 0 | 0 | 0 |
| Convention deviation | 0 | 0 | 0 | 2 | 2 |
| **Total confirmed** | **3** | **6** | **23** | **40** | **72** |

- **Open questions:** 21 (not part of the confirmed statistics).
- **Systemic patterns:** 13 (section 6).

## 4. File-ranking table

The score reflects the likelihood of defects and determines the review depth only, never severity. Depth is the depth actually achieved.

| File | Score | Depth | Rationale |
|---|---|---|---|
| ./src/Window.cpp | 5 | full | event dispatch, popups, drag, update cycle, global window registry, snapshots |
| ./src/View.cpp | 5 | full | view-tree mutation, attach/detach hooks, layout and draw loops over children |
| ./src/TextView.cpp | 5 | full | offsets, undo, drop, IME, bidi caret logic |
| ./src/Looper.cpp, ./src/LooperPort.cpp | 5 | full | thread ownership, queues, reply waits, filters |
| ./src/Message.cpp | 5 | full | unflatten parser for remote and recorded input |
| ./src/Application.cpp | 5 | full | main loop, quit protocol, shutdown ordering |
| ./src/platform/sdl3/SdlPlatform.cpp | 5 | full | window-thread → main-thread hand-off (`OnMain`), window lifetime, GPU contexts |
| ./src/platform/sdl3/X11DragDrop.cpp | 5 | full | parses foreign XDND/INCR data, global state from an X11 event hook |
| ./src/ListView.cpp, ./src/OutlineListView.cpp, ./src/ColumnListView.cpp | 5 | full | hand-kept selection indices, ownership moves, hooks during mutations |
| ./src/MenuTracker.cpp, ./src/Menu.cpp, ./src/PopUpMenu.cpp | 5 | full | tracking state machine, submenu lending, asynchronous `Go()` |
| ./src/gfx/RegionSupport.cpp | 5 | full | X11 region banding port, realloc bookkeeping |
| ./src/gfx/DisplayList.cpp | 5 | full | deserialize validation (fuzzed), child references |
| ./src/Bitmap.cpp | 5 | full | size/stride guards, float→int casts |
| ./src/svg/LunaSvgRenderer.cpp | 5 | full | untrusted SVG, far-out guard |
| ./src/remote/LocalSocket.cpp, ./src/remote/RemoteControl.cpp, ./src/remote/RemoteServer.h | 5 | full | socket framing, server thread lifetime, token files |
| ./src/locale/Catalog.cpp, ./src/locale/PluralForms.cpp | 5 | full | untrusted `.mo` files and plural expressions |
| ./src/text/FontTextSystem.cpp | 5 | full | caches shared across window threads, font bytes, BiDi |
| ./src/LooperPort.h, ./src/Messenger.cpp, ./src/MessageRunner.cpp, ./src/Clock.cpp, ./src/Clipboard.cpp | 4 | full | sync send, timers, deadline arithmetic, a process-wide clipboard |
| ./include/ngui/Window.h, ./include/ngui/Message.h | 4 | full / targeted | API contracts (Message.h accessor list skimmed) |
| ./src/ToolTip.cpp | 4 | full | raw popup/owner pointers, close ordering |
| ./src/TextStyleBuffer.cpp | 4 | full | run index arithmetic |
| ./src/TextLayout.cpp, ./src/TextSystem.cpp | 4 | full | line breaking, bidi runs, carets |
| ./src/text/FontconfigSource.cpp, ./src/locale/Formats.cpp | 4 | full | dlopen'd fontconfig; locale-independent formatting |
| ./src/ColumnListViewViews.cpp | 4 | full | mouse tracking with raw `BRow*`/`BColumn*`, user column hooks |
| ./src/MenuTracker.h, ./src/MenuItem.cpp, ./src/MenuBar.cpp, ./include/ngui/PopUpMenu.h | 4 | full | submenu ownership, overflow lending, done-callback contract |
| ./src/gfx/Region.cpp, ./src/ColorConversion.cpp, ./src/gfx/Dump.cpp, ./src/gfx/ImageRegistry.cpp | 4 | full | self-pointer region storage, pixel conversion, dump writers, global image registry |
| ./src/gfx/skia/SkiaBackend.cpp, ./src/gfx/blend2d/Blend2DBackend.cpp | 4 | full | device conversion, caches |
| ./src/svg/MediaQueries.cpp, ./src/svg/IconGamma.cpp, ./src/IconUtils.cpp | 4 | full | icon caches, LOD queries |
| ./src/record/Recording.cpp, ./src/LookPlugins.cpp, ./src/print/SkiaPrintService.cpp, ./src/print/CupsPrinters.cpp, ./src/print/GdiPrinters.cpp | 4 | full | global recorder, dlopen'd plugins and CUPS, file writes |
| ./src/platform/HeadlessPlatform.cpp, ./src/platform/sdl3/SdlEvents.cpp, ./src/platform/sdl3/OleDragDrop.cpp, ./src/platform/sdl3/AccessKitBridge.cpp | 4 | full | raw window pointers across threads, event strings, COM, AccessKit callbacks |
| ./src/layout/LayoutOptimizer.cpp, ./src/layout/ComplexLayouter.cpp, ./src/layout/SimpleLayouter.cpp, ./src/TwoDimensionalLayout.cpp, ./src/SplitLayout.cpp | 4 | full | numeric solver, float→int interface, re-entrancy |
| ./src/Handler.cpp, ./src/Locker.cpp, ./src/MessageFilter.cpp | 3 | full | handler chain, recursive lock, filter matching |
| ./src/Cursor.cpp, ./src/remote/Hey.cpp, ./src/LookRegistry.cpp, ./src/PrintJob.cpp, ./src/PrintPanels.cpp, ./src/FilePanel.cpp | 3 | full | parsing, registry singleton, settings hand-off |
| ./src/Font.cpp, ./src/TruncateString.cpp, ./src/locale/NumberGrouping.cpp, ./src/locale/LocaleRoster.cpp, ./src/text/DirectWriteSource.cpp | 3 | full | font wrappers, grouping, catalog registry, DirectWrite (Windows) |
| ./src/gfx/DisplayListBuilder.cpp, ./src/gfx/skia/PdfDocument.cpp, ./src/gfx/SvgExportBackend.cpp, ./src/gfx/PngWriter.cpp, ./src/gfx/Canvas.cpp, ./src/gfx/Path.cpp | 3 | full | recording/export paths |
| ./src/ControlIcon.cpp, ./src/Shape.cpp, ./src/ColumnTypes.cpp | 3 | full | icon trimming, shape ops, typed column fields |
| ./src/platform/sdl3/Dbus.cpp, DbusNotifications.cpp, DbusAccent.cpp, WinNotifications.cpp, ./src/platform/CpuPresenter.cpp | 3 | full | dlopen'd libdbus, worker threads, presenter copy |
| ./src/MenuField.cpp, ./src/Alert.cpp, ./src/MenuPrivate.h | 3 | full | field/bar wiring, alert buttons |
| ./src/GridLayout.cpp, ./src/layout/CollapsingLayouter.cpp | 3 | full | grid bounds, proxy infos |
| ./include/ngui/LayoutBuilder.h | 3 | targeted | lines 1–560 and 950–1064 read; Split/Cards builder bodies grepped |
| ./src/TextInput.cpp, ./include/ngui/TextView.h, ./include/ngui/TextSystem.h | 3 | full | IME hooks, contracts |
| ./src/TextControl.cpp | 3 | targeted | lines 300–1085; layout-item classes (1–300) not read |
| ./src/ScrollBar.cpp, ./src/Slider.cpp, ./src/ChannelSlider.cpp, ./src/ChannelControl.cpp, ./src/Spinner.cpp, ./src/DecimalSpinner.cpp, ./src/ColorControl.cpp, ./src/TabView.cpp, ./src/SplitView.cpp | 3 | targeted | value/range math, index and hit tests, drag paths |
| ./src/platform/sdl3/CocoaDragDrop.mm | 3 | targeted | lines 30–260 (drop target, drag writers), macOS only |
| ./src/GroupLayout.cpp, ./src/CardLayout.cpp, ./src/AbstractLayout.cpp, ./src/Layout.cpp, ./src/LayoutItem.cpp, ./src/LayoutUtils.cpp, ./src/LayoutContext.cpp, ./src/ViewLayoutItem.cpp, ./src/layout/OneElementLayouter.cpp, ./src/layout/Layouter.cpp | 2–3 | full | layout plumbing |
| ./src/Accessibility.cpp, ./src/CursorState.h, ./src/WindowList.h, ./src/ScreenFrame.h, ./src/ToolTipPopup.h | 2 | full | small helpers |
| ./src/Notification.cpp, ./src/DragData.cpp, ./src/MimeType.cpp, ./src/MenuFieldBar.cpp, ./src/OptionPopUp.cpp, ./src/OptionControl.cpp, ./src/locale/Languages.cpp, ./src/Invoker.cpp, ./src/PropertyInfo.cpp, ./src/ScriptingSupport.h | 2 | full | thin logic |
| ./src/gfx/Backend.cpp, BackendRegistry.cpp, RRect.cpp, LinearGradient.cpp, DumpBackend.cpp, ./src/Polygon.cpp, ./src/Hsl.cpp, ./src/Picture.cpp | 2 | full | small helpers |
| ./src/platform/sdl3/WinAccent.cpp, ./src/platform/PlatformRegistry.cpp, ./include/ngui/platform/Platform.h | 2–3 | full | threading contracts |
| ./src/AbstractSpinner.cpp, ./src/ScrollView.cpp, ./src/StatusBar.cpp | 2 | targeted | casts, divisions, scripting |
| ./tools/hey/main.cpp, ./tools/replay/main.cpp, ./src/test/Snapshot.cpp, ./src/test/Image.cpp, ./src/test/ImageCompare.cpp | 2 | full | CLI front ends, test kit file I/O |
| ./src/test/Driver.cpp, ./src/test/Lint.cpp | 2 | targeted | ctor/dtor, WaitForIdle, Replay; truncation observer |
| ./src/platform/sdl3/CocoaNotifications.mm | 2 | targeted | threading and delegate (grep) |
| ./src/Box.cpp, Button.cpp, CheckBox.cpp, RadioButton.cpp, Control.cpp, StringView.cpp, SeparatorView.cpp, PictureButton.cpp, Palette.cpp | 1–2 | skimmed | grep for casts, divisions, indexing |
| ./src/looks/**, ./src/decor/**, ./src/compat/** | 1–2 | skimmed | drawing ports; grep for integer conversions only |
| ./src/AbstractLayoutItem.cpp, ./src/SpaceLayoutItem.cpp, ./src/LayoutViews.cpp | 1–2 | targeted | setters/getters |
| ./src/MimeTable.cpp, ./src/test/Report.cpp, ./src/test/Render.cpp, ./src/MenuSymbols.cpp | 1 | skimmed / targeted | generated table, HTML/PNG writers, symbol arrays (sizes checked) |
| ./src/ProcessInfo.cpp, ./src/Version.cpp, ./src/Error.cpp, ./src/text/FontSource.cpp, ./src/ViewText.h, ./src/ViewPrivate.h, ./src/PlatformEvent.h, ./src/Environment.cpp, ./src/ApplicationPrivate.h, ./src/platform/sdl3/WinStacking.cpp, ./include/ngui/Flags.h | 1 | full | trivial |
| ./src/ControlLook.cpp, ./src/compat/*.h (declarations) | 1 | skimmed | trivial / declarations |
| ./src/platform/sdl3/CocoaMenuBar.mm, CocoaAccent.mm, CocoaStacking.mm | 2 | not reviewed | macOS only; outside the time budget |
| remaining `./include/ngui/**` headers not named above | 1–2 | skimmed | declarations; inline code reviewed with the owning `.cpp` |

## 5. Findings

### 🔴 Critical

- [x] 1. [./src/Application.cpp:420 with ./src/platform/sdl3/SdlPlatform.cpp:513] {Critical} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #240 (`fix/quit-deadlock`)
  - Symptom → cause: the process hangs for ever on quit. The main thread is blocked without a timeout, waiting for a window's reply. That window thread is blocked without a timeout in `SdlPlatformData::OnMain()`, which only the blocked main thread can serve.
    - Violated contract/invariant:
      - Window threads may call `CreateWindow()`, `Displays()`, `Clipboard()`/`SetClipboard()` "from any thread" (`./include/ngui/platform/Platform.h:444`, `:470-474`). The SDL implementation makes them wait for the main thread's loop (`./include/ngui/platform/SdlPlatform.h:34-38`; `./src/platform/sdl3/SdlPlatform.cpp:513-521`: `Queue` + `future.get()`). That work runs only in `ProcessEvents()` (`./src/platform/sdl3/SdlPlatform.cpp:1668`).
      - `BApplication::QuitRequested()` waits for every window's answer with an infinite timeout (`./src/Application.cpp:420-424`, `./src/LooperPort.cpp:361-367`, a pure condition-variable wait). After the loop, `Run()` waits in `WaitForLooperQuit()` (`./src/Application.cpp:296-299`), also without a timeout. Neither wait runs the work queue.
      - `./include/ngui/Application.h:165-170` says "a window must not wait for the application meanwhile", but the library itself makes `BWindow`/`BAlert` construction wait for the main thread invisibly.
    - Feasible path: SIGTERM, session end or Cmd+Q → `SDL_EVENT_QUIT` → `kQuitRequested` to the application (`./src/platform/sdl3/SdlEvents.cpp:394-398`) → `BApplication::QuitRequested` (`./src/Application.cpp:422`) blocks on the reply → on the window thread, an overridden `BWindow::QuitRequested()` creates a "Save changes?" `BAlert` (`BAlert::Go()` is asynchronous, so this is the natural pattern) → `BWindow::BWindow` → `platform->CreateWindow` (`./src/Window.cpp:377`) → `./src/platform/sdl3/SdlPlatform.cpp:1492` → `OnMain` → both threads wait for each other.
      - The same happens for any of the 7 `OnMain` sites (`./src/platform/sdl3/SdlPlatform.cpp:1092, 1492, 1619, 2004, 2031, 2086, 2121`) reached by a window while the application waits. Examples: TextView Paste/Copy/Cut → `./src/Clipboard.cpp:103/149`; `_ScreenArea` (`./src/Window.cpp:1077`); `./src/Alert.cpp:79`; `ApplyColorScheme` (`./src/Application.cpp:564`).
    - Triggering condition & premises: SDL platform (the headless platform has no main-thread hop).
      - Deterministic when a window's `QuitRequested()` creates a window or alert, reads the clipboard or queries the displays. This is the canonical "save before quit" pattern.
      - Timing-dependent when such a call is queued ahead of `kQuitRequested`/`kQuitNow`.
    - Evidence status: static argument, found independently by two reviewers and re-read by the lead reviewer (`./src/LooperPort.cpp:362-366`, `./src/platform/sdl3/SdlPlatform.cpp:513-521`, `./src/Application.cpp:416-424`).
    - Impact: hang. The process does not end on quit, Ctrl+C, SIGTERM or logout and must be killed; unsaved data may be lost.
  - Coverage (variant b): `./tests/sdl3/SdlPlatformTest.cpp:384-386` (`AQuitEventAsksTheApplicationToQuit`) asserts that `Run()` ends after a refusal. Its `ReluctantWindow::QuitRequested` (`:376-379`) touches no platform API. `./tests/ApplicationTest.cpp:250` (`QuittingAsksTheWindows`) runs on the headless platform. No test found within the searched scope (searched: `./tests/**` for `QuitRequested` overrides combined with `BAlert`/`BClipboard`/`CreateWindow`, and for `OnMain`).
  - Fix strategy: never block the main thread on a window without serving the platform work queue. Either collect quit answers asynchronously as messages, or let the main thread's reply and quit waits keep running `RunWork()`. Alternatively make the window-side entry points non-blocking.

- [x] 2. [./src/TextView.cpp:4060] {Critical} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - Symptom → cause: the window thread loops for ever on Ctrl/Option+Right, Option+Down, Option+Delete, a double-click or `FindWord()` in text that starts with a right-to-left paragraph. `_NextInitialByte()` is meant to be a *logical* grapheme step, but it calls `TextLayout::CaretRight()`, which moves *visually* (since the BiDi work). At offset 0 of an RTL paragraph, `CaretRight` returns 0 (`./src/TextLayout.cpp:309-312`: `data.line.start > 0 ? … : data.line.start`), so loops of the form `while (offset < textLen) offset = _NextInitialByte(offset)` never advance.
    - Violated contract/invariant: `_NextInitialByte`/`_PreviousInitialByte` "step over" graphemes (`./src/TextView.cpp:15-16`). Offsets are logical byte offsets (`./include/ngui/TextView.h:71-72`). `CaretRight` is documented as visual (`./include/ngui/TextLayout.h:96-97`), and `./tests/text/BidiTest.cpp:250` asserts the visual sequence 4→10→8→6→12.
    - Feasible path:
      - Ctrl/Option+Right → `KeyDown`/`kMsgNavigateArrow` (`./src/TextView.cpp:963`) → `_HandleArrowKey` (`:2838-2839`; the modifier branch bypasses the visual RTL branch at `:2831`) → `_NextWordEnd` (`:4178-4183`): `_NextInitialByte(0) == 0` → endless loop.
      - Double-click: `MouseDown` (`:677-705`) → `_PerformMouseMoved` (`:3637/3641`) → `_NextWordBoundary` (`:4128-4131`).
      - Option+Down: `_NextLineEnd` (`:4097-4101`).
      - Option+Delete: `:2974`.
      - Public `FindWord()`: `:1873`.
    - Triggering condition & premises: build with the `text` feature (SheenBidi). The text starts with an RTL paragraph (its first strong character is Hebrew or Arabic). For word moves and double-click, the caret or click lies in its first word; for Option+Down, anywhere in that paragraph. Deterministic.
    - Evidence status: static argument, re-read by the lead reviewer (`./src/TextView.cpp:4055-4060`, `./src/TextLayout.cpp:293-313`). The `CaretRight` behaviour is confirmed by the existing test expectations.
    - Impact: hang of the window thread at 100 % CPU. The window cannot be redrawn or closed, and the application's quit round (finding 1's protocol) never completes.
  - Coverage (variant b): `./tests/text/BidiTest.cpp:262` presses arrow keys without modifiers only. `./tests/fuzz/TextStyleFuzz.cpp` is ASCII-only. No test found within the searched scope (searched: `./tests/**/*.cpp` for Hebrew/Arabic literals, `RTL`, `RightToLeft`, `kShalom`).
  - Fix strategy: use the layout's logical grapheme boundaries (`NextBoundary/PreviousBoundary(…, Grapheme)`) for `_Next/_PreviousInitialByte`, and keep `CaretLeft/Right` only for the visual arrow-key branch. Add a progress guard to the word and line loops.

- [x] 3. [./src/Window.cpp:3069] {Critical} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: Shift+Tab in a window where nothing has focus and no view is navigable spins the window thread for ever. The port of `_FindPreviousNavigable()` replaced Haiku's stop condition (`previousFocus == NULL` → return NULL) with a wrap to `_LastViewChild(top)` (`./src/Window.cpp:3069-3071`). For `focus == nullptr`, `focus` is set to `top`, and the walk cycles through all views except `top` without ever meeting `previousFocus == focus` (`:3073`).
    - Violated contract/invariant: navigation returns `nullptr` when no view qualifies (forward direction `./src/Window.cpp:3049-3050`; Haiku `Window.cpp:4087`).
    - Feasible path: `kKeyDown` "\t" with Shift → `DispatchMessage` (`./src/Window.cpp:1819`) → `_KeyEvent`, `fFocus == nullptr` (`:2985-2988`) → `_KeyboardNavigation` → `_FindPreviousNavigable(nullptr, Navigable)` (`:3014-3015`) → endless `while (true)`. Option+Shift+Tab (`:2961`, flag `NavigableJump`, set only by `BBox`) is a second route.
    - Triggering condition & premises: no focus, at least one child view, and no visible view with the requested flag. Examples: an about or info window with labels only, a custom canvas, or a form whose controls are all disabled (`BControl::SetEnabled` drops `Navigable`, `./src/Control.cpp:165-168`). One keypress; deterministic on every platform.
    - Evidence status: static argument, loop traced by the lead reviewer (`./src/Window.cpp:3056-3076`).
    - Impact: hang of the window thread at 100 % CPU. No redraw and no quit for that window, and the application's quit round blocks on it.
  - Coverage (variant b): `./tests/WindowTest.cpp:753` (`TabMovesTheFocus`) asserts the focus sequence A,C,F,F,E,E,C,A,F, always with a focus set and navigable views present. No test found within the searched scope (searched: `./tests/*.cpp` for `Tab(`, `Shift`, `Navigat`).
  - Fix strategy: stop when the walk returns to its start (or to `top` a second time), or keep Haiku's `nullptr` result when there was no starting focus. Use the same termination rule as the forward direction.

### 🟠 High

- [x] 4. [./src/TextView.cpp:2749] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - Symptom → cause: in lines with RTL runs, Backspace and Delete remove the wrong range. This has the same root cause as finding 2: `_PreviousInitialByte()` is the visual `CaretLeft`.
    - Example "abc שלום def":
      - Backspace at 12 deletes 6..12, and Backspace at 10 deletes 4..10.
      - Backspace at 8 yields `fSelStart = 10 > fSelEnd = 8`: nothing is deleted and the caret jumps.
      - Delete at 4 deletes 4..10 (`:2982`).
    - The typing undo buffer computes a negative `charLen` (`./src/TextView.cpp:406, 415-417`), so a later Undo deletes the wrong range. The `SetMaxBytes` boundary cut (`:2256-2258`) uses the same calls.
    - Violated contract/invariant: Backspace and Delete remove one grapheme (`./src/TextView.cpp:38-39`). Undo undoes the last change (`./include/ngui/TextView.h:219-220`).
    - Feasible path: `KeyDown(kBackspace)` (`./src/TextView.cpp:806`) → `_HandleBackspace` (`:2748-2753`). `KeyDown(kDelete)` → `_HandleDelete` (`:2980-2986`).
    - Triggering condition & premises: any line containing RTL text (`fLayout.HasRightToLeft()`). Deterministic.
    - Evidence status: static argument (offsets from the `CaretLeft/Right` sequences asserted at `./tests/text/BidiTest.cpp:250-251`).
    - Impact: wrong text deleted (data loss), and undo is corrupted too. Editing RTL text is effectively broken.
  - Coverage (variant b): no test found within the searched scope (same search as finding 2; no Backspace or Delete test on RTL text).
  - Fix strategy: as finding 2; editing must step over logical grapheme boundaries.

- [x] 5. [./src/TextView.cpp:3175] {High} {Confidence: medium} {Runtime defect} {error handling}
  - **Fix:** PR #238 (`fix/textview`)
  - Symptom → cause: typing over a selection at the `SetMaxBytes` limit can crash the process while a screen reader is active.
    - `_HandleAlphaKey` deletes the selection (`:3175-3177`). `_DoInsertText` then refuses the character because of MaxBytes and returns before `_Refresh()` (`:3212-3213`).
    - `fLayout` still describes the old, longer text. `GetAccessibleText` walks the stale layout and calls `std::string::append(fText, offset, …)` with `offset > fText.size()` (`:4367`), which throws `std::out_of_range`.
    - No `catch` exists in `./src/`, and the looper runs on a `std::thread` (`./src/Looper.cpp:86`), so the result is `std::terminate`.
    - Violated contract/invariant: `fLayout` must describe `fText` whenever control returns to the loop (every other mutation path calls `_Refresh`). No exceptions cross the API (`./CONVENTIONS.md` §3.2).
    - Feasible path: `KeyDown` (`./src/TextView.cpp:843`) → `_HandleAlphaKey` → `DeleteText` → refused `_DoInsertText` → next frame → `./src/Window.cpp:3745` `_UpdateAccessibility` → `GetAccessibleItems` → `./src/TextView.cpp:4367`.
    - Triggering condition & premises: all of the following.
      - MaxBytes is set and the text is near the limit.
      - A selection of k ≥ 2 bytes is replaced by a typed character or IME text of n > k bytes (e.g. "€", CJK), so the result exceeds the limit.
      - Assistive technology is active.
      - The view is not in hidden-typing mode.
      - Without AT, the view only shows stale text until the next refresh.
    - Evidence status: static argument.
    - Impact: process crash (`std::terminate`) for screen-reader users.
  - Coverage (variant b): `./tests/TextViewTest.cpp:344` checks only that `Insert("z")` beyond MaxBytes leaves the text unchanged. No test found within the searched scope (searched: `./tests/` for `SetMaxBytes`, `TextViewTest`, `AccessibilityTest`).
  - Fix strategy: check the limit before deleting the selection, or always relayout after `DeleteText`. Bound the offsets in `GetAccessibleText` by `fText.size()`.

- [x] 6. [./src/ListView.cpp:561] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #234 (`fix/list-views`)
  - Symptom → cause: `AddList(items, index)` with `index` equal to the selected index does not shift `fFirstSelected`/`fLastSelected`/`fAnchorIndex`. It uses `index < fFirstSelected` (`:561-568`), whereas `AddItem` correctly uses `<=` (`:517-524`). The tracked selection then points at an inserted, unselected item.
    - Violated contract/invariant: "The selection stays right where Haiku's lost track" (`./include/ngui/ListView.h:48-50`). The intent of `./tests/ListViewTest.cpp:454-455` is that "the selection must follow its item". The invariant is that `fFirstSelected`/`fLastSelected` are selected items within `[0, CountItems())`.
    - Feasible path:
      - Wrong result: [A, B], `Select(1)`, `AddList({X}, 1)` gives [A, X, B] with first = last = 1 (X). `CurrentSelection()` returns X, `CurrentSelection(1)` returns -1, and `DeselectAll()` (`_DeselectAll`, `:1296-1310`) finds nothing and leaves B selected.
      - Crash: then `MakeEmpty()` or `RemoveItems(0, n)` keeps first/last at 1 on an empty list, because the reset depends on `_DeselectAll`'s result (`:810-814`, `:644-648`). After that, `CurrentSelection(1)` (`:919-920`) or `Invoke()` in a multiple-selection list (`:948-949`) dereferences a nullptr `ItemAt()`.
    - Triggering condition & premises: inserting a batch at the selected index, i.e. the idiom `AddList(v, CurrentSelection())`. The crash additionally needs a later clear plus `CurrentSelection(n ≥ 1)` or `Invoke()`.
    - Evidence status: static argument, re-read by the lead reviewer (`./src/ListView.cpp:517-568`).
    - Impact: wrong selection reported and sent; items remain selected after `DeselectAll`; null-dereference crash.
  - Coverage (variant b): `./tests/ListViewTest.cpp:446` (`AddedListsKeepTheSelection`) inserts only at index 0 < selection and asserts `CurrentSelection() == 3`. `./tests/fuzz/ListViewFuzz.cpp:97-163` never calls `AddList`. No test found for `index == selection` (searched: `./tests/` for `AddList`).
  - Fix strategy: use `<=` as `AddItem` does. Reset the selection indices unconditionally in `MakeEmpty`/`RemoveItems`.

- [x] 7. [./src/OutlineListView.cpp:977] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #234 (`fix/list-views`)
  - Symptom → cause: removing a selected item with subitems runs the `SelectionChanged()` hook while `fFullList` holds dangling pointers.
    - `_RemoveItem` first destroys the subitems: visible ones through `BListView::RemoveItem` with the returned `unique_ptr` discarded (`:980`), hidden ones through `fHidden.erase` (`:982`).
    - Only at the end does it erase them from `fFullList` (`:991`).
    - In between, `BListView::RemoveItem` of a selected item calls `Deselect` → `_NotifySelection` → `SelectionChanged()` (`./src/ListView.cpp:600-601, 1364-1368`).
    - Haiku removes each subitem from the full list before deleting it.
    - Violated contract/invariant: every pointer in `fFullList` refers to a live item owned by `fList` or `fHidden` (`./src/OutlineListView.cpp:10-11`; `./include/ngui/OutlineListView.h:30-31`). `SelectionChanged()` is a documented hook (`./include/ngui/ListView.h:196`), and reading the full list in it is legitimate.
    - Feasible path: a `BOutlineListView` subclass whose `SelectionChanged()` calls `FullListDoForEach`, `CountItemsUnder`, `ItemUnderAt`, `Superitem()` or `FullListItemAt(i)` → the user selects a folder → the app calls `RemoveItem(folder)` → `./src/OutlineListView.cpp:977-982` → `:987` → `./src/ListView.cpp:601` → hook reads freed items.
    - Triggering condition & premises: removing a selected item that has subitems (or a selected non-last subitem in the removed subtree), plus a `SelectionChanged` override that reads the full list, e.g. a status line counting items.
    - Evidence status: static argument, re-read by the lead reviewer (`./src/OutlineListView.cpp:970-991`).
    - Impact: use-after-free (crash or garbage) on an ordinary "delete the selected folder" path.
  - Coverage (variant b): `./tests/fuzz/OutlineListViewFuzz.cpp:117-119` removes such items, but without a hook that reads the full list, so ASan cannot observe the window. No `SelectionChanged` override for `BOutlineListView` found in `./tests/` (searched: `./tests/OutlineListViewTest.cpp`, the fuzz target, and grep `SelectionChanged`).
  - Fix strategy: erase the subtree range from `fFullList` before destroying any item, as Haiku does, or keep the removed items alive until the list is consistent and notify at the end.

- [x] 8. [./src/ColumnListViewViews.cpp:463] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #234 (`fix/list-views`)
  - Symptom → cause: a column event hook that removes the clicked row leaves `ColumnRowView::MouseDown` using the freed row. It calls `column->MouseDown(fMaster, row, …)`, then continues with the local `row`: `fLastClickRow = row` (`:480`) and `fMaster->_ClickRow(row, modifiers)` (`:482`).
    - `_ClickRow` stores the freed pointer in `fFocusRow`/`fAnchorRow` (`./src/ColumnListView.cpp:2303, 2306`).
    - With Command it writes `row->fIsSelected` (`:2298`).
    - With Shift it reads `row->fList` via `_SelectRange` → `_VisibleIndexOf` (`:2259, 1854`).
    - Violated contract/invariant: the list keeps no pointer to a removed row. That is what the `ForgetRow` mechanism and `_RemoveRow` resetting focus and anchor exist for (`./src/ColumnListViewPrivate.h:72`, `./src/ColumnListView.cpp:2133-2150`). The hook contract does not forbid changing the list (`./include/ngui/ColumnListView.h:209`).
    - Feasible path: a `BColumn` with `SetWantsEvents(true)` whose `MouseDown` calls `parent->RemoveRow(row)` (a "delete" button column) → click → `:463` hook frees the row → `:482` → dangling focus and anchor → next key press → `KeyDown` → `_VisibleIndexOf(fFocusRow)` (`./src/ColumnListView.cpp:1448, 1854`).
    - Triggering condition & premises: a column hook that removes or clears the clicked row. Whether hooks may mutate the list is not documented either way; the `ForgetRow` design implies support.
    - Evidence status: static argument.
    - Impact: use-after-free read and write.
  - Coverage (variant b): `./tests/ColumnListViewTest.cpp:715-796` (`ColumnsThatWantEventsGetTheMouse`) only records events. `./tests/fuzz/ColumnListViewFuzz.cpp` has no mouse input. No test found within the searched scope.
  - Fix strategy: re-validate the row after the hook and return if it is gone, or call the hook after `_ClickRow`.

- [x] 9. [./include/ngui/LayoutBuilder.h:419] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - Symptom → cause: the Grid builder keeps using a control it has just destroyed when an add into an occupied or out-of-range cell fails. `AddTextControl` takes `control = textControl.get()` and moves the control into the label item (`TakeView`, `:418`). It then moves the item into `fLayout->AddItem` (`:419-420`). When `BGridLayout::AddItem` rejects the cell (`./src/GridLayout.cpp:279-285`: out of range or cells occupied → `nullptr`), the item and with it the control are destroyed. `:422` then calls `control->CreateTextViewLayoutItem()` on freed memory (`./src/TextControl.cpp:660-666` writes to it).
    - Violated contract/invariant: a raw pointer must not outlive the ownership it was taken from. Since NewGUI, a label item owns its control (`BLayoutItem::fRemovedView`, `./include/ngui/LayoutItem.h:135`); Haiku did not delete the control here.
    - Feasible path: `BLayoutBuilder::Grid<>(window).Add(view, 0, 0).AddTextControl(std::make_unique<BTextControl>(…), 0, 0)` → `./include/ngui/LayoutBuilder.h:418-422`.
      - `AddMenuField` behaves the same (`:396-399` → `./src/MenuField.cpp:687-695`).
      - The Grid `AddGroup`/`AddGrid`/`AddSplit`/`AddCards` overloads that take a view (`:443, 486, 507, 537`) continue with a builder pointing into the destroyed view.
      - The layout-taking overloads continue with a `nullptr` layout.
    - Triggering condition & premises: an add into an occupied cell (a plausible slip that the layout API reports with `nullptr`) or a column/row beyond 1024. Deterministic.
    - Evidence status: static argument, re-read by the lead reviewer (`./include/ngui/LayoutBuilder.h:413-425`, `./src/GridLayout.cpp:275-290`).
    - Impact: heap use-after-free write (memory corruption) or a null-dereference crash during window construction.
  - Coverage (variant b): `./tests/TextControlTest.cpp:67-68`, `./tests/layout/LayoutBuilderTest.cpp:293-294` and `./tests/skia/TextSkiaTest.cpp:1180` cover only free cells. No test found for a failing add (searched: `./tests/**` for `AddTextControl|AddMenuField|AddGroup|AddGrid`).
  - Fix strategy: check each `AddItem` result before using pointers derived from the moved object, and report the failure instead of continuing.

### 🟡 Medium

- [x] 10. [./src/Clipboard.cpp:100] {Medium} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #240 (`fix/quit-deadlock`)
  - Symptom → cause: deadlock between a window thread and the main thread. `BClipboard::Lock()` holds its `BLocker` across `_DownloadFromSystem()` → `platform->Clipboard()`, which is a synchronous `OnMain` (`./src/Clipboard.cpp:100-103, 185`). `Commit()` likewise holds it across `SetClipboard` (`OnMain`).
    - Violated contract/invariant: a lock that the main thread may take must not be held while waiting for the main thread (`./src/platform/sdl3/SdlPlatform.cpp:513-521, 2086, 2121`). `BClipboard::System()` is usable from any thread (`./include/ngui/Clipboard.h`).
    - Feasible path: window thread: Ctrl+V → `./src/TextView.cpp:905` → `BClipboard::Lock` takes the lock → `OnMain` waits for the main thread. Main thread: an application handler calls `BClipboard::System().Lock()` → `./src/Locker.cpp:56` waits for ever, so `RunWork` never runs.
    - Triggering condition & premises: SDL platform; clipboard use on the application thread overlapping clipboard use on a window thread.
    - Evidence status: static argument
    - Impact: permanent hang.
  - Coverage (variant b): `./tests/ClipboardTest.cpp:39` is single-threaded without a platform. No test found within the searched scope (searched: `./tests/*Clipboard*`, `BClipboard` in `./tests/`).
  - Fix strategy: fetch and publish the platform data outside `fLock`, or let main-thread waits serve the work queue (see finding 1).

- [x] 11. [./src/Looper.cpp:204] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #236 (`fix/messaging`)
  - Symptom → cause: `_ApplyFilters` range-iterates `fCommonFilters`/`target->fFilters` while calling the user's filter function (`./src/Looper.cpp:198-212`). A filter that removes itself or another filter (`./src/Looper.cpp:251-258`, `./src/Handler.cpp:186-193`), or adds one (push_back, possible reallocation), invalidates the iterator. A discarded `unique_ptr` return value even destroys the running `BMessageFilter` and its `std::function` during the call.
    - Violated contract/invariant: vector iterator validity across erase and push_back ([sequence.reqmts]). Haiku iterates by index, so self-removal is memory-safe there. `./include/ngui/MessageFilter.h` and `./include/ngui/Looper.h` do not forbid it.
    - Feasible path: `AddCommonFilter` with a one-shot filter whose hook calls `f->Looper()->RemoveCommonFilter(f)` → next message → `./src/Looper.cpp:169` → `:209` erase while iterating → `++it` on freed storage.
    - Triggering condition & premises: a filter that changes the filter list it belongs to during `Filter()`.
    - Evidence status: static argument
    - Impact: UB; crash or heap corruption on the looper thread.
  - Coverage (variant b): `./tests/MessageFilterTest.cpp:90` removes filters only outside dispatch. No test found within the searched scope (searched: `./tests/` for `RemoveFilter`, `RemoveCommonFilter`).
  - Fix strategy: iterate over a snapshot of raw pointers and re-check membership before each call, or defer list changes until filtering ends.

- [x] 12. [./src/MessageFilter.cpp:79] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #236 (`fix/messaging`); `Applies()` is fixed; drops pass the looper and handler filters since PR #246 (`fix/drops-through-filters`)
  - Symptom → cause: `BMessageFilter::Applies()` still hard-codes "every message is local and programmed until drag and drop and remote control exist" (`./src/MessageFilter.cpp:82-84`). Both now exist: remote-control messages carry a remote mark (`./src/remote/RemoteControl.cpp:497`, `./src/RemoteSource.h:22`), and drops set `WasDropped()`.
    - Filters for `BMessageSource::Remote` and `BMessageDelivery::Dropped` therefore never apply.
    - Filters for `Local`/`Programmed` also apply to remote and dropped messages.
    - Violated contract/invariant: the constructor "filters only delivery from source", and `Applies()` is "whether message matches command, delivery and source" (`./include/ngui/MessageFilter.h`). `WasDropped()`/`IsSourceRemote()` are documented as real states (`./include/ngui/Message.h:174-198`).
    - Feasible path: an application enables remote control and installs `AddCommonFilter(BMessageFilter(Any, Remote, {}, guard))` → a remote scripting message → `BLooper::_Dispatch` (`./src/Looper.cpp:169`) → `Applies()` returns false → the guard never runs and the message is dispatched.
    - Triggering condition & premises: an application that relies on source or delivery filtering.
    - Evidence status: static argument, re-read by the lead reviewer (`./src/MessageFilter.cpp:82-90`).
    - Impact: wrong result. A filter meant to vet remote-control or dropped messages is silently bypassed (security-relevant for apps that gate remote control this way; exploitability is a matter for the security audit).
  - Coverage (variant b): `./tests/MessageFilterTest.cpp:126-129` asserts that Dropped/Remote filters do not apply, and Local does apply, but only to a plain local message. No test with a remote or dropped message found within the searched scope (searched: `./tests/` for `BMessageSource`, `BMessageDelivery`, `RemoteSourceMark`).
  - Fix strategy: match `fSource` against `IsSourceRemote()` and `fDelivery` against `WasDropped()`, and update the stale enum docs.

- [x] 13. [./src/platform/sdl3/X11DragDrop.cpp:791] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #242 (`fix/platform`)
  - Symptom → cause: a large drag dropped back onto one of the application's own windows leaves that window without events.
    - To serve INCR, `RequestOf` calls `XSelectInput(requestor, PropertyChangeMask)` (`:791`), and `PropertyOf` later calls `XSelectInput(requestor, NoEventMask)` (`:830`).
    - `XSelectInput` replaces the client's whole event mask for that window. When the requestor is an SDL window of this process (the same `Display*`), SDL's key, expose, structure and focus mask is overwritten.
    - Violated contract/invariant: SDL's event mask on its own windows must be preserved. `AcceptX11Drops` does this itself by OR-ing into `your_event_mask` (`./src/platform/sdl3/X11DragDrop.cpp:907-914`).
    - Feasible path:
      1. A drag leaves the app: `./src/Window.cpp:2679-2684` → `StartSystemDrag` → `StartX11Drag` (`:960`).
      2. The pointer returns over a NewGUI window, which SDL marks XdndAware.
      3. Drop → `ClientMessageOf` → `ConvertSelection` with our own window as requestor (`:343`) → `RequestOf` (`:758`). A payload above `kIncrChunk` (256 KiB) reaches `:791`, then `:830`.
    - Triggering condition & premises: X11 video driver with `NGUI_WITH_X11_DND`; a system drag dropped onto a window of the same process; an item larger than 256 KiB.
    - Evidence status: static argument
    - Impact: the window stops receiving keyboard, Expose, ConfigureNotify and focus events and appears frozen.
  - Coverage (variant b): `./tests/sdl3/SdlX11DragDropTest.cpp:590` (`DragsGoToOtherPrograms`) asserts INCR delivery to a foreign client's window only. No test found for a drop onto the application's own window (searched: `./tests/sdl3/SdlX11*.cpp`).
  - Fix strategy: OR in and later restore the requestor's existing mask, or skip `XSelectInput` for requestors that are our own windows.

- [x] 14. [./src/remote/LocalSocket.cpp:316] {Medium} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Symptom → cause: a connected client that stops reading replies blocks the remote-control thread in `send()` for ever, and then `~BApplication`/`DisableRemoteControl()` hang in `join()`. `Socket::WriteAll` (`./src/remote/LocalSocket.cpp:306-328`) sends on a blocking socket with no deadline; only reads poll `fStop`.
    - Violated contract/invariant: `~RemoteServer` "stops the thread and removes the socket" (`./src/remote/RemoteServer.h:52-53`). The destructor relies on the thread noticing `fStop` (`./src/remote/RemoteControl.cpp:430-434`).
    - Feasible path: `NGUI_REMOTE_CONTROL=1` → a client authenticates → it pipelines requests without reading, and the buffers fill → `WriteFrame` (`./src/remote/RemoteControl.cpp:510`) blocks at `LocalSocket.cpp:316` → the app quits → `./src/Application.cpp:213` `fRemote.reset()` → `join` never returns.
    - Triggering condition & premises: remote control enabled (opt-in); a same-user client that does not drain its socket (a buggy script, or `ngui-hey` suspended with Ctrl+Z). A killed client is fine (EPIPE/`MSG_NOSIGNAL`).
    - Evidence status: static argument
    - Impact: hang on quit or disable.
  - Coverage (variant b): no test found within the searched scope (searched: `./tests/RemoteControlTest.cpp`, all 6 tests; `./tests/fuzz/RemoteFrameFuzz.cpp` decodes frames only).
  - Fix strategy: give server writes a deadline and a stop check (poll `POLLOUT` in slices, or `SO_SNDTIMEO`), and `shutdown()` the active connection before joining.

- [x] 15. [./src/PrintPanels.cpp:312] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Symptom → cause: on Windows, a job for a paper printer can be written into the file the user typed earlier for the PDF printer. That file is overwritten and nothing is printed.
    - `PrintJobPanel::Accepted()` copies the file field unconditionally (`:310-312`), although `_Update()` disables the field for printers that do not write files (`:333-337`).
    - `GdiPrint` passes any non-empty `settings.file` as `DOCINFOW::lpszOutput` (`./src/print/GdiPrinters.cpp:181-185`).
    - Violated contract/invariant: `BPrintSettings::file` applies only "for a printer that writes files" (`./include/ngui/PrintJob.h:85-87`). The panel comment at `./src/PrintPanels.cpp:333` says the same.
    - Feasible path: `BPrintJob::ConfigJob()` (`./src/PrintJob.cpp:186`) → the user picks "PDF file" and types a path, switches back to a GDI printer and clicks Print → `CommitJob()` → `./src/print/SkiaPrintService.cpp:129-148` (Windows branch) → `GdiPrint` with `lpszOutput` set to that path.
    - Triggering condition & premises: Windows build only (the CUPS path ignores `file`).
    - Evidence status: static argument
    - Impact: wrong destination; a user file is silently overwritten with spool data.
  - Coverage (variant b): `./tests/PrintJobTest.cpp:~520-575` asserts `settings.file` only for the PDF printer. No test found for switching back to a non-file printer (searched: `./tests/PrintJobTest.cpp`, `./tests/skia/SkiaPrintTest.cpp`).
  - Fix strategy: clear `file` in the panel when the chosen printer does not write files, or honour `lpszOutput` only for file printers.

- [x] 16. [./src/print/SkiaPrintService.cpp:159] {Medium} {Confidence: medium} {Runtime defect} {build & portability}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Symptom → cause: on Windows, printing to a PDF file whose path contains non-ASCII characters fails, or creates a file with a garbled name while reporting success. `std::ofstream::open(std::string)` uses MSVC's narrow ANSI-code-page overload, whereas paths are UTF-8 throughout.
    - Violated contract/invariant: paths are UTF-8 (`./include/ngui/FilePanel.h:61`, `./include/ngui/AppDefs.h:164`). The sibling GDI path converts the same string with `CP_UTF8` (`./src/print/GdiPrinters.cpp:181`). The project elsewhere converts via `std::u8string` (`./src/FilePanel.cpp:41`, `./src/locale/Catalog.cpp:215`).
    - Feasible path: `BFilePanel` result or panel text → `BPrintSettings::file` → `BPrintJob::CommitJob()` → `./src/print/SkiaPrintService.cpp:159`.
    - Triggering condition & premises: MSVC, an active code page other than UTF-8 (the repo has no `activeCodePage` manifest; `git ls-files | grep -i manifest` is empty), and a path with non-ASCII characters (e.g. "Übersicht.pdf").
    - Evidence status: static argument
    - Impact: wrong file name with success reported, or a spurious I/O error.
  - Coverage (variant b): no test found within the searched scope (`./tests/skia/SkiaPrintTest.cpp` uses ASCII temporary paths).
  - Fix strategy: open the file through `std::filesystem::path(std::u8string(…))`, as `FilePanel.cpp` and `Catalog.cpp` do.

- [x] 17. [./src/locale/Catalog.cpp:206] {Medium} {Confidence: high} {Runtime defect} {resources}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Symptom → cause: a small crafted `.mo` file makes `BCatalog::FromData` allocate memory quadratic in the file size.
    - Every translation is copied into its own `std::string`.
    - Only each (offset, length) pair is checked against the file size (`:174, :181`), so many entries may alias one large region.
    - Violated contract/invariant: catalogs "may be damaged or made to attack" (`./tests/fuzz/CatalogFuzz.cpp:25-26`). A broken file must give `BadData` (`./include/ngui/Catalog.h:43-44`), and no exceptions cross the API (`./CONVENTIONS.md` §3.2).
    - Feasible path: `BLocaleRoster::LoadCatalog` (`./src/locale/LocaleRoster.cpp:94`) → `BCatalog::Load` (`./src/locale/Catalog.cpp:213-221`) → `FromData` loop (`:189-207`) → `insert_or_assign(std::string(key), std::string(translation))` at `:206`.
    - Triggering condition & premises: a catalog with N entries whose translations all reference the same 1 MiB region. With N = 65,536 the file is ≈ 2 MiB but needs ≈ 64 GiB. The result is an uncaught `std::bad_alloc` (→ `std::terminate`) or the OOM killer.
    - Evidence status: static argument (arithmetic of the checks against the copy).
    - Impact: the process aborts or is killed when it loads a malicious or corrupted catalog.
  - Coverage (variant b): `./tests/CatalogTest.cpp:168` (`BrokenFilesAreRejected`) covers short files, bad magic, bad revision and out-of-range tables and strings only. `./tests/fuzz/CatalogFuzz.cpp` runs with `-rss_limit_mb=2048`; libFuzzer's default input length limits the amplification to ≈ 1 MiB. No test found for aliased string ranges.
  - Fix strategy: keep one owned copy of the file and store views into it, or cap the total bytes copied at a small multiple of the input size and return `BadData` beyond it.

- [x] 18. [./src/svg/LunaSvgRenderer.cpp:189] {Medium} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #251 (`fix/plutovg-far-coordinates`): the overlay port `./ports/plutovg` clamps coordinates, stroke widths and miter limits before plutovg's fixed-point conversion
  - Symptom → cause: the "far-out" guard can be bypassed with a clip path.
    - The guard measures `document->boundingBox()`. In lunasvg 3.5.0 that is the paint box intersected with the clip and mask boxes, and `<clipPath>` children are excluded from it (vcpkg buildtree, `svgelement.cpp:306-326`).
    - plutovg still rasterizes the clip path. Its coordinate conversion `FT_COORD(x) = roundf(x*64)` to `PVG_FT_Pos` runs before clipping (`plutovg-rasterize.c:192`).
    - Violated contract/invariant: content reaching more than 65,536 px outside the bitmap is `BadData`, because plutovg hangs on such coordinates where `long` is 32 bits (`./include/ngui/svg/LunaSvgRenderer.h`; `./src/svg/LunaSvgRenderer.cpp:185-188`).
    - Feasible path: `BIconUtils::GetVectorIcon` (`./src/IconUtils.cpp:180`), `GetSystemIcon` (`:202`) or `BCursor::FromSvg` → `LunaSvgRenderer::Render` (`:140`) → the guard passes (`:189-200`) → `document->render` (`:205`).
    - Triggering condition & premises: an icon such as `<clipPath id="c"><path d="M0 0L1e30 0L0 1z"/></clipPath><rect … clip-path="url(#c)"/>` from an icon directory, MIME data or app resources.
    - Evidence status: static argument, traced through the vendored lunasvg/plutovg sources; not executed.
    - Impact: hang of a window thread on Windows; float→long overflow UB on the other platforms.
  - Coverage (variant b): `./tests/IconUtilsTest.cpp:138-172` (`ContentFarOutsideIsRefused`) covers far paths, wide strokes and translated rects. The corpus `./tests/fuzz/corpus/VectorIcon/reaches-far-1.bin` holds a plain far path. No clip-path, mask or pattern case found (searched: `./tests/**` and the corpus for `clipPath`, `clip-path`, `<mask`, `<pattern`).
  - Fix strategy: bound what is actually rasterized (the unclipped boxes of clip, mask and pattern content, or all parsed coordinates) instead of lunasvg's clipped paint box.

- [x] 19. [./src/gfx/skia/SkiaBackend.cpp:711] {Medium} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #239 (`fix/gfx`)
  - Symptom → cause: work grows exponentially with the nesting depth of shared child lists.
    - Children form a DAG: the same child may be referenced repeatedly (`./src/gfx/DisplayList.cpp:317-326` only orders first uses; `./src/gfx/Canvas.cpp:413-419` accepts a reference again).
    - Every consumer walks the DAG as a tree with a depth limit only (`kMaxDepth = 64`, `./include/ngui/gfx/DisplayList.h:306`): Skia `:711`, Blend2D `./src/gfx/blend2d/Blend2DBackend.cpp:659-666`, SVG export `./src/gfx/SvgExportBackend.cpp:732-741`, Dump `./src/gfx/Dump.cpp:225, 602`.
    - Violated contract/invariant: `Deserialize` is the boundary for lists "from outside" (spec 11.3, `./docs/canvas-core-profil-spezifikation.md:339-347`; `./tests/fuzz/DisplayListFuzz.cpp:96-97`).
    - Feasible path: 64 levels, each holding two `DrawList(child)` ops → `DisplayList::Deserialize` accepts the input → Render, ExportSvg, ExportPdf or a Dump visits 2^64 leaves.
    - Triggering condition & premises: crafted serialized input of a few KB through the public API. No caller in `./src/` deserializes untrusted bytes today.
    - Evidence status: static argument
    - Impact: CPU hang; exponential output growth for SVG export and the dumps, until memory runs out.
  - Coverage (variant b): DisplayListFuzz, DumpFuzz, SvgExportFuzz and PdfExportFuzz run under `-timeout=25`. No regression input with a shared child was found (searched: `./tests/` for "same child", `kMaxDepth`).
  - Fix strategy: give each Render/Export/Dump call an op-visit budget, or let `Deserialize` cap the total expanded op count bottom-up.

- [x] 20. [./src/MenuTracker.cpp:361] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #232 (`fix/menus`)
  - Symptom → cause: destroying a non-owned `BPopUpMenu` inside its `Go()` done callback frees the `MenuTracker` while `Stop()` is still running.
    - `Stop()` calls `done(chosen)` and then uses `this`: `_InvalidateField()` reads `fFieldBar`/`fBar` (`:363, :984`), and `:365` reads `fBar`.
    - Its callers continue on the freed tracker: `TrackMouse` `:395` (`_CheckTrackingHook`), `TrackKey` `:411`, `Tick` `:247`.
    - Violated contract/invariant: the tracker is owned by the menu (`./include/ngui/PopUpMenu.h:98`; `./src/PopUpMenu.cpp:36, 46-51`). The done contract only says "the item is valid during the call" (`./include/ngui/PopUpMenu.h:61-62`); it does not forbid destroying the menu. Only the owning `Go()` overload defers destruction (`./src/PopUpMenu.cpp:95-102`).
    - Feasible path: `fMenu->Go(where, {}, [this](BMenuItem*) { fMenu.reset(); })` → release on an item → `./src/Window.cpp:2839` → `MenuTracker::TrackMouse` (`:394`) → `Stop(item)` (`:559`) → done → `~BPopUpMenu` → back in `Stop` `:363`.
    - Triggering condition & premises: a done callback that destroys the menu (e.g. to rebuild it next time). Valid under the documented contract.
    - Evidence status: static argument
    - Impact: heap use-after-free (UB; possibly silent with glibc tcache, a wild dereference otherwise).
  - Coverage (variant b): no test found within the searched scope (searched: `./tests/MenuTest.cpp` `PopUpMenuTest.*` and `ContextView` `:1020-1060`, `./tests/MenuScrollingTest.cpp`, `./tests/ContextMenuKeyTest.cpp`, `./tests/fuzz/`; pattern `Go(`).
  - Fix strategy: make done the last action in `Stop` (copy what follows into locals) and let the callers return without touching members, or document the restriction.

- [x] 21. [./src/Menu.cpp:938] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #232 (`fix/menus`)
  - Symptom → cause: removing the selected item while its submenu is open orphans the submenu and leads to a use-after-free at window close.
    - The non-overflow branch of `_RemoveItemAt` only sets `fSelected = nullptr` (`:938-939`) and never hides the open submenu. The submenu stays in its popup, unreachable for the tracker.
    - If the item is re-added, window teardown destroys the popup together with the submenu (`./src/Window.cpp:441-442`). `BMenuItem::Uninstall` then calls `fSubmenu->_Uninstall()` on freed memory (`./src/MenuItem.cpp:533-534`), and `~BMenuItem` touches it again (`:166-167`).
    - Violated contract/invariant: a shown submenu is owned by its popup and returns to its superitem when hidden (`./src/Menu.cpp:16-18, 1444-1445, 1493-1497`). The overflow branch of the same function stops tracking first (`:929-932`).
    - Feasible path: File menu open → a window message handler calls `bar->RemoveItem(0)` and then `bar->AddItem(std::move(item), 1)` → Escape (`./src/MenuTracker.cpp:327-329`, nothing to hide) → the window quits → `./src/Window.cpp:435-443`.
    - Triggering condition & premises: `RemoveItem` of the currently selected item with an open submenu while menus are open, and the item is re-added or kept beyond the window's life.
    - Evidence status: static argument
    - Impact: a stuck popup on screen, then a heap use-after-free at window close.
  - Coverage (variant b): `./tests/MenuTest.cpp:820-824, 976` removes items only after the menus have closed. `./tests/fuzz/MenuBarFuzz.cpp` never tracks. No test found within the searched scope.
  - Fix strategy: when the removed item is selected and its submenu is shown, deselect it (hiding the submenu chain) before uninstalling, or stop tracking as the overflow branch does.

- [x] 22. [./src/TextView.cpp:1320] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - Symptom → cause: undo records an insertion before `_DoInsertText` silently refuses it because of MaxBytes (`:3212-3213`). Undo then deletes bytes that were never inserted.
    - Paste: `PasteUndoBuffer` is created at `:1320-1321`, and `UndoSelf` deletes `fPasteText.size()` bytes (`:293`).
    - Typing: `InputCharacter` adds the length at `:396`, and `UndoSelf` deletes `[fTypedStart, fTypedEnd)` (`:445`).
    - Drop: the same pattern at `:1248-1259` and `:332-333`.
    - Violated contract/invariant: Undo "undoes the last change" (`./include/ngui/TextView.h:219-220`); a refused change is no change.
    - Feasible path: "abcdefghij" with MaxBytes 10 and the caret at 0 → paste "XYZ" (refused) → Undo → "defghij".
    - Triggering condition & premises: `SetMaxBytes` in use, and a paste, drop or keystroke that exceeds it. Inherited from Haiku.
    - Evidence status: static argument
    - Impact: user text silently lost on Undo.
  - Coverage (variant b): `./tests/fuzz/TextStyleFuzz.cpp` sets MaxBytes(2048) and pastes and undoes, but checks only run invariants, not text content. `./tests/TextViewTest.cpp:468` tests undo without MaxBytes. No test found that asserts the text after undoing a refused insert.
  - Fix strategy: create or extend undo records only after the insertion happened (let `_DoInsertText` report refusal).

- [x] 23. [./src/TextView.cpp:990] {Medium} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #238 (`fix/textview`)
  - Symptom → cause: the `kMsgTrackPing` handler checks `fTrackingMouse.has_value()` and calls `_PerformMouseMoved()`, which in drag mode can end tracking (`fTrackingMouse.reset()`) and start a drag (`:3609-3614`). The handler then calls `_PerformAutoScrolling()`, which dereferences `fTrackingMouse->where` (`:3783`) on an empty optional.
    - Violated contract/invariant: `std::optional::operator->` requires `has_value()` ([optional.observe]).
    - Feasible path: `MouseDown` inside the selection (`:664-673`, ping runner at `:649`) → the mouse is held still while the content scrolls or changes under it (e.g. an app appending to a log view) → ping → a drag starts inside `_PerformMouseMoved` → `:990` → `:3783`.
    - Triggering condition & premises: content moves under a stationary pressed mouse. Rare but reachable.
    - Evidence status: static argument
    - Impact: UB. In practice a stale read and a spurious scroll; an abort under `_GLIBCXX_ASSERTIONS` or hardened libc++/MSVC debug builds.
  - Coverage (variant b): `./tests/TextViewTest.cpp:517` covers auto-scrolling while selecting, not while dragging. `./tests/DragTest.cpp:508` sends no ping during a drag. No test found within the searched scope.
  - Fix strategy: re-check `fTrackingMouse.has_value()` (or return when tracking ended) before auto-scrolling.

- [x] 24. [./src/TwoDimensionalLayout.cpp:401] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - Symptom → cause: `DoLayout` caches the item count and dereferences `ItemAt(i)` (`:401-413`). A frame hook that removes an item of the layout being laid out makes `ItemAt` return `nullptr`, which is dereferenced at `:404`. `BSplitLayout::DoLayout` has the same pattern (`./src/SplitLayout.cpp:497-526`, null `info` at `:746`).
    - Violated contract/invariant: the loop needs an unchanged item list. `FrameMoved`/`FrameResized` are called synchronously when the frame changes (`./include/ngui/View.h:195-196`; `./src/View.cpp:258, 294`). `BLayout::RemoveItem` has no in-progress guard (`./src/Layout.cpp:233-255, 313-315`).
    - Feasible path: window layout → `./src/Layout.cpp:410` → `BTwoDimensionalLayout::DoLayout` → `AlignInFrame` → `BView::ResizeBy` → a user `FrameResized()` calls `GetLayout()->RemoveView(sibling)` → next iteration → null dereference.
    - Triggering condition & premises: a view with `FrameEvents` whose frame hook adds or removes items of the layout being laid out. No documented restriction exists (searched: `./docs/*.md` for `FrameResized`).
    - Evidence status: static argument
    - Impact: null-dereference crash.
  - Coverage (variant b): the frame-hook overrides in `./tests/ViewTest.cpp:63` and `./tests/WindowTest.cpp:121` only record. No test found within the searched scope (searched: `./tests/layout/*`, `./tests/*.cpp` for `FrameResized|FrameMoved`).
  - Fix strategy: re-read the count and null-check each item, or iterate over a snapshot; document the rule for frame hooks.

- [x] 25. [./src/SplitLayout.cpp:803] {Medium} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - Symptom → cause: `fDraggingSplitterIndex` survives the removal of a neighbouring item (`ItemRemoved`/`LayoutInvalidated` do not reset it, `:443-454, 644-653`, and `DragSplitter` does not check `fLayoutValid`, `:586-601`). Continuing the drag dereferences a null item info at `:804` or a null splitter at `:948`.
    - Violated contract/invariant: `_SetSplitterValue` requires both neighbours and the splitter to exist.
    - Feasible path: `BSplitView::MouseDown` → `StartDraggingSplitter(k)` → window-thread code (message, `BMessageRunner`, scripting) calls `split->RemoveChild(pane k+1)` → `MouseMoved` → `DragSplitter` → `_SetSplitterValue(k)`.
    - Triggering condition & premises: an item removed while the mouse button is held on a splitter. Inherited from Haiku.
    - Evidence status: static argument
    - Impact: crash.
  - Coverage (variant b): `./tests/ContainerTest.cpp:700-760` asserts frames for drags without structural changes. No test found within the searched scope (searched: `./tests/**` for `BSplitView|DragSplitter`).
  - Fix strategy: end the drag in `ItemRemoved`/`ItemAdded`/`LayoutInvalidated`, or validate the neighbours in `_SetSplitterValue`.

- [x] 26. [./src/layout/SimpleLayouter.cpp:150] {Medium} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - Symptom → cause: explicit sizes of 2^31 or more (e.g. `FLT_MAX` meant as "unlimited") are cast to `int32` unchecked at `:149-150`. `./src/layout/ComplexLayouter.cpp:209-210` additionally subtracts the spacing in `int32`. The same casts occur in `BSplitLayout` (`:704-716, 1093`).
    - Violated contract/invariant: [conv.fpint]; signed overflow. `SetExplicitMaxSize`/`SetMaxColumnWidth` document no upper bound (`./include/ngui/View.h:620`, `./include/ngui/LayoutItem.h:70`); `kSizeUnlimited` is only a convention (`./include/ngui/LayoutUtils.h:24-26`).
    - Feasible path: `view->SetExplicitMaxSize({FLT_MAX, kSizeUnset})` in a group with ≥ 2 items → `./src/TwoDimensionalLayout.cpp:615` → `:1052` → `./src/layout/CollapsingLayouter.cpp:316` → `SimpleLayouter::AddConstraints`.
    - Triggering condition & premises: any explicit size or column/row limit ≥ 2^31.
    - Evidence status: static argument
    - Impact: UB with platform-divergent layout. On x86-64 the cast yields `INT32_MIN`, which pins the item to its minimum; on AArch64 it saturates.
  - Coverage (variant b): `./tests/fuzz/LayouterFuzz.cpp:88-92` and `./tests/fuzz/GridLayoutFuzz.cpp:87-104` cap their sizes. No test found with sizes above 2^31.
  - Fix strategy: clamp sizes to `[0, kSizeUnlimited]` (rejecting NaN) once at the layouter interface.

- [x] 27. [./src/View.cpp:139] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: `RemoveChild()` moves the child out of its `fChildren` slot (`:139`) before running the detach hooks (`:142`). Only afterwards does it `erase(found)` (`:144`).
    - During `DetachedFromWindow`/`AllDetached`, the tool-tip close and `BMenuBar::DetachedFromWindow` (whose `MenuTracker::Stop` runs the done callback and `MenusEnded()`), the parent's list contains a null `unique_ptr`.
    - Haiku keeps the child in the list until after detaching.
    - Violated contract/invariant: the parent's child list stays intact during detach; `ChildAt`/`FindView` never return or visit a null slot.
    - Feasible path: `RemoveChild(v)` → a user `DetachedFromWindow()` calls `Window()->FindView(name)` → `BView::FindView` iterates the null slot (`./src/View.cpp:217-218`) → null dereference. If the hook adds or removes a sibling, `found` is invalidated, and `erase(found)` is UB or removes the wrong slot.
    - Triggering condition & premises: a detach-time hook that walks or mutates the tree.
    - Evidence status: static argument
    - Impact: null-dereference crash or a corrupted view tree.
  - Coverage (variant b): `./tests/ViewTest.cpp:82` and `./tests/ToolTipTest.cpp:109` remove views without such hooks. No `DetachedFromWindow`/`AllDetached` override in `./tests/` touches the tree.
  - Fix strategy: detach while the child is still in `fChildren`, then find it again by pointer and erase it.

- [x] 28. [./src/View.cpp:1416] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: a child added in `AttachedToWindow()` is attached twice. `_Attach` sets `fWindow` (`:1406`) before calling `AttachedToWindow` (`:1411`), so `AddChild` inside the hook attaches the new child at once (`:123-124`). The loop at `:1416-1417` attaches it again. The port dropped Haiku's `fAttached` check, whose comment covers exactly this case. A hook that adds a sibling also reallocates the vector the range-for iterates.
    - Violated contract/invariant: each view is attached once (Haiku `View.cpp:6597-6602`). The second `AddHandler` trips `assert(handler->fLooper == nullptr)` (`./src/Looper.cpp:416`), which is compiled out with `NDEBUG`.
    - Feasible path: `AttachedToWindow() { AddChild(std::make_unique<X>()); }` (a common Haiku idiom) → `window->AddChild(view)` → `_Attach` → X is attached twice.
    - Triggering condition & premises: building children in `AttachedToWindow`. No library class does this (all 25 overrides in `./src/` checked).
    - Evidence status: static argument
    - Impact: hooks run twice (duplicate grandchildren, double timers or registrations). With a sibling insertion, UB on the vector.
  - Coverage (variant b): only `./tests/WindowTest.cpp:87` overrides `AttachedToWindow`, and it only records. No test found within the searched scope.
  - Fix strategy: skip children already attached to this window, and iterate by index (re-reading the size) in `_Attach`/`_Detach`.

- [x] 29. [./src/Window.cpp:2908] {Medium} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: `_MouseEvent` holds the local `under` (`:2854`) across user hooks and assigns `fMouseView = under` only after them (`:2913`).
    - The hooks are the previous view's `MouseMoved(Exited)` (`:2910`) and the pointer listeners (`:2896-2901`).
    - If a hook removes and destroys `under`, `under->MouseMoved(Entered/Inside)` (`:2915/2919`) runs on freed memory, and `fMouseView` keeps the dangling pointer (wheel `:1865-1866`, next move `:2910`).
    - `_DragMoved` has the same pattern (`:2580-2587`).
    - Violated contract/invariant: the window clears its view pointers when a view leaves (`_ViewDetached`, `:2241-2265`). The code itself allows hooks to change views (`:2318`).
    - Feasible path: the mouse moves from A onto X → A's `MouseMoved(Exited)` rebuilds a list and removes X → `under->MouseMoved(...)` on freed X.
    - Triggering condition & premises: a mouse hook removes and destroys the view the pointer just entered.
    - Evidence status: static argument
    - Impact: use-after-free with virtual calls; crash or heap corruption.
  - Coverage (variant b): `./tests/WindowTest.cpp:106` (`EventView`) only records transits. No test found that removes views in mouse hooks (searched: `./tests/*.cpp` for `RemoveChild|RemoveSelf`).
  - Fix strategy: set `fMouseView`/`fDragView` before calling the Exited hook, and re-check that `under` is still attached before each later call.

- [x] 30. [./src/Window.cpp:2151] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: the public `ClosePopup()`/`PopupAt()` also reach the window's internal popups (tooltip, menu frames, drag image). Their owners keep raw pointers that `ClosePopup` does not clear: `ToolTipPopup::fView` (`./src/ToolTip.cpp:330`), `BTextToolTip::fTextView`, `BMenu::fPopup` (`./src/Menu.cpp:1486-1500`), and `Drag::image` (`./src/Window.cpp:308, 2657`).
    - Violated contract/invariant: the popup API covers "the open popups" without excluding internal ones (`./include/ngui/Window.h:543-549`). Every owner must hear when its popup goes.
    - Feasible path: tooltip shown → app code closes all popups → the mouse rests on the same view again → `kMouseIdle` → `ToolTipPopup::Show` sees `fView != nullptr && fTip == tip` (`./src/ToolTip.cpp:311`) → `_ResetFrame` → `fView->PreferredSize()` on the freed root. `SetToolTip("x")` (`./src/View.cpp:1484-1485`) and `GetAccessibleInfo` (`:1519-1520`) take the same route.
    - Triggering condition & premises: the app closes popups it did not open.
    - Evidence status: static argument
    - Impact: use-after-free.
  - Coverage (variant b): `./tests/WindowTest.cpp:425` closes only its own popup. No test found within the searched scope.
  - Fix strategy: refuse internal popups in the public `ClosePopup`, or notify their owners as `_ViewDetached` does.

- [x] 31. [./src/Window.cpp:4383] {Medium} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: `Shortcut::fTarget` (a raw `BHandler*`, `./src/Window.cpp:274, 4167`) is not cleared when its target view leaves the window. Pressing the shortcut then posts to freed memory: `PostMessage` reads `handler->fLooper` (`./src/Looper.cpp:405`).
    - Violated contract/invariant: the window clears its view pointers on detach (`_ViewDetached`, `./src/Window.cpp:2241-2265`). `AddShortcut` documents no duty to remove the shortcut (`./include/ngui/Window.h:518`). `BTextView` removes its own shortcuts (`./src/TextView.cpp:3983-3985`), which shows the hazard.
    - Feasible path: `AddShortcut('S', Command, msg, someView)` → `RemoveChild(someView)` with the result dropped → Cmd+S → `_HandleKeyDown` → `PostMessage(message, target)` (`./src/Window.cpp:4396`).
    - Triggering condition & premises: the app does not call `RemoveShortcut` before destroying the target view.
    - Evidence status: static argument
    - Impact: use-after-free read; the message may reach a wrong or reused handler.
  - Coverage (variant b): `./tests/MenuTest.cpp:331-332` adds shortcuts without a target. No test found with a removed target view.
  - Fix strategy: drop or null shortcuts targeting the view in `_ViewDetached`, or store a `BMessenger`.

- [x] 32. [./src/Window.cpp:3886] {Medium} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #235 (`fix/window-view`)
  - Symptom → cause: the static `BWindow::Snapshot`/`CaptureFrame`/`Record(const BMessenger&)` forms deadlock when called on the target window's own thread. They run `std::async` with a synchronous `SendMessage` (infinite timeout) that only this thread could answer (`:3889-3894, 3917, 3935, 3953`; `./src/LooperPort.cpp:167`). The instance form handles its own thread (`:3908-3909`); the static form does not.
    - Violated contract/invariant: "From any thread while it lives (see the BMessenger form)" (`./include/ngui/Window.h:483-488`).
    - Feasible path: in a window's `MessageReceived`, `BWindow::Snapshot(BMessenger(this)).get()`. Discarding the future blocks too, because `~future` of `std::async` joins. Two windows snapshotting each other at the same time deadlock in the same way.
    - Triggering condition & premises: the static form used for the calling window (e.g. a generic helper that takes a messenger).
    - Evidence status: static argument
    - Impact: permanent hang of the window thread.
  - Coverage (variant b): `./tests/WindowSnapshotTest.cpp:85-105, 159-163` call the static forms from the test thread only. No test found for the window's own thread.
  - Fix strategy: run inline (returning a ready future) when the caller is that window's thread, and document that cross-window waits are not allowed.

### 🟢 Low

The evidence fields are condensed for Low findings, as the method permits. Every Low finding was established by static argument, and each one names the covering test, or the absence of one within the searched scope, from the reviewer's search.

- [x] 33. [./src/Looper.cpp:342] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #236 (`fix/messaging`); the regression test cannot fail without the fix outside a UBSan build
  - Signed overflow: `CountHandlers() - handlerIndex` for a reverse-index "Handler" specifier with `INT32_MIN`. The guarded `detail::SpecifiedIndex` helper (`./src/ScriptingSupport.h:41-48`) is not used here.
    - Violated contract/invariant: [expr.pre]/4.
    - Feasible path: `hey app get InternalName of Handler [--2147483648]` (`./src/remote/Hey.cpp:174-177` clamps) → `./src/Looper.cpp:340-342`.
    - Triggering condition & premises: a negative reverse index.
    - Evidence status: static argument
    - Impact: UB (in practice an error reply).
  - Coverage: `./tests/ScriptingTest.cpp:239-256` has no reverse index.
  - Fix strategy: use `SpecifiedIndex`.

- [x] 34. [./src/MessageRunner.cpp:49] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #236 (`fix/messaging`)
  - `from + interval` overflows for huge intervals. Above ≈ 292 years, `./src/Clock.cpp:133-134` (`duration_cast<ns>`) overflows as well. The guarded counterparts are `./src/LooperPort.cpp:23-38` and `./src/Locker.cpp:47-56`.
    - Violated contract/invariant: the constructor accepts any interval > 0 (`./include/ngui/MessageRunner.h:48`); no signed overflow.
    - Feasible path: `BMessageRunner(target, msg, Clock::Time::max())` or `SetPulseRate(huge)`.
    - Triggering condition & premises: interval > max − now.
    - Evidence status: static argument
    - Impact: UB; a message flood or a clock thread at 100 % CPU.
  - Coverage: `./tests/MessageRunnerTest.cpp:76, 109` use small intervals only.
  - Fix strategy: saturate due times.

- [x] 35. [./src/Message.cpp:262] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #236 (`fix/messaging`)
  - `reserve(itemCount)` is bounded only by the bytes left, at ≈ 40 B per item, and repeats at up to 65 nesting levels. A 16 MiB remote frame (`./src/remote/LocalSocket.h:41`) can reserve ≈ 40 GiB, and the uncaught `bad_alloc` in the server thread leads to `std::terminate`.
    - Violated contract/invariant: "forged counts … must not allocate without bound" (`./tests/fuzz/MessageFuzz.cpp:24-27`).
    - Feasible path: an authenticated local client → `./src/remote/RemoteControl.cpp:486` → `./src/remote/LocalSocket.cpp:411` → `BMessage::FromFlattened`.
    - Triggering condition & premises: remote control enabled; a strict-commit OS.
    - Evidence status: static argument
    - Impact: local DoS.
  - Coverage: MessageFuzz cannot reach that input size.
  - Fix strategy: cap the reservation by the minimum encoded item size.

- [x] 36. [./src/Clipboard.cpp:85] {Low} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #240 (`fix/quit-deadlock`)
  - `LocalCount()` reads `fCount` without a lock, while `Lock()`/`Commit()` write it on other threads (`:196, :207`).
    - Violated contract/invariant: data-race freedom for the process-wide `System()` object.
    - Feasible path: `LocalCount()` on thread A while thread B calls `Lock()`.
    - Triggering condition & premises: concurrent use.
    - Evidence status: static argument
    - Impact: UB (stale value).
  - Coverage: no test found (`./tests/ClipboardTest.cpp`).
  - Fix strategy: read under the store lock, or make `fCount` atomic.

- [x] 37. [./src/platform/HeadlessPlatform.cpp:221] {Low} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #242 (`fix/platform`)
  - `HeadlessWindow::Activate` copies `fShared->active`, unlocks, then sends to it (`:221-222`, `:498-503`), while that window may be destroyed concurrently (`:79-92`). `DeactivateAll` has the same pattern (`:763-773`).
    - Violated contract/invariant: the file's own rule "sent under the lock" (`:571-578`).
    - Feasible path: `BWindow::Activate` on window A while the active window B closes on its own thread.
    - Triggering condition & premises: concurrent and narrow; headless platform only (tests, `NGUI_PLATFORM=headless`).
    - Evidence status: static argument
    - Impact: use-after-free; flaky tests.
  - Coverage: no concurrent close-versus-activate test found.
  - Fix strategy: send under `fShared->lock`, as `SetScreen` does.

- [x] 38. [./src/platform/sdl3/X11DragDrop.cpp:365] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #242 (`fix/platform`)
  - `XdndTypeList` (`:365-370`) and `XdndAware` (`:621-625`) are read as an `Atom` array without checking `format == 32`. Format-8 or format-16 data leads to a heap over-read.
    - Violated contract/invariant: Xlib returns format-8/16 data as char/short arrays. The other property reads do check the format (`:462, :555`).
    - Feasible path: a foreign X client sets a malformed type list and sends XdndEnter.
    - Triggering condition & premises: a buggy or malicious X client on the same display.
    - Evidence status: static argument
    - Impact: UB; garbage atoms, possibly BadAtom errors.
  - Coverage: `./tests/sdl3/SdlX11DragDropTest.cpp:167` covers well-formed lists only.
  - Fix strategy: require `type == XA_ATOM && format == 32`.

- [x] 39. [./src/platform/sdl3/DbusNotifications.cpp:86] {Low} {Confidence: medium} {Runtime defect} {error handling}
  - **Fix:** PR #242 (`fix/platform`)
  - After a session-bus disconnect the worker thread ends, while `Show()` keeps queueing without bound (`:273-277`) and `ShowNotification` reports success (`./src/platform/sdl3/SdlPlatform.cpp:2074-2075`).
    - Violated contract/invariant: `ShowNotification` hands the notification to the system (`./include/ngui/platform/Platform.h:501-505`).
    - Feasible path: dbus-daemon restarts → `BNotification::Send`.
    - Triggering condition & premises: Linux with `NGUI_WITH_DBUS_NOTIFICATIONS`.
    - Evidence status: static argument
    - Impact: lost notifications and slow memory growth.
  - Coverage: no disconnect test in `./tests/sdl3/DbusNotificationsTest.cpp`.
  - Fix strategy: mark the instance dead and return an error, or reconnect.

- [x] 40. [./src/remote/RemoteControl.cpp:456] {Low} {Confidence: medium} {Runtime defect} {error handling}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Any `Accept()` error (EMFILE, ECONNABORTED) ends `_Run()` silently. The socket file remains, and `RemoteControlPath()` still reports it.
    - Violated contract/invariant: remote control stays on until `DisableRemoteControl()` (`./include/ngui/Application.h:267-276`).
    - Feasible path: `./src/remote/RemoteControl.cpp:452-464` → `./src/remote/LocalSocket.cpp:279-280`.
    - Triggering condition & premises: temporary fd exhaustion, or a peer abort on BSD/macOS.
    - Evidence status: static argument
    - Impact: the feature is lost silently; clients time out.
  - Coverage: no test found (`./tests/RemoteControlTest.cpp`).
  - Fix strategy: treat per-connection errors as transient.

- [x] 41. [./src/remote/Hey.cpp:198] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #237 (`fix/io-remote`)
  - `last - first` overflows `int32_t` for clamped extreme range bounds (`:100-107, 181-198`).
    - Violated contract/invariant: no signed overflow.
    - Feasible path: `ngui-hey app get Item [2147483647 to -2147483648` → `./tools/hey/main.cpp:116`.
    - Triggering condition & premises: such numbers on the command line.
    - Evidence status: static argument
    - Impact: UB in a CLI tool.
  - Coverage: `./tests/HeyTest.cpp:95-129` uses small ranges; HeyCommandFuzz has no extreme seed.
  - Fix strategy: compute in `int64_t` and clamp.

- [x] 42. [./src/remote/RemoteControl.cpp:233] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #237 (`fix/io-remote`)
  - The client `Connect`/`Send` calls do not honour their timeout. A blocking `connect()` (`./src/remote/LocalSocket.cpp:255`) waits while the backlog of 4 (`:235`) is full, and a negative timeout reaches `poll()` as −1 (`:341`), which means "wait for ever".
    - Violated contract/invariant: "TimedOut after timeout" (`./include/ngui/RemoteControl.h:98-111`).
    - Feasible path: more than 5 concurrent `ngui-hey` calls, or `Send(msg, -1ms)`.
    - Triggering condition & premises: Linux AF_UNIX backlog semantics; a caller passing a negative duration.
    - Evidence status: static argument
    - Impact: the client hangs beyond its stated timeout.
  - Coverage: no test found.
  - Fix strategy: connect non-blocking and poll; clamp negative timeouts to zero.

- [x] 43. [./src/record/Recording.cpp:109] {Low} {Confidence: high} {Runtime defect} {persistence & I/O}
  - **Fix:** PR #237 (`fix/io-remote`)
  - The `fwrite`/`fflush`/`fclose` results are ignored (`:109-110, 246`), `StopRecording()` returns `void`, and `Recording::Save` checks the stream before the final flush (`:457-463`). Files are truncated in place rather than replaced atomically.
    - Violated contract/invariant: the `std::expected` error model (`./CONVENTIONS.md` §3.2).
    - Feasible path: `StartRecording`/`NGUI_RECORD` → write; `Recording::Save(path)`.
    - Triggering condition & premises: disk full or an I/O error.
    - Evidence status: static argument
    - Impact: a truncated recording reported as fine.
  - Coverage: no I/O-error test found.
  - Fix strategy: keep the first write error and report it; write to a temporary file, close and check it, then rename.

- [x] 44. [./src/remote/LocalSocket.cpp:231] {Low} {Confidence: medium} {Runtime defect} {concurrency}
  - **Fix:** PR #237 (`fix/io-remote`)
  - `Socket::Listen` changes the process-wide umask to 0177 around `bind()`, so files that other threads create in that window get mode 0600.
    - Violated contract/invariant: umask is process-global (POSIX umask(2)).
    - Feasible path: `EnableRemoteControl()` while a window thread saves a file.
    - Triggering condition & premises: concurrent file creation within the bind window.
    - Evidence status: static argument
    - Impact: wrong permissions on an unrelated file.
  - Coverage: no test found.
  - Fix strategy: rely on the private 0700 directory plus `chmod`, or bind to a temporary name and rename.

- [x] 45. [./src/TextLayout.cpp:746] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - `_Measure` cuts "paragraphs" at `'\n'` only (`:746-753`), and `FontTextSystem::VisualRuns` builds only SheenBidi's first UAX #9 paragraph (`./src/text/FontTextSystem.cpp:1057-1065`). RTL text after a lone CR, NEL or U+2029 inside such a block is therefore shaped as one left-to-right run.
    - Violated contract/invariant: "each paragraph takes the direction of its first strong character" (`./include/ngui/TextLayout.h:88-90`).
    - Feasible path: BTextView (`./src/TextView.cpp:2686`) → `_Layout` → `_Measure` → `VisualRuns`.
    - Triggering condition & premises: a lone CR, U+0085 or U+2029 before RTL text.
    - Evidence status: static argument (the SheenBidi contract is cited from its header).
    - Impact: RTL text displayed reversed; wrong carets.
  - Coverage: `./tests/text/BidiTest.cpp:65, 154, 217, 262` use single paragraphs only.
  - Fix strategy: delimit paragraphs by the UAX #9 separators, or find the SheenBidi paragraph that contains the line.

- [x] 46. [./src/locale/Formats.cpp:80] {Low} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #237 (`fix/io-remote`)
  - `tm_year + 1900` is computed in `int` (`:80, :85`). glibc `gmtime_r` accepts `tm_year` up to `INT_MAX`, so the addition can overflow.
    - Violated contract/invariant: no signed overflow; `BDateFormat::Format` accepts any `time_t` (`:551-553`).
    - Feasible path: `BDateFormat("C").Format(t, …)` → `CDate`.
    - Triggering condition & premises: 64-bit `time_t` ≥ ≈ 6.8e16 s; glibc.
    - Evidence status: static argument
    - Impact: UB; a negative year string.
  - Coverage: `./tests/FormatsTest.cpp:36` uses one fixed date only.
  - Fix strategy: widen to `int64_t`, or reject out-of-range years.

- [x] 47. [./src/Bitmap.cpp:188] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - The size guard compares against `float(INT_MAX)`, which rounds up to 2^31, so a size of exactly 2^31 passes the guard and `static_cast<int32>` at `:206-207` overflows.
    - Violated contract/invariant: [conv.fpint]. The guard's intent (`:188`) is to reject sizes that do not fit.
    - Feasible path: `ImportBits(…, {0,0}, {0,0}, {2147483648.0f, 1})`.
    - Triggering condition & premises: a size of 2^31.
    - Evidence status: static argument
    - Impact: UB (an `InvalidArgument` result in practice).
  - Coverage: `./tests/fuzz/BitmapFuzz.cpp:122-123` uses sizes up to 79 only.
  - Fix strategy: compare with `>= 2147483648.0f`.

- [x] 48. [./src/Bitmap.cpp:277] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #239 (`fix/gfx`)
  - `EncodePng` and three other sites (`./src/ControlIcon.cpp:54-55, 195-196`, `./src/svg/LunaSvgRenderer.cpp:165`) take the pixel width from `static_cast<int32>(Bounds().Width())`. For fractional origins this can be one pixel short, e.g. bounds `{4048.1877, …, 4219.6436}` give 171 instead of 172.
    - Violated contract/invariant: Bounds() is "at whole pixels" (`./include/ngui/Bitmap.h`). `Image()` (`:244`) uses the stored pixel count.
    - Feasible path: `EncodePng(BBitmap({4048.1877f, 0, 4219.6436f, 10}, RGBA32))`.
    - Triggering condition & premises: a user bitmap with a fractional, non-zero origin.
    - Evidence status: static argument plus a numeric check (float32 emulation, outside the workdir).
    - Impact: a PNG or icon trim silently truncated by one pixel; no out-of-bounds read.
  - Coverage: no test found with a fractional origin.
  - Fix strategy: use the stored pixel dimensions everywhere.

- [x] 49. [./src/gfx/Region.cpp:259] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - `Contains(Point)` excludes only NaN and infinity before `(int32)floorf(...)`, so finite |x| ≥ 2^31 overflows.
    - Violated contract/invariant: [conv.fpint]; no range precondition is documented (`./include/ngui/gfx/Region.h:86-88`).
    - Feasible path: `region.Contains({3e9f, 0})`, or `./src/TextView.cpp:3677` in a view scrolled beyond 2^31.
    - Triggering condition & premises: huge finite coordinates.
    - Evidence status: static argument
    - Impact: UB.
  - Coverage: `./tests/gfx/RegionTest.cpp:163-179` has no huge values.
  - Fix strategy: return false outside the int32 range.

- [x] 50. [./src/gfx/RegionSupport.cpp:132] {Low} {Confidence: high} {Runtime defect} {error handling}
  - **Fix:** PR #239 (`fix/gfx`)
  - `MEMCHECK` assigns the result of `realloc` straight to `fData` (`:132-141`). On failure the old buffer leaks, `fData` becomes NULL while the counts stay, and `miRegionOp` ignores the band function's 0 and writes through NULL.
    - Violated contract/invariant: "a failed allocation leaves the region empty instead of throwing" (`./include/ngui/gfx/Region.h:45`).
    - Feasible path: `Region::Include/Exclude/IntersectWith` (`./src/gfx/Region.cpp:296-364`) → `miRegionOp`.
    - Triggering condition & premises: memory exhaustion.
    - Evidence status: static argument
    - Impact: a crash instead of the documented empty region.
  - Coverage: no fault-injection test found.
  - Fix strategy: realloc into a temporary, empty the region on failure and stop the operation.

- [x] 51. [./src/gfx/blend2d/Blend2DBackend.cpp:149] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - The device conversion casts to `int` unclamped (also at `:339, :515, :519-527`), whereas Skia clamps to ±2^29 (`./src/gfx/skia/SkiaBackend.cpp:305-312`).
    - Violated contract/invariant: [conv.fpint]; Skia and Blend2D are to be pixel-identical (spec C1×, `./docs/canvas-core-profil-spezifikation.md:947`).
    - Feasible path: `Canvas::FillRect({-3e9f, 0, 3e9f, 10}, …)` → Blend2D render.
    - Triggering condition & premises: the Blend2D backend (a proof backend, not a production target) and huge coordinates.
    - Evidence status: static argument
    - Impact: UB; a missing fill.
  - Coverage: no test found.
  - Fix strategy: share Skia's clamped helper.

- [x] 52. [./src/gfx/skia/SkiaBackend.cpp:311] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - On the PDF path, `pointsPerPixel * dotsPerPoint` can be +inf, `(0 + -0) * inf` gives NaN, and `std::clamp` passes NaN on to `static_cast<int>`.
    - Violated contract/invariant: [conv.fpint]. Any positive finite `pointsPerPixel` is accepted (`./include/ngui/gfx/PdfDocument.h:100-108`).
    - Feasible path: `PdfDocument::Draw(list, …, 1e38f)` (`./src/gfx/skia/PdfDocument.cpp:107-126`).
    - Triggering condition & premises: a combined scale above `FLT_MAX`.
    - Evidence status: static argument
    - Impact: UB; a blank page.
  - Coverage: `./tests/skia/PdfDocumentTest.cpp:269-286` has no huge factor.
  - Fix strategy: reject a non-finite combined scale and map NaN to 0.

- [x] 53. [./src/gfx/Path.cpp:208] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - `Flatten` casts `wanted` to `int` before clamping it to [1, 1024] (`:208-211`).
    - Violated contract/invariant: [conv.fpint]; at most 1024 lines per curve (`./include/ngui/gfx/Path.h:86-91`).
    - Feasible path: `Flatten(1e-30f)` on a cubic.
    - Triggering condition & premises: a tiny tolerance or huge control points.
    - Evidence status: static argument
    - Impact: UB; on x86 the coarsest output instead of the finest.
  - Coverage: `./tests/gfx/PathTest.cpp:121-147` has no such case.
  - Fix strategy: clamp in float before the cast.

- [x] 54. [./src/svg/LunaSvgRenderer.cpp:265] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - `CircleCenter` casts `size.w`/`size.h` to `int` without a NaN or range check.
    - Violated contract/invariant: [conv.fpint]. `Size` explicitly allows NaN.
    - Feasible path: `renderer.CircleCenter(svg, "ngui.hotspot", {NAN, NAN})`. The internal caller `./src/Cursor.cpp:98-113` validates first.
    - Triggering condition & premises: public API misuse with NaN or huge sizes.
    - Evidence status: static argument
    - Impact: UB.
  - Coverage: `./tests/SvgCursorTest.cpp:99` uses {22, 22} only.
  - Fix strategy: return `InvalidArgument` for invalid sizes.

- [x] 55. [./src/Shape.cpp:287] {Low} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #239 (`fix/gfx`)
  - `AddShape(*this)` calls `insert(end, other.begin, other.end)` on the same vector.
    - Violated contract/invariant: [sequence.reqmts] requires that the iterators do not point into the container itself.
    - Feasible path: `shape.AddShape(shape)`.
    - Triggering condition & premises: a self-append (works with libstdc++; UB formally and with libc++ and the MSVC STL).
    - Evidence status: static argument
    - Impact: possible out-of-bounds read in `BShapeIterator` (`:194, :210`).
  - Coverage: `./tests/ShapeTest.cpp:127` appends a different shape.
  - Fix strategy: copy first when `&other == this`.

- [x] 56. [./src/Menu.cpp:480] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #232 (`fix/menus`)
  - `index + count - 1` is computed in `int32`.
    - Violated contract/invariant: no signed overflow; `count` is unbounded (`./include/ngui/Menu.h:108-110`).
    - Feasible path: `RemoveItems(5, INT32_MAX)`.
    - Triggering condition & premises: a large count.
    - Evidence status: static argument
    - Impact: UB; the call removes nothing and returns false.
  - Coverage: `./tests/MenuTest.cpp:161` uses small counts only.
  - Fix strategy: compute in `int64`, or clamp the count.

- [x] 57. [./src/OptionPopUp.cpp:106] {Low} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #232 (`fix/menus`); the regression test pins the contract; the old read had no observable effect
  - `GetOptionAt` and `SelectedOption` (`:286`) pass `*outValue` as the default to `GetInt32`, which reads the caller's possibly uninitialized variable.
    - Violated contract/invariant: reading an indeterminate value is UB. The out-parameter docs do not require initialization.
    - Feasible path: `int32 value; popUp.GetOptionAt(i, &name, &value);` (the Haiku idiom).
    - Triggering condition & premises: an uninitialized out-parameter.
    - Evidence status: static argument
    - Impact: formally UB, practically benign.
  - Coverage: `./tests/SeparatorOptionTest.cpp:163-169` initializes the out-parameter.
  - Fix strategy: use `FindInt32` and assign only on success.

- [x] 58. [./src/OutlineListView.cpp:884] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Fix:** PR #234 (`fix/list-views`)
  - `_SortRange` recurses once per outline level.
    - Violated contract/invariant: "deep trees must not exhaust the stack" (`./src/ColumnListView.cpp:1826`); levels are unbounded `uint32`.
    - Feasible path: items with levels 0..N → `SortItems`.
    - Triggering condition & premises: thousands of levels.
    - Evidence status: static argument
    - Impact: stack overflow.
  - Coverage: the fuzz target caps levels at 0–3.
  - Fix strategy: use an explicit work stack.

- [x] 59. [./src/ListView.cpp:1623] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #234 (`fix/list-views`)
  - `first + range` from scripting input overflows `int`. Inherited from Haiku.
    - Violated contract/invariant: no signed overflow.
    - Feasible path: a scripting message with a range specifier → `MessageReceived` (`:1657/1690`) → `SpecifiedItems`.
    - Triggering condition & premises: hostile or garbage scripting input.
    - Evidence status: static argument
    - Impact: UB (a rejected request in practice).
  - Coverage: no test found.
  - Fix strategy: check `range > count - first`.

- [x] 60. [./src/OutlineListView.cpp:304] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #234 (`fix/list-views`)
  - `while (count-- > 0 …)` with `count == INT32_MIN` overflows, and negative counts return true, unlike the base class (`./src/ListView.cpp:637`).
    - Violated contract/invariant: no signed overflow; consistent semantics of the override.
    - Feasible path: `RemoveItems(0, INT32_MIN)`.
    - Triggering condition & premises: an absurd argument.
    - Evidence status: static argument
    - Impact: UB; inconsistent result.
  - Coverage: the fuzz target uses counts 0–3.
  - Fix strategy: reject `count < 0`.

- [x] 61. [./src/TextView.cpp:3253] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #238 (`fix/textview`)
  - Run offsets from a dropped `application/x-vnd.Be-text_run_array` are not clamped (the drop path skips the normalization that Paste gets, `:1233` vs. `:1312-1313`), and `theRun.offset + startOffset` overflows `int32`.
    - Violated contract/invariant: no signed overflow; runs style only the inserted range (`./include/ngui/TextView.h:460-463`).
    - Feasible path: a foreign drag → `./src/Window.cpp:2503-2564` → `_MessageDropped` (`:1241-1259`) → `_SetRunArray`.
    - Triggering condition & premises: a stylable view and a crafted drag source.
    - Evidence status: static argument
    - Impact: UB; wrong styling of existing text.
  - Coverage: `./tests/DragTest.cpp:408, 508` drop well-formed data.
  - Fix strategy: normalize dropped runs as Paste does.

- [x] 62. [./src/TextView.cpp:1087] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #238 (`fix/textview`)
  - `Delete(start, end)` with start > end passes the `start == end` check and moves the caret beyond `TextLength()`. Inherited from Haiku.
    - Violated contract/invariant: the selection lies within [0, TextLength()] (`Select` rejects reversed ranges, `:1423-1428`).
    - Feasible path: `Delete(5, 2)`.
    - Triggering condition & premises: reversed arguments.
    - Evidence status: static argument
    - Impact: caret and selection out of range; wrong IME, undo and a11y positions.
  - Coverage: `./tests/fuzz/TextStyleFuzz.cpp:80` always passes ordered ranges.
  - Fix strategy: swap or reject reversed ranges.

- [x] 63. [./src/TextView.cpp:202] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - The undo buffers read the selection through the public `GetSelection()`, which reports 0,0 for a non-selectable view, so typing undo deletes at offset 0. Inherited from Haiku.
    - Violated contract/invariant: Undo undoes the last change (`./include/ngui/TextView.h:219`).
    - Feasible path: `MakeSelectable(false)` on an editable view → type → Undo.
    - Triggering condition & premises: an editable, non-selectable view.
    - Evidence status: static argument
    - Impact: wrong text deleted; possibly invalid UTF-8.
  - Coverage: no test found.
  - Fix strategy: read `fSelStart`/`fSelEnd` directly.

- [x] 64. [./src/TextView.cpp:1254] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - An internal drop shifts `dropOffset` by the size of the filtered text, whereas `Delete()` removes the whole selection. Inherited from Haiku.
    - Violated contract/invariant: "dropped into the same view it moves" (`./include/ngui/TextView.h:102-103`).
    - Feasible path: `_MessageDropped` (`:1222-1261`).
    - Triggering condition & premises: a selection containing a disallowed character, dragged behind itself.
    - Evidence status: static argument
    - Impact: text inserted at the wrong place; possibly invalid UTF-8.
  - Coverage: `./tests/DragTest.cpp:508` has no filtered case.
  - Fix strategy: subtract the selection length.

- [x] 65. [./src/Slider.cpp:1109] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - `fMaxValue - fMinValue` and `value - fMinValue` are computed in `int32` (also `./src/Slider.cpp:417, 430, 437, 1113` and `./src/ChannelSlider.cpp:448, 450, 679`). Inherited from Haiku.
    - Violated contract/invariant: no signed overflow; any limits with min ≤ max are accepted.
    - Feasible path: `BSlider(…, INT32_MIN, INT32_MAX)` → `SetValue`.
    - Triggering condition & premises: very wide limits.
    - Evidence status: static argument
    - Impact: UB; wrong thumb position or value.
  - Coverage: `./tests/ChannelSliderTest.cpp:74-77` uses small limits.
  - Fix strategy: compute ranges in `int64` or `double`.

- [x] 66. [./src/ChannelSlider.cpp:666] {Low} {Confidence: medium} {Runtime defect} {undefined behavior}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - `fDragChannel` is not revalidated after `SetChannelCount` shrinks the vectors (`./src/ChannelControl.cpp:245-256`, also reachable by scripting `:92`).
    - Violated contract/invariant: `operator[]` requires an index below the size.
    - Feasible path: `MouseDown` (`:202`) → `SetChannelCount(k)` → `MouseMoved` → `_ValueAt` (`:666-667`).
    - Triggering condition & premises: the channel count is reduced during a drag.
    - Evidence status: static argument
    - Impact: out-of-bounds read.
  - Coverage: `./tests/ChannelSliderTest.cpp:84-86` changes the count without tracking.
  - Fix strategy: check the index or end tracking when the count changes.

- [x] 67. [./src/Spinner.cpp:243] {Low} {Confidence: high} {Runtime defect} {undefined behavior}
  - **Fix:** PR #241 (`fix/layout-controls`); the regression test pins the behaviour; glibc/MSVC `atol` already saturates
  - `std::atol` is used on user-typed digits.
    - Violated contract/invariant: C 7.22.1: the behaviour is undefined when the value is not representable.
    - Feasible path: the user types 25 digits → `SetValueFromText`.
    - Triggering condition & premises: an overlong number.
    - Evidence status: static argument
    - Impact: formally UB; libcs saturate in practice.
  - Coverage: `./tests/SpinnerTest.cpp:200-205` uses "3" and "x" only.
  - Fix strategy: use `std::from_chars` into `int64` and clamp.

- [x] 68. [./src/ColorControl.cpp:664] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - The palette frame is one pixel wider than its cells (`:317`), so the right border pixel maps to `col == fColumns`, which is the first cell of the next row.
    - Violated contract/invariant: the selected cell is the one under the pointer.
    - Feasible path: palette mode, `MouseDown`/`MouseMoved` → `_ChoosePaletteCell` (`:662-670`).
    - Triggering condition & premises: the pointer exactly on the right edge.
    - Evidence status: static argument
    - Impact: the wrong color is selected.
  - Coverage: no edge-pixel test found.
  - Fix strategy: clamp `col` and `row`.

- [x] 69. [./src/Window.cpp:435] {Low} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #235 (`fix/window-view`) and PR #249 (`fix/window-quit-closes-menus`): `BLooper::Quit()` is virtual, and `BWindow::Quit()` ends the menus at once, also when window code calls it directly
  - Menu tracking is cancelled only in `~BWindow`, after the subclass part is destroyed. The done callback and `MenusEnded()` (`./src/MenuTracker.cpp:359-366`) then run against destroyed subclass state, and the `MenusEnded` override is not dispatched.
    - Violated contract/invariant: done is "called when the menu closes" (`./include/ngui/PopUpMenu.h:61-63`). Members of a destroyed subclass must not be accessed.
    - Feasible path: menu open with a callback capturing the window subclass → the application quits.
    - Triggering condition & premises: a callback that touches subclass state.
    - Evidence status: static argument
    - Impact: UB on destroyed members; the `MenusBeginning`/`MenusEnded` pairing is lost.
  - Coverage: `./tests/MenuTest.cpp:1245` (`AHandedOverMenuDestroysItself`) captures a view only.
  - Fix strategy: cancel tracking and close popups in the quit path, before destruction starts.

- [x] 70. [./src/Window.cpp:2408] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Fix:** PR #235 (`fix/window-view`)
  - The rubber-band dash loop `for (float at = 0; at < length; at += 4)` is neither clipped nor bounded. At 2^26, `at + 4 == at`, so the loop never ends.
    - Violated contract/invariant: the loop must terminate; compare `_DrawViewBitmap`'s `kMaxTiles` (`./src/View.cpp:1065`).
    - Feasible path: `BeginRectTracking({0, 0, 1e8, 10})` → `_Update` → `_WithTracking` (`./src/Window.cpp:3673/3705`).
    - Triggering condition & premises: a tracking rectangle wider than ≈ 2^26 px.
    - Evidence status: static argument
    - Impact: window hang, or memory blow-up for smaller huge widths.
  - Coverage: `./tests/EventMaskTest.cpp` uses small rectangles.
  - Fix strategy: clip to `Bounds()` and use an integer counter.

- [x] 71. [./src/Looper.cpp:86] {Low} {Confidence: high} {Convention deviation} {error handling}
  - **Fix:** PR #236 (`fix/messaging`)
  - Rule: no exception crosses the API; errors are `std::expected` (`./CONVENTIONS.md` §3.2, `./include/ngui/Error.h:40-42`).
  - Deviation: `BLooper::Run` returns `std::expected`, but `std::thread(...)` can throw `std::system_error` there. The looper is then destroyed with `fOwnThread` already set, so `Finish()` never runs.
  - Impact: maintainability; an exception escapes the API under resource exhaustion.
  - Fix strategy: catch it and return a failure, resetting the state.

- [x] 72. [./src/remote/RemoteControl.cpp:181] {Low} {Confidence: high} {Convention deviation} {error handling}
  - **Fix:** PR #237 (`fix/io-remote`)
  - Rule: no exceptions across the API (`./CONVENTIONS.md` §3.2).
  - Deviation: the range-for over `directory_iterator(where, error)` uses the throwing `operator++` (contrast `./src/LookPlugins.cpp:184-185`, which uses `increment(error)`). The same throwing pattern appears at `./src/test/Snapshot.cpp:202` (`exists`).
  - Impact: a rare `filesystem_error` escapes `ListApplications`.
  - Fix strategy: iterate with `increment(error)`.

### ❔ Open questions

These are not confirmed and not counted in the statistics. Each carries a potential severity instead of a severity.

- [x] Q1. [./src/FilePanel.cpp:41, ./src/IconUtils.cpp:123] {potential Low} {Open question} {error handling}
  - **Fix:** PR #257 (`fix/utf8-paths`); answered by test in CI: yes, MSVC throws (the Windows job of `FilePanelTest.TextThatIsNoUtf8IsNoPathOnWindowsOnly`); all eight conversions now go through `detail::PathFromUtf8()`, which does not throw
  - Missing premise: whether MSVC's `std::filesystem::path(std::u8string)` throws `std::system_error` for invalid UTF-8. `SetSaveText`/`SetPanelDirectory`, `GetFileIcon` and system icon names do not validate UTF-8.
  - Missing evidence: the MSVC STL source of `_Convert_narrow_to_wide`, or a Windows run with `"\xff"`.
  - Potential impact if confirmed: an exception escapes a public API (`std::terminate`).
- [x] Q2. [./src/LookPlugins.cpp:164] {potential Low} {Open question} {lifetime & memory}
  - **Status (2026-12-22):** Superseded by question Q1 of `DEFECT_ANALYSIS-2026-12-06T09-48-07.md`, the same question.
  - Missing premise: whether a plugin look's destructor uses the plugin's own static objects. Those are destroyed (`__cxa_atexit`, registered later) before the registry deletes the look at exit.
  - Missing evidence: a plugin contract, or an ASan run of `./tests/plugin` with a look that owns a static.
  - Potential impact if confirmed: use-after-destruction at exit.
- [x] Q3. [./src/TextLayout.cpp:746-760] {potential Low} {Open question} {correctness}
  - **Fix:** PR #255 (`fix/text-open-questions`); answered by test: yes, the broken lead byte swallowed the line break (one line); lead bytes without their continuation bytes reach libunibreak as 0xFF
  - Missing premise: whether libunibreak sets no mandatory break after `'\n'` that follows a broken UTF-8 lead byte (e.g. `"\xC3\nfoo"`). In that case the tail of the line after the `'\n'` gets no segment.
  - Missing evidence: libunibreak's `ub_get_next_char_utf8` source, or `Boundaries("\xC3\nfoo")` executed.
  - Potential impact if confirmed: invisible text and wrong carets after the newline.
- [x] Q4. [./src/text/FontTextSystem.cpp:456-483 with ./src/text/FontconfigSource.cpp:202] {potential Medium} {Open question} {performance}
  - **Status (2026-12-22):** Answered. The cost was measured (PR #335) and accepted (PR #482).
  - Missing premise: the cost of one `FcFontSort` per distinct missing code point on a real desktop. Fallback fonts already loaded are not tried first.
  - Missing evidence: a measurement with a CJK document.
  - Potential impact if confirmed: a window thread stalls for seconds on the first layout.
- [x] Q5. [./src/svg/LunaSvgRenderer.cpp:140] {potential Medium} {Open question} {concurrency}
  - **Fix:** PR #258 (`fix/plutovg-font-cache-lock`); answered in CI: Apple's SDK has no `<threads.h>` (macos-15), so the lock did nothing; `./ports/plutovg/font-cache-lock.patch` adds a recursive pthread mutex
  - Missing premise: whether `HAVE_THREADS_H` is defined in the vcpkg arm64-osx build of plutovg. Without it, plutovg's font-cache mutex is a no-op (`plutovg-font.c:115-140`), although `Render` is documented as thread-safe (`./include/ngui/IconUtils.h:38-43`).
  - Missing evidence: that build's CMakeCache.
  - Potential impact if confirmed: heap corruption on macOS when two windows render SVGs containing `<text>`.
- [x] Q6. [./src/platform/sdl3/AccessKitBridge.cpp:400] {potential Medium} {Open question} {lifetime & memory}
  - **Status (2026-12-22):** Done. Freeing the adapter on Linux only queues its removal, so a handler looks its bridge up by number under `live_bridges_lock` and finds none once the bridge is gone.
  - Missing premise: whether `accesskit_unix_adapter_free` waits for callbacks that are already running on AccessKit's thread (`:499-541`).
  - Missing evidence: AccessKit-C adapter drop semantics, or an ASan/TSan run that closes a window during AT-SPI activity.
  - Potential impact if confirmed: use-after-free of the bridge.
- [x] Q7. [./src/platform/sdl3/CocoaDragDrop.mm:103] {potential Low} {Open question} {robustness}
  - **Fix:** PR #257 (`fix/utf8-paths`); answered by test: yes, `PathsOf()` yields `/a\xFF` for `file:///a%FF`; the Cocoa drag builds the URL from the bytes now (`SdlCocoaDragDropTest.PathsAndTypesThatAreNoUtf8AreWritten`, macOS job)
  - Missing premise: whether `detail::PathsOf` (`./src/DragData.cpp`) can yield non-UTF-8 bytes. `stringWithUTF8String` would then return nil, and `fileURLWithPath:nil` raises an Objective-C exception through C++ frames.
  - Missing evidence: PathsOf's UTF-8 validation, or a macOS drag of `file:///a%FF`.
  - Potential impact if confirmed: crash on macOS.
- [x] Q8. [./src/platform/sdl3/SdlPlatform.cpp:2021] {potential Low} {Open question} {concurrency}
  - **Status (2026-12-22):** Done. `SdlPlatform::accent_color()` makes the accent object without holding `accent_lock`.
  - Missing premise: whether the main thread can call `AccentColor()` while a window thread holds `accentLock` across `OnMain(create)` (`:2029-2031`, macOS).
  - Missing evidence: a trace of that interleaving.
  - Potential impact if confirmed: deadlock.
- [x] Q9. [./src/Application.cpp:822-827] {potential Medium} {Open question} {lifetime & memory}
  - **Fix:** PR #265 (`fix/application-lifecycle`); decided: allowed any time; the any-thread calls hold the platform while they run, and `Run()` waits for them (ADR-003)
  - Missing premise: whether the any-thread APIs (`SetColorScheme` → `ApplyColorScheme`, `BNotification::Send`) are meant to work while `Run()` is ending. `platform::Current()` hands out a raw pointer that is cleared at `:300-303`; `./include/ngui/platform/Platform.h:509-511` limits it to "while Run() runs".
  - Missing evidence: the documented contract of those APIs relative to `Run()`.
  - Potential impact if confirmed: use-after-free, or a hang in `OnMain`.
- [x] Q10. [./src/Looper.cpp:91-95] {potential Low} {Open question} {lifetime & memory}
  - **Fix:** PR #265 (`fix/application-lifecycle`); decided: BApplication waits for all; `Run()` quits the remaining loopers and waits until their threads, `thread_local` cleanup included, are gone (ADR-004)
  - Missing premise: whether all loopers must be quit and awaited before `main` returns. `Finish()` is signalled before the detached thread exits, so `thread_local` destructors (`./src/View.cpp:1227`, a `shared_ptr<const ControlLook>`) run concurrently with static destruction and with plugin `dlclose` (`./src/LookPlugins.cpp:100-102`).
  - Missing evidence: a documented requirement, and whether the TLS `shared_ptr` can hold the last reference.
  - Potential impact if confirmed: crash at exit.
- [x] Q11. [./src/MenuTracker.cpp:294, 465, 480] {potential Low} {Open question} {correctness}
  - **Fix:** PR #262 (`fix/popup-go-with-supermenu`); decided: supported; tracking started by `Go()` stays in the menu it opened (ADR-005)
  - Missing premise: whether `Go()` on a `BPopUpMenu` that has a supermenu (a `BMenuField`'s menu) is supported. The tracker climbs past `fRoot` into the field bar and leaves its item selected.
  - Missing evidence: the contract in `./include/ngui/PopUpMenu.h:39-41`.
  - Potential impact if confirmed: a stale selection in the field.
- [x] Q12. [./src/ListView.cpp:833, ./src/OutlineListView.cpp:400] {potential Medium} {Open question} {lifetime & memory}
  - **Fix:** PR #234 (`fix/list-views`)
  - Missing premise: whether `DoForEach`/`FullListDoForEach` callbacks may modify the list. Both range-iterate the owning vector; Haiku's index loop tolerates such changes.
  - Missing evidence: a contract statement (`./include/ngui/ListView.h:153`, `./include/ngui/OutlineListView.h:116`), or a decision to keep Haiku's tolerance (K5).
  - Potential impact if confirmed: UAF, or a null pointer passed to user code.
- [x] Q13. [./src/ListView.cpp:600-604] {potential High} {Open question} {lifetime & memory}
  - **Fix:** PR #234 (`fix/list-views`)
  - Missing premise: whether `SelectionChanged()` overrides may modify the list. `RemoveItem(index)` runs the hook through `Deselect` and then erases by the old index. The same shape appears at `:644-648`, `1407→1410`, `1450→1453` and `1486→1488`.
  - Missing evidence: a contract statement, or a test with a mutating hook.
  - Potential impact if confirmed: an out-of-bounds vector access, or the wrong item destroyed.
- [x] Q14. [./src/TextView.cpp:3431] {potential Medium} {Open question} {correctness}
  - **Fix:** PR #255 (`fix/text-open-questions`); answered by test: yes, a `Delete()` before the composition made its next update delete user text; `Delete()` ends the composition, as `Insert()` did
  - Missing premise: whether undo, cut, application code or AT actions can run while the platform IME composes. `fInline` offsets go stale on `Delete()`, `Select()`, undo, or `ReplaceSelectedText` (`:4447-4448`).
  - Missing evidence: an SDL3 trace with an active IME.
  - Potential impact if confirmed: the next IME update deletes user text.
- [x] Q15. [./src/TextView.cpp:1783] {potential Medium} {Open question} {robustness}
  - **Fix:** PR #238 (`fix/textview`); non-finite sizes are ignored; huge finite sizes are still accepted
  - Missing premise: how TextLayout and the backends handle +inf or 1e38 font sizes from flattened run arrays. `BFont::SetSize` accepts them (`./src/Font.cpp:171`).
  - Missing evidence: a fuzz run feeding run arrays through drops or the clipboard.
  - Potential impact if confirmed: a hang, a huge allocation or NaN geometry.
- [x] Q16. [./src/TextView.cpp:4442] {potential Low} {Open question} {correctness}
  - **Fix:** PR #261 (`fix/textview-accessible-text-limits`); decided: counts as typing; `MaxBytes()` and `DisallowChar()` apply (ADR-006)
  - Missing premise: whether text set by assistive technology counts as typing. The a11y `SetValue`/`ReplaceSelectedText` bypass MaxBytes and `DisallowChar` (`./include/ngui/TextView.h:385-387`).
  - Missing evidence: a spec statement.
  - Potential impact if confirmed: the invariant TextLength ≤ MaxBytes is broken.
- [x] Q17. [./src/TwoDimensionalLayout.cpp:1132] {potential High} {Open question} {lifetime & memory}
  - **Fix:** PR #256 (`fix/layout-aligned-height-for-width`); answered by test: yes, a crash; the aligned layouts are validated before their height-for-width items are read
  - Missing premise: a call order in which A's `GetHeightForWidth` runs before B is revalidated, for layouts A and B aligned only vertically. B's stale `fHeightForWidthItems` and its null horizontal `LayoutInfo` would then be used (`:576, 764-768, 959-960`).
  - Missing evidence: a test with two vertically aligned grids, a height-for-width item removed from B, then `A->GetHeightForWidth()`.
  - Potential impact if confirmed: a null dereference or use-after-free.
- [x] Q18. [./src/Window.cpp:2850-2854] {potential High} {Open question} {lifetime & memory}
  - **Fix:** PR #259 (`fix/drag-image-release`); answered by test for the case that matters: a release delivered to the drag image was a use-after-free (ASan); it now goes on in the window's own views, so which platforms deliver it no longer matters
  - Missing premise: whether any platform delivers a mouse-up to the drag-image popup (`SDL_WINDOW_TOOLTIP`). `_DragTo` → `_EndDrag` → `ClosePopup(image)` would then free the `root` that `ViewAt(root, …)` uses next. `./src/Window.cpp:2186-2187` allows that the mouse "may reach it anyway".
  - Missing evidence: an X11, Windows or macOS run of a drag with an image.
  - Potential impact if confirmed: use-after-free.
- [x] Q19. [./src/Window.cpp:211-214] {potential Medium} {Open question} {undefined behavior}
  - **Fix:** PR #235 (`fix/window-view`)
  - Missing premise: whether `CreateWindowSurface` succeeds for content of 2^30 (`kSizeUnlimited`) times the scale, so that `Present()` reaches `static_cast<int32_t>(std::ceil(x1*scale))`. Such sizes are reachable via `ResizeTo` or the scripting "Frame" setter.
  - Missing evidence: the platform behaviour for huge surfaces.
  - Potential impact if confirmed: UB.
- [x] Q20. [./src/Window.cpp:1872-1878] {potential Low} {Open question} {robustness}
  - **Fix:** PR #264 (`fix/window-size-clamp`); decided: clamp to 0 instead of tracing GNOME; content sizes, zoom area, size limits and tab location never go negative (ADR-007)
  - Missing premise: whether the platform can report an outer size smaller than the frame extras for a decorated transparent window (the GNOME 0-size behaviour). The content width would then be negative and reach `fRoot->ResizeTo`.
  - Missing evidence: a platform trace.
  - Potential impact if confirmed: negative sizes in layout.
- [x] Q21. [./src/remote/LocalSocket.cpp (pre-auth hello), ./src/platform/sdl3/X11DragDrop.cpp:557] {potential Low} {Open question} {resources}
  - **Fix:** PR #263 (`fix/peer-allocation-caps`); decided: same-user peers are in scope; the pre-auth hello is capped at 64 KiB, X11 drop data at 64 MiB per type, INCR included (ADR-008)
  - Missing premise: whether unbounded allocations driven by foreign peers on the same machine are in scope: the pre-auth hello frame (up to 16 MiB) and the INCR receive without the 64 MiB cap that the direct path has. Both need a same-user peer or X client.
  - Missing evidence: a decision about which peers count as trusted (security audit).
  - Potential impact if confirmed: memory exhaustion.

## 6. Systemic patterns

A pattern documents how a risk is distributed. Only the referenced findings are confirmed defects.

1. **Synchronous waits on the main thread from window threads, and unbounded waits by the main thread on window threads.** 7 `OnMain` call sites (`grep -n "OnMain(" ./src/platform/sdl3/SdlPlatform.cpp`, excluding the definition) plus 2 unbounded application waits (`./src/Application.cpp:298, 422`) and the clipboard lock. Findings: 1, 10; Q8, Q9.
2. **User hooks or callbacks invoked mid-mutation, with pre-hook indices, iterators or pointers reused afterwards.** About 30 sites:
   - ListView/Outline/Column: 7, counted by reading the 29 `SelectionChanged();|_NotifySelection();` sites.
   - MenuTracker: 7 (done, `MenusEnded`, `MenusBeginning`, the tracking hook, and the continuations).
   - `View.cpp` range-for loops over `fChildren` that call hooks: 6 of 9 (`grep -n "for (.*: fChildren)" ./src/View.cpp`).
   - Looper filters: 1; Window mouse and drag dispatch: 2; layout `DoLayout`: 2.
   - ColumnListView is notably clean: it notifies at the end of each operation.
   - Findings: 7, 8, 11, 20, 21, 24, 27, 28, 29; Q12, Q13.
3. **Raw back-pointers that are not cleared when their target leaves.** `Shortcut::fTarget`, `Drag::image`, `ToolTipPopup::fView`, `BMenu::fPopup`, the column hook's row, and submenu lending. 22 raw `BMenu*/BMenuItem*/BView*/BWindow*` members in the menu code alone (`grep -E "^\s+(BMenu|BMenuItem|BMenuBar|BView|BWindow|BMenuField)\*\s+f[A-Z]"`). Findings: 8, 21, 30, 31.
4. **Visual caret functions used as logical steps.** 18 call sites of `_NextInitialByte(`/`_PreviousInitialByte(` in `./src/TextView.cpp` (22 grep hits minus 2 comments and 2 definitions); 6 loops can stop advancing. Findings: 2, 4.
5. **Undo records written before the change is known to happen.** About 5 undo buffer classes (`./src/TextView.cpp:195-477`); Paste, Drop, typing and Cut. Findings: 4 (undo part), 22, 63.
6. **Unchecked float→int casts (NaN, ±inf, or beyond int32).** 46 hits of `static_cast<int|int32|int32_t>(floor|ceil|round|lround` in `./src/`, plus about 55 `int32` casts in the layout and control code. Most are guarded upstream; `std::clamp` does not stop NaN. Findings: 26, 47, 49, 51, 52, 53, 54; Q19.
7. **int32 range and index arithmetic without overflow checks.** About 15 sites: Slider/ChannelSlider 8, Menu 1, ListView 1, Outline 1, Hey 1, Looper 1, TextView run offsets, Formats `tm_year` 3. Findings: 33, 41, 46, 56, 59, 60, 61, 65.
8. **Input-controlled allocation amplification.** 2 confirmed (the `.mo` translation copies, `BMessage` reserve), plus 2 open (Q21). Findings: 17, 35.
9. **Recursion bounded by depth but not by work.** 5 display-list consumers (Skia, Blend2D, SVG export, text dump, JSON dump), plus outline sorting. Findings: 19, 58.
10. **File writes without a final close or flush check and without atomic replace.** About 7 sites (`grep -nE "std::ofstream|fwrite|fclose|fflush"` over the I/O files: Recording ×4, Snapshot, Report ×2, Image); 0 of 8 use write-temp-then-rename. Finding: 43.
11. **Throwing `std::filesystem` overloads and narrow paths on Windows.** 2 throwing sites (`./src/remote/RemoteControl.cpp:181`, `./src/test/Snapshot.cpp:202`), 1 narrow-path `ofstream` (`./src/print/SkiaPrintService.cpp:159`), and 7 unvalidated `std::u8string(...)` → `path` conversions (`grep -rn "std::u8string(" ./src`). Findings: 16, 72; Q1.
12. **Deadline arithmetic without saturation.** 2 sites (`./src/MessageRunner.cpp:49`, `./src/Clock.cpp:133-134`) against 2 correctly saturating ones (`./src/LooperPort.cpp:23-38`, `./src/Locker.cpp:47-56`). Finding: 34.
13. **No `[[nodiscard]]` on `std::expected`- or `unique_ptr`-returning APIs.** 386 `std::expected<` occurrences in `./include/`, but `[[nodiscard]]` appears only 8 times in the whole include tree (`git grep -c nodiscard -- include`). None of them is on the `std::expected` APIs of `Window.h`/`View.h`, nor on the `unique_ptr<BView>` removal APIs (`RemoveChild` ×2, `RemoveSelf`, `ClosePopup`). A bare `RemoveSelf();` inside a hook silently destroys `this`, which feeds the patterns in 2 and 3. Maintainability risk; no single runtime finding is attributed to it.

## 7. Fix status (added 2026-12-01)

This section and the **Fix** lines were added after publication on the user's request; the findings themselves are unchanged.

The findings were fixed after the analysis, in one pull request per area. Each fix has a regression test that fails without it (exceptions are noted per finding). A ticked box (`- [x]`) and a **Fix** line mark a finding or open question whose fix is in the named pull request. Merge state: all pull requests below are merged (last update 2026-12-01, after #265).

| Pull request | Branch | Findings | Open questions |
|---|---|---|---|
| #240 | `fix/quit-deadlock` | 1, 10, 36 | – |
| #250, #252 | `fix/locker-serves-main-thread-work`, `fix/shared-lock-test` | 1, 10, 36 (every `BLocker` wait on the main thread serves platform work; follow-up) | – |
| #238 | `fix/textview` | 2, 4, 5, 22, 23, 45, 61, 62, 63, 64 | Q15 |
| #235 | `fix/window-view` | 3, 27, 28, 29, 30, 31, 32, 69 (partly), 70 | Q19 |
| #249 | `fix/window-quit-closes-menus` | 69 (rest) | – |
| #234 | `fix/list-views` | 6, 7, 8, 58, 59, 60 | Q12, Q13 |
| #241 | `fix/layout-controls` | 9, 24, 25, 26, 65, 66, 67, 68 | – |
| #247 | `fix/menu-builder-failed-add` | follow-up of 9 (menu builder) | – |
| #236 | `fix/messaging` | 11, 12, 33, 34, 35, 71 | – |
| #246 | `fix/drops-through-filters` | 12 (follow-up: drops through the filters) | – |
| #242 | `fix/platform` | 13, 37, 38, 39 | – |
| #237 | `fix/io-remote` | 14, 15, 16, 17, 40, 41, 42, 43, 44, 46, 72 | – |
| #239 | `fix/gfx` | 19, 47–55 | – |
| #251 | `fix/plutovg-far-coordinates` | 18 | – |
| #255 | `fix/text-open-questions` | – | Q3, Q14 |
| #256 | `fix/layout-aligned-height-for-width` | – | Q17 |
| #257 | `fix/utf8-paths` | – | Q1, Q7 |
| #258 | `fix/plutovg-font-cache-lock` | – | Q5 |
| #259 | `fix/drag-image-release` | – | Q18 |
| #261 | `fix/textview-accessible-text-limits` | – | Q16 |
| #262 | `fix/popup-go-with-supermenu` | – | Q11 |
| #263 | `fix/peer-allocation-caps` | – | Q21 |
| #264 | `fix/window-size-clamp` | – | Q20 |
| #265 | `fix/application-lifecycle` | – | Q9, Q10 |
| #232 | `fix/menus` | 20, 21, 56, 57 | – |

- **All 72 findings are fixed.**
  - Finding 18 by the overlay port `./ports/plutovg` (#251).
  - Finding 69 completely, since #249.
- **Follow-ups found while fixing, all fixed:**
  - `BWindow` delivered dropped messages past the looper and handler filters (finding 12), fixed in #246.
  - The menu builder in `./include/ngui/LayoutBuilder.h` had the same failed-add pattern as finding 9, fixed in #247.
  - Every `BLocker` wait on the main thread now serves the platform's work, not only the waits #240 covered (findings 1, 10, 36), fixed in #250 and #252.
- **Open questions:**
  - Q12, Q13, Q15 and Q19 were resolved by the fixes above.
  - Q1, Q3, Q5, Q7, Q14, Q17 and Q18 were answered by tests run in CI, on Linux, Windows (Q1) and macOS (Q5, Q7). All seven were defects, fixed in #255 to #259.
  - Q9, Q10, Q11, Q16, Q20 and Q21 were decided by the maintainer and implemented in #261 to #265; each decision
    is recorded as an ADR in `../adr/` (ADR-003 to ADR-008).
  - Four remain open: Q2, Q4, Q6 and Q8 need a sanitizer run with plugins, a measurement, AccessKit's sources or
    a trace.

## 8. Re-verification (added 2026-12-06)

This section was added on the user's request; sections 1 to 7 are unchanged.

The analysis of 2026-12-06 (`./DEFECT_ANALYSIS-2026-12-06T09-48-07.md`) re-verified this report's findings at commit `e7dde8d`. Most fixes hold. The exceptions below were partly fixed, or their fix introduced a new defect. Each one became a finding of that report, and its fix is in the pull request named; item 15 turned out to be intended behaviour.

| Item here | Status at `e7dde8d` | Finding there | Fix |
|---|---|---|---|
| 3 | partly fixed (Shift+Tab with the focus in a popup still hung) | 2 | #337 |
| 15 | as intended: GDI printing uses the file of the settings for printers that write files (finding 37, no defect) | 37 | documentation in #332 |
| 17 | partly fixed (catalog header entries escaped the budget) | 20 | #332 |
| 19 | partly fixed (the budget counted operations, not payload; Blend2D clip passes) | 18, 33 | #338 |
| 26 | partly fixed (weights and spacings were still unchecked) | 32 | #331 |
| 32 | partly fixed (the static capture forms still deadlocked in filters) | 9 | #337 |
| 45 | fixed, but the fix misplaced the caret at CR LF line ends | 7 | #335 |
| 51 | fixed, but the new Blend2D `ShapeRows` reintroduced the unclamped casts | 34 | #338 |
| 69 | fixed, but `Quit()` from a drop handler now dereferenced a null drag | 1 | #337 |
| Q13 | partly answered (a hook could reselect the item being removed) | 14 | #334 |
| Q17 | partly answered (horizontal alignment kept removed items) | 4 | #331 |

The four open questions of section 7 were carried over:

| Question here | Question or finding there | Outcome |
|---|---|---|
| Q2 | Q1 | Premise confirmed; a plugin-contract decision is pending. |
| Q4 | Q2 | Measured at 3–6 s for 3,000 CJK characters; a decision is pending. |
| Q6 | Q3 | Confirmed as a use-after-free; fixed in #333. |
| Q8 | finding 10 | Confirmed as a deadlock; fixed in #333. |

Merge state (2026-12-06): all pull requests named in this section are merged.
