# Code & Defect Analysis: NewGUI / libngui – T10 and T11 (functional and unit tests)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git`
   - **Commit (full object ID, SHA-1 object format):** `34cd8344869a81cb5f0546963c3af7533999fc49`
   - **Reference (branch/tag):** `refs/heads/main` / no tag on the commit
   - **Working tree:** within the scope clean (`git diff --stat HEAD` over the 58 files of section 4 is empty). Untracked, outside the scope: `./large-file-refactoring-plan.md` (the input of this analysis, SHA-256 `fc54522e8c30f3f530e03f598d20f723d775ed534d2e95595e17bff734dfda64`), `./docs/showcase-agent-prompt.md` and `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` (another analysis, read-only). No archived snapshot was made: the analyzed code is reconstructable from the commit; the plan file is not.
2. Scope of the analysis
   - **Included:** the files of themes T10 and T11 of `./large-file-refactoring-plan.md:363-409` as they are after the splits (commits `6c497ffc` to `55b8aef8`): the 12 functional test files of T10 and the 5 unit test files of T11, the files split off them, and the helper headers made for them; 58 files, 35,089 lines, listed in section 4. The production code that these tests exercise was read where a test path led there (named per finding).
   - **Excluded:** all other test files, the library itself as an analysis subject, generated and third-party code (`./build/`, `./vcpkg_installed/`, `./vcpkg-ports/`), the snapshot references in `./libngui/tests/snapshots/` (consulted as evidence only).
   - **Test-scope variant:** (a) – test code is the analysis subject; the test-specific heuristics of Phase 2 apply. Production defects are reported only where a test path established one (none was).
