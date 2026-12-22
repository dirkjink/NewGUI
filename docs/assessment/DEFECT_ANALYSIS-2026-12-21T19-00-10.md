# Code & Defect Analysis: NewGUI / libngui, themes T7, T8 and T9 of the large-file refactoring plan

This report merges two analyses of the same scope and commit that were made in parallel on 2026-12-21 by mistake: analysis A (started 19:00:10, first written to this file; its items are cited here as A1 to A19) and analysis B (started 19:13:46, items as numbered below). Every item of both was checked again at the code before it was taken in; section 2 records how the two were reconciled. The merged report replaces both; the file of analysis B was removed.

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `34cd8344869a81cb5f0546963c3af7533999fc49` (committed 2026-12-21 18:50:09 +0100)
   - **Reference (branch/tag):** `refs/heads/main`; no tag on the commit
   - **Working tree:** every analyzed source file is identical to the commit (`git status --porcelain -- libngui/` is empty). Untracked, outside the code scope: `./large-file-refactoring-plan.md` (the input that defines the scope, SHA-256 `fc54522e8c30f3f530e03f598d20f723d775ed534d2e95595e17bff734dfda64`), `./docs/showcase-agent-prompt.md`. Analysis A began while HEAD was still `280832d140e1a533b813ba161abb82d77ca55be4`; all of its core files were compared against `34cd8344` afterwards and the affected view call paths checked again. No archived snapshot was made: the analyzed code can be reconstructed from the commit, but the plan file cannot be reconstructed from Git, only compared against its checksum while it exists.
2. Scope of the analysis
   - **Included:** the production code that themes T7, T8 and T9 of `./large-file-refactoring-plan.md` (`:312-361`) split and reduced. All of these are already on `main` at the analyzed commit.
     - T7 Message: `./libngui/libngui/message.cpp`, `message_flatten.cpp`, `message_text.cpp`, `private/message_fields.hpp`, and the inline code and contracts of `message.hpp`.
     - T8 SDL3 platform, core: `./libngui/libngui/platform/sdl3/sdl_platform.cpp`, `sdl_native_window.cpp`, `sdl_gpu.cpp`, `sdl_window.cpp`, `sdl_platform_services.cpp`, and `private/sdl_window_state.hpp`, `sdl_platform_state.hpp`, `sdl_window.hpp`, `sdl_native_window.hpp`, `sdl_gpu.hpp`.
     - T8 step 2, one interface per native feature: `private/system_drag_drop.hpp`, `system_notifications.hpp`, `window_input_shape.hpp`, `window_stacking.hpp`, `system_accent.hpp`; `null_*.cpp` (5); `win_stacking.cpp`, `cocoa_stacking.mm`, `linux_input_shape.cpp`, `cocoa_input_shape.mm`, `dbus_notifications.cpp`, `win_notifications.cpp`, `cocoa_notifications.mm` with their private headers; `ole_drag_drop.cpp`, `cocoa_drag_drop.mm`; the SDL3 source selection in `./libngui/CMakeLists.txt` (targeted).
     - T9: `./libngui/libngui/text/font_text_system.cpp`, `font_text_system_shaping.cpp`, `font_text_system.hpp`; `platform/sdl3/x11_drag_drop.cpp`, `x11_drag_source.cpp`, `x11_drop_target.cpp`, `private/x11_drag_drop.hpp`, `private/x11_drag_drop_state.hpp`; `private/library_symbols.hpp` and how its five users changed; `widgets/abstract_spinner.cpp`, `abstract_spinner_parts.cpp`, `abstract_spinner.hpp`, `widgets/private/abstract_spinner_parts.hpp`, `label_layout_item.hpp`, `field_layout_item.hpp`; `widgets/scroll_bar.cpp`, `scroll_bar.hpp`.
     - Paths were followed into callers and contracts (`view*.cpp`, `layout/*.cpp`, `looper*.cpp`, `messenger.cpp`, `window*.cpp`, `text/truncate_string.cpp`, `fontconfig_source.cpp`, `sdl_events.cpp`, `text_field.cpp`, `menu_field.cpp`, `spinner.cpp`, `decimal_spinner.cpp`), and into the SDL 3.4.20, HarfBuzz 15.1.0, libunibreak and SheenBidi sources under `~/vcpkg/buildtrees` as API evidence. Findings are reported only where their root lies in the scope.
   - **Excluded:** the rest of the library (T1 to T6 and T10/T11 files), applications, benchmarks, other backends; generated code (`./libngui/libngui/mime_table.cpp`); vendored and third-party code in `./build/`, `./vcpkg-ports/` and `./build/*/vcpkg_installed/`.
   - **Test-scope variant:** (b). `./libngui/tests/`, `./libngui/libngui/**/*.test.cpp`, `*.test.mm` and `*.fuzz.cpp` were consulted only as coverage evidence. Test quality was not assessed.
3. Analysis environment & tools
   - **Target environment:** GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.2) with libstdc++ 13.3.0, `-std=c++23`, x86_64 Linux, glibc 2.39. Windows (MSVC 2022) and macOS (apple-clang, arm64) branches were reviewed by reading only; CI builds them.
   - **Build system:** CMake 4.5.1 + Ninja 1.11.1, vcpkg (triplet `x64-linux`, toolchain `~/vcpkg/scripts/buildsystems/vcpkg.cmake`).
   - **Analyzed build configurations:**
     - `ci` preset: `Release`, `-O3 -DNDEBUG`, static (`LIBNGUI_STATIC_DEFINE`), `-fvisibility=hidden`. Flags from `./build/ci/compile_commands.json` for `message.cpp`. This preset does not build the SDL3 files.
     - `skia` preset: `RelWithDebInfo`, `-O2 -g -DNDEBUG`, with `LIBNGUI_WITH_ACCESSKIT`, `LIBNGUI_WITH_WAYLAND_INPUT_SHAPE`, `LIBNGUI_WITH_X11_DND` and `LIBNGUI_WITH_X11_INPUT_SHAPE`. Flags from `./build/skia/compile_commands.json` for `sdl_platform.cpp`.
     - Both use warnings `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`, exceptions and RTTI on, and none of `-ffast-math`, `-fwrapv`, `-fno-strict-aliasing`, sanitizers or `_GLIBCXX_ASSERTIONS`.
     - The `asan` preset adds `-fsanitize=address,undefined -fno-sanitize-recover=undefined` (`./CMakePresets.json:138-146`).
     - Which configuration is shipped: **[MISSING - please supply]**.
   - **Libraries (from `./build/skia/vcpkg_installed/vcpkg/status`):** SDL3 3.4.20, HarfBuzz 15.1.0, SheenBidi 3.0.0, libunibreak 7.0; feature-test macros of the local headers `__cpp_lib_expected=202211L`, `__cpp_lib_format=202110L`.
   - **Analysis tools used:** static review by reading in two independent analyses (analysis B with five parallel reviewers), each finding checked again at the cited lines before it was taken in; Git 2.43, grep, the `gh` CLI for CI evidence. Nothing was compiled or run (Phase 3 execution needs a go-ahead).
   - **CI evidence (configured / executed / result):** build run 50856676346 at `f75357a1`, which already contains every T7 to T9 change, passed all jobs except tidy, which was still running: Linux gcc-13, gcc-14, clang-19, clang-20; skia; Windows MSVC (static, DLLs, skia); macOS apple-clang (with and without skia); preset asan; multi; shared; reproducible; SDL boundary. The build for the analyzed commit `34cd8344` had not finished (run 50860495002 was pending for `280832d1`). The nightly fuzz run at `8462eef3` failed in `libngui.gfx.svg_export.fuzz`, which is outside the scope.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` (local time CET; the timestamp of the earlier of the two merged analyses, kept because `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-10-20.md` and `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-12-44.md` refer to this file)
   - **Scope root (relative to the workdir):** `./libngui/libngui/`
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>` at commit `34cd8344`

## 1. Executive summary

The splits of T7, T8 and T9 are complete on `main`, and they are clean as moves.
- A sorted line comparison of the T7 and T9 files against their pre-split originals shows no lost or diverged logic.
- The objects shared across the new translation units are constant-initialized or function-local statics.
- In each configuration, the source lists of the step-2 native-feature interfaces compile exactly one implementation.
- The two label and field layout-item unifications kept the behavior of all three owners.

The defects lie in the code itself, not in the moves. Five findings are use-after-free paths on unusual but valid API use, and they are rated High:
- `Message::operator=` frees its own source when a reply is assigned from its `previous()`.
- Layout items keep a pointer to a destroyed control.
- `AbstractSpinner::update_frame()` and `ScrollBar::set_orientation()` (also `AbstractSpinner::attached_to_window()`) touch their view after a hook that ADR-150 allows to destroy it.
- `SdlWindow::send_behind()` hands a destroyed sibling's native handle to the stacking code, a crash on macOS and probably a process exit on X11.

Two Medium findings follow:
- An X11 drop can take a late answer of an abandoned drop as its own data.
- A held spinner button keeps stepping after the spinner was disabled.

The rest is Low: diagnostics, edge geometry, X11 protocol cleanup, MIME prefix matching, truncation of malformed UTF-8, and one stale lock-rule comment. Twenty open questions remain. The largest is the project's undecided position on `std::bad_alloc`: with it, three exception-safety gaps would become a hanging sender and a dangling index. The earlier open questions 94, 114 and 115 are still open, and the earlier fixes in scope still hold.

