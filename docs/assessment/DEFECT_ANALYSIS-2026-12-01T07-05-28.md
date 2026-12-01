# Code & Defect Analysis: NewGUI, Phase-3 verification follow-up

This report extends `./docs/assessment/DEFECT_ANALYSIS-2026-11-30T22-43-12.md` (SHA-256 `4ab242afd318ebc0cc8707808d6c5a9357eee6f8b13e1393f4f1200e0979504e` as first published, before the fix status was added to it on the user's request; called "the base report" below) with the local verification by execution (Phase 3) that the user approved. The base report keeps its findings as written; on the user's request it was later annotated with the fix status only (its section 7 and the **Fix** lines). This report carries all of its findings forward by reference and states in full only what changed: the evidence status of the executed findings and a correction to the identification.

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (remote `origin`)
   - **Commit (full object ID, SHA-1 object format):** `3c28827b514c2b061478e2b2f0d64f9d5c4af1f5`, the commit of the base report.
     - At verification time the working tree was at `refs/heads/main` = `83284a1c9a48b7083fc1b016ad96f40fb84b2fc4`. That merge commit (PR #231) has a root tree identical to the one of `3c28827…`: `git diff --stat 3c28827 83284a1` is empty, `./src/` is tree `8207134fbcabe5b935ac03d5f996b26058a46303` and `./include/` is tree `210660af0df95a40311b7ad7bd25a8dcc118ae6c` in both.
     - Every statement therefore applies to both commits.
   - **Reference (branch/tag):** analyzed as `refs/heads/ci/vcpkg-tools-cache`, executed on `refs/heads/main` (same tree). No tag.
   - **Correction to the base report:** according to the reflog, HEAD moved from `ci/vcpkg-tools-cache` to `main` (fast-forward to `83284a1`) at 2026-11-30 22:39:11 +01:00, while the static review was still running.
     - Because the trees are identical, the reviewed content is the content of `3c28827…`.
     - The base report's statement "`main` was at `83284a1…` at analysis time" holds. Its implicit claim that HEAD was `3c28827…` throughout does not.
   - **Working tree:** clean within the scope. The only untracked path is `./docs/assessment/` (the reports themselves, outside the scope). No archived snapshot is needed: the analyzed state is fully reconstructable from the commit.
2. Scope of the analysis
   - **Included:** as in the base report: `./src/`, `./include/ngui/`, `./tools/hey/main.cpp`, `./tools/replay/main.cpp`.
   - **Excluded:** as in the base report.
   - **Test-scope variant:** (b), as in the base report. `./tests/` was read only for coverage evidence and to reuse its helpers in the reproductions (`./tests/sdl3/RunningApp.h`, the font `./tests/data/fonts/NotoSansHebrew-Subset.ttf`).
3. Analysis environment & tools
   - **Target environment (static analysis):** unchanged (GCC 13.3.0, libstdc++ 13 `20240904`, `-std=c++23`, x86_64 Linux, glibc 2.39). MSVC compile line still [MISSING - please supply].
   - **Verification build (Phase 3):**
     - Built out of source, entirely outside the workdir, in `/tmp/claude-1000/-home-dirk-IdeaProjects-NewGUI/8e010883-952b-4dea-8f55-78c12e4f7dc4/scratchpad/phase3/build`. That scratch directory is not archived and may be deleted.
     - A wrapper CMake project includes the workdir via `add_subdirectory` (read-only).
     - Compiler: GCC 13.3.0 (`g++-13`). CMake 3.28.3 + Ninja 1.11.1.
     - vcpkg manifest from the workdir: features `tests;text;svg;sdl3`, installed into the scratch directory. Resolved versions: SDL3 3.4.20, HarfBuzz 15.1.0, SheenBidi 3.0.0, libunibreak 7.0, lunasvg 3.5.0, GoogleTest 1.18.0.
     - Configuration: `RelWithDebInfo` (`-O2 -g -DNDEBUG`, the same semantics as the analyzed `ci` preset) plus `-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined -fno-omit-frame-pointer` for all of NewGUI's own code. Taken from the scratch `CMakeCache.txt`.
     - Runtime settings: `ASAN_OPTIONS=detect_leaks=0`. `SDL_VIDEODRIVER=offscreen` for the SDL run. gdb 15 (Ubuntu) for the thread dump.
   - **Analysis tools used:** the reproductions (three GoogleTest executables in the scratch directory, described in prose under each finding), ASan, UBSan and gdb.
4. Placement & Output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI` (absolute reference point; all relative paths refer to it)
   - **Report output path:** `./docs/assessment/DEFECT_ANALYSIS-2026-12-01T07-05-28.md`
   - **Base report:** `./docs/assessment/DEFECT_ANALYSIS-2026-11-30T22-43-12.md` (unchanged)
   - **Scope root (relative to the workdir):** `./`
   - **Path convention for finding locations:** `<path relative to the workdir>:<line>`

---

## 1. Executive summary

Execution confirmed every finding that was tried: 9 findings of the base report in 10 reproductions (finding 6 twice), including all 3 Critical ones and 4 of the 6 High ones. Each behaved exactly as the static argument predicted, down to the byte counts.

- **Critical #1:** the SDL application deadlocks on quit when a window's `QuitRequested()` creates a `BAlert`. gdb shows the application thread in `BApplication::QuitRequested` → `BMessenger::SendMessage` → `ReplyWaiter::Wait`, and the window thread in `BAlert::BAlert` → `BWindow::BWindow` → `future::get()` of `CreateWindow`. A plain window quits in 83 ms under the same setup.
- **Critical #2:** `BTextView::FindWord(0)` on text that starts with Hebrew never returns.
- **Critical #3:** Shift+Tab in a window with only a label and no focus stops the window answering.
- **High #4:** Backspace at 12, 10 and 8 removes 6, 6 and 0 bytes instead of 2, and Delete at 4 removes 6.
- **High #6:** `AddList` at the selected index loses the selection, `DeselectAll` leaves B selected, and the follow-up `CurrentSelection(1)` makes a member call on a null pointer (UBSan).
- **High #7 and #9:** ASan reports a heap-use-after-free for each: OutlineListView removal and the Grid builder.
- **Medium #12 and #28:** the remote-source filter mismatch and the double `AttachedToWindow` were also confirmed.

The base report's other findings, open questions and patterns are unchanged and were not executed. No finding was refuted, and no severity changes. The test verdict is unchanged (variant b). The reproductions additionally show that none of the executed failure modes is caught by the existing suite, since each fails or crashes on the first try with a trivial input.

## 2. Scope & methodology

- Scope, test-scope variant, review depth and the detected stack are as in the base report, sections 2 and 4. This follow-up did no further static review.
- **Method of the verification:**
  - Each selected finding got a minimal reproduction that drives only the public API, as an application would.
  - Hang findings run the suspect call on a helper thread with a 5 s or 10 s deadline. On a confirmed hang the process ends with `_Exit(42)`, because the spinning thread cannot be joined.
  - Memory findings run under ASan and UBSan with `-fno-sanitize-recover`.
  - Each test ran in its own process (`--gtest_filter`) under `timeout`.
  - Controls in the same build show that the harness itself works: a left-to-right `FindWord`, a ping before Shift+Tab, a plain window quitting.
- **Selection:** all Critical findings; High #4, #6, #7 and #9; Medium #12 and #28. Each was chosen because a reproduction needs only the headless platform or the SDL offscreen driver.
- **Not executed:** High #5 (needs an active screen reader), High #8 (ColumnListView column hook) and all other Medium and Low findings. Their evidence status stays "static argument".
- **Limitations:** Linux and GCC only; no Windows/MSVC or macOS run; no TSan run.

## 3. Statistics

The finding set is unchanged from the base report. The new information is how many findings are now confirmed by execution.

| Finding type | Critical | High | Medium | Low | Total | of which confirmed by execution |
|---|---|---|---|---|---|---|
| Runtime defect | 3 | 6 | 23 | 38 | 70 | 9 (3 Critical, 4 High, 2 Medium) |
| Convention deviation | 0 | 0 | 0 | 2 | 2 | 0 |
| **Total confirmed** | **3** | **6** | **23** | **40** | **72** | **9** |

Open questions: 21, unchanged. Systemic patterns: 13, unchanged.

## 4. File-ranking table

Unchanged; see the base report, section 4. No further files were reviewed.

## 5. Findings

The numbers refer to the base report. Only the fields that changed are given. Everything else (description, violated contract, path, impact, fix strategy) is as in the base report.

### 🔴 Critical

- [x] 1. [./src/Application.cpp:420 with ./src/platform/sdl3/SdlPlatform.cpp:513] {Critical} {Confidence: high} {Runtime defect} {concurrency}
  - **Fix:** PR #240 (`fix/quit-deadlock`)
  - Quit deadlock on the SDL platform when a window's `QuitRequested()` creates a `BAlert`.
    - Evidence status: **confirmed by execution.**
      - Setup: `RunningApp` (`./tests/sdl3/RunningApp.h`, SDL offscreen driver) with a window whose `QuitRequested()` constructs `BAlert("Quit", "Save changes?", "Save", "Don't save")` and returns true; then `PushQuit()` (an `SDL_EVENT_QUIT`, as SIGTERM sends).
      - Result: the application did not end within 10 s. The window's progress marker stayed at "inside the `BAlert` constructor".
      - Control: a window without an alert, same setup, quit in 83 ms.
      - gdb, all threads after 6 s:
        - application/SDL thread: `BApplication::Run` → `BLooper::_RunOnThisThread` → `BApplication::QuitRequested` → `BMessenger::SendMessage` → `condition_variable::wait` in `ReplyWaiter::Wait`;
        - window thread: `BLooper::_Loop` → `BWindow::DispatchMessage` → `BAlert::BAlert` → `BWindow::BWindow` → `std::future<expected<unique_ptr<PlatformWindow>, Error>>::get`.
    - Impact: hang (confirmed).

- [x] 2. [./src/TextView.cpp:4060] {Critical} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - Endless loop in word navigation over RTL text.
    - Evidence status: **confirmed by execution.** A standalone `BTextView` with the FontTextSystem plus the Hebrew test font, text "שלום abc", public `FindWord(0, …)` on a helper thread: it did not return within 5 s. Control: "hello world" → `[0, 5)` at once.
    - Impact: hang (confirmed).

- [x] 3. [./src/Window.cpp:3069] {Critical} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #235 (`fix/window-view`)
  - Shift+Tab without focus and without a navigable view spins the window thread.
    - Evidence status: **confirmed by execution.**
      - Setup: a running `BWindow` (headless platform) with one `BStringView`.
      - Control: a synchronous ping is answered.
      - After `kKeyDown` "\t" with Shift, the next ping got no answer within 5 s.
    - Impact: hang (confirmed).

### 🟠 High

- [x] 4. [./src/TextView.cpp:2749] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #238 (`fix/textview`)
  - Backspace and Delete remove the wrong range in lines with RTL text.
    - Evidence status: **confirmed by execution.** Text "abc שלום def" (Hebrew at bytes 4..12). The expected removal is always 2 bytes, one letter.

      | Key at offset | Bytes removed | Caret after |
      |---|---|---|
      | Backspace at 12 | 6 | 6 |
      | Backspace at 10 | 6 | 4 |
      | Backspace at 8 | 0 | 10 (the caret jumped) |
      | Delete at 4 | 6 | – |

      These are exactly the values derived statically.
    - Impact: wrong text deleted (confirmed).

- [x] 6. [./src/ListView.cpp:561] {High} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #234 (`fix/list-views`)
  - `AddList` at the selected index does not shift the selection range.
    - Evidence status: **confirmed by execution.** Multiple-selection `BListView` [A, B], `Select(1)`, `AddList({X}, 1)`:
      - `CurrentSelection(0)` = 1 (X, which is not selected); `CurrentSelection(1)` = −1; B is still selected.
      - After `DeselectAll()`, B is still selected.
      - In a second process, the same steps plus `MakeEmpty()`, then `CurrentSelection(1)`: UBSan reports `./src/ListView.cpp:920:28: runtime error: member call on null pointer of type 'struct BListItem'`.
    - Impact: wrong selection; null dereference (confirmed).

- [x] 7. [./src/OutlineListView.cpp:977] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #234 (`fix/list-views`)
  - The `SelectionChanged()` hook runs while `fFullList` points to freed subitems.
    - Evidence status: **confirmed by execution.**
      - Setup: a `BOutlineListView` subclass whose `SelectionChanged()` calls `FullListDoForEach` and reads `OutlineLevel()`. Items: "folder" with subitems "a" and "b"; `Select(0)`; `RemoveItem(folder)`.
      - ASan reports a heap-use-after-free.
        - Read: in the hook, through `FullListDoForEach`.
        - Freed: by `~unique_ptr<BListItem>` in `BOutlineListView::_RemoveItem` at `./src/OutlineListView.cpp:980` (called from `RemoveItem`, `:284`).
    - Impact: use-after-free (confirmed).

- [x] 9. [./include/ngui/LayoutBuilder.h:419] {High} {Confidence: high} {Runtime defect} {lifetime & memory}
  - **Fix:** PR #241 (`fix/layout-controls`)
  - The Grid builder uses a control that a failed `AddItem` destroyed.
    - Evidence status: **confirmed by execution.**
      - Setup: `BLayoutBuilder::Grid<>(&window, 5, 5).Add(BStringView, 0, 0).AddTextControl(BTextControl, 0, 0)`, an occupied cell.
      - ASan reports a heap-use-after-free.
        - Read: in `BTextControl::CreateTextViewLayoutItem()` at `./src/TextControl.cpp:662`, called from `./include/ngui/LayoutBuilder.h:422`.
        - Freed: by `~unique_ptr<BView>` in `BLayoutItem::~BLayoutItem` (`./src/LayoutItem.cpp:34`).
    - Impact: use-after-free (confirmed).

### 🟡 Medium

- [x] 12. [./src/MessageFilter.cpp:79] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #236 (`fix/messaging`); `Applies()` is fixed; `BWindow` still hands drops to `MessageReceived()` past the filters (follow-up)
  - Source filters treat every message as local.
    - Evidence status: **confirmed by execution.** A `BMessage` marked remote (`RemoteSourceMark::Set`, `./src/RemoteSource.h`, the mark remote control sets) reports `IsSourceRemote()` = true. Yet `BMessageFilter(Any, Remote).Applies(it)` = false, and `BMessageFilter(Any, Local).Applies(it)` = true.

- [x] 28. [./src/View.cpp:1416] {Medium} {Confidence: high} {Runtime defect} {correctness}
  - **Fix:** PR #235 (`fix/window-view`)
  - A child added in `AttachedToWindow()` is attached twice.
    - Evidence status: **confirmed by execution.** A parent view whose `AttachedToWindow()` adds a child, added to a `BWindow`: the child's `AttachedToWindow()` ran 2 times. The debug `assert` in `BLooper::AddHandler` was compiled out (`-DNDEBUG`), so nothing stopped the second attach.

### 🟢 Low

No Low finding was executed. All 40 stay as stated in the base report.

### ❔ Open questions

Unchanged (21); none was resolved by this verification.

## 6. Systemic patterns

Unchanged (13); see the base report, section 6. The executions support patterns 1 (blocking main-thread hops: finding 1), 2 (hooks during a mutation: findings 7, 28), 4 (visual caret used as a logical step: findings 2, 4) and 3/2 (stale pointers after ownership moves: finding 9).

## 7. Fix status (added 2026-12-01)

All nine findings confirmed by execution here are fixed, each with a regression test that fails without its fix. The **Fix** lines above name the pull request; the full table for all findings is in section 7 of the base report. Merge state when this section was written: #234 merged; #235, #236, #238, #240 open (CI green; #235 re-running after a test fix for MSVC).