3. Analysis environment & tools
   - **Target environment:** x86_64 Linux (glibc 2.39), GCC 13.3.0 with libstdc++ 13 (`__GLIBCXX__=20240904`), `-std=c++23`. CI additionally builds with GCC 14, Clang 19 and 20 (`./.github/workflows/build.yml:123-126`), MSVC 2022 and Apple Clang; those were not analyzed separately.
   - **Build system:** CMake 4.5.1, Ninja 1.11.1, vcpkg (triplet `x64-linux`), GoogleTest 1.18.0 (`./build/ci/vcpkg_installed/x64-linux/share/gtest/vcpkg.spdx.json`).
   - **Analyzed build configuration:** preset `ci`, `Release`: `-O3 -DNDEBUG -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Werror`, exceptions and RTTI on, no sanitizers, no `-ffast-math`, no `-fwrapv`/`-fno-strict-aliasing`, no `_GLIBCXX_ASSERTIONS`; taken from `./build/ci/compile_commands.json` (entries of `view_hook_test.cpp` and `menu_bar.test.cpp`). Further CI configurations that run these tests: `asan` (Debug, `-fsanitize=address,undefined`, `./CMakePresets.json:137-148`) and `skia` (RelWithDebInfo; the only one with the SDL3/X11 tests).
   - **Analysis tools used:** manual static review (seven parallel readers, one per file group, each finding of Medium checked again against the code by the author), Python scripts over the sources (test-name comparison against `ab05326f`, rationale blocks, pattern counts), Pillow for pixel counts of snapshot references, `md5sum`, `gh api` for the log of CI job 156813835698. No build, no test run, no sanitizer run in this analysis.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-13-29.md` (local time Europe/Berlin)
   - **Scope root (relative to the workdir):** `./libngui/` (test files in `./libngui/tests/` and `./libngui/libngui/**/*.test.cpp`)
   - **Path convention for finding locations:** `./<path relative to the workdir>:<line>`

## 1. Executive summary

The splits of T10 and T11 are mechanically sound. All 482 tests of `ab05326f` are still there, and 5 were added since. No suite and test name repeats within an executable. Every test opens with its rationale block. The new helper headers hold only `inline` code without shared state. All four `TextSkiaTest` files are in the group's file list, and the 67 snapshot names of the tests match the references exactly. No runtime defect of the library was established along the test paths. The findings concern the evidential value of the tests: places where a test stays green although the behavior it names is broken.

Four clusters stand out:

- **Snapshots that cannot see what they claim to guard.** `Tolerance::text()` counts its 3 % over the whole canvas, not over the text's bounding box as specification 21.2 says, so a whole line of Arabic text may vanish and `RightToLeftTextMatchesItsSnapshot` stays green (1). The dark references of `ScrollingMenuMatchesItsSnapshot` are byte-identical to the light ones, because `Application::run()` sets the light palette over the test's scheme (2).
- **The X11 drag and drop tests.** One assertion cannot fail (4), one can read the result of the previous drop (5), and one negative test has no positive control (6). The CI step that exists to run them counts a skipped test as passed (7). The parser of foreign XDND data runs neither under ASan nor under a fuzz target (11).
- **Error paths read through `.error()` without a fatal guard.** About 94 lines in 9 files (pattern P1). A concrete case shows a regression turning green by reading the value as an `ErrorCode` (3).
- **Single tests whose central claim is not observable.** The password copy is checked before the key was handled (8). A removed column is kept alive by the test itself, so ASan cannot see a use after removal (9). `load_state()` re-sorting is never proven (10). About 20 smaller claims are covered only by a tautology or an inequality, or not asserted at all (12-26).

Failure paths are fragile: global defaults are set by hand, and threads are left joinable across `ASSERT_*`. Because `gtest_discover_tests` runs one test per process under ctest, this does not reach other tests in CI; it does when the binaries are run directly.

**Test verdict (variant a).**

1. *Reliability as a safety net:* high for the single-threaded API tests (exact values, `ManualClock`, mutation-sensitive hook tests). The `ci` preset runs them in Release with `NDEBUG`, and `asan` runs them in Debug under ASan+UBSan, so both branches of the death tests run. The weak spots are the snapshot comparisons (1, 2) and the X11 tests. The X11 tests run only without sanitizers, depend on timing, and can pass with every test skipped (4-7, 11). The error-path checks (P1) can turn green by accident in the shipped `-O3` build, and neither sanitizer instruments that.
2. *Usage & coverage:* the pyramid is unit-heavy and deterministic. Synchronization goes through injected clocks, `wait_for_idle()` and round-trip replies, not through sleeps, apart from the X11 harness. The score-3/4 spots (X11 drop target and source, scrolling menu, column removal, `load_state`) are exactly those with the gaps above.
3. *Most significant gaps:*
   - snapshot tolerance over the whole canvas (1);
   - a dark variant that is really light (2);
   - green-by-accident `.error()` reads (3, P1);
   - a vacuous X11 assertion and a stale X11 result (4, 5);
   - skipped tests counted as passed in the X11 step (7);
   - an unsynchronized password-copy check (8);
   - test-held objects that hide use-after-remove from ASan (9).

## 2. Scope & methodology

- **Analyzed:** the 58 files of section 4, all read completely (depth `full`). Production code was read per finding, mainly `./libngui/libngui/widgets/{menu_tracker,column_list_view*,list_view*,text_view*,scroll_bar,abstract_spinner_parts,spinner}.cpp`, `./libngui/libngui/{window_drag,message_flatten,application}.cpp`, `./libngui/libngui/look/{decorator,haiku_decorator,be_decorator}.cpp`, `./libngui/libngui/remote/{recording,local_socket}.cpp`, `./libngui/libngui/test/{image_compare,snapshot}.cpp`, `./libngui/libngui/platform/sdl3/sdl_events.cpp`.
- **Not analyzed:** the other functional and unit tests, fuzz targets, the library outside the paths named, MSVC/macOS-only branches of the tests.
- **Split check (scripted):** test names of the 18 originals at `ab05326f` (including `window_popup_test.cpp`) against the 47 test sources now: 482 before, 487 after. None is missing. The 5 added tests are later additions with their own commits (`TextViewTest.APasteOverASelectionLaysTheTextOutOnce`, `TextViewTest.EnterWithAutoindentLaysTheTextOutOnce`, two `ViewHookTest`, one `WindowPopupTest`). No `Suite.Name` repeats within an executable. All tests have the three-part rationale block (TEST-7).
- **Detected stack:** GoogleTest 1.18 with `gtest_discover_tests` (one process per test under ctest, `./libngui/tests/CMakeLists.txt:123`, `./libngui/CMakeLists.txt:1177`). The test kit is `ngui::testkit` (`Driver`, `ManualClock`, snapshot macros). Windows run as loopers on threads of their own (`std::thread`), so a test talks to them through `Messenger` round trips. Error model: `std::expected<T, ngui::Error>`, with exceptions on. Remote tests use real AF_UNIX sockets. The X11 tests run against Xvfb with XTest.
- **Static and dynamic analysis in CI:** warnings with `-Werror` and clang-tidy (`tidy` preset) are configured. ASan+UBSan (`asan` preset) are configured and demonstrably executed: run 50798667252 at `92a5135e`, which contains all T10/T11 commits, ended "Preset asan (gcc-13): success". The SDL3 groups are not part of the sanitizer builds (`./libngui/tests/CMakeLists.txt:110-113`). TSan is not configured. The X11 tests were demonstrably executed in the same run (job 156813835698, step "Test drag & drop, frames and colors on X11"): 26 tests "Passed", none skipped. Fuzzing: 38 targets exist, none for the X11 drop parser.
- **Local verification:** none. No build, test or sanitizer run was made (Phase 3 needs a go-ahead). Pixel counts and hashes of snapshot references were measured read-only.
- **Prior decisions respected:** the classification of test sleeps (CODE_STYLE-2026-12-20, finding 35, PR #475: poll loops with a deadline, XTest pacing, intended slow work and quiet periods stay). Sleeps of those classes are not reported again.
- **Limitations:** findings of Low were checked by the reader of their file group and spot-checked, not all re-verified by the author. Platform branches for Windows and macOS were not examined.

## 3. Statistics

| Finding type | Critical | High | Medium | Low | Total |
|---|---:|---:|---:|---:|---:|
| Test defect | 0 | 0 | 10 | 17 | 27 |
| Coverage gap | 0 | 0 | 1 | 1 | 2 |
| Maintainability risk | 0 | 0 | 0 | 5 | 5 |
| Runtime defect | 0 | 0 | 0 | 0 | 0 |
| **Total** | 0 | 0 | 11 | 23 | 34 |

Open questions: 7 (not counted above). Systemic patterns: 7.

## 4. File-ranking table

Score = weight as a safety proof and likelihood of a test defect (1-5). Depth achieved: `full` for all.

| File | Score | Rationale | Depth |
|---|---:|---|---|
| `./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp` | 4 | Foreign XDND data, real X server, threads, timing; findings 4, 5, 28 | full |
| `./libngui/tests/sdl3/sdl_x11_drag_source_test.cpp` | 4 | Drag source against a real X client; negative test without control (6) | full |
| `./libngui/tests/skia/text_skia_containers_test.cpp` | 4 | Thread racing the test, dark variant rendered light (2, 27) | full |
| `./libngui/tests/api/text_view_test.cpp` | 4 | Password and clipboard paths, unsynchronized check (8) | full |
| `./libngui/tests/sdl3/x11_peer.hpp` | 3 | Polling harness with deadlines, X11 resources | full |
| `./libngui/tests/skia/record_tree.hpp` | 3 | Test-only copy of `View::record_tree` behind 28 snapshots (30) | full |
| `./libngui/tests/skia/text_skia_test.cpp` | 3 | Only BiDi/fallback snapshot; tolerance (1) | full |
| `./libngui/tests/skia/text_skia_controls_test.cpp` | 3 | 13 snapshot-only tests | full |
| `./libngui/tests/skia/text_skia_views_test.cpp` | 3 | Alert with a live looper on failure paths | full |
| `./libngui/tests/api/column_list_view_input_test.cpp` | 3 | Press, resize and removal paths (9, 16) | full |
| `./libngui/tests/api/column_list_view_columns_test.cpp` | 3 | Only tests of `load_state()` (10) | full |
| `./libngui/tests/api/window_test.cpp` | 3 | Threads joinable across `ASSERT_*` (27) | full |
| `./libngui/tests/api/scroll_bar_look_test.cpp` | 3 | Repeat timing and arrows; unobservable claims (14, 18) | full |
| `./libngui/tests/api/abstract_spinner_test.cpp` | 3 | Tautology at the minimum (17) | full |
| `./libngui/tests/api/message_test.cpp` | 3 | 35 unguarded `.error()` (3) | full |
| `./libngui/libngui/remote/recording.test.cpp` | 3 | Frame limits (15), 16 unguarded `.error()` | full |
| `./libngui/libngui/remote/remote_control.test.cpp` | 3 | AF_UNIX sockets, process limits, wall-clock bounds | full |
| `./libngui/libngui/remote/remote_protocol.test.cpp` | 3 | Wall-clock bounds near the production limit (29) | full |
| `./libngui/libngui/widgets/pop_up_menu.test.cpp` | 3 | Real 500 ms click window (12) | full |
| `./libngui/tests/api/text_view_window.hpp` | 3 | Synchronization helper `ask()` used by many tests | full |
| `./libngui/tests/api/column_list_view_test.cpp` | 2 | Exact assertions; weak `next_selected` check | full |
| `./libngui/tests/api/column_list_view_drawing_test.cpp` | 2 | Sound; `is_visible` false case not covered | full |
| `./libngui/tests/api/list_view_test.cpp` | 2 | `deselect_except` notification unchecked | full |
| `./libngui/tests/api/list_view_mouse_test.cpp` | 2 | Proportion unchecked, garbled rationale (34) | full |
| `./libngui/tests/api/text_view_api_test.cpp` | 2 | Weak NE (19) | full |
| `./libngui/tests/api/text_view_limits_test.cpp` | 2 | Exact assertions | full |
| `./libngui/tests/api/text_view_undo_test.cpp` | 2 | Diverged `composition()` (31) | full |
| `./libngui/tests/api/text_view_keys_test.cpp` | 2 | Drop test without control (26) | full |
| `./libngui/tests/api/window_hook_test.cpp` | 2 | One hook not shown to run (25) | full |
| `./libngui/tests/api/window_popup_test.cpp` | 2 | Locked shared state; untimed quit waits | full |
| `./libngui/tests/api/window_events.hpp` | 2 | Plain counters read across threads (OQ 39) | full |
| `./libngui/tests/api/view_hook_test.cpp` | 2 | Single-threaded, mutation-sensitive | full |
| `./libngui/tests/api/scroll_bar_test.cpp` | 2 | Mutation-sensitive | full |
| `./libngui/tests/api/abstract_spinner_settings_test.cpp` | 2 | 9 unguarded `.error()` | full |
| `./libngui/tests/api/message_flatten_test.cpp` | 2 | Byte offsets correct; depth boundary (21) | full |
| `./libngui/libngui/widgets/menu.test.cpp` | 2 | One weak substring check (22) | full |
| `./libngui/libngui/widgets/menu_bar.test.cpp` | 2 | Deterministic; unasserted rationale claims (23) | full |
| `./libngui/libngui/widgets/menu_field.test.cpp` | 2 | Clock left dangling on a fatal path (32) | full |
| `./libngui/libngui/look/window_frames.test.cpp` | 2 | Guard invisible (13) | full |
| `./libngui/libngui/remote/recording_files.test.cpp` | 2 | Sound | full |
| `./libngui/libngui/gfx/display_list.test.cpp` | 2 | Fields of 7 operations unchecked (20) | full |
| `./libngui/tests/support/recording_login.hpp` | 2 | PID-named temporary files removed by hand | full |
| `./libngui/tests/support/framed_app.hpp` | 2 | Stale comment (33) | full |
| `./libngui/libngui/look/window_frame_geometry.test.cpp` | 1 | NaN and negative inputs asserted exactly | full |
| `./libngui/libngui/remote/recording_masking.test.cpp` | 1 | Exact per-key assertions | full |
| `./libngui/libngui/gfx/display_list_deserialize.test.cpp` | 1 | Message-specific rejections with positive controls | full |
| `./libngui/tests/api/list_view_selection_test.cpp` | 1 | Strong hook tests | full |
| `./libngui/tests/api/text_view_input_method_test.cpp` | 1 | Exact byte offsets | full |
| `./libngui/tests/api/window_focus_test.cpp` | 1 | Bounded replies | full |
| `./libngui/tests/api/view_test.cpp` | 1 | Single-threaded, exact | full |
| `./libngui/tests/api/column_list_rows.hpp` | 1 | RAII fixture | full |
| `./libngui/tests/api/list_view_items.hpp` | 1 | Trivial | full |
| `./libngui/tests/api/abstract_spinner_looks.hpp` | 1 | Inline recording looks | full |
| `./libngui/tests/api/message_fields.hpp` | 1 | Two constants | full |
| `./libngui/tests/api/text_view_fixed.hpp` | 1 | RAII guard | full |
| `./libngui/tests/api/view_probe.hpp` | 1 | Trivial | full |
| `./libngui/tests/support/menu_items.hpp` | 1 | Inline helpers | full |
| `./libngui/tests/support/remote_directory.hpp` | 1 | Joins after release | full |
| `./libngui/tests/support/display_list_records.hpp` | 1 | Plain fixture | full |

## 5. Findings

**Addendum on the fix status (2026-12-22, PR #478, branch `fix/defect-analysis-2026-12-21`).** Every finding was checked against the code at `e1c9272f`. A ticked entry is fixed in the pull request; an entry without a tick is open. Fixed: 1 to 10, 12 to 31, 33 and 34. Partly fixed: 32. Not fixed: 11 (the X11 parser under AddressSanitizer and a fuzz test need a larger change of the CI). The open questions 35 to 41 are undecided.

**Second addendum (2026-12-22, PR #482).** The maintainer decided the open questions; each carries the decision and what was done. The questions 35 to 41 are all settled. The findings 11 and 32 stay as the first addendum says.

**Third addendum (2026-12-22, PR #483).** Finding 11 is fixed by a fuzz target. Only finding 32 is open, in part.

**Fourth addendum (2026-12-22, PR #484).** Finding 32 is fixed. Nothing in this report is open.

### 🔴 Critical

None.

### 🟠 High

None. No runtime defect was established, so no test conceals an established one.

### 🟡 Medium

- [x] 1. [./libngui/libngui/test/image_compare.cpp:46] {Medium} {Confidence: high} {Test defect} {test quality}
  - The text tolerance is measured over the whole image → whole text lines or controls may disappear within it.
    - Safeguarded behavior: the 34 snapshot calls with `Tolerance::text()` (e.g. `./libngui/tests/skia/text_skia_test.cpp:264-266`) claim to guard text within spec 21.2: "≤ 3 % deviating pixels in the bounding-box area" (`./docs/canvas-core-profile-specification.md:1139`); `./libngui/libngui/test/image_compare.hpp:43` says the tolerance is meant for an image cut to the text's bounding box.
    - Misleading case: `pixel_count` is width × height of the whole canvas (`image_compare.cpp:46`), and `max_channel_difference` is 255. In `TextSkiaTest_RightToLeft.none.skia.1x.png` (240 × 60), the limit is 431 pixels. The Arabic line has 247 ink pixels (more than 3/255 from the background) and the third line 274. At 2x the limit is 1,727 and the Arabic line has 748. If the Arabic fallback font is not found and the line is not drawn, both scales stay green. The readers measured the same for 10 of 66 snapshot names (switches, menu items, the check box row of ViewFonts).
    - Linked finding: none established.
    - Evidence status: static argument plus a pixel count of the references (Pillow, read-only).
    - Impact: concealed defect (lost text, wrong font or state color).
  - Fix strategy: compare text snapshots over the bounding box of the drawn content (or of the text), as 21.2 and the header say, or lower the fraction for whole-canvas comparisons.

- [x] 2. [./libngui/tests/skia/text_skia_containers_test.cpp:668] {Medium} {Confidence: high (colors) / medium (race)} {Test defect} {test quality}
  - `ScrollingMenuMatchesItsSnapshot` renders its dark variants light → the dark references guard the light picture.
    - Safeguarded behavior: the scrolling menu in every look and scheme (rationale of the test; `ScopedLookVariant` sets the scheme).
    - Misleading case: `Application::run()` calls `details::apply_color_scheme()` (`./libngui/libngui/application.cpp:523`), which follows the system scheme and sets the light palette (`:842`). The fake platform reports no scheme. The references `MenuPopupScrolling.<look>.dark` and `.light` are byte-identical in all three looks (md5 `7bfbd29d…` haiku, `9e4b559c…` be, `fd517a14…` flat); the haiku dark image is dominated by (216, 216, 216), while `MenuPopup.haiku.dark` is (28, 28, 28). A dark-scheme regression of the scrollers stays green. And since `running_platform()` is set (`application.cpp:518`) before the scheme is applied (`:523`), and the test proceeds as soon as `current() != nullptr` (test `:680`), a fast test thread can render dark and turn red without a defect. `NGUI_COLOR_SCHEME` in the environment also changes the result.
    - Linked finding: none.
    - Evidence status: static argument plus hashes and color counts of the references.
    - Impact: concealed defect / flaky test.
  - Fix strategy: make the scheme of the variant reach the running application (or let the fake platform report the variant's scheme), then regenerate the six dark references.

- [x] 3. [./libngui/tests/api/message_test.cpp:90] {Medium} {Confidence: medium} {Test defect} {undefined behavior}
  - `.error()` is read without a fatal check that the result holds an error → in the case the line should catch, it is UB and can be green by accident.
    - Safeguarded behavior: `find_int32("value", -1)` is refused with `ErrorCode::out_of_range`.
    - Misleading case: the message holds `value = 1` (`:84`). If `find_int32` regressed to return item 0 for index -1, `.error()` reads the inactive member of the union of `std::expected<std::int32_t, Error>`. The `int32_t` 1 lies little-endian at offset 0, `Error::code` is a `std::uint8_t` at offset 0 (`./libngui/libngui/error.hpp:24,52`), and 1 is `out_of_range` (`error.hpp:26`). The test stays green. The precondition of `error()` is `!has_value()`. The libstdc++ assertion that checks it is off in `ci` (no `_GLIBCXX_ASSERTIONS`), and ASan/UBSan do not instrument inactive union members. For `expected<void, Error>` compared with `invalid_argument` (0), any zero byte matches. Pattern P1 lists all occurrences.
    - Linked finding: none established.
    - Evidence status: static argument (layout of libstdc++ 13 and the enum values).
    - Impact: undefined behavior in the test / concealed defect.
  - Fix strategy: one checked helper (for example an `ASSERT_FALSE(x.has_value())` before every `.error()`, or a matcher that compares the whole `expected` with `std::unexpected(code)`).

- [x] 4. [./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:1019] {Medium} {Confidence: high} {Test defect} {test quality}
  - `EXPECT_FALSE(dropped.has_string("text"))` cannot fail → leftover text of the first drag is not detected.
    - Safeguarded behavior: the second drop carries "no text of the first drag's type" (rationale `:952-954`).
    - Misleading case: the message a view gets never has a string field "text". `Window` builds it from "paths" and MIME data, and text goes in as `add_data("text/plain", TypeCode::mime, …)` (`./libngui/libngui/window_drag.cpp:208-224`). The name "text" exists only in the internal `msg_drop_text` (`./libngui/libngui/platform/sdl3/sdl_events.cpp:373`). If the first drag's `text/plain` leaks into the second, the drop holds the MIME field `text/plain`, and the assertion stays green.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: assert the absence of the MIME field `text/plain` instead.

- [x] 5. [./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:602] {Medium} {Confidence: high} {Test defect} {test quality}
  - The lambda `drop` resets `done` but not `dropped`, and reads `dropped` without checking `done` → the second drop can report the first drop's text.
    - Safeguarded behavior: a drop whose types come inline in XdndEnter, with one entry that is no atom, delivers "hi" (`named`, `:637`).
    - Misleading case: XdndFinished is answered as accepted, but no message reaches the view within the 5 s wait (`:617-620`). The lambda then returns "hi" from the first drop (`:621-626`), and `EXPECT_EQ(named, "hi")` passes.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: clear the received message together with the flag under the lock, and return an empty result when `done` is still false.

- [x] 6. [./libngui/tests/sdl3/sdl_x11_drag_source_test.cpp:463] {Medium} {Confidence: high} {Test defect} {test quality}
  - `AnXdndAwareOfBytesTakesNoDrags` asserts only that nothing arrived → it is green when the drag never starts.
    - Safeguarded behavior: a target with a malformed `XdndAware` property (bytes instead of atoms) gets no XDND messages.
    - Misleading case: the XTest press misses the view, starting a drag is broken, or the pointer never reaches the target. `types.empty()`, `positions == 0` and `!dropped` (`:536-538`) hold anyway. The sibling `ATypeListOfBytesOffersNothing` has positive controls (XdndStatus and XdndFinished asserted); this test has none.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: add a positive control in the same run, such as a well-formed second target that does receive XdndEnter, or a check that the drag cursor was set.

- [x] 7. [./.github/workflows/build.yml:664] {Medium} {Confidence: high} {Test defect} {test quality}
  - The X11 tests skip themselves when there is no display or no X11 driver (28 `GTEST_SKIP` lines in the scope). The CI step that exists to run them counts a skip as a pass → a broken Xvfb setup or a vcpkg SDL3 without X11 leaves the job green with no assertion run.
    - Safeguarded behavior: the step "Test drag & drop, frames and colors on X11" (`xvfb-run -a ctest … -R '^SdlX11' --no-tests=error`) runs the X11 tests.
    - Misleading case: `--no-tests=error` fails only when no test is found. The log of job 156813835698 shows that ctest reports skipped tests as passed: the main step ends "100% tests passed, 0 tests failed out of 1819" (log line 5462), with the same X11 tests listed as "Skipped". In the X11 step of that run all 26 ran ("Passed"), so the gap is latent. It is made more likely because `AWindowTakesDropsWithAllTheirData` (`./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:326`) and `DragsGoToOtherPrograms` (`./libngui/tests/sdl3/sdl_x11_drag_source_test.cpp:271`) call `XOpenDisplay(nullptr)` directly. They do not use `open_display()`, which retries while the server restarts after the last client left (`./libngui/tests/sdl3/x11_peer.hpp:86-98`).
    - Linked finding: 11.
    - Evidence status: static argument plus the CI log of run 50798667252.
    - Impact: concealed defect (the whole X11 group).
  - Fix strategy: let the X11 step turn skips into failures (an environment variable the tests check, or a scan of the ctest output for "Skipped"), and use `open_display()` everywhere.

- [x] 8. [./libngui/tests/api/text_view_test.cpp:577] {Medium} {Confidence: high} {Test defect} {concurrency}
  - `HiddenTypingKeepsThePasswordIn` reads the clipboard before the window has handled Command+C → the refusal to copy a password is not checked.
    - Safeguarded behavior: Command+C in a view with hidden typing does not put the text on the clipboard (`./libngui/libngui/widgets/text_view.cpp:285` `if (!is_typing_hidden())`; ADR-067).
    - Misleading case: `RunningText::key()` only queues the message (`./libngui/tests/api/text_view_window.hpp:127-132`), and the shortcut reaches the view as a second, queued message. `EXPECT_EQ(clipboard_text(), before)` at `:580` runs without a `text.ask()` barrier in front, unlike the other five clipboard reads of the file. If the guard at `text_view.cpp:285` were removed, the copy would almost always land after the read, and the test would stay green. The cut half is caught, because the text is read after `ask()` at `:581`. No other test checks the copy refusal (search: `hide_typing(true)` with copy or clipboard in `./libngui/tests/` and `./libngui/libngui/**/*.test.cpp`).
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect (password on the system clipboard).
  - Fix strategy: wait for the window (`ask()`) before reading the clipboard.

- [x] 9. [./libngui/tests/api/column_list_view_input_test.cpp:844] {Medium} {Confidence: high} {Test defect} {lifetime & memory}
  - `ColumnsRemovedWhilePressedAreForgotten` keeps the removed columns alive until the end of the test → a use after removal is neither visible to ASan nor asserted.
    - Safeguarded behavior: `ColumnTitleView::forget_column()` (`./libngui/libngui/widgets/column_list_view_views.cpp:318`) clears `pressed_` and `resizing_`, so the titles never use a removed column (rationale: "the release sorts nothing and the move resizes nothing").
    - Misleading case: with an empty `forget_column()`, `mouse_moved` resizes the removed Name column through `resizing_`. Name is still alive in the test's `std::unique_ptr` (`:849-850`), so ASan reports nothing, and Name's width is never asserted. The release on Size calls `title_clicked(size)`, and `set_sort_column` drops it through its `column->list_ != this` guard (`./libngui/libngui/widgets/column_list_view.cpp:258`), so `count_sort_columns() == 0` holds too. The test stays green.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect (use-after-free in the titles if the forgetting regresses).
  - Fix strategy: destroy the removed columns right after `remove_column()` so that ASan sees any later use, and assert the width of the removed column.

- [x] 10. [./libngui/tests/api/column_list_view_columns_test.cpp:368] {Medium} {Confidence: high} {Test defect} {test quality}
  - Both tests of `load_state()` would see the same row order without the re-sort → `sort_all()` at the end of `load_state` is unguarded.
    - Safeguarded behavior: after `load_state()` the rows follow the loaded sort columns (rationales of `StateKeepsTheArrangementOfTheColumns`: "its rows follow (b before a)", and of `StateOfUnknownColumnsIsSkipped`: "the rows sort by Size"; production `./libngui/libngui/widgets/column_list_view.cpp:921`).
    - Misleading case: in the first test the list is sorted by Kind ascending before loading (`:367`), which already gives b (y), a (z). The expected order after loading by Name descending is the same `{"b", "a"}` (`:399`). In the second test (`:695-725`) the insertion order b/1, a/2 equals the Size-ascending order. Remove `sort_all()` from `load_state`, and both stay green. No other test calls `load_state` (`grep -rn load_state ./libngui/tests ./libngui/libngui`: only the fuzz target).
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect (restored lists shown unsorted).
  - Fix strategy: give each test a starting order that differs from the expected loaded order.

- [x] 11. [./libngui/tests/CMakeLists.txt:110] {Medium} {Confidence: high} {Coverage gap} {robustness}
  - **Fixed:** PR #483: the parsing of the properties moved to `private/xdnd_data.hpp`, without Xlib and SDL, with the fuzz target `libngui.platform.sdl3.xdnd_data.fuzz`, whose corpus the `asan` build replays. The calls to Xlib themselves still run without sanitizers.
  - The X11 drop target parses data of other programs (type lists, `XdndAware`, selections up to 64 MiB). Its tests run only without sanitizers, and no fuzz target covers it.
    - Risk path: `./libngui/libngui/platform/sdl3/x11_drag_drop.cpp` (receiving side), guarded by `ATypeListOfBytesOffersNothing`, whose rationale is that a list of bytes must not be read "far past its end".
    - Search scope: the presets in `./CMakePresets.json`, the `asan` job, the X11 step of `./.github/workflows/build.yml:664`, and all 38 `*.fuzz.cpp` under `./libngui/` (none for SDL3, X11 or drag and drop). The SDL groups "are not part of the sanitizer builds" (`./libngui/tests/CMakeLists.txt:110-113`).
    - Result: the test is present, but an out-of-bounds read is caught only if it happens to produce visible garbage; no ASan run and no fuzz target was found within the searched scope.
    - Evidence status: static argument.
    - Impact: concealed defect (memory-safety on foreign input).
  - Fix strategy: run the X11 step also in a sanitizer build, or factor the parsing of the XDND properties into a function with a fuzz target (TEST-8).

### 🟢 Low

- [x] 12. [./libngui/libngui/widgets/pop_up_menu.test.cpp:310] {Low} {Confidence: high (mechanism) / low (frequency)} {Test defect} {test quality}
  - Three tests depend on the real 500 ms click window → red without a defect on a slow runner.
    - Safeguarded behavior: a quick click keeps a handed-over pop-up open (`AHandedOverMenuDestroysItself`, `AMenuOpenedWhileTheWindowQuitsIsDestroyedOnce` `:353`, `TheDoneCallbackMayDestroyTheMenu` `:381`).
    - Misleading case: `MenuTracker::start_pop_up` sets `click_end_ = Clock::get_default().now() + click_speed` (500 ms, `./libngui/libngui/widgets/menu_tracker.cpp:91,223`); the release keeps the menu only if `now() <= *click_end_` (`:632`). The three tests set no `ManualClock`, unlike their sibling `GoOpensWhereTheMouseIsAndChooses` (`:267`). More than 500 ms between press and release (load, ASan) chooses the first item instead.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: flaky test.
  - Fix strategy: install a `ManualClock` in the three tests, as the sibling does.

- [x] 13. [./libngui/libngui/look/window_frames.test.cpp:1061] {Low} {Confidence: medium-high} {Test defect} {test quality}
  - `ButtonsWithoutRoomAreLeftOut` checks clamped accessors, not the draw guard it names.
    - Safeguarded behavior: a frame too narrow for its buttons "must not make the decorator draw buttons of negative size".
    - Misleading case: `close_rect()`/`zoom_rect()` go through `half_open()`, which returns an empty rect for any invalid one (`./libngui/libngui/look/decorator.cpp:55-60`), independent of drawing. The guards are in the draw functions (`haiku_decorator.cpp:465,479`, `be_decorator.cpp`, `flat_decorator.cpp:522`). Remove them, and `op_count() > 0` and `width × height ≤ 1` still hold.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect (drawing with negative sizes).
  - Fix strategy: compare the drawn list with that of the same frame without buttons.

- [x] 14. [./libngui/tests/api/scroll_bar_look_test.cpp:749] {Low} {Confidence: high} {Test defect} {test quality}
  - The double-arrow test cannot observe that an arrow is "found again under the mouse after it moved off".
    - Safeguarded behavior: as quoted from the rationale; production `button_rect_for()` toggles `do_repeat` (`./libngui/libngui/widgets/scroll_bar.cpp:659-664`, `1189-1243`).
    - Misleading case: no time is advanced, so repeat never fires, and the steps -1, +1, -1, +1 cancel each other. Only `bars.value("h") == 50` is asserted (`:770`), and the vertical result not at all. A wrong rectangle for the inner arrows would pause a held arrow forever and stay green. Repeat is tested only on the lower single arrow (`:602`).
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: advance the test clock while each inner arrow is held after re-entry, and assert the value of both bars.

- [x] 15. [./libngui/libngui/remote/recording.test.cpp:543] {Low} {Confidence: high} {Test defect} {test quality}
  - The oversized frame is the first frame of the file → the size limit is not isolated.
    - Safeguarded behavior: `if (size > max_frame_size)` in `./libngui/libngui/remote/recording.cpp:72` refuses frames over 16 MiB.
    - Misleading case: without the check, `decode_at` returns `nullopt` (cut off, `:76-78`), `read()` reports a missing start (`:217-219`), and the result is the same `bad_data` (`:561`, `:578`). A valid start followed by a frame claiming more than 16 MiB would be silently truncated without the check; no test does that.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: put the oversized header after a valid start frame.

- [x] 16. [./libngui/tests/api/column_list_view_input_test.cpp:770] {Low} {Confidence: high} {Test defect} {test quality}
  - The Shift click "below the rows" lands outside the window → no view gets it.
    - Safeguarded behavior: a Shift click below the rows keeps the selection (`!modifiers.has(Modifier::shift)` guard, `./libngui/libngui/widgets/column_list_view_views.cpp:548`).
    - Misleading case: `click(20, shift)` puts the point at y ≈ 367.5 in a window 300 high; `details::view_at()` returns nullptr and the click reaches nobody. Remove the guard, and the test stays green.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: click below the last visible row but inside the list.

- [x] 17. [./libngui/tests/api/abstract_spinner_test.cpp:438] {Low} {Confidence: high} {Test defect} {test quality}
  - Down with horizontal arrows is tested at the minimum → a step down could not change the value.
    - Safeguarded behavior: Down edits the text and does not step.
    - Misleading case: the value is 0, the minimum, and `Spinner::decrement()` does nothing there (`./libngui/libngui/widgets/spinner.cpp:94-97`). If `Field::key_down` always decremented (`abstract_spinner_parts.cpp:403-408`), `after_down == 0` would still hold (`:455`). The caret movement the rationale promises is not asserted.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: start from a value above the minimum and assert the caret.

- [x] 18. [./libngui/tests/api/scroll_bar_look_test.cpp:813] {Low} {Confidence: high} {Test defect} {test quality}
  - "A bar without a range ignores clicks" is a tautology.
    - Safeguarded behavior: the `min_ == max_` guard in `mouse_down` (`./libngui/libngui/widgets/scroll_bar.cpp:526`).
    - Misleading case: `set_value()` clamps to the range 0..0 (`scroll_bar.cpp:711-715`), so `without_range == 0` (`:827`) holds whether the click is ignored or not. In the same file, `ABarOutsideAWindowStepsWithoutRepeating` (`:997-1003`) claims "no repeat without a window", but it advances no clock, so the claim cannot be observed either.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: observe the click itself (a hook or the pressed state), not the clamped value.

- [x] 19. [./libngui/tests/api/text_view_api_test.cpp:763] {Low} {Confidence: high} {Test defect} {test quality}
  - "Lightened" is asserted as "not equal".
    - Safeguarded behavior: a read-only view on a dark background is lightened (tint 0.853, `./libngui/libngui/widgets/text_view_settings.cpp:704-713`).
    - Misleading case: if `uneditable_tint()` always darkened, the dark gray gets darker, and `EXPECT_NE(read_only, background)` stays green.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: assert the direction (`r` above the background) or the exact color.

- [x] 20. [./libngui/libngui/gfx/display_list.test.cpp:47] {Low} {Confidence: medium} {Test defect} {test quality}
  - `RecordsOperationsInOrder` promises that records "are exactly what was recorded", but it checks fields only for some operations.
    - Safeguarded behavior: the builder records every operation with its arguments.
    - Misleading case: for fill_rrect, fill_ring, fill_ellipse, stroke_rect, stroke_rrect, stroke_arc and draw_image only `flags() == 0` is checked (`:107-109`). `SerializationRoundTrips` (`:171-192`) proves only self-consistency. A swapped src/dst of draw_image or a dropped `sweep_deg` stays green here. `svg_export.test.cpp` and `dump.test.cpp` may cover some fields; that was not verified field by field.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: assert the fields of every recorded operation once.

- [x] 21. [./libngui/libngui/message_flatten.cpp:97] {Low} {Confidence: high} {Coverage gap} {robustness}
  - The nesting limit of flattened messages is tested only above it.
    - Risk path: `if (depth > max_depth)` (documented as "out_of_range beyond 64 levels", `./libngui/libngui/message.hpp:1615`).
    - Search scope: `./libngui/tests/` and `./libngui/libngui/**/*.test.cpp` for depth and nesting tests of `Message`; `DamagedFlattenedDataIsRefused` (`./libngui/tests/api/message_flatten_test.cpp`) uses 65 levels.
    - Result: no test that accepts 64 levels; the mutation `>=` goes unnoticed.
    - Evidence status: static argument.
    - Impact: concealed defect (messages of 64 levels refused).
  - Fix strategy: add the boundary case of exactly 64 levels.

- [x] 22. [./libngui/libngui/widgets/menu.test.cpp:399] {Low} {Confidence: high} {Test defect} {test quality}
  - The substring `"width=2"` also matches `width=20` and `width=2.5`.
    - Safeguarded behavior: "one polyline of width 2 … in the margin".
    - Misleading case: the dump writes `" width={}"` (`./libngui/libngui/gfx/dump.cpp:364`). A pen-width mutation 2 → 20 or 2 → 2.5 stays green, and neither "one" nor "in the margin" is checked.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: match the whole operation line, including the delimiter and the position.

- [x] 23. [./libngui/libngui/widgets/menu_bar.test.cpp:588] {Low} {Confidence: high} {Test defect} {test quality}
  - Rationale claims of three menu-bar tests are not asserted.
    - Safeguarded behavior: `TheNavigationAreaDelaysSwitching`: "Recent stays selected … after one second 'Quit' is selected". `ItemsThatDoNotFitGoIntoTheOverflowMenu` (`:1079-1093`): "the bar keeps its four items". `PressDragAndReleaseChooses` (`:290`): the bar's height and the item rectangle.
    - Misleading case: `MenuState::selected` is never asserted, so a tracker that selects nothing after the delay stays green. `narrow.items` is unused, so an overflow that moves the items out of the bar stays green.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: assert the selection and the bar's items where the rationale names them.

- [x] 24. [./libngui/tests/api/text_view_test.cpp:392] {Low} {Confidence: high} {Test defect} {test quality}
  - Inequalities stand where the rationale gives an exact rule.
    - Safeguarded behavior: `SelectingScrollsTowardsTheMouse`: "scrolls down by the mouse's distance to its bottom" (`perform_auto_scrolling`, `./libngui/libngui/widgets/text_view_mouse.cpp:437-442`: 31 px per ping here).
    - Misleading case: `EXPECT_GT(once.top, 0); EXPECT_GT(twice.top, once.top)` accept 1 px per ping and the revert of the half-open `y1 - 1` correction. The same holds for `./libngui/tests/api/text_view_keys_test.cpp:1089-1091` (`LongLinesScrollSideways`) and the Page Up check at `text_view_test.cpp:698`.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: assert the exact offsets (31 and 62).

- [x] 25. [./libngui/tests/api/window_hook_test.cpp:340] {Low} {Confidence: medium} {Test defect} {test quality}
  - `AHookMayTakeTheMessageOfAScriptingRequest` does not show that its hook ran.
    - Safeguarded behavior: a hook may take the scripting message (use after destruction caught by ASan).
    - Misleading case: today `script_frame` → `resize_to` → `frame_resized` runs (`./libngui/libngui/window_scripting.cpp:125-126`, `window_geometry.cpp:242`, `window_frame.cpp:480`). If scripted frames stopped calling `frame_resized()`, only the new bounds are asserted and the test stays green with nothing tested. The two sibling tests record their hooks.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect (vacuous test).
  - Fix strategy: record that the hook ran, as the siblings do.

- [x] 26. [./libngui/tests/api/text_view_keys_test.cpp:734] {Low} {Confidence: medium} {Test defect} {test quality}
  - `ADropThatCannotBeTakenChangesNothing` has no positive control in its sequence.
    - Safeguarded behavior: a drop over the view's `max_bytes` is refused.
    - Misleading case: both outcomes are "the other view stays empty", and nothing shows that the drags reached it. If the second drag never starts, the test is green even if the limit were ignored.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: concealed defect.
  - Fix strategy: end with a drag that must arrive after the limit is lifted.

- [x] 27. [./libngui/tests/api/window_test.cpp:188] {Low} {Confidence: high} {Test defect} {resources}
  - A `std::thread` is left joinable across `ASSERT_*` → a failing assertion ends in `std::terminate`.
    - Safeguarded behavior: an orderly failure report.
    - Misleading case: `std::thread runner([&] { (void)app.run(); });` and `ASSERT_*` before `runner.join()` in four tests (`:188-240`, `:272-296`, `:418-463`, `:642-668`), and in `./libngui/tests/skia/text_skia_containers_test.cpp:678-729`. A failed assertion destroys the joinable thread, which calls `std::terminate`. The failure text is printed, but the cleanup is lost and the process crashes. Under ctest only that test's process is affected. `fake->windows()[0]` is read without a size check at `:432` and `:660`.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: crash on a failure path.
  - Fix strategy: an RAII guard that quits the application and joins.

- [x] 28. [./libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp:332] {Low} {Confidence: high} {Test defect} {lifetime & memory}
  - `DropView` refers to the locals `lock`, `dropped` and `done`, which are declared after `RunningApp app` → they die before the window's thread.
    - Safeguarded behavior: clean teardown on every path.
    - Misleading case: in all 8 receiving tests, `DropView::message_received` (`:86-88`, window thread) locks and writes them, while the test thread ends their lifetime first. The window ends only in `~RunningApp`. On a failure path (a drop that arrives after the 5 s wait, so `ASSERT_TRUE(done)` returns), this is a use after scope. Since these tests do not run under ASan (11), nothing reports it. `DragWindow` in `x11_peer.hpp:192-199` uses `shared_ptr`.
    - Linked finding: 11.
    - Evidence status: static argument.
    - Impact: undefined behavior on a failure path.
  - Fix strategy: declare the shared state before `app`, or hold it in a `shared_ptr`.

- [x] 29. [./libngui/libngui/remote/remote_protocol.test.cpp:312] {Low} {Confidence: medium} {Test defect} {test quality}
  - Four tests bound real durations with `steady_clock` → red without a defect on a slow or instrumented run.
    - Safeguarded behavior: hangs are bounded (hello timeout, slow clients, large lists).
    - Misleading case: `AHelloMustComeWithinItsTimeInAll` (`:312-332`) allows `< 7s` around a production limit of 5 s, which leaves about 1.6 s of margin under load or ASan. The others are `./libngui/libngui/remote/remote_control.test.cpp:520` (`< 2s`), `remote_protocol.test.cpp:241` (`< 2500ms`), `./libngui/libngui/gfx/display_list.test.cpp:501-508` (`< 5s`) and `./libngui/tests/api/message_flatten_test.cpp:463-466` (`< 30s`). They are not sleeps, so the classification of CODE_STYLE-2026-12-20 finding 35 does not cover them.
    - Linked finding: none.
    - Evidence status: static argument.
    - Impact: flaky test.
  - Fix strategy: inject the clock of the timeout where the production code allows it, or widen the bounds so they test "does not hang" only.

- [x] 30. [./libngui/tests/skia/record_tree.hpp:28] {Low} {Confidence: medium} {Maintainability risk} {maintainability}
  - A test-only copy of `View::record_tree` stands behind 28 snapshot calls, and it differs from the production walk.
    - Locations: `./libngui/tests/skia/record_tree.hpp:28-53`, as against `./libngui/libngui/view_drawing.cpp:328-511`.
    - Mechanism: the copy draws hidden children (production skips them, `:466`), sets no `DrawContext.font` (`:346`), ignores `child_surface()` palettes (`:472-483`), calls `draw()` without `will_draw` (`:340`), and has no `draw_view_bitmap` or `draw_on_children` pass. So the snapshots test the test's walk, not the window's. For example, the hiding of unselected tab pages does not reach `TabViewsMatchTheirSnapshots`. `ViewFonts` already avoids the helper because of the font gap (`text_skia_test.cpp:401-406`).
    - Evidence status: static argument (reported by the reader, not re-traced by the author).
    - Impact: maintainability / concealed defect.
  - Fix strategy: record through the production `View::record_tree()` wherever the public API allows it, and document what the copy deliberately leaves out.

- [x] 31. [./libngui/tests/api/text_view_undo_test.cpp:764] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - The input-method message is built in four diverging ways, two of them under the name `composition()`.
    - Locations: `./libngui/tests/api/text_view_window.hpp:212` (two `be:selection` values), `text_view_window.hpp:158` (`compose()`, two values), `./libngui/tests/api/text_view_undo_test.cpp:764` (one value, same name and doc comment as the header's), `./libngui/tests/api/text_view_keys_test.cpp:445` (one value, on purpose).
    - Mechanism: production treats a missing second value differently (`find_int32("be:selection", 1)` is optional, `./libngui/libngui/widgets/text_view_editing.cpp:715`). A step-2 merge of the copies would quietly change what the undo hooks exercise.
    - Evidence status: static argument.
    - Impact: maintainability.
  - Fix strategy: give the one-value builder a name of its own that says so before any merge.

- [x] 32. [./libngui/libngui/widgets/menu_field.test.cpp:557] {Low} {Confidence: high} {Maintainability risk} {test quality}
  - **Fixed:** PR #484: the rest. There were 387 pairs of calls in tests and fuzz targets, not about 70; they use `ScopedDefault` now. Classes that set a default in their constructor and reset it in their destructor were safe already and stay.
  - **Partly fixed:** PR #478: part of the places use `ScopedDefault` now. Open: about 70 places still set the default by hand.
  - Process-wide defaults are set to stack objects and reset by hand with fatal assertions in between (pattern P2) → after a failure they dangle.
    - Locations: here, `Clock::set_default(&clock)` (`:541`), `ASSERT_EQ(reopened.items.size(), 3U)` (`:557`) and the reset (`:587`); representative of P2.
    - Mechanism: `set_default` stores a raw pointer (`./libngui/libngui/text/text_system.cpp:143`, the same for `Clock`). An early return leaves it pointing at a destroyed object, and the window thread or a later test of the same process dereferences it. Under ctest (one process per test) only the failing test's process is affected. A direct run of the binary, `--gtest_repeat` or `--gtest_shuffle` cascades into unrelated crashes. RAII guards exist (`FixedText` in `text_view_fixed.hpp`, `TestEnvironment`, `framed_app.hpp:94/109`).
    - Evidence status: static argument.
    - Impact: maintainability (one failure masks others outside ctest).
  - Fix strategy: one scoped guard per default in `./libngui/tests/support/`, used instead of the paired calls.

- [x] 33. [./libngui/tests/support/framed_app.hpp:51] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - The comment says `FramedWindow` "counts its quit requests that were granted", but there is no such counter, and an empty `public:` stands before `private:` (`:170-171`).
    - Locations: `./libngui/tests/support/framed_app.hpp:51-52`, `:170-171`.
    - Mechanism: moved unchanged from `window_frames.test.cpp` (`git show efe2da45^`); a reader trusts a counter that does not exist.
    - Evidence status: static argument.
    - Impact: maintainability.
  - Fix strategy: drop the stale sentence and the empty section.

- [x] 34. [./libngui/tests/api/list_view_mouse_test.cpp:276] {Low} {Confidence: high} {Maintainability risk} {maintainability}
  - The rationale contains a merge leftover: "Shift+Home extends the / Shift+Down extends item 1 by item 2".
    - Locations: `./libngui/tests/api/list_view_mouse_test.cpp:276-277`.
    - Mechanism: the test catalog takes the rationale literally; the broken sentence states no checkable criterion.
    - Evidence status: static argument.
    - Impact: maintainability.
  - Fix strategy: rewrite the sentence after the body's actual steps.

### ❔ Open questions

- [x] 35. [./libngui/libngui/widgets/text_view.hpp:325] {Potential: Low-Medium} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** the selection after an undo is Haiku's: undoing a paste or a drop selects what was selected before, undoing a cut or a deletion leaves the caret at the start; documented at `undo()`. Test `TextViewUndoTest.UndoLeavesTheSelectionHaikuLeaves`.
  - Does undo restore the selection?
    - Missing premise: the contract says "put back what was there, where it was" and does not name the selection; `TheClipboardAndUndo` promises "undo restores … the caret" but checks only `start` (`./libngui/tests/api/text_view_test.cpp:328`). Of about 57 undo calls in the scope, 3 assert the selection afterwards.
    - Missing evidence: a decision whether undo restores selection and caret (as Haiku's undo buffer does), documented in `text_view.hpp`.
    - Potential impact if confirmed: undo regressions of the selection go unnoticed.

- [x] 36. [./libngui/libngui/remote/remote_control.test.cpp:701] {Potential: Low} {Open question} {test quality}
  - **Decided (2026-12-22, PR #482):** local sockets are not a network in the sense of the test rules; `./CONVENTION.md` says so.
  - Do AF_UNIX sockets count as "network" under TEST-6?
    - Missing premise: about 20 remote tests use real local sockets and change process-wide state (RLIMIT_NOFILE = 0 for a moment, `:715-721`; umask, `:759`).
    - Missing evidence: a maintainer decision or an ADR on local IPC in unit tests.
    - Potential impact if confirmed: a convention deviation in about 20 tests.

- [x] 37. [./libngui/tests/skia/text_skia_test.cpp:270] {Potential: Low} {Open question} {test quality}
  - **Decided (2026-12-22, PR #482):** the test sets the look "haiku", whose font is Noto.
  - Does `TwiceTheScaleIsTwiceTheText` depend on the current look?
    - Missing premise: it sets no `ScopedLook`. Under the fallback look "be" (`./libngui/libngui/look/look_registry.cpp:140`), `create_bundled` picks Liberation Sans (`./libngui/libngui/text/font_text_system.cpp:185`). The bound `≤ 2 · 21 + 1` comes from Noto's advance, and Liberation's "OK" ends at about 42.7, against 43.
    - Missing evidence: a run of the test with each look current at start.
    - Potential impact if confirmed: a red result without a defect when the default look changes.

- [x] 38. [./libngui/tests/sdl3/sdl_x11_drag_source_test.cpp:372] {Potential: Low} {Open question} {test quality}
  - **Decided (2026-12-22, PR #482):** no change: the platform keeps one SDL cursor for each system cursor, so a serial does name a cursor.
  - Do XFixes cursor serials prove that the drag cursor was taken back?
    - Missing premise: serials identify cursor objects, not images. If the platform creates a new cursor object per use, `back != copy` passes even when the drag cursor stays.
    - Missing evidence: whether the SDL platform caches one `SDL_Cursor` per shape.
    - Potential impact if confirmed: a weak assertion on the cursor after a drop.

- [x] 39. [./libngui/tests/api/window_events.hpp:66] {Potential: Medium} {Open question} {concurrency}
  - **Decided (2026-12-22, PR #482):** `draws` is atomic.
  - Is reading `EventView::draws` from the test thread race-free?
    - Missing premise: the window thread writes the plain `int` in `draw()`. The test reads it after an `ask()` reply (`./libngui/tests/api/window_test.cpp:147-148`), which gives a happens-before edge only if no frame follows the reply. Today none does (no application, no pulse).
    - Missing evidence: a TSan run, or making the counter atomic.
    - Potential impact if confirmed: a data race (UB) in the test.

- [x] 40. [./libngui/tests/api/column_list_view_input_test.cpp:170] {Potential: Low} {Open question} {resources}
  - **Decided (2026-12-22, PR #482):** every test that waits for the end of a looper checks the result now (127 places), and none waits without a limit.
  - Should a looper that does not quit fail the test?
    - Missing premise: 26 teardowns in the scope ignore the result of `wait_for_looper_quit(…)` (`(void)…`). On `timed_out` (`./libngui/libngui/messenger.cpp:186`), the looper thread keeps running while the objects it uses are destroyed, and the test is still reported green. Four in `window_popup_test.cpp` wait without a time limit and hang until the ctest timeout.
    - Missing evidence: a project decision (the unit test `looper.test.cpp:51` checks the result).
    - Potential impact if confirmed: UB after a hidden hang; a green result for a hanging window.

- [x] 41. [./libngui/tests/api/scroll_bar_look_test.cpp:396] {Potential: Low} {Open question} {correctness}
  - **Decided (2026-12-22, PR #482):** the minimum breadth is the look's width, as the maximum is. `ScrollBarLookTest.ItsSizeLeavesRoomForArrowsAndThumb` expects it.
  - May a look have scroll bars thinner than the fixed minimum?
    - Missing premise: the test pins `vertical_min == {15, 59}` and `vertical_max.w == 6` with the stub look, i.e. min > max. `minimum_size()` uses the fixed `v_scroll_bar_width + 1` (`./libngui/libngui/widgets/scroll_bar.cpp:1306`), while `max_size()` uses the look's width (`:914-923`). The shipped looks return at least 14.
    - Missing evidence: whether spec 18.13/18.15 allows thinner looks, and how the layout resolves min > max.
    - Potential impact if confirmed: inconsistent size constraints for plugin or overlay looks, pinned by the test.

## 6. Systemic patterns

1. **P1 – `.error()` without a fatal guard.** About 94 lines in 9 files of 263 `.error()` uses in the scope. The script counted lines without `ASSERT_FALSE(…has_value())`, `ASSERT_FALSE(x)` or `if (!` in the six preceding lines, and without `?`, `&&` or a stream message on the same line. Distribution: `message_test.cpp` 35, `remote_protocol.test.cpp` 17, `recording.test.cpp` 16, `abstract_spinner_settings_test.cpp` 9, `message_flatten_test.cpp` 7, `remote_control.test.cpp` 6, `view_test.cpp` 2, one each in `display_list_deserialize.test.cpp` and `recording_files.test.cpp`. Confirmed case: finding 3. An `EXPECT_FALSE(x.has_value())` in front does not guard, because it does not return.
2. **P2 – Defaults set by hand.** 142 `set_default(&…)`/`set_default(x.get())` calls in the scope (`TextSystem`, `Clock`, `VectorIconRenderer`). The readers found about 70 tests with a fatal assertion between set and reset. Confirmed case: finding 32. Isolation holds under ctest; it does not hold for direct runs.
3. **P3 – Rationale claims without an assertion, tautologies, inequalities instead of exact values.** About 25 tests, found by reading rationales against the Then blocks. Confirmed cases: findings 10, 13-26.
4. **P4 – Unchecked `*Looper::run(…)` and ignored waits.** 49 dereferences of the `std::expected` that `Looper::run` returns, and 26 `(void)…wait_for_looper_quit` in the scope (grep). These are UB only if no thread can be started (`./libngui/libngui/looper.hpp:85-95`); see open question 40.
5. **P5 – Snapshot-only tests with the whole-canvas text tolerance.** 34 calls of `Tolerance::text()` (grep). 34 of the 39 `TextSkiaTest` tests have a snapshot as their only assertion. Confirmed case: finding 1.
6. **P6 – Threads and shared state on failure paths.** 10 `std::thread` objects in the scope (grep `std::thread <name>(`), of which 5 are left joinable across `ASSERT_*` (finding 27). Locals that a window thread uses are declared after the owner of that thread in 8 X11 tests (finding 28).
7. **P7 – Wall-clock time in the X11 harness and duration bounds.** 25 `sleep_for`/`sleep_until` and 59 `steady_clock::now` in the scope (grep), almost all in `./libngui/tests/sdl3/`. The sleeps belong to the classes accepted in CODE_STYLE-2026-12-20 finding 35 and are not findings. The duration bounds of finding 29 are not covered by that decision.

**Checked and not reported:**

- The split is complete (section 2).
- The helper headers are `inline` and free of shared state.
- The temporary names of the remote tests carry the PID, and each test has its own process, so the separate executables cannot collide.
- The byte offsets of `message_flatten_test.cpp` match `message_flatten.cpp`.
- The X11 frame length is explicitly little-endian.
- All 67 snapshot names have references and there are no orphans. A missing reference fails the test outside update mode (`./libngui/libngui/test/snapshot.cpp:271-278`).
- The Be look draws "partially on" like "off" (`CheckBoxPartial.be` equals `CheckBoxOff.be`). So does Haiku's `BeControlLook::DrawCheckBox`, which tests only `B_ACTIVATED`; this is faithful to the port, not a defect.
- The `asan` preset is Debug and `ci` is Release, so both branches of the `#ifdef NDEBUG` death tests run.
- This report does not repeat the findings of `./docs/assessment/DEFECT_ANALYSIS-2026-12-21T19-00-10.md` (T7-T9, production code, variant b), whose scope does not overlap with this one.