**Test verdict (variant b).** Test quality was not assessed. Per examined risk path:
- `AbstractSpinnerTest.ItsLayoutItemsOutliveIt` (`./libngui/tests/api/abstract_spinner_test.cpp:684`), `TextFieldTest.LayoutItemsOutliveTheirControlSafely` and `MenuFieldTest.LayoutItemsOutliveTheirField` assert sizes, visibility and frames of orphaned items. They never call `view()` or `relayout()` and never add such an item to a layout.
- `MessengerTest.RepliesKnowWhatTheyAnswer` (`./libngui/tests/api/messenger_test.cpp:462`) reads `previous()` but never assigns from it.
- `SpinnerTest.AButtonRepeatsWhileItIsPressed` (`./libngui/tests/api/spinner_test.cpp:503`) covers the repeat, but not a disable during the press.
- `SdlX11DragDropTest.ADropWhoseSourceStopsKeepsNoLaterDrop` (`./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:857`) covers a source that stops for good, not one that answers late.
- `WorkQueuedForAWindowClosedMeanwhileDoesNothing` (`./libngui/tests/sdl3/sdl_window_test.cpp:421`) covers queued work on a closed window itself, not `send_behind` with a closed sibling.
- `ViewHookTest.AViewMayEndItselfWhenALayoutPlacesIt` (`./libngui/tests/api/view_hook_test.cpp:1207`) and `AViewMayEndItselfWhenItsLayoutIsInvalidated` (`:1363`) prove the ADR-150 promise for plain views. They do not cover a spinner placed through its two items or a bar that changes its orientation.
- `MessengerTest.SynchronousSendWaitsForTheReply` (`./libngui/tests/api/messenger_test.cpp:50`, `msg_no_reply` at `:95`), `MessageTest.NoOperationLeavesAFieldWithoutItems` (`./libngui/tests/api/message_test.cpp:1046`) and `FontsThatAreThereOrNoFontsAreNotAdded` (`./libngui/tests/text/text_system_edges_test.cpp:371`) cover the ordinary paths of open question 21, not an allocation failure in between.
- `BidiTest.ParagraphsAskedAboutInTurnsKeepTheirOwnOrder` (`./libngui/tests/text/bidi_test.cpp:489`) and `ALongLeftToRightParagraphIsOrderedOnce` (`./libngui/tests/api/text_layout_test.cpp:356`, fewer than 2n ordered bytes for 200 LTR lines) bound the left-to-right case, not the comparison volume of finding 15.
- `ScrollBarLookTest.DoubleArrowsStepBothWaysAtEachEnd` (`./libngui/tests/api/scroll_bar_look_test.cpp:715`) clicks the middles of the arrows, not the first row of the second arrow (finding 12).

For each of the 20 findings, the specific trigger has "no test found within the searched scope"; the searched directories and patterns are listed per finding.

## 2. Scope & methodology

- **Analyzed:** see the metadata block. **Not analyzed:** everything outside T7 to T9, the generated MIME table, third-party code.
- **Test-scope variant:** (b), coverage evidence only.
- **Review depth achieved:** every file of score 3 to 5 `full`. Declarations-only headers `full` (they are short). `./libngui/CMakeLists.txt` `targeted` (SDL3 source selection, lines 860-972 and 1092-1307). `message.hpp` `full` for inline code, `targeted` for declarations.
- **Detected stack:**
  - **Concurrency:** C++ threads, one looper thread per window. The SDL main thread runs platform work through `run_on_main()` (immediately when already on the main thread, otherwise queued FIFO in `PlatformState::work`). The notification services have their own threads (Win32 message loop, D-Bus).
  - **Errors:** `std::expected<T, Error>` throughout; exceptions only from the standard library (`std::bad_alloc`, `std::system_error`).
  - **Memory:** RAII and `unique_ptr`/`shared_ptr`, raw back pointers in layout items and child parts. Objective-C++ is compiled with ARC (`./libngui/CMakeLists.txt:962`).
  - **I/O:** the binary message format (clipboard, drag and drop, remote control frames up to 16 MiB), and XDND, OLE and NSPasteboard peers.
  - **Interop:** C callbacks from SDL, Xlib, D-Bus and Win32, and `dlopen()`ed libraries through `private/library_symbols.hpp`.
- **Static and dynamic analysis present:** warnings as errors; clang-tidy (`./.clang-tidy`, the CI tidy job on changed files); ASan + UBSan preset, configured and executed in CI at `f75357a1` with success; libFuzzer nightly, configured, last run failed in a target outside the scope. GCC's UBSan lacks `float-cast-overflow`.
- **Local verification:** none. Nothing was built or run.
- **Earlier analyses:**
  - `./docs/assessment/DEFECT_ANALYSIS-2026-12-19T20-52-47.md`:
    - Findings 4, 13, 17, 19, 20, 21, 49, 58, 63, 76, 91 and 116 in scope were re-verified at the current lines and still hold as fixed.
    - Open questions 94, 114 and 115 are still open (items 36, 22 and 37 below).
    - The record of finding 21 mentions reading "XdndProxy", but no XdndProxy code exists (item 39).
- **Merge of analyses A and B:**
  - Found by both: A1 = 5, A2 = 2, A8 = 6, A9 = 8, A11 = 9, A14 = 16, A16 = 7.
  - Found by A only and confirmed: A3 = 3, A4 = 4, A7 = 15, A12 = 18, A13 = 17, A17 = 12.
  - Found by B only: 1, 10, 11, 13, 14, 19, 20 and the open questions 22 to 26 and 28 to 40.
  - From A to open questions, because the expected behavior is not documented: A5, A6, A10 (allocation failure, item 21) and A18 (wheel in an inactive window, item 27).
  - Not taken in: A15 (a drop payload left in SDL's queue at shutdown leaks). `./libngui/libngui/platform/sdl3/private/drop_payload.hpp:20-21` documents this as known: "An event still queued when SDL shuts down is not handed out any more, and its payload is not freed". It is listed under pattern 11.
  - A19 (one coverage gap for the four lifetime paths) is kept in the coverage lines of findings 2 to 5 instead of as a finding of its own.
  - Severity: A rated A1 to A4 Critical. None of them is reachable in normal operation (each needs an unusual idiom or a hook that destroys its view), so they are High here, as `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-10-20.md` rates the same mechanism. A7, A12 and A13 were rated down by their trigger (see the findings).
- **Known limitations:**
  - The Windows and macOS branches were read, not run.
  - No libX11 source was on disk, so whether `XReconfigureWMWindow` passes BadWindow to the default error handler is a premise (finding 1).
  - No measurement backs the performance items.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Runtime defect | 0 | 5 | 2 | 11 | 18 |
| Maintainability risk | 0 | 0 | 0 | 1 | 1 |
| Coverage gap | 0 | 0 | 0 | 1 | 1 |
| **Total** | 0 | 5 | 2 | 13 | 20 |

Open questions: 20 (not counted above). Systemic patterns: 11.

## 4. File ranking

| File | Score | Rationale | Depth |
|---|---:|---|---|
| `./libngui/libngui/message_flatten.cpp` | 5 | Parses untrusted bytes (clipboard, drops, remote frames) | full |
| `./libngui/libngui/platform/sdl3/sdl_window.cpp` | 5 | About 24 main-thread tasks per window, lock order, window lifetime | full |
| `./libngui/libngui/platform/sdl3/sdl_platform.cpp` | 5 | Event loop, wake protocol, registry by id, payload release | full |
| `./libngui/libngui/platform/sdl3/x11_drop_target.cpp` | 5 | Untrusted XDND peer: property sizes, INCR, drop state machine | full |
| `./libngui/libngui/platform/sdl3/x11_drag_source.cpp` | 5 | Untrusted XDND peer: SelectionRequest, INCR out | full |
| `./libngui/libngui/platform/sdl3/ole_drag_drop.cpp` | 5 | COM ref counting, HGLOBAL/STGMEDIUM, OLE modal loop | full |
| `./libngui/libngui/widgets/abstract_spinner_parts.cpp` | 5 | Repeat runner, raw `parent_`, calls that may destroy the caller | full |
| `./libngui/libngui/widgets/scroll_bar.cpp` | 5 | Target registration, repeat, float geometry, hooks in event paths | full |
| `./libngui/libngui/message.cpp` | 4 | Field invariants, reply and delivery state, specifiers | full |
| `./libngui/libngui/text/private/font_text_system_font.hpp` | 4 | Font lifetime, immutable HarfBuzz font | full |
| `./libngui/libngui/platform/sdl3/private/sdl_platform_state.hpp` | 4 | Work queue, `on_main`, cursors | full |
| `./libngui/libngui/platform/sdl3/sdl_native_window.cpp` | 4 | Geometry under two locks, SDL hit-test C callback | full |
| `./libngui/libngui/platform/sdl3/sdl_gpu.cpp` | 4 | GL context lifetime, frame handover | full |
| `./libngui/libngui/platform/sdl3/sdl_platform_services.cpp` | 4 | File dialog and clipboard C callbacks, ownership transfer | full |
| `./libngui/libngui/platform/sdl3/win_notifications.cpp` (+ header) | 4 | Own thread, hidden window, Shell_NotifyIcon | full |
| `./libngui/libngui/platform/sdl3/dbus_notifications.cpp` (+ header) | 4 | Own thread, dlopen'd libdbus, blocking calls | full |
| `./libngui/libngui/platform/sdl3/cocoa_drag_drop.mm` | 4 | Method swizzling, payload through SDL's queue | full |
| `./libngui/libngui/platform/sdl3/linux_input_shape.cpp` | 4 | dlopen'd Wayland/Xlib, proxy and queue lifetimes | full |
| `./libngui/libngui/platform/sdl3/private/x11_drag_drop_state.hpp` | 4 | Global error trap, statics shared by three TUs | full |
| `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp` | 4 | Event-hook dispatch, window forget, stacking | full |
| `./libngui/libngui/text/font_text_system.cpp` | 4 | `lock_`, caches, loading under the lock | full |
| `./libngui/libngui/text/font_text_system_shaping.cpp` | 4 | UTF-8/HarfBuzz/libunibreak/SheenBidi offsets, truncation, thread_local cache | full |
| `./libngui/libngui/widgets/abstract_spinner.cpp` | 4 | Owns children and item back pointers, geometry, scripting | full |
| `./libngui/libngui/widgets/private/label_layout_item.hpp` | 4 | Template with back pointers into three owners | full |
| `./libngui/libngui/widgets/private/field_layout_item.hpp` | 4 | Same, slot as pointer to member | full |
| `./libngui/libngui/platform/sdl3/cocoa_notifications.mm` (+ header) | 3 | Global click map, completion blocks on other queues | full |
| `./libngui/libngui/platform/sdl3/cocoa_input_shape.mm` | 3 | `__weak` windows in a static vector, event monitors | full |
| `./libngui/libngui/platform/sdl3/private/sdl_window_state.hpp` | 3 | The lock rules; layout depends on `#ifdef` | full |
| `./libngui/libngui/message.hpp` | 3 | Contracts; inline `four_char_code` | full (inline), targeted (declarations) |
| `./libngui/CMakeLists.txt` (SDL3 part) | 3 | Selects one implementation per interface | targeted |
| `./libngui/libngui/message_text.cpp` | 2 | Diagnostic text and escaping | full |
| `./libngui/libngui/private/message_fields.hpp` | 2 | Shared constants, `code_text` | full |
| `./libngui/libngui/platform/sdl3/private/sdl_window.hpp` | 2 | `run_on_main` template | full |
| `./libngui/libngui/platform/sdl_platform.hpp` | 2 | Thread and lifetime contract of the platform | full |
| `./libngui/libngui/platform/sdl3/win_stacking.cpp`, `cocoa_stacking.mm` | 2 | Handle casts | full |
| `./libngui/libngui/private/library_symbols.hpp` | 2 | Step-2 loader helper; users checked against `dff9a394`, `92a5135e` | full (helper), targeted (users) |
| `./libngui/libngui/text/font_text_system.hpp` | 2 | Contracts, member guards | full |
| `./libngui/libngui/widgets/abstract_spinner.hpp`, `scroll_bar.hpp`, `private/abstract_spinner_parts.hpp` | 2 | Contracts, declarations | full |
| `./libngui/libngui/platform/sdl3/private/system_*.hpp`, `window_input_shape.hpp`, `window_stacking.hpp`, `sdl_native_window.hpp`, `sdl_gpu.hpp`, `x11_drag_drop.hpp` | 1 | Interfaces and declarations | full |
| `./libngui/libngui/platform/sdl3/null_*.cpp` (5) | 1 | Trivial | full |

Interfaces traced beyond the scope. Their scores refer to the parts read only:

| Files | Score | Rationale | Depth |
|---|---:|---|---|
| `./libngui/libngui/messenger.hpp`, `messenger.cpp`, `looper.cpp`, `looper_port.cpp`, `private/looper_port.hpp` | 3 | Waiting, hand-over, reply token, scripting resolution | targeted |
| `./libngui/libngui/view.hpp`, `view.cpp`, `view_layout.cpp`, `view_geometry.cpp`, `view_drawing.cpp`, `window.cpp`, `layout/layout_item.hpp`, `layout/layout_item.cpp`, `layout/layout.cpp` | 3 | Hooks, ownership, relayout, wheel delivery | targeted |
| `./libngui/libngui/widgets/spinner.hpp`, `spinner.cpp`, `text_field.cpp`, `menu_field.cpp`, `control.cpp` | 3 | Derived controls, item lifetime, enabled state | targeted |
| `./libngui/libngui/text/text_system.cpp`, `text_layout.cpp`, `truncate_string.cpp`, `fontconfig_source.cpp` | 3 | Style contract, line breaking, BiDi calls, truncation, fallback | targeted |
| `./libngui/libngui/platform/extension/platform.hpp`, `platform/sdl3/sdl_events.cpp`, `platform/sdl3/private/drop_payload.hpp` | 3 | Data types, translation and release of drops | targeted |
| `./libngui/libngui/compat/rect.cpp`, `compat/private/compat_view.hpp` | 3 | Inclusive rectangles and coordinates | targeted |

## 5. Findings

**Addendum on the fix status (2026-12-22, PR #478, branch `fix/defect-analysis-2026-12-21`).** Every finding was checked against the code at `e1c9272f`. A ticked entry is fixed in the pull request; an entry without a tick is open. Fixed: 1 to 5, 7 to 14, 16 to 20. Partly fixed: 6. Not fixed: 15 (the comparison is a small constant cost, and no gain was measured). The open questions 21 to 40 are undecided.

**Second addendum (2026-12-22, PR #482).** The maintainer decided the open questions; each carries the decision and what was done. The questions 21 to 40 are all settled: 21 to 35, 37 and 39 by a change or a documented rule, 36, 38 and 40 without one. Finding 6 is still fixed in part and 15 is not fixed.

**Third addendum (2026-12-22, PR #483).** Finding 6 is fixed. Only finding 15 is open.

**Fourth addendum (2026-12-22, PR #484).** Finding 15 is fixed. Nothing in this report is open.

### 🔴 Critical

None. No finding is reachable on a normal-operation path.

### 🟠 High

- [x] 1. [./libngui/libngui/platform/sdl3/sdl_window.cpp:390] {High} {Confidence: medium} {Runtime defect} {lifetime & memory}
  - **Symptom → cause:** a queued `send_behind()` passes the native handle of a sibling whose SDL window is already destroyed to `stack_behind()`. The task checks its own window (`if (state->window != nullptr)`), but reads `sibling = behind->native.window;` without checking `behind->window`. The destroy task of `~SdlWindow` (`:96-128`) sets `state->window = nullptr` but leaves `native` as it was.
    - Violated contract/invariant: `./libngui/libngui/platform/sdl3/private/sdl_window_state.hpp:43-46` lets `native` be read "through the SdlWindow" "while its SdlWindow lives"; the task reads it after that SdlWindow is gone. The project's rule for late work: `./libngui/tests/sdl3/sdl_window_test.cpp:431-432`, "the late work must not use the freed SDL window".
    - Feasible path:
      1. Looper thread A: `Window::send_behind(B)` → `SdlWindow::send_behind` (`:367-399`) captures `behind = window->state_` and queues the task, because A is not the main thread (`./libngui/libngui/platform/sdl3/private/sdl_window.hpp:93-98`).
      2. B's `SdlWindow` is destroyed on the main thread, for example a `Window` that never ran deleted by the application's main thread, or an `extension::PlatformWindow` destroyed there. `run_on_main` runs the destroy task at once, so `SDL_DestroyWindow` precedes A's queued task.
      3. `run_work` runs A's task → `stack_behind(state->native, stale)`:
         - macOS: `./libngui/libngui/platform/sdl3/cocoa_stacking.mm` messages the bridged NSWindow, which SDL has released (`SDL_cocoawindow.m:3246-3280`).
         - X11: `XReconfigureWMWindow` with a destroyed `CWSibling` (`./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:224-233`), with no error trap. SDL 3.4.20 installs only temporary X error handlers (`SDL_x11window.c:971-1020` and others), so Xlib's default handler applies.
    - Triggering condition & premises: only under concurrency. The sibling is destroyed on the main thread between the `send_behind` call and the next drain of the work queue. If B is destroyed on its own looper thread, its task is queued after A's (FIFO), and nothing happens. Premise for X11: libX11 reports the BadWindow of this request to the default handler, which exits. Not verified, because the libX11 source was not on disk.
    - Coverage: no test found within the searched scope (`./libngui/tests/sdl3/`, `./libngui/libngui/platform/sdl3/*.test.*`; grep `send_behind`). `WindowsGoBehindOthers` (`win_stacking_test.cpp:69`, `sdl_cocoa_stacking_test.mm:50`, `sdl_x11_window_test.cpp:188`) uses live siblings only.
    - Evidence status: static argument. One reviewer rejected the path on the grounds of FIFO order; that rejection does not cover the immediate execution on the main thread.
    - Impact: use-after-free crash (macOS), probable process exit (X11), a stale or reused HWND (Windows).
  - Fix strategy: take the sibling handle only while `behind->window != nullptr` under `behind->lock`, and skip the restack otherwise, as every other task does for its own window.

- [x] 2. [./libngui/libngui/widgets/private/label_layout_item.hpp:68] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Symptom → cause:** a label or field layout item whose control was destroyed still returns the freed control from `view()`. `parent_gone()` clears `parent_` but keeps `view_` (`:98`: `void parent_gone() { parent_ = nullptr; }`, `:68`: `View* view() override { return view_; }`). The same holds in `./libngui/libngui/widgets/private/field_layout_item.hpp:77` and `:102`: two templates, six instantiations (TextField, MenuField, AbstractSpinner).
    - Violated contract/invariant: `./libngui/libngui/layout/layout_item.hpp:132-145` (view(): "The view it stands for, or nullptr"; relayout(): "Nothing happens without a view"). `./libngui/libngui/widgets/abstract_spinner.hpp:199-208` hands the item to the caller ("owned by the caller") without a precondition. `./libngui/tests/api/abstract_spinner_test.cpp:693-694`: "Layouts and spinners are destroyed in either order; an item must not reach a spinner that is gone."
    - Feasible path: `spinner->create_label_layout_item()` (`./libngui/libngui/widgets/abstract_spinner.cpp:431-440`), keep the item outside a layout → destroy the spinner (`~AbstractSpinner` → `parent_gone()`, `:127-136`) → then any of:
      - `item->relayout()` → `./libngui/libngui/layout/layout_item.cpp:75-81` `target->relayout()` on freed memory (a virtual call through a freed object);
      - `layout->add_item(std::move(item))` → `./libngui/libngui/layout/layout.cpp:139` `item->view()` → `:155` `view->parent_` read from freed memory;
      - `item->view()` handed to the caller.
    - Triggering condition & premises: edge case. An item held outside any layout outlives its control and is used afterwards. Items inside a layout are destroyed with the control's removal (`./libngui/libngui/view.cpp:234`), so the comment at `abstract_spinner.cpp:128-129` ("the items stay in their layouts until BView's destructor takes them out") describes Haiku, not NewGUI. The defect predates the unification: all six copies before `72f4d3d6`/`9470feb2` had it.
    - Coverage: the three "outlive" tests (`abstract_spinner_test.cpp:684`, `text_field_test.cpp:237`, `menu_field_test.cpp:117`) assert sizes, visibility and frames. No test found within the searched scope that calls `view()` or `relayout()` on an orphaned item or adds one to a layout (grep `Outlive|->view()|relayout` in `./libngui/tests/api/`).
    - Evidence status: static argument
    - Impact: undefined behavior (use-after-free read and call) for all three controls.
  - Fix strategy: clear `view_` in `parent_gone()` (or return `parent_`'s view), and correct the Haiku-derived comment in the three destructors.

- [x] 3. [./libngui/libngui/widgets/abstract_spinner.cpp:735] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Symptom → cause:** `update_frame()` calls `move_to()`, whose `frame_moved()` hook may destroy the spinner, and then reads `bounds()`, calls `resize_to()` (hook `frame_resized()`) and `relayout()` on it. Lines `:734-743`: `move_to({frame.x0, frame.y0}); const gfx::Rect old_bounds = bounds(); resize_to(...); const gfx::Rect new_bounds = bounds(); ... relayout();`. The spinner turns frame events on itself (`:115`, `:123`: `ViewFlag::frame_events`), so `View::move_by` calls the hook (`./libngui/libngui/view_geometry.cpp:47-50`).
    - Violated contract/invariant: `./libngui/libngui/view.hpp:247-258` and ADR-150 (`./docs/adr/150-hooks-that-change-the-view-tree.md`): `frame_moved()` and `frame_resized()` "may add, remove and destroy views, its own view included", and "a view that such a hook destroyed is not touched again".
    - Feasible path: a subclass of `Spinner` whose `frame_moved()` removes and drops itself, laid out through its label and field items in a grid → the layout sets the item frames → `LabelLayoutItem::set_frame` / `FieldLayoutItem::set_frame` → `parent_->update_frame()` → `move_to` → hook destroys the spinner → `bounds()` (`view_geometry.cpp:42-44`) reads freed members.
    - Triggering condition & premises: edge case. The combined frame moves the origin, and the hook destroys the view synchronously.
    - Coverage: `AbstractSpinnerTest.ASpinnerMayEndItselfWhenItsValueChanges` (`./libngui/tests/api/abstract_spinner_test.cpp:522`) covers `value_changed()`, not the frame hooks; `ViewHookTest.AViewMayEndItselfWhenALayoutPlacesIt` (`./libngui/tests/api/view_hook_test.cpp:1207`) covers a plain view. No test found within the searched scope (grep `frame_moved|frame_resized` in `./libngui/tests/api/abstract_spinner*_test.cpp`, `spinner_test.cpp`).
    - Evidence status: static argument (A3, verified again at the code)
    - Impact: undefined behavior (use-after-free) during layout.
  - Fix strategy: change position and size in one step and call the hooks last (as `view.hpp:268-272` describes for layouts), or watch the view across each hook and return when it is gone.

- [x] 4. [./libngui/libngui/widgets/scroll_bar.cpp:900] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Symptom → cause:** `set_orientation()` calls `invalidate_layout()` and then `invalidate()` (`:899-900`). `View::invalidate_layout` calls the hook `layout_invalidated()` of the view and, through `invalidate_parent_layout()`, of its ancestors. The base method watches its own view and returns if it was destroyed (`./libngui/libngui/view_layout.cpp:198-202`, `:215-220`), but the caller goes on. The same shape occurs in `AbstractSpinner::attached_to_window()`: `invalidate_layout(); layout_text_view();` (`./libngui/libngui/widgets/abstract_spinner.cpp:177-178`).
    - Violated contract/invariant: `./libngui/libngui/view.hpp:247-258` lists `layout_invalidated()` among the hooks that may destroy views, the own view included.
    - Feasible path: `ScrollBar` subclass (or an ancestor) whose `layout_invalidated()` removes and drops the bar → `bar->set_orientation(other)` → `invalidate_layout()` (hook destroys the bar) → `invalidate()` reads the freed drawing state (`./libngui/libngui/view_drawing.cpp:72-75`). For the spinner: `add_child` of a spinner into a window → `attached_to_window()` → `invalidate_layout()` → an ancestor's `layout_invalidated()` destroys the spinner → `layout_text_view()`. `View::add_child` guards this case for itself (`./libngui/libngui/view.cpp:130-147`).
    - Triggering condition & premises: edge case. Layout invalidation is not suppressed (`min_max_valid_`, no layout in progress, invalidation not disabled), and the hook destroys the view synchronously.
    - Coverage: `ViewHookTest.AViewMayEndItselfWhenItsLayoutIsInvalidated` (`./libngui/tests/api/view_hook_test.cpp:1363`) covers a plain view; `ScrollBarTest.ANewOrientationMovesTheBarToTheTargetsOtherSide` (`./libngui/tests/api/scroll_bar_test.cpp:374`) changes the orientation without a destroying hook. No test found within the searched scope for the trigger (grep `layout_invalidated|set_orientation` in `./libngui/tests/api/scroll_bar*_test.cpp`, `abstract_spinner*_test.cpp`).
    - Evidence status: static argument (A4, verified; the spinner site from analysis B)
    - Impact: undefined behavior (use-after-free).
  - Fix strategy: watch the view across `invalidate_layout()` and return when it is gone, or make the hook-raising call the last statement.

- [x] 5. [./libngui/libngui/message.cpp:193] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Symptom → cause:** `reply = *reply.previous();` reads freed memory. The copy assignment drops `delivery_` (`:193`), which holds the only `shared_ptr` to the previous message, and then reads `other.drop_point_`, `drop_offset_`, `current_specifier_`, `platform_event_` and `from_remote_` (`:194-198`). The guard `if (this != &other)` does not catch an `other` owned by `*this`.
    - Violated contract/invariant: `./libngui/libngui/message.hpp:211` ("The answered message, owned by this one"). `operator=(const Message&)` accepts any `const Message&`. The only owner is set at `message.cpp:277` (`answer->delivery_->previous = std::make_shared<const Message>(*this);`); copies carry no delivery (`:176-183`).
    - Feasible path: `Messenger::send_message(request, &reply)` → the handler's `send_reply` (`:257-288`) → `./libngui/libngui/messenger.cpp:172` moves the answer, with its delivery, into `reply` → `reply = *reply.previous();` → use-after-free reads at `:194-198`. The same applies to an asynchronous reply in a handler: `message = *message.previous();`.
    - Triggering condition & premises: deterministic, with an unusual but valid idiom.
    - Coverage: `MessengerTest.RepliesKnowWhatTheyAnswer` (`./libngui/tests/api/messenger_test.cpp:462`) asserts `previous() != nullptr` and reads only. No test found within the searched scope assigns from it (`message_test.cpp`, `messenger_test.cpp`, `message_flatten_test.cpp`, `./libngui/libngui/*.test.cpp`, `message.fuzz.cpp`; grep `previous()`, `operator=`).
    - Evidence status: static argument
    - Impact: undefined behavior. In practice, garbage in five copied members, one of which (`from_remote_`) feeds `MessageFilter::applies` (`./libngui/libngui/message_filter.cpp:60`). ASan would report it.
  - Fix strategy: read all members of `other` before the old delivery is dropped (reset last, or copy and swap).

### 🟡 Medium

- [x] 6. [./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:121] {Medium} {Confidence: medium} {Runtime defect} {correctness}
  - **Fixed:** PR #483: the rest. Each request names a property of its own, so late data, whole or in pieces, is deleted and not taken for the data asked for now; a late refusal is known by its type and time. Test `SdlX11DragDropTest.ALateAnswerIsNoDataOfTheNextDrop`.
  - **Partly fixed:** PR #478: an answer of another type than the one asked for is no longer taken as the data. Open: a late answer of the same type and stray INCR pieces are not told apart.
  - **Symptom → cause:** a late SelectionNotify from an abandoned drop is stored as data of the next drop, under the next drop's first requested MIME type. The hook accepts any SelectionNotify for a registered window with pending requests whose property is None or NewGUI's property (`:121-131`). It does not check `xselection.selection`, `xselection.target` against `pending.front().first`, or the time. `selection_of` then stores the bytes under `target.pending.front().second` (`./libngui/libngui/platform/sdl3/x11_drop_target.cpp:329-334`). INCR pieces have the same gap (`x11_drag_drop.cpp:41-46`).
    - Violated contract/invariant: drop data is paired with its offered MIME type (`./libngui/libngui/platform/sdl3/private/x11_drag_drop.hpp:11-18`). Successive drops are kept apart, as the `on_enter` comment says (`x11_drop_target.cpp:166-172`).
    - Feasible path: drop 1 requests type A (`x11_drop_target.cpp:125-135`), and the source is slow → the user drags again: XdndEnter → `forget_data` → XdndDrop requests B → the old source's SelectionNotify(target A) arrives → stored as B, B popped, C requested → B's real answer is taken as C.
    - Triggering condition & premises: X11, the same target window, and a source that answers after the user started the next drag.
    - Coverage: `SdlX11DragDropTest.ADropWhoseSourceStopsKeepsNoLaterDrop` (`./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:857`) covers a source that stops for good. No test found within the searched scope for a late answer (grep `late|stale|xselection.target` in `sdl_x11_drag_drop_test.cpp`, `x11_peer.hpp`).
    - Evidence status: static argument
    - Impact: wrong result (wrong bytes under a wrong type reach the view).
  - Fix strategy: accept a SelectionNotify only for XdndSelection and the atom requested last, and bind INCR pieces to the current request (a per-request property or a generation).

- [x] 7. [./libngui/libngui/widgets/abstract_spinner_parts.cpp:248] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Symptom → cause:** a held spinner button keeps stepping after the spinner or that button was disabled during the press. The repeat checks `if (is_mouse_down_ && repeater_ != nullptr && parent_ != nullptr)`. The press checks `is_enabled_` (`:191`), and the repeat does not.
    - Violated contract/invariant: `./libngui/libngui/widgets/abstract_spinner.hpp:173-184` ("Whether the up button works"); `Spinner::set_enabled()` disables both buttons (`./libngui/libngui/widgets/spinner.cpp:161-169`). The accessibility action refuses a disabled spinner (`./libngui/libngui/widgets/abstract_spinner.cpp:494-507`).
    - Feasible path: press the up button (`:188-203`, 200 ms repeater) → the application disables the spinner, for instance in reaction to the spinner's own message from `invoke()` → the next `_SPR` → `parent_->increment()` → `Spinner::increment` (`spinner.cpp:87-92`) changes the value and invokes, every 200 ms until the release.
    - Triggering condition & premises: the spinner or button is disabled while a button is held and the value is below its limit.
    - Coverage: `SpinnerTest.AButtonRepeatsWhileItIsPressed` (`./libngui/tests/api/spinner_test.cpp:503`) asserts 1, 2, 3, nothing after the release, and a stop at the minimum. No test found within the searched scope with a disable during the press (grep `_SPR|set_enabled(false)|set_increment_enabled` in `abstract_spinner*_test.cpp`, `spinner_test.cpp`).
    - Evidence status: static argument
    - Impact: wrong result (value changes and messages from a disabled control).
  - Fix strategy: end the repeat when the button is disabled, and check the enabled state when a repeat message arrives.

### 🟢 Low

- [x] 8. [./libngui/libngui/message_flatten.cpp:500] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - **Symptom → cause:** after a flatten round trip, a nested scripting message has `current_specifier_index() == -1` instead of its last specifier. Only `from_flattened` sets the index, and only at the top level (`:543-555`). The recursive `read(bytes, depth + 1)` keeps the default -1 (`./libngui/libngui/message.hpp:1701`).
    - Violated contract/invariant: `message.hpp:146-148` ("a message read from flatten() output starts at its last specifier, as a new one does"); the nested bytes are `flatten()` output of the nested message. Premise: the sentence covers nested messages. Both independent reviews read it so.
    - Feasible path: `inner.add_specifier("Frame")` → `outer.add_message("m", inner)` → `from_flattened(outer.flatten())` → `find_message("m")` → `-1`; sent on, `get_current_specifier()` fails with `bad_script_syntax` (`./libngui/libngui/message.cpp:866`).
    - Triggering condition & premises: always, for nested messages with specifiers.
    - Coverage: `ScriptingTest.SpecifiersAreAddedAndPopped` (`./libngui/tests/api/scripting_test.cpp:103`) covers the top level only; nothing nested was found (grep `current_specifier_index` in `./libngui/tests/api/`).
    - Evidence status: static argument
    - Impact: wrong result (a forwarded nested scripting message cannot be resolved).
  - Fix strategy: set the index at each level in `MessageFlattener::read`, or restrict the sentence to the top level.

- [x] 9. [./libngui/libngui/message_text.cpp:149] {Low} {Confidence: high} {Runtime defect} {robustness}
  - **Symptom → cause:** field names go raw into `to_string()` (`text += "  " + field.name + ...`). A name containing `'\n'` forges extra field lines, and an embedded NUL ends `print_to_stream()`'s `fputs` (`:141`) early. Values are escaped (`:70-105`) exactly so that they "cannot be taken for the next item or field".
    - Violated contract/invariant: `./libngui/libngui/message.hpp:1630-1636` ("one field per line"); the rationale at `message_text.cpp:70-74`.
    - Feasible path: `add_int32("a\n  b 'CSTR': \"x\"", 1)` (only empty names are refused, `message.cpp:426`), or a name read through `from_flattened` → `to_string()`.
    - Triggering condition & premises: edge case, a name with control characters.
    - Coverage: `MessageFlattenTest.ToStringEscapesStrings` (`./libngui/tests/api/message_flatten_test.cpp:221`) covers values only.
    - Evidence status: static argument
    - Impact: misleading diagnostics.
  - Fix strategy: escape names as values are escaped, and write the text with its length.

- [x] 10. [./libngui/libngui/widgets/abstract_spinner_parts.cpp:79] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Symptom → cause:** `Button::detached_from_window()` resets `parent_` and `repeater_` but not `is_mouse_down_`, so a button taken out during a press is drawn pressed when it is attached again. `ScrollBar::detached_from_window()` handles this case (`./libngui/libngui/widgets/scroll_bar.cpp:686-699`).
    - Violated contract/invariant: the press ends with the press; precedent `ScrollBarTest.ABarTakenOutOfItsWindowLetsGoOfTheThumb`.
    - Feasible path: press (`:192`) → `value_changed()` moves the spinner to another parent (allowed, `abstract_spinner.hpp:118-123`) → attached again → `draw()` uses `is_mouse_down_` (`:103`, `:133-135`).
    - Triggering condition & premises: edge case.
    - Coverage: no test found within the searched scope (`./libngui/tests/api/abstract_spinner*_test.cpp`).
    - Evidence status: static argument
    - Impact: stale pressed drawing.
  - Fix strategy: clear the press state on detach.

- [x] 11. [./libngui/libngui/widgets/scroll_bar.cpp:312] {Low} {Confidence: medium} {Runtime defect} {correctness}
  - **Symptom → cause:** a bar moved from a deactivated window into an active one ignores clicks and is drawn disabled. `private_data_->enabled` is set only by `window_activated()` (`:701-709`), which the window sends on a change of activation. `attached_to_window()` does not take the new window's state, and `mouse_down` returns at `:526`.
    - Violated contract/invariant: `./libngui/libngui/widgets/scroll_bar.hpp:148` ("Works only in an active window"), and so works in an active one.
    - Feasible path: bar in window A → A deactivated → `remove_child` from A → `add_child` into the active window B → clicks return at `:526`.
    - Triggering condition & premises: edge case, a view moved between windows.
    - Coverage: `ScrollBarLookTest.TheWheelScrollsAndAnInactiveBarIgnoresTheMouse` (`./libngui/tests/api/scroll_bar_look_test.cpp:774`) covers one window; no test moves a bar between windows.
    - Evidence status: static argument
    - Impact: an unresponsive bar until the next activation change.
  - Fix strategy: take the window's activation in `attached_to_window()`.

- [x] 12. [./libngui/libngui/widgets/scroll_bar.cpp:138] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Symptom → cause:** the first pixel row (column) of the second arrow of a double-arrow bar hits the first arrow, which scrolls the other way. `vertical_arrow_at` tests `Rect(top, top + button_size)` with an inclusive `contains` (`./libngui/libngui/compat/rect.cpp:184-187`) and `button_size = width + 1` (`:1179`): that is `width + 2` rows. The drawing gives the first arrow `width + 1` rows and starts the second at `top + width + 1` (`:404-411`). The horizontal path at `:166` is the same. The code is a port of Haiku's `_ButtonFor()`.
    - Violated contract/invariant: `./libngui/libngui/widgets/scroll_bar.hpp:70-75` (the arrow's action); the drawn arrow and the hit arrow differ.
    - Feasible path: vertical double-arrow bar 15 × 200, click at the first row of the drawn down arrow → `arrow1` → a negative step.
    - Triggering condition & premises: double arrows visible, a click on that one row.
    - Coverage: `ScrollBarLookTest.DoubleArrowsStepBothWaysAtEachEnd` (`./libngui/tests/api/scroll_bar_look_test.cpp:715`) asserts 0, 1, 0, 1 for clicks in the middles of the arrows. No test found within the searched scope for the boundary row (grep `arrow2|double` in `./libngui/tests/api/scroll_bar*_test.cpp`).
    - Evidence status: static argument (A17, verified)
    - Impact: wrong scroll direction on one pixel row.
  - Fix strategy: use the drawn rectangles for the hit test.

- [x] 13. [./libngui/libngui/platform/sdl3/win_notifications.cpp:249] {Low} {Confidence: medium} {Runtime defect} {robustness}
  - **Symptom → cause:** a WM_CLOSE from outside ends the hidden notification window and its thread (`:249-258`), but `is_connected()` keeps its default `true` (`./libngui/libngui/platform/sdl3/private/system_notifications.hpp:39-40`). Every later notification is posted to a destroyed HWND (`(void)PostMessageW(impl_->window, show_message, 0, 0);`, `:364`) and reported as success (`:370-374`).
    - Violated contract/invariant: `system_notifications.hpp:39` ("False once the system's service is lost; a new instance connects anew").
    - Feasible path: another program posts WM_CLOSE to the process's top-level windows (the window is a top-level `WS_POPUP`, `:284-287`); the application survives → `Notification::send()` → `./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:276-289` keeps the instance → `notify` → lost.
    - Triggering condition & premises: Windows only. Premise: an external WM_CLOSE reaches hidden top-level windows (for example `taskkill` without `/F`). This is not evidenced in the repo.
    - Coverage: no test found within the searched scope (`win_notifications.test.cpp`; grep `WM_CLOSE|is_connected`).
    - Evidence status: static argument
    - Impact: notifications silently lost for the rest of the process.
  - Fix strategy: report the instance as lost once its window or thread ended, or ignore a WM_CLOSE that the destructor did not send.

- [x] 14. [./libngui/libngui/text/font_text_system_shaping.cpp:585] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Symptom → cause:** for UTF-8 with stray continuation bytes, `truncate()` sums the wrong advances. The escapements are made per HarfBuzz code point (`decoded_code_points`, `:52-66`, one U+FFFD per ill-formed byte). `truncate_string` consumes them per non-continuation byte (`./libngui/libngui/text/truncate_string.cpp:45`).
    - Violated contract/invariant: `./libngui/libngui/text/private/truncate_string.hpp:22-25` ("the advance of each code point of text"), as the base class counts them (`./libngui/libngui/text/text_system.cpp:119`).
    - Feasible path: `TextSystem::truncate("50\xB0C", width, ...)` → `do_truncate` (`:577-598`): 4 escapements for 3 code points; the guard at `truncate_string.cpp:212` passes; the advance of `C` is never counted.
    - Triggering condition & premises: edge case, malformed UTF-8 such as Latin-1 file names. No out-of-bounds read (the HarfBuzz count is never smaller).
    - Coverage: `FontTextSystemTest.TruncationUsesTheCharactersAdvances` (`./libngui/tests/text/font_text_system_test.cpp:128`) is ASCII only; the fuzz checks run on valid UTF-8 only (`text.fuzz.cpp:183-187`).
    - Evidence status: static argument
    - Impact: truncated text that overruns its box, or is cut too early.
  - Fix strategy: make one escapement per code point start as `code_point_starts()` counts them.

- [x] 15. [./libngui/libngui/text/font_text_system_shaping.cpp:225] {Low} {Confidence: medium} {Runtime defect} {performance}
  - **Fixed:** PR #484: a layout keeps the analysis of the paragraph it lays out (`TextSystem::order_paragraph()`), so nothing is compared per line. Measured, a right-to-left paragraph of 640 KB at a width of 200: 420 ms before, 176 ms after; up to 80 KB no difference. Test `TextLayoutTest.ALongRightToLeftParagraphIsOrderedOnce`.
  - **Symptom → cause:** the per-thread BiDi cache compares the whole paragraph byte by byte, twice per line (`holds()` in `visual_runs`, `:539`, and again in `of()`, `:229-231`). A wrapped paragraph of n bytes and k lines therefore still costs Θ(n·k) comparison work. The cache comment (`:215-221`) names exactly this quadratic growth as what it avoids.
    - Violated contract/invariant: the stated purpose at `:215-221`.
    - Feasible path: a long right-to-left paragraph wrapped at a narrow width → the layout asks `visual_runs` per line (`./libngui/libngui/text/text_layout.cpp`, per-line calls) → two full `std::string` comparisons per line.
    - Triggering condition & premises: long wrapped RTL paragraphs. The constant factor (a memcmp) is small compared with a new analysis, and nothing was measured.
    - Coverage: `BidiTest.ParagraphsAskedAboutInTurnsKeepTheirOwnOrder` (`./libngui/tests/text/bidi_test.cpp:489`) asserts the order of alternating paragraphs, and `ALongLeftToRightParagraphIsOrderedOnce` (`./libngui/tests/api/text_layout_test.cpp:356`) bounds the left-to-right case. No benchmark or test found within the searched scope for the right-to-left comparison volume (`./libngui/tests/text/`, `./bench/`; grep `visual_runs|long.*paragraph`).
    - Evidence status: static argument (A7, verified; re-rated from High because the residual cost is a comparison, not an analysis)
    - Impact: layout time quadratic in paragraph length, with a small constant.
  - Fix strategy: identify the analyzed paragraph per layout pass (a version or an owned handle), not by its bytes.

- [x] 16. [./libngui/libngui/platform/sdl3/x11_drag_source.cpp:234] {Low} {Confidence: medium} {Runtime defect} {resources}
  - **Symptom → cause:** `end_drag()` drops the running drag, including its INCR transfers, without undoing `select_property_changes()` on the foreign requestor windows (`:79-88`, `:402-407`). The only deselect runs when a transfer completes (`./libngui/libngui/platform/sdl3/x11_drag_drop.cpp:65-72`).
    - Violated contract/invariant: the transfer bookkeeping undoes the mask it added (`x11_drag_drop.cpp:59-71`).
    - Feasible path: a target requests more than 256 KiB (INCR) → before the last piece, a new drag (`:434-439`), the source window closing (`x11_drag_drop.cpp:141-145`) or an early XdndFinished → `end_drag`.
    - Triggering condition & premises: an INCR transfer aborted mid-way.
    - Coverage: `SdlX11DragSourceTest.DragsGoToOtherPrograms` (`./libngui/tests/sdl3/sdl_x11_drag_source_test.cpp:247`) covers the complete transfer only.
    - Evidence status: static argument
    - Impact: the remote transfer stalls, and the foreign window's property events keep waking the event loop.
  - Fix strategy: deselect every transfer marked `selected` in `end_drag()`.

- [x] 17. [./libngui/libngui/platform/sdl3/x11_drop_target.cpp:100] {Low} {Confidence: high} {Runtime defect} {error handling}
  - **Symptom → cause:** `finish()` reports a successful copy to the source (`any ? 1 : 0`, `:104-105`) even when `SDL_PushEvent` refused the drop event (`:100-103`; the payload is then freed by its `unique_ptr`).
    - Violated contract/invariant: the comment at `:91` ("the data in SDL's queue, the source told"); SDL documents that the push may fail (`SDL_events.h`, `SDL_PushEvent`).
    - Feasible path: an X11 drop with data → the SDL queue is full or a filter drops the event → XdndFinished(accepted, copy) → the view gets nothing.
    - Triggering condition & premises: a full queue (SDL's limit) or an event filter.
    - Coverage: `SdlX11DragDropTest.AWindowTakesDropsWithAllTheirData` (`./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:308`) covers a successful push. No test found within the searched scope for a refused event (grep `PushEvent|SDL_SetEventFilter|full.*queue`).
    - Evidence status: static argument (A13, verified; re-rated from Medium because the trigger is a full SDL queue)
    - Impact: the source believes a copy happened that the user never got.
  - Fix strategy: report acceptance only after the push succeeded.

- [x] 18. [./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:151] {Low} {Confidence: high} {Runtime defect} {correctness}
  - **Symptom → cause:** `is_text_mime_type()` takes every type that starts with `text/plain` as plain text (`mime.starts_with("text/plain")`), which is meant for parameters like `;charset=utf-8`. A distinct type such as `text/plain-patch` is served as `text/plain` (`serve`, `:164-167`), and skipped when the clipboard is read (`:361-363`). `mime_of()` in `./libngui/libngui/platform/sdl3/x11_drop_target.cpp:63` merges the same names for drops.
    - Violated contract/invariant: data per MIME type (`./libngui/libngui/platform/extension/platform.hpp:408`).
    - Feasible path: `set_clipboard` with `text/plain` and `text/plain-x` of different bytes → a request for the second yields the first.
    - Triggering condition & premises: a custom type that begins with `text/plain`.
    - Coverage: `SdlPlatformTest.TheSystemClipboardIsSdls` (`./libngui/tests/sdl3/sdl_platform_test.cpp:335`) covers text and further types. No test found within the searched scope for a subtype with the prefix (grep `text/plain[-+.]|text/plain;charset`).
    - Evidence status: static argument (A12, verified; re-rated from Medium, rare type names)
    - Impact: wrong bytes or a lost format.
  - Fix strategy: compare the media type up to the parameter separator exactly.

- [x] 19. [./libngui/libngui/platform/sdl3/private/sdl_window_state.hpp:43] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - Locations: the lock-rule comment at `:43-46` lists `native` and `x11_drops` as "set before register_window() … any thread may read it without the lock". `x11_drops` no longer exists; `a8bb99b0` replaced it with `system_drops`, which `:123-129` puts under the lock. `native.size` and `native.scale` are rewritten on every move (`./libngui/libngui/platform/sdl3/sdl_native_window.cpp:94-95`).
  - Mechanism: a new reader that follows the comment would race with `update_geometry` (UB). Today all readers lock or run on the main thread.
  - Evidence status: static argument
  - Impact: maintainability; a likely future data race.
  - Fix strategy: correct the list (drop `x11_drops`; say which parts of `native` are fixed and which the main thread writes).

- [x] 20. [./libngui/CMakeLists.txt:908] {Low} {Confidence: high} {Coverage gap} {build & portability}
  - Risk path: the configuration "Linux without Xlib or D-Bus headers", which compiles `null_drag_drop.cpp`, `null_stacking.cpp` (`:907-909`), `null_notifications.cpp` and `null_accent.cpp` (`:946-948`).
  - Search scope: `.github/workflows/*.yml` (every Linux job installs `libx11-dev`; grep `null_|libx11|dbus`), and the commit messages of `75c1a102`, `259350ad` and `a8bb99b0`, which state that these files are compiled in no CI job.
  - Result: no CI job builds or tidies these files. Their signatures match the interfaces today, by reading only.
  - Evidence status: static argument
  - Impact: build breakage in an unbuilt configuration goes unnoticed.
  - Fix strategy: build one configuration without Xlib and D-Bus in CI, or compile the null files in an existing job.

### ❔ Open questions

- [x] 21. [./libngui/libngui/message.cpp:271] {Potential: High} {Confidence: low} {Open question} {error handling}
  - **Decided (2026-12-22, PR #482):** allocation failure ends the program and is no state to recover from: ADR-151, `./CONVENTION.md` rule 2. No code change.
  - Missing premise: the project's position on `std::bad_alloc`. Three operations change state before the allocation that completes them:
    - `send_reply` marks the token answered (`:271`) before it builds the answer (`:273-277`), so a synchronous sender waits forever if that throws and the handler catches it;
    - `FontTextSystem::add` registers an index (`./libngui/libngui/text/font_text_system.cpp:385-391`) before `styles_.push_back`, leaving an index past the end;
    - `Message::add` inserts the field (`message.cpp:426-436`) before its first item, leaving an empty field that `flatten` writes and `from_flattened` refuses (`message_flatten.cpp:215`).
  - Missing evidence: an ADR or convention that says whether allocation failure ends the program (then nothing to fix) or must leave consistent state. The open question 114 of `DEFECT_ANALYSIS-2026-12-19T20-52-47.md` found none.
  - Potential impact if confirmed: a hanging thread and undefined behavior after a caught allocation failure. These are A5, A6 and A10.
  - Fix strategy: decide the policy once; if allocation failure is recoverable, build the new state completely before publishing it.

- [x] 22. [./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:55] {Potential: Medium} {Confidence: low} {Open question} {error handling}
  - **Decided (2026-12-22, PR #482):** hooks and callbacks of the application do not throw, and every callback that C code calls is `noexcept` (ADR-151): SDL's, Xlib's, AccessKit's, the window procedure, the COM methods and the Cocoa drag operation. `show_file_dialog()` documents it for `done`. The Windows and macOS parts are compiled by the CI only.
  - Missing premise: earlier open question 114, refined. `FileDialogRequest::callback` (`:55-70`) runs under SDL's C frames and calls the extension's `done`. The contract (`./libngui/libngui/platform/extension/platform.hpp:618-623`) does not say whether `done` may throw, so any exception, not only `bad_alloc`, can cross C frames. `frame_hit_test` (`./libngui/libngui/platform/sdl3/sdl_native_window.cpp:155-175`) allocates only under `NGUI_TRACE_FRAME`.
  - Missing evidence: the policy on exceptions at C boundaries.
  - Potential impact if confirmed: `std::terminate`, or UB while unwinding through C.
  - Fix strategy: catch at the boundary or mark the callbacks `noexcept`.

- [x] 23. [./libngui/libngui/message.cpp:287] {Potential: Low} {Confidence: low} {Open question} {error handling}
  - **Decided (2026-12-22, PR #482):** a reply that could not be sent does not count as the answer; `send_reply()` marks the message answered after the delivery and documents it. Test `MessengerTest.AReplyThatCouldNotBeSentMayBeSentAgain` checks what the caller sees; the moment between the check and the sending cannot be made in a test.
  - Missing premise: whether a failed asynchronous `send_reply` counts as answered. The token is consumed at `:271`; when `token->reply_to.send` fails (`:287`), a retry gets `invalid_argument`. The doc at `message.hpp:230-237` is silent.
  - Missing evidence: an intended-behavior statement.
  - Potential impact if confirmed: a reply that can never be delivered.
  - Fix strategy: consume the token only after the send succeeded.

- [x] 24. [./libngui/libngui/message_flatten.cpp:473] {Potential: Low} {Confidence: low} {Open question} {persistence & I/O}
  - **Decided (2026-12-22, PR #482):** an alignment outside its enumerators is a programming error: asserted, else `invalid_argument`, and nothing is stored. Test `MessageTest.AnAlignmentOutsideItsEnumeratorsIsRefused`.
  - Missing premise: `flatten()` writes alignment values outside the enumerators (valid values of the `std::int8_t` enums, `./libngui/libngui/interface_defs.hpp:42,51`), and `read_alignment` refuses them (`:473-479`), although `unflatten` takes bytes "as flatten() gives them" (`message.hpp:1617`).
  - Missing evidence: which side the contract means.
  - Potential impact if confirmed: messages that do not round-trip.

- [x] 25. [./libngui/libngui/message_flatten.cpp:125] {Potential: Medium} {Confidence: low} {Open question} {robustness}
  - **Decided (2026-12-22, PR #482):** no further limit. Who has the token is trusted; `./libngui/libngui/remote/remote_control.hpp` says so, and that a frame of many small items takes a multiple of its size in memory.
  - Missing premise: the trust model and memory budget for authenticated remote peers.
    - A 16 MiB frame of one-byte items expands to roughly 0.7 to 1 GB in memory (estimate, about 40 B per `Item`, not measured).
    - The duplicate-name check uses `std::unordered_set<std::string_view>` with libstdc++'s fixed-seed hash, which crafted names could make quadratic.
  - Missing evidence: a stated budget, and a measurement.
  - Potential impact if confirmed: memory exhaustion or a stalled looper from a token holder.

- [x] 26. [./libngui/libngui/widgets/scroll_bar.cpp:587] {Potential: Medium} {Confidence: low} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, PR #482):** `value_changed()` may remove and destroy the bar (not its target). `mouse_down()`, `value_changed()` and the repeat watch the bar. Test `WidgetHookTest.AScrollBarMayEndInValueChanged`.
  - Missing premise: whether `ScrollBar::value_changed()` may destroy the bar. `mouse_down` calls `set_value()` (hook last at `:735`) and then uses the bar (`:587-600`). The hook's doc (`scroll_bar.hpp:161-164`) is silent, whereas the spinner's grants it (`abstract_spinner.hpp:118-123`).
  - Missing evidence: a decision whether widget hooks inherit the ADR-150 promise.
  - Potential impact if confirmed: use-after-free.

- [x] 27. [./libngui/libngui/widgets/scroll_bar.cpp:479] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** intended: the wheel and assistive technology scroll in an inactive window too; documented at `ScrollBar`. Test `ScrollBarTest.TheWheelScrollsInAnInactiveWindowToo`.
  - Missing premise: whether the wheel should move a bar of an inactive window. `mouse_down` checks `enabled` (`:526`), and the wheel (`:479-497`) and the accessibility action do not. `scroll_bar.hpp:148` documents inactivity at `window_activated()`. The test name `TheWheelScrollsAndAnInactiveBarIgnoresTheMouse` limits the assertion to clicks.
  - Missing evidence: the intended behavior. Many desktops scroll inactive windows on purpose.
  - Potential impact if confirmed: scrolling in a background window (A18).

- [x] 28. [./libngui/libngui/widgets/abstract_spinner_parts.cpp:244] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** a window that becomes inactive ends the press. Test `SpinnerTest.AnInactiveWindowEndsThePressAndADisabledSpinnerTakesNoKeys`.
  - Missing premise: a held spinner button has no `window_activated` override, so the repeat runs until a release arrives, which is "up to the platform". ScrollBar settled the same question by ending the press (`scroll_bar.cpp:701-709`).
  - Missing evidence: the platform's release delivery after deactivation.
  - Potential impact if confirmed: a value that keeps stepping in a background window.

- [x] 29. [./libngui/libngui/widgets/abstract_spinner_parts.cpp:385] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** a disabled spinner does not step by the keys (marked `NewGUI:`). Same test as 28.
  - Missing premise: whether the keyboard should step a disabled spinner. `Field::key_down` steps on Up and Down without an enabled check (`:385-409`), and a disabled spinner keeps its focus (`./libngui/libngui/widgets/control.cpp:135-154`). Haiku behaves the same.
  - Missing evidence: the intended behavior.
  - Potential impact if confirmed: messages from a disabled control.

- [x] 30. [./libngui/libngui/widgets/abstract_spinner_parts.cpp:301] {Potential: Low} {Confidence: low} {Open question} {undefined behavior}
  - **Decided (2026-12-22, PR #482):** the parity is computed in floating point, so no conversion can overflow.
  - Missing premise: whether a button of about 2^31 px or more is drawn. `static_cast<int>(rect.width() - 1) % 2` (`:301`, `:304`) is UB out of range, and view sizes are limited only to finite values (`./libngui/libngui/view_geometry.cpp:90-100`).
  - Missing evidence: a run with such a frame, under clang's `float-cast-overflow`.
  - Potential impact if confirmed: UB (in practice a parity off by one pixel).

- [x] 31. [./libngui/libngui/platform/sdl3/sdl_platform.cpp:434] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** reproduced on Xvfb without a compositing manager: after another window had covered it, all 20,000 pixels compared of a GPU window were wrong; a CPU window was right. Fixed: the window shows its last frame again when it is exposed (`show_gpu_frame_again()`). Test `SdlX11WindowTest.AGpuWindowShowsItsFrameAgainWhenUncovered`.
  - Missing premise: whether uncovered GL default framebuffers lose their content. `show_frames_again()` re-shows only CPU frames (`:434-458`), and `SDL_EVENT_WINDOW_EXPOSED` is not translated.
  - Missing evidence: a run with the opt-in GPU renderer on non-composited X11.
  - Potential impact if confirmed: garbage in uncovered parts of a static GPU window.

- [x] 32. [./libngui/libngui/platform/sdl3/private/sdl_platform_state.hpp:246] {Potential: Low} {Confidence: low} {Open question} {undefined behavior}
  - **Decided (2026-12-22, PR #482):** the platform keeps the hot spot within the image; NaN and infinity count as 0. Test `SdlX11PlatformTest.AnImagesHotSpotIsKeptWithinIt`.
  - Missing premise: whether extension callers must validate `CursorImage::hotspot`. `static_cast<int>(image.hotspot.x)` (`:246-247`) is UB for NaN or out-of-range values. `Cursor` clamps (`./libngui/libngui/cursor.cpp:68-75`), but a direct `extension::Platform::set_cursor()` does not.
  - Missing evidence: the contract of `CursorImage` (`platform.hpp:413-418`).
  - Potential impact if confirmed: UB.

- [x] 33. [./libngui/libngui/platform/sdl3/dbus_notifications.cpp:136] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Decided (2026-12-22, PR #482):** the thread waits for an answer in small steps: at most 5 s for a call and 0.5 s in all once the platform ends; what was taken before the end is still sent. With 100 notifications waiting, `show_notification()` fails with `timed_out`. Test `DbusNotificationsTest.AServerThatDoesNotAnswerHoldsUpNothing`.
  - Missing premise: whether a hung (not absent) notification server is supported. `run()` checks `stop` once per pass and sends every queued entry with a 5 s blocking call (`:136-145`); `~DbusNotifications` joins (`:370-372`); `show()` queues without a limit (`:383`).
  - Missing evidence: a bound on shutdown time.
  - Potential impact if confirmed: exit delayed by N × 5 s, and a growing queue.

- [x] 34. [./libngui/libngui/platform/sdl3/cocoa_drag_drop.mm:242] {Potential: Medium} {Confidence: low} {Open question} {robustness}
  - **Decided (2026-12-22, PR #482):** the method is put into the class of the window itself (`class_replaceMethod()`), not into a class above it. Compiled and tested by the CI only.
  - Missing premise: `class_replaceMethod(object_getClass(ns_window), ...)` uses the dynamic class. If the first window were KVO-swizzled, the method would land on the swizzle subclass. A second swizzled window would then store NewGUI's own method as `sdl_perform()`, and drops on unregistered windows would recurse (`:154-159`).
  - Missing evidence: any observer that swizzles SDL's NSWindow before `accept_cocoa_drops()`. None was found in the repo.
  - Potential impact if confirmed: a crash on drops into popups.

- [x] 35. [./libngui/libngui/platform/sdl3/ole_drag_drop.cpp:293] {Potential: Low} {Confidence: low} {Open question} {persistence & I/O}
  - **Decided (2026-12-22, PR #482):** a known limit, documented at the code.
  - Missing premise: a drag source whose HGLOBAL is larger than its payload. `items_of()` copies `GlobalSize()` bytes for binary types (`:293`), and only text is trimmed.
  - Missing evidence: such a source.
  - Potential impact if confirmed: trailing bytes in dropped binary data.

- [x] 36. [./libngui/libngui/text/font_text_system.cpp:249] {Potential: Medium} {Confidence: low} {Open question} {performance}
  - **Decided (2026-12-22, PR #482):** measured, no change: with 506 font files under fontconfig a missing character costs about 0.36 ms the first time (300 different CJK characters: 110 ms) and nothing afterwards. A cache by script would change which font a character gets.
  - Missing premise: earlier open question 94, still open. There is one `FontSource::fallback()` per distinct (primary font, missing code point), keyed by `std::pair(primary.file.id, code_point)` (`:249-285`, `:290-321`). Fallback fonts already loaded are not tried first. With fontconfig, each question is a full `FcFontSort` under the source's lock (`./libngui/libngui/text/fontconfig_source.cpp:187`, `:218-220`), so window threads serialize on it.
  - Missing evidence: a measurement with CJK or other non-Noto scripts.
  - Potential impact if confirmed: a long first layout.

- [x] 37. [./libngui/libngui/platform/sdl3/x11_drop_target.cpp:223] {Potential: Low} {Confidence: low} {Open question} {robustness}
  - **Decided (2026-12-22, PR #482):** a source or target that is silent for 30 s is given up, a target that has taken the drop after 300 s, as it may ask its user first. Test `SdlX11SilentPeersTest.ADropOrDragNobodyAnswersEnds`.
  - Missing premise: earlier open question 115, still open: there is no XDND time limit.
    - Leaves are ignored while requests are pending (`:223-225`), and `request_next` and `piece_of` wait without a limit (`:125-135`, `:348-393`).
    - On the source side, a released drag with a position in flight waits only for XdndStatus (`./libngui/libngui/platform/sdl3/x11_drag_source.cpp:316-319`, `:345-347`).
  - Missing evidence: the required feedback while a drop is pending.
  - Potential impact if confirmed: stale drop feedback, retained data and selection ownership.

- [x] 38. [./libngui/libngui/platform/sdl3/x11_drag_source.cpp:159] {Potential: Low} {Confidence: low} {Open question} {performance}
  - **Decided (2026-12-22, PR #482):** measured, no change: a round trip takes 9 µs on a local server (Xvfb), and a movement needs 9 to 15 of them by the code, so about 0.1 ms. Over a network connection it is slower; that is accepted.
  - Missing premise: the cost on remote displays. Every motion, release and XI2 event during a drag runs `track()` without coalescing: `XQueryPointer`, error traps with an `XSync` in constructor, check and destructor (`./libngui/libngui/platform/sdl3/private/x11_drag_drop_state.hpp:237-261`), and up to 16 × (`XTranslateCoordinates` + `XGetWindowProperty`). That is roughly 10 to 20 round trips per event.
  - Missing evidence: a measurement over `ssh -X`.
  - Potential impact if confirmed: drag lag.

- [x] 39. [./libngui/libngui/platform/sdl3/x11_drag_source.cpp:136] {Potential: Low} {Confidence: low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** a known limit, documented at `target_at()`: XdndProxy is not followed. The entry of finding 21 in `DEFECT_ANALYSIS-2026-12-19T20-52-47.md` is corrected.
  - Missing premise: whether targets that delegate through `XdndProxy` must be supported. `target_at` and `aware_of` (`:136-185`) never follow a proxy. The record of finding 21 in `DEFECT_ANALYSIS-2026-12-19T20-52-47.md` mentions XdndProxy reading that does not exist (`git log -S"XdndProxy"` hits only the report).
  - Missing evidence: a requirement.
  - Potential impact if confirmed: no drops onto proxy targets; an inaccurate earlier record.

- [x] 40. [./libngui/libngui/platform/sdl3/private/x11_drag_drop_state.hpp] {Potential: Low} {Confidence: low} {Open question} {lifetime & memory}
  - **Decided (2026-12-22, PR #482):** no change: the contract requires the windows to be gone before the platform ends, and each window takes its entry out.
  - Missing premise: whether a platform can be destroyed and a new one created while windows of the first still exist. `drop_targets()` and `running_drag()` keep raw `Display*`/`SDL_Window*` keyed by XIDs and are not reset in `~SdlPlatform` (`./libngui/libngui/platform/sdl3/sdl_platform.cpp:160-164`), so reused XIDs could match stale entries.
  - Missing evidence: a path that destroys the platform before its windows (`./libngui/libngui/platform/sdl_platform.hpp:66-70` requires the opposite).
  - Potential impact if confirmed: stale state in tests that restart the platform.

## 6. Systemic patterns

1. **An object or handle used after a call that may have destroyed it.** 5 confirmed findings (1-5) and 1 open question (26). Counting basis:
   - in scope: 1 of about 24 main-thread tasks in `sdl_window.cpp`/`sdl_gpu.cpp`/`sdl_platform_services.cpp` (grep `run_on_main`/`queue(`);
   - 2 templates × 3 owners for the layout items (grep `parent_gone()`);
   - 2 of 3 `invalidate_layout();` calls in scope that continue (`scroll_bar.cpp:899`, `abstract_spinner.cpp:177`; `:375` is last);
   - 1 of about 25 `Message` mutators that read a parameter after a mutation;
   - 2 hook-raising geometry calls in `update_frame`.

   Outside the scope, `TextField` and `MenuField` repeat the sequence of finding 3 (`move_to`, then `bounds()`, `resize_to`; `./libngui/libngui/widgets/text_field.cpp:626-629`, `./libngui/libngui/widgets/menu_field.cpp:712-715`). Whether their frame hooks are on was not traced, so they are no findings here. `grep -c 'invalidate_layout();'` over `./libngui/libngui/widgets/*.cpp` gives 48 call sites. They were not reviewed.
2. **Peer replies not bound to their request** (X11): 2 sites (`x11_drag_drop.cpp:121-131`, `:41-46`); finding 6.
3. **Step entry points without an enabled check:**
   - spinner: 2 of 4 entry points (repeat `:248`, keyboard `:385-409`; finding 7, open question 29);
   - ScrollBar: wheel and accessibility, 2 of 3 (open question 27).
4. **Press state not ended with the window's lifecycle.** ScrollBar ends it on detach and on deactivation. The spinner button ends neither (finding 10, open question 28): 2 of 4 cases missing.
5. **State published before the allocation that completes it:** 3 sites (open question 21).
6. **C callback entry points without a catch:** 4 in the T8 scope (`FileDialogRequest::callback`, `frame_hit_test`, `ClipboardOffer::serve`/`cleanup`), 2 of which can throw (open question 22).
7. **Unchecked float→int casts:** 4 sites (`abstract_spinner_parts.cpp:301`, `:304`; `sdl_platform_state.hpp:246-247`; `sdl_native_window.cpp:234-237`, which is bounded by the window frame). Counting basis: grep `static_cast<int>(` in the scope files with a float operand.
8. **Several notions of "code point" on the text path:** 4 (`decoded_code_points` `font_text_system_shaping.cpp:52`, `for_unibreak` `:270`, `Chars` `truncate_string.cpp:41`, `code_point_starts` `text_system.cpp:85`). Finding 14 is one mismatch; the libunibreak pair agrees.
9. **Recursion over nested messages without a depth limit:** 5 functions (`write` `message_flatten.cpp:372`, `same_item` `message.cpp:162`, `has_same_data` `:761`, `to_string` `message_text.cpp:59`, the destructor chain), against 1 bounded reader (64 levels). The application chooses the depth, so this is a design note, not a finding.
10. **The MIME type decided by a common prefix:** 2 separate classifiers, one for the clipboard (`./libngui/libngui/platform/sdl3/sdl_platform_services.cpp:151`) and one for XDND (`./libngui/libngui/platform/sdl3/x11_drop_target.cpp:63`); finding 18.
11. **Incomplete cleanup when a transfer is switched or ended:** 3 lifetime boundaries.
    - Requests of an abandoned drop: `./libngui/libngui/platform/sdl3/x11_drop_target.cpp:169`, finding 6.
    - Foreign requestor windows: `./libngui/libngui/platform/sdl3/x11_drag_source.cpp:248`, finding 16.
    - Drop payloads still queued at shutdown: `./libngui/libngui/platform/sdl3/sdl_platform.cpp:163`. This one is documented as known in `./libngui/libngui/platform/sdl3/private/drop_payload.hpp:20-21` and is no finding (A15).
