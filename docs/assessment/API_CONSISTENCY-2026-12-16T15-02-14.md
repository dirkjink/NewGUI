# API Consistency Analysis: NewGUI (library `libngui`, public API)

1. Identification of the codebase
   - **Repository:** `https://github.com/dirkjink/NewGUI.git` (remote `origin`)
   - **Commit (full object ID, SHA-1 object format):** `306ee7f1b38b12da42dec42db36286e016b7315f` (merge of PR #420)
   - **Reference (branch/tag):** `refs/heads/main` / no tag
   - **Working tree:** clean (`git status --porcelain` was empty before this report was written). This report is the only file created afterwards, and it is outside the scope.
   - **Previous analyses (read-only history, not modified):** the defect analyses in `./docs/assessment/DEFECT_ANALYSIS-*.md`. They look for runtime defects; this report looks for operations that behave differently from their siblings. Where a finding here is also a runtime defect, that is stated.
2. Scope of the analysis
   - **Included:** every public header `./libngui/libngui/**/*.hpp` outside `private/` and `details/` directories (about 42,300 lines), and the `.cpp` files that implement them.
   - **Excluded:**
     - the internal compatibility layer `./libngui/libngui/compat/` and the platform internals `./libngui/libngui/platform/sdl3/private/`;
     - the tests, fuzz targets and tools (`./libngui/tests/`, `./libngui/fuzz/`, `./ngui_*`);
     - third-party code (`./vcpkg_installed/`, `./vcpkg-ports/`).
   - **Question asked:** do similar operations of the public API behave the same way? The analysis compared:
     - error reporting;
     - invalid and out-of-range input;
     - ownership in and out;
     - "none" sentinels;
     - thread affinity;
     - notifications from setters;
     - repeated calls;
     - units and index types;
     - `[[nodiscard]]`;
     - names.

     It also records where a documentation comment and the implementation disagree.
   - **Added on the user's request (same day, same commit):** the feature toggles, that is:
     - the build options (`./vcpkg.json` features, the CMake options in `./CMakeLists.txt` and `./libngui/CMakeLists.txt`, `./CMakePresets.json`);
     - the environment variables the library reads.

     Findings 75 and 76. The toggles themselves are described in `./docs/feature-toggles.md`.
3. Method & tools
   - **Reviewers:** five reviewers worked in parallel, one per subsystem:
     - core and messaging;
     - View, Window and layout;
     - control widgets;
     - menus, lists and containers;
     - gfx, text, look, locale, platform, print, svg and test.

     Each read the headers and their implementations.
   - **Lead verification:** the lead reviewer verified the findings marked ✔ against the source (`sed -n`/`grep -n` at the cited lines) and made the mechanical counts in section 3 (`awk`/`grep` over the public headers).
   - **Not executed:** nothing was compiled or executed. Every evidence status is a **static argument**.
   - **Reference rules:**
     - `./CONVENTION.md` N2 (API rules) and section 6 (C++ language rules);
     - the ADRs in `./docs/adr/`, in particular ADR-007, ADR-012, ADR-015 and ADR-019.

     A deviation is reported only if no documentation comment or ADR justifies it, or if the justification contradicts another place.
4. Placement & output
   - **Working directory (workdir):** `/home/dirk/IdeaProjects/NewGUI`
   - **Report output path:** `./docs/assessment/API_CONSISTENCY-2026-12-16T15-02-14.md`
   - **Path convention:** locations are `<path>:<line>`. Paths without a leading `./` are relative to `./libngui/libngui/`, so `widgets/menu.cpp:468` means `./libngui/libngui/widgets/menu.cpp:468`.

---

## 1. Executive summary

The public API follows its rules well in the parts that were written new. `ColumnListView`, `Messenger`, the registries and `Message` are internally consistent. The inconsistencies come from three sources:

1. **Ported Haiku behavior next to NewGUI behavior.** A deviation from Haiku was fixed in one class but not in its siblings:
   - the Enter/Space handling in `ChannelSlider` and `ColorControl` but not in `Slider`;
   - the handling of text that is no number in `DecimalSpinner` but not in `Spinner`;
   - `floor` in `Region` but truncation in `Bitmap`.
2. **No common contract for failure.** The same kind of failure is reported as `std::expected`, `bool`, `nullptr`, `-1`, a clamp, an append, or nothing, depending on the class. Overrides even change the contract of their base (`OutlineListView::add_item` clamps where `ListView::add_item` refuses).
3. **Setters notify by class, not by operation.** Whether a setter sends a message, calls a hook, invalidates or triggers a relayout depends on the concrete class: `Spinner` vs `Slider`, `View` vs `AbstractLayoutItem` vs `SpaceLayoutItem`.

Six findings are runtime defects reachable through the public API with plausible input (priority 1):

- a null dereference in `Menu`;
- an out-of-bounds read in `ChannelSlider`;
- undefined behavior in `std::clamp` in `Slider`;
- the Enter key changing a `Slider` value to 0 or 1;
- lost explicit layout sizes;
- the hang of a synchronous send to a looper that never ran.

**Compatibility.** Most fixes in priorities 1 and 2 keep every declaration and change behavior only. The systemic unifications in section 6 (`[[nodiscard]]`, error returns instead of `void`, index types) change declarations and therefore break source or ABI compatibility.

- `libngui` is at version 0.1.0, with only the pre-release tags `v0.1.0-rc.1` and `v0.1.0-rc.2`. Now is the cheapest time for such changes.
- The installed package configuration uses `SameMajorVersion` with `SOVERSION` = major = 0 (`./libngui/CMakeLists.txt:143`, `:1258`). As a result, CMake and the dynamic loader treat every 0.x version as compatible with every other one. A source or ABI break inside 0.x is therefore not detected by `find_package` or the loader (section 7).

## 2. Priorities and compatibility classes

**Priority** (sorted in section 5 from 1 to 4):

| Priority | Meaning |
|---|---|
| 🔴 **P1** | Runtime defect reachable through the public API with plausible input: crash, undefined behavior, hang, or wrong data on a common user path. |
| 🟠 **P2** | Wrong or inconsistent state without a crash: a value outside its range, settings lost, a missing relayout, a notification that is lost or duplicated, a documented contract that the code breaks, an override that changes its base's contract. |
| 🟡 **P3** | Sibling operations with different contracts, each possibly documented: different failure handling, different error codes, different meanings of "none", documentation that disagrees with the code without leading to wrong state. |
| 🟢 **P4** | Cosmetic: two names for one concept, missing symmetric overloads, `[[nodiscard]]`, constructor sets, convention violations without behavioral effect. |

**Compatibility of the fix.** Each finding states what its proposed fix does to the API's compatibility:

| Class | Meaning |
|---|---|
| **none** | Only the defect disappears; the documented contract holds. No caller that follows the documentation notices a difference. |
| **behavior** | Declarations unchanged, source and ABI compatible. A caller that relies on today's (undocumented or inconsistent) behavior sees a difference: other values, other or additional messages, a refusal where there was none. |
| **warnings** | Only attributes change (`[[nodiscard]]`). Source and ABI compatible, but callers get new diagnostics; callers that build with `-Werror` (as NewGUI's own presets do) fail to build until they handle the result. |
| **ABI** | Callers must recompile against the shared library, but need no edits (for example a new virtual function, a changed class layout). |
| **source** | Declarations change (return type, parameter type, name, `explicit`, access). Callers need edits. Always also an ABI break. |

Where a finding has two possible fixes with different classes, both are given.

## 3. Statistics

| Priority | Findings | of them ✔ verified by the lead | none | behavior | warnings | ABI | source |
|---|---|---|---|---|---|---|---|
| 🔴 P1 | 6 | 5 | 2 | 4 | – | – | – |
| 🟠 P2 | 38 | 15 | 3 | 34 | – | – | 1 |
| 🟡 P3 | 32 | 4 | 5 | 14 | – | – | 13 |
| 🟢 P4 | 7 | 2 | 2 | – | 1 | – | 4 |
| **Total** | **83** | **26** | **12** | **52** | **1** | **–** | **18** |
| Open questions | 6 (Q1–Q5 answered, Q6 decided) | | | | | | |

"Verified by the lead" means the lead reviewer read the cited lines. The other findings were read in the source by one reviewer each.

The compatibility columns count the *preferred* fix of each finding. For findings with two options, the class of the first option is counted.

Mechanical counts over the public headers (lead reviewer):

- **`std::expected` results:**
  - 405 declarations return `std::expected`; 56 of them carry `[[nodiscard]]`, 349 do not.
  - The declarations without it lie in 75 files; the largest numbers are in `message.hpp` (100), `window.hpp` (18), `widgets/channel_control.hpp` (16), `test/driver.hpp` (15) and `platform/headless_platform.hpp` (10).
  - Count command: an `awk` scan for `std::expected<` declarations, with `[[nodiscard]]` on the same or the previous line.
- **Index parameters:** 187 parameters `std::int32_t index`, 29 `std::int32_t row`, 29 `std::int32_t column`; against 2 `std::size_t index` and 11 `std::size_t from` (all in `text/text_layout.hpp`).
- **"-1 for none":** 22 documented returns or parameters across 13 headers (`grep -nE '(-1)' … | grep -iE 'none|no |not found|nothing'`).

---

## 4. Findings by subsystem (index)

Some findings compare classes of several subsystems and are listed more than once.

| Subsystem | Findings |
|---|---|
| Core & messaging (`application`, `looper`, `handler`, `message*`, `messenger`, `invoker`, `clipboard`, `notification`, `remote`, `accessibility`) | 6, 7–12, 53, 55, 58, 60, 61, 62, 68, 73 |
| View, Window, layout | 5, 13–20, 47, 48, 54, 60, 65, 66, 67, 70, 71, 83 |
| Control widgets | 2, 3, 4, 21–27, 46, 49, 51, 58, 59, 72, 78, 82 |
| Menus, lists, containers | 1, 28–37, 45, 47, 48, 49, 50, 52, 74, 79 |
| gfx, text, look, locale, platform, print, svg, test | 38–44, 55, 56, 57, 63, 64, 66, 69, 71, 80, 81, 83 |
| Build options and environment variables (feature toggles) | 39, 75, 76 |
| Whole API (`[[nodiscard]]`, index types, versioning) | 77, section 6 D4, section 7 |

---

## 5. Findings

### 🔴 P1 – runtime defects

- [x] 1. [widgets/menu.cpp:468] {P1} {✔} {Compatibility: **none**}
  - **Fix:** PR #425 (`fix/api-p1`): the three `add_item()` overloads for a submenu return `false` for `nullptr`, and a `MenuItem` made from a `nullptr` submenu is a plain item. Test `MenuTest.ANullSubmenuIsRefused` (SIGSEGV without the fix).
  - `Menu::add_item(std::unique_ptr<Menu>)` with `nullptr` dereferences a null pointer.
    - What happens: the overload wraps the submenu in `MenuItem(std::unique_ptr<Menu>)` (`widgets/menu.cpp:468-479`), whose `init_menu_data` writes `submenu_->superitem_ = this` unconditionally (`widgets/menu_item.cpp:525-529`).
    - Contrast: the `MenuItem` overload returns `false` for `nullptr` (`widgets/menu.cpp:427`). The documentation of the `Menu` overloads (`widgets/menu.hpp:129-145`) says nothing about `nullptr`.
    - Triggering condition: any `nullptr` submenu, for example a moved-from `unique_ptr` or a factory that failed. Deterministic.
    - Impact: crash (SIGSEGV).
  - Fix: return `false` for `nullptr` in all three `Menu` overloads before building the item; guard `init_menu_data` as well. No declaration changes, and `false` is what the sibling overload already documents.

- [x] 2. [widgets/channel_control.cpp:74] {P1} {✔} {Compatibility: **none** (vector) / **behavior** (clamp)}
  - **Fix:** PR #425 (`fix/api-p1`), option B (**behavior**): the `ChannelSlider` constructors clamp the channels to 0 ... 32, and `set_channel_count()` accepts `max_channel_count()`. Option A failed because the masks would have needed `std::unique_ptr<bool[]>`, which clang-tidy's C-array checks refuse. Test `ChannelSliderTest.TheConstructorsKeepToThirtyTwoChannels` (`std::out_of_range` without the fix).
  - `ChannelSlider` with more than 32 channels reads past a `std::array<bool, 32>` or throws `std::out_of_range` from a mouse handler.
    - The capacity mismatch:
      - The `ChannelControl` constructors accept any channel count (`widgets/channel_control.cpp:74-91`, only `std::max(count, 0)`).
      - `ChannelSlider` keeps its masks in `std::array<bool, max_channels>` with 32 elements (`widgets/channel_slider.cpp:558`, `:583`).
      - It passes `std::span(mask.data(), count_channels())` on (`:563-564`), so `invoke_channel()` reads past the array (`widgets/channel_control.cpp:219-225`).
      - `in_mask.at(drag_channel_)` throws inside a mouse handler, so an exception crosses the event loop (N2.2).
    - Off by one in addition:
      - The header says "Up to 32 channels" (`widgets/channel_slider.hpp:25`), and the constructor accepts 32.
      - `set_channel_count()` refuses `count >= max_channel_count()` (`widgets/channel_control.cpp:270`), so `set_channel_count(32)` returns `out_of_range`.
    - Impact: out-of-bounds read (undefined behavior); an uncaught exception terminates the program.
  - Fix, option A: size the masks dynamically (`std::vector<bool>` or a small vector). This is the **none** class.
  - Fix, option B: clamp the count in the constructor to `max_channel_count()`. This is the **behavior** class, because a slider created with 40 channels then has 32.
  - Fix, in both options: make `set_channel_count` accept `count == max_channel_count()`. This is **behavior**: a call that failed now succeeds.

- [x] 3. [widgets/slider.cpp:85] {P1} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #425 (`fix/api-p1`): the constructors swap reversed limits (decided 2026-12-16); `set_limits()` keeps refusing them. Test `SliderTest.TheConstructorsSwapReversedLimits`.
  - The `Slider` constructors store `min_value > max_value` unchecked, although `set_limits` refuses that pair (`widgets/slider.cpp:907-908`).
    - `value_for_point` (`:390`) and `set_position` (`:400`) then call `std::clamp(v, min, max)` with `lo > hi`, which is undefined behavior: a precondition of `std::clamp`. libstdc++ checks it only with `_GLIBCXX_ASSERTIONS`, which no preset sets.
    - Triggering condition: a slider constructed with reversed limits (for example a "high to low" scale), then any mouse click or `set_position`.
    - Impact: undefined behavior; in practice a value outside both limits.
  - Fix: normalize in the constructors as the setter does. Either swap the limits, or keep the previous valid pair as `set_limits` does (then only the default 0..100 is available, which is worse). Both are **behavior**: a slider built with reversed limits gets a different range.

- [x] 4. [widgets/slider.cpp:209] {P1} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #425 (`fix/api-p1`): `Slider::key_down()` passes the keys it does not handle to `View::key_down()`, as `ChannelSlider` and `ColorControl` do. Test `SliderTest.SpaceAndEnterLeaveTheValue` (value 1 and five invocations without the fix; Q1 answered).
  - Enter or Space on a focused `Slider` sets its value to 0 or 1 and sends the message.
    - Cause: `Slider::key_down` passes every key it does not handle to `Control::key_down` (`widgets/slider.cpp:209`). That function toggles the value between `control_off` and `control_on` and invokes (`control.cpp:95-104`).
    - Contrast: `ChannelSlider` (`widgets/channel_slider.cpp:262`), `ColorControl` (`widgets/color_control.cpp:746`), `ColorWell`, `Switch` and `CheckBox` bypass `Control::key_down` exactly for this reason. ADR-012 lists the deviation only for `ChannelSlider`.
    - Unverified: whether `key_up` (`widgets/slider.cpp:228`) invokes a second time.
    - Triggering condition: a user presses Enter or Space while the slider has the focus. That is a common path: Enter is also the default-button key of dialogs.
    - Impact: wrong data. The user's setting is replaced by 0 or 1 and sent to the application.
  - Fix: handle Enter and Space in `Slider::key_down`, either as "invoke with the current value" or by passing them to `View::key_down`; mark the deviation in ADR-012. This is **behavior**: the key no longer changes the value.

- [x] 5. [layout/abstract_layout.cpp:231] {P1} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #425 (`fix/api-p1`): from its own proxy to its first owner, the layout hands its explicit sizes and alignment on, where the owner has none of its own; visibility stays the owner's. Test `LayoutTest.ExplicitSizesSetBeforeTheOwnerGoToIt`.
  - Explicit sizes, alignment and visibility set on a layout before it gets an owner are lost.
    - Cause: `AbstractLayout::owner_changed` replaces the `DataProxy` that holds them with a new `ViewProxy`, and the reverse when the owner goes (`layout/abstract_layout.cpp:231-237`). The header (`layout/abstract_layout.hpp:21-23`) says only that the owner's values are used.
    - Triggering condition: the usual order of building:

      ```cpp
      auto l = std::make_unique<GroupLayout>(...);
      l->set_explicit_max_size(...);
      view->set_layout(std::move(l));
      ```

      Deterministic.
    - Impact: wrong layout, silently. The explicit size never takes effect.
  - Fix: when the owner changes, copy the values that were set from the old proxy into the new one (the owner's own explicit values take precedence or are merged; to be decided). This is **behavior**: values that were dropped now take effect.

- [x] 6. [messenger.cpp:123] {P1} {Compatibility: **behavior**}
  - **Fix:** PR #425 (`fix/api-p1`): a synchronous `send_message()` to a looper that was not started returns `not_found` at once (decided 2026-12-16), with or without a time limit. `wait_for_looper_quit()` is unchanged: a looper that never ran also ends when its owner destroys it. Test `MessengerTest.ALooperThatWasNotStartedAnswersNothing` (hangs without the fix).
  - A synchronous `Messenger::send_message(msg, reply, timeout)` or `wait_for_looper_quit` with `infinite_timeout` to a looper that has not been run yet blocks until that looper is destroyed.
    - Cause: the guard rejects only a call from the target's own thread, through `port->thread()` (`messenger.cpp:123`, `:152`; the reviewer cites `:290`/`:319` in the overloads). The thread is not set before `run()`.
    - The application itself guards this case internally with `port->has_started()` (`application.cpp:641`); the public API has no such check.
    - Triggering condition: in `main`, before `app.run()`, a synchronous send to the application, or a send to a window that was constructed but not yet run.
    - Impact: hang. When the target is the application itself, the program never continues.
  - Fix: fail at once with an error (for example `not_found` or a new `ErrorCode`) when the target was never started. This is **behavior**: a call that hung now returns an error. A new `ErrorCode` enumerator is source compatible unless callers `switch` over `ErrorCode` exhaustively with `-Werror`.

### 🟠 P2 – wrong or inconsistent state

#### Core & messaging

- [x] 7. [looper.cpp:486] {P2} {✔} {Compatibility: **behavior** / **source**}
  - **Fix:** PR #435 (`fix/api-p2-core`): option A (**behavior**): every own-thread function of `Looper` and the filter and chain functions of `Handler` assert and change nothing from another thread (ADR-138). Test `LooperTest.CallsFromAnotherThreadAreIgnored`.
  - Calls from the wrong thread behave differently in release builds, where assertions are off.
    - `Looper::add_handler` asserts and also returns early (`looper.cpp:480-493`).
    - Every other own-thread call asserts and then carries on, which is a data race: `quit` (`:351`), `post_message` (`:471`), `remove_handler` (`:497`), `lock` (`:552`), `add_common_filter`/`remove_common_filter` (`:315`/`:326`).
    - Some calls are not checked at all:
      - `set_preferred_handler` (`:536`) has no assertion, although ADR-019 says it has one.
      - `Handler::add_filter`, `remove_filter` and `set_next_handler` (`handler.cpp:719`, `:728`, `:753`) have none, although the looper thread walks their lists during dispatch, just as it walks the common filters, which are checked.
    - `looper.hpp:40-44` documents "an assertion" for all of these.
  - Fix, option A: refuse uniformly, as `add_handler` does, and assert everywhere. This is **behavior**: racing calls become no-ops.
  - Fix, option B: return `std::expected` with an error. This is **source**: `void` results become `std::expected`.

- [x] 8. [messenger.cpp:27] {P2} {✔} {Compatibility: **behavior** / **source**}
  - **Fix:** PR #435 (`fix/api-p2-core`): the constructor makes an invalid messenger for a handler of another looper; `Invoker::set_target(handler, looper)` and `Menu::set_target_for_items(handler)` return `std::expected` (**source**). Test `InvokerTest.ATargetInAnotherLooperIsRefused`.
  - A handler of another looper is handled in four ways:
    - `Looper::post_message` → `invalid_argument` (`looper.cpp:473`);
    - `Messenger::set_to` → `invalid_argument` (`messenger.cpp:44-57`);
    - the constructor `Messenger(handler, looper)` silently targets the handler's own looper and ignores `looper` (`messenger.cpp:27-42`), which `messenger.hpp:48-55` does not mention;
    - `set_preferred_handler` and `set_next_handler` assert and ignore it.
  - `Invoker::set_target(handler, looper)` returns `void` (`invoker.hpp:70`), so a mismatch or an unattached handler leaves an invalid target without an error, while `Messenger::set_to` reports the same case.
  - Fix:
    - Make the constructor produce an invalid messenger on a mismatch, as `set_to` does. This is **behavior**.
    - Make `Invoker::set_target` return `std::expected<void, Error>`. This is **source**.

- [x] 9. [clipboard.cpp] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #435 (`fix/api-p2-core`): `commit()` commits to the window system first and changes nothing in the process when it refuses; a nested `lock()` keeps the pending data (marked deviation). Test `ClipboardTest.ARefusedCommitChangesNothingInTheProcess`.
  - `Clipboard::commit` reports a platform error after the commit has already happened inside the process.
    - Order: it updates the shared store and the change count, then calls `platform->set_clipboard` (`upload_to_system`). A platform failure is returned, but the in-process clipboard has changed.
    - A nested `lock()` (the lock is recursive) downloads again and discards the outer holder's uncommitted `data()`. That may mirror Haiku (unverified).
  - Fix: either commit to the system first and roll back on failure, or return success with a separate "not shared with the system" status. Make the nested `lock()` keep the pending data. Both are **behavior**.

- [x] 10. [application.cpp:1130] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #435 (`fix/api-p2-core`): with another directory the new server starts before the old one goes; the same directory restarts with a new token, on purpose (Q5). Test `RemoteControlTest.AFailedMoveKeepsWhatListens`.
  - `Application::enable_remote_control` destroys the running server before it starts the new one, so a failed re-enable leaves remote control off.
    - Contrast:
      - `start_recording` refuses while a recording runs (`invalid_argument`, `remote/recording.cpp:232`).
      - `use_platform` and `set_app_metadata` refuse while running.
    - Probably intended: the new server may use the same endpoint path. But the caller is not told that the old one is gone, and the documentation does not say that a second call restarts.
  - Fix: on failure, restart the old server, or document that a failed call leaves remote control off. Either is **behavior**, or **none** if only the documentation is changed.

- [x] 11. [message_runner.cpp:46] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #435 (`fix/api-p2-core`): the constructor refuses a count below -1, as `set_count()` does (`init_check()` gives `invalid_argument`). Test `MessageRunnerTest.InvalidRunnersAndStartSending`.
  - The `MessageRunner` count domain differs between the constructor and the setter.
    - The constructor accepts any negative count as "unlimited" (`the_count != 0`, `message_runner.cpp:46`); `count()` then returns, for example, -5.
    - `set_count` refuses anything below -1 (`:149`; `message_runner.hpp:74`).
    - The constructor's own documentation says both "a negative count is unlimited" and "-1 for no limit".
  - Fix: treat every negative count as -1 in both places, or refuse below -1 in both. **behavior**.

- [x] 12. [application.cpp:402] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #435 (`fix/api-p2-core`): option **none**: the documentation says "once `run()` was called", which is what the functions check.
  - `use_platform` and `set_app_metadata` are documented as refused "while running", but the code checks "ever ran". They test `thread() != id()` (`application.cpp:402`, `:421`), and `thread_` is never reset, so both also fail after `run()` has returned.
  - Fix: reset the thread id at the end of `run()`, or change the documentation to "after `run()` was called". **behavior** / **none**.

#### View, Window & layout

- [x] 13. [layout/space_layout_item.cpp:124] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): a changed flag invalidates the layout. Test `LayoutTest.EveryKindOfItemInvalidatesWhenItChanges`.
  - `SpaceLayoutItem::set_visible` only stores the flag; it neither invalidates nor relayouts.
    - Contrast: `AbstractLayout::set_visible` invalidates `layout()` (`layout/abstract_layout.cpp` ~243). `ViewLayoutItem::set_visible` goes through `View::hide()`/`show()`, which call `invalidate_parent_layout()` (`view.cpp:710-726`).
    - Effect: hiding glue or a strut, or a `CardLayout` page that is a space item, shows only after some other invalidation.
  - Fix: invalidate the owning layout when the flag changes. **behavior** (now immediate).

- [x] 14. [layout/abstract_layout_item.cpp:39] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): every `set_explicit_*` invalidates when the value changes: `AbstractLayoutItem`, `SpaceLayoutItem`, and `AbstractLayout` without owner. Same test.
  - Whether `set_explicit_*` invalidates depends on the concrete class:
    - `View::set_explicit_*` invalidates (`view.cpp:1578-1603`);
    - `SpaceLayoutItem::set_explicit_*` invalidates (`layout/space_layout_item.cpp:78ff`);
    - `AbstractLayoutItem::set_explicit_*` does not (`layout/abstract_layout_item.cpp:39ff`);
    - `AbstractLayout::set_explicit_*` invalidates only with an owner, through the `ViewProxy`. A nested layout without an owner uses the `DataProxy` and is never invalidated (`layout/abstract_layout.cpp:177ff`).
  - Fix: every `set_explicit_*` invalidates its layout when the value changes. **behavior**.

- [x] 15. [layout/split_layout.cpp:262] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): the item overload lays out anew when the weight changes. Test `SplitViewTest.AWeightOfAnItemTakesEffectAtOnce`.
  - `SplitView::set_item_weight(LayoutItem*, float)` is documented to take effect "at the next layout" (`layout/split_view.hpp:113-114`), but it only writes `info->weight` (`layout/split_layout.cpp:262-265`).
    - The weight is read only when the layouters are rebuilt (`:1078`), which happens only after `layout_invalidated`. A relayout without invalidation, such as a resize, keeps the old weight.
    - Contrast:
      - the overload `set_item_weight(index, weight, invalidate)` (`layout/split_view.hpp:109`) updates the layouters at once;
      - `GroupLayout::set_item_weight` (`layout/group_layout.hpp:62`) always invalidates.

      That makes three behaviors for one concept.
  - Fix: invalidate in the pointer overload, as in the other two. **behavior**.

- [x] 16. [layout/layout.cpp:84] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): a second item of `add_view()` for a view in the layout is refused (`nullptr`), as the same item is; other items of a view, such as a menu field's label, still join. Test `LayoutTest.AddViewMakesTheViewAChildOfTheTarget`.
  - `Layout::add_view(View*)` and `add_item` do not check whether the view already has an item in this layout.
    - Effect: `layout->add_view(child)` after `View::add_child(child)`, which already adds the view to the layout (`view.cpp:93`), creates a second item, and the view is placed in two cells.
    - Contrast: `View::add_child` can never add the same child twice.
  - Fix: return the existing item, or `nullptr`, when the view is already in the layout. **behavior**.

- [x] 17. [view.cpp:245] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): width and height stop at 0. Test `ViewTest.TheSizeStopsAtZero`.
  - `View::resize_by` and `resize_to` accept negative sizes: the frame becomes inverted, and `frame_resized()` receives negative values (`view.cpp:245-297`).
    - Contrast: `Window::resize_to` clamps to its size limits (`window.cpp:966-971`).
    - ADR-007 says that "views, layout and surfaces never see a negative size"; that holds only when the size comes from the window.
  - Fix: clamp the width and height at 0 in `resize_by`. **behavior**.

- [x] 18. [layout/space_layout_item.cpp:78] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): `SpaceLayoutItem` keeps its explicit values apart from the constructor's; an unset part takes the constructor's value again. Test `LayoutItemTest.ViewItemsAndSpaceItemsTakeExplicitSizes`.
  - `set_explicit_*` with `size_unset` means two things.
    - On `View` and `AbstractLayoutItem` the unset parts are stored, so an unset size clears the override.
    - On `SpaceLayoutItem` an unset part keeps the old value (`layout/space_layout_item.cpp:78-115`), so the override can never be cleared.
    - Both documentation comments use the word "keeps".
  - Fix: store unset parts in `SpaceLayoutItem` as well; reword the documentation. **behavior**.

- [x] 19. [view.hpp:406] {P2} {Compatibility: **behavior** / **source**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): option B: the documentation of `is_hidden()` names the difference (the window does not count), and that of `show()` the stop at level 0 (Q4).
  - `View::is_hidden()` ignores the window: a view in a hidden window reports `false` (`view.cpp:728`).
    - Haiku's `IsHidden()` includes the owner window.
    - Under rule K5 (N2.8) a changed meaning needs a new name or a documented difference; this has neither.
  - Fix:
    - Option A: include the window (**behavior**).
    - Option B: keep the meaning and document it.
    - Option C: rename it to `is_hidden_itself()` or similar (**source**).

- [x] 20. [view.cpp:603] {P2} {Compatibility: **behavior** / **none**}
  - **Fix:** PR #436 (`fix/api-p2-layout`): stop at the root (**behavior**), as Haiku's `ConvertToScreen()`; also for `convert_to_window()` and back. Test `ViewTest.WithoutAWindowConversionsStopAtTheRoot`.
  - Without a window, `View::convert_to_screen` is documented to answer "in the coordinates of its root view". It actually returns the root's parent coordinates: the root's `frame.x0/y0` is added, because `is_surface_root()` is false (`view.cpp:603-613`).
  - Fix: stop at the root (**behavior**), or correct the documentation (**none**).

#### Control widgets

- [x] 21. [widgets/button.cpp:204] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): Space and Enter toggle a toggle button (marked deviation). Test `ButtonTest.AToggleButtonTogglesFromTheKeyboard`.
  - A toggle `Button` can be switched only on from the keyboard or by an accessibility click.
    - Cause: `key_down` always calls `set_value(control_on)` (`widgets/button.cpp:204`), and `invoke()` resets the value only for buttons that are not toggles (`:345`). The mouse does toggle (`:161-164`, `:312-313`).
    - Contrast: `PictureButton` in two-state mode (`widgets/picture_button.cpp:75`) and `Switch` toggle from the keyboard.
    - Inherited from Haiku, but not marked (ADR-012).
  - Fix: for `Behavior::toggle`, invert the value in `key_down`. **behavior**.

- [x] 22. [widgets/channel_control.cpp:392] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): `value()` follows the clamped current channel and the control draws anew; a batch is all or nothing; `set_limit_labels_for` draws anew and still accepts channels added later. Test `ChannelControlTest.NewLimitsMoveTheControlsValue`.
  - `ChannelControl::set_limits` and `set_limits_for` clamp `channel_values_` (`widgets/channel_control.cpp:392-414`, `:451-466`), but update neither `Control::value_` nor the drawing.
    - Effect: `value()` and the scripting property "be:value" can lie outside the new limits.
    - Contrast: `set_all_value` (`:316`), `stuff_values` (`:508`) and `set_current_channel` (`:256`) do synchronize it.
    - `set_limit_labels_for` accepts any channel silently and does not invalidate, while `set_limit_labels` does (`:466` vs `:473`).
  - Fix: synchronize `value_` and invalidate in all of them. **behavior**.

- [x] 23. [widgets/scroll_bar.cpp:259] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): the constructors normalize the range as `set_range` does and keep the value within it. Test `ScrollBarTest.TheValueStaysWithinTheRange`.
  - The `ScrollBar` constructors skip `set_range`'s handling of NaN, rounding and `min > max`. They leave `value_ = 0` even when 0 lies outside [min, max], which contradicts the documentation of `value()` ("within the range").
  - Fix: run the constructor's arguments through the same normalization as `set_range`. **behavior**.

- [x] 24. [widgets/status_bar.cpp:287] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): the value is lowered to a new maximum; a negative or NaN maximum is 0. Test `StatusBarTest.ANewMaximumKeepsTheValueWithinIt`.
  - `StatusBar::set_max_value` does not clamp the current value, so `current_value()` can exceed `max_value()`. That contradicts `widgets/status_bar.hpp:103` ("from 0 to max_value()"). A negative maximum is not handled.
  - Fix: clamp the current value to [0, max] and treat a negative maximum as 0. **behavior**.

- [x] 25. [widgets/text_view.cpp:1099] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): `set_text` sends no modification message (ADR-140, marked deviation). Test `TextFieldTest.SetTextSendsNoModificationMessage`.
  - `TextField::set_text` sends the modification message twice, first for the deletion and then for the insertion (`widgets/text_view.cpp:1099`/`:1103` → `text_input.cpp:135`/`:144`), also when the text does not change.
    - Contrast: most other setters of a control send nothing at all (finding 51).
  - Fix: send at most one message, and none when the text is unchanged. **behavior**.

- [x] 26. [widgets/spinner.cpp:226] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): text that is no number keeps the value and shows it again. Tests `SpinnerTest.ValuesStayInTheirRange` and `OverlongNumbersSaturate`.
  - Text that is not a number becomes 0 in `Spinner` (`widgets/spinner.cpp:226-245`, documented at `widgets/spinner.hpp:110`), while `DecimalSpinner` keeps the old value (`widgets/decimal_spinner.cpp:303`, marked as a NewGUI change).
    - The fix was made in one sibling only.
  - Fix: keep the old value in `Spinner` as well. **behavior**.

- [x] 27. [widgets/spinner.cpp:201] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #437 (`fix/api-p2-controls`): `set_range` of both spinners asserts and ignores a reversed pair (and NaN) under ADR-141. Test `SpinnerTest.AReversedRangeIsRefused`. The other treatments of `min > max` follow with finding 46.
  - `Spinner::set_range` and `DecimalSpinner::set_range` accept `min > max`, and `set_value` then clamps to min first, giving value = min > max (`widgets/spinner.cpp:201`, `widgets/decimal_spinner.cpp:273`).
    - This is one of the four treatments of `min > max` (finding 46). It is listed here on its own because the result breaks the value's invariant.
  - Fix: see finding 46. **behavior**.

#### Menus, lists & containers

- [x] 28. [widgets/menu.cpp:579] {P2} {✔} {Compatibility: **none**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): `nullptr` gives -1 and removes nothing. Test `MenuItemTest.SubmenusAreFoundAndRemovedByTheirMenu`.
  - `Menu::index_of(const Menu*)` with `nullptr` returns the index of the first plain item, because it compares `item->submenu() == submenu` and a plain item's submenu is `nullptr` (`widgets/menu.cpp:579-587`).
    - So `remove_item(static_cast<Menu*>(nullptr))` removes the first item without a submenu (`:550`).
    - The documentation (`widgets/menu.hpp:173`) promises -1 and `nullptr`.
    - Contrast: `ListView::index_of` (`widgets/list_view.cpp:788`) and `TabView::index_of` (`widgets/tab_view.cpp:960`) check for `nullptr`.
  - Fix: return -1 for `nullptr`. **none**.

- [x] 29. [widgets/outline_list_view.cpp:274] {P2} {✔} {Compatibility: **none**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): `add_list` refuses a list holding `nullptr` and adds none of it, as `ListView::add_list` does (ADR-138), instead of skipping it. Test `OutlineListViewTest.TheFullListGrowsAtItsEdgesAndRefusesStrangers`.
  - `OutlineListView::add_list(items, index)` inserts item i at `index + i` (`widgets/outline_list_view.cpp:274-277`). A skipped `nullptr` still uses up a position, so the later items land between existing ones: `[A, nullptr, B]` at 0 into `[X, Y]` gives `[A, X, B, Y]`.
  - Fix: advance the index only after a successful add. **none** (the documented order holds again).

- [x] 30. [widgets/list_view.cpp:1218] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): a single selection list ignores `extend` and selects the first item of a range. Test `ListViewTest.ASingleSelectionListKeepsOneItem`.
  - In single-selection mode, `ListView::select(i, extend = true)` and `select(a, b)` select several items: `do_select` never checks `list_type_` (`widgets/list_view.cpp:1218-1227`, `:1257-1284`).
    - `invoke()` then reports only `first_selected_` (`:965-966`).
    - Contrast: `ColumnListView::add_to_selection` enforces single selection (`widgets/column_list_view.cpp:416-417`).
    - Possibly inherited from Haiku (unverified).
  - Fix: ignore `extend` and clamp ranges to one item in single-selection mode. **behavior**.

- [x] 31. [widgets/list_view.cpp:1293] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): `do_deselect` reports a change only for a selected item. Test `ListViewTest.EveryChangeOfTheSelectionNotifiesOnceLast`.
  - `ListView::deselect(i)` notifies when nothing changed: `do_deselect` returns `true` for every valid index, also for an item that is not selected (`widgets/list_view.cpp:1293-1321`). `deselect()` then calls `selection_changed()` and sends the selection message (`:997-1001`).
    - Contrast: `select()` on a selected item does not notify. `ColumnListView::deselect` returns early for a row that is not selected (`widgets/column_list_view.cpp:402`).
  - Fix: return `true` only when the item was selected. **behavior** (fewer notifications).

- [x] 32. [widgets/list_view.cpp:1457] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): swap, move and replace call `notify_selection()` as their last step. Same test.
  - In `ListView`, swap, move and replace skip the selection message.
    - These paths call only the `selection_changed()` hook (`widgets/list_view.cpp:1457`, `:1490`, `:1529`).
    - select, remove, sort and `make_empty` go through `notify_selection()`, which calls the hook and sends the message (`:1396-1401`).
    - `ColumnListView::swap_rows` sends it (`widgets/column_list_view.cpp:890-894`).
    - In addition, `do_move_item` and `do_replace_item` call the hook *before* `recalc_item_tops` and the invalidation. That contradicts the rule stated at the swap code ("the hook comes last, it may change the list", `:1453-1455`).
  - Fix: use `notify_selection()` as the last step in all three. **behavior** (an additional message; the hook sees the final state).

- [x] 33. [widgets/outline_list_view.cpp:214] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): `add_item` and `add_list` refuse an index out of range, as the base does (listed among the differences). Test `OutlineListViewTest.TheFullListGrowsAtItsEdgesAndRefusesStrangers`.
  - `OutlineListView::add_item(item, index)` clamps the index (`widgets/outline_list_view.hpp:99-101`, `.cpp:214-218`), while the base `ListView::add_item` refuses it and destroys the item (`widgets/list_view.hpp:134-136`, `.cpp:561`).
    - So the same call through a `ListView*` behaves differently: the override changes the contract of its base (Liskov substitution).
    - The class's list of differences (`widgets/outline_list_view.hpp:34-46`) does not mention it.
  - Fix: refuse as the base does. **behavior**.

- [x] 34. [widgets/outline_list_view.cpp:361] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): the selection is notified first, while both lists agree. Test `OutlineListViewTest.MakeEmptyNotifiesWhileBothListsAgree`.
  - `OutlineListView::make_empty` clears `full_list_` and `hidden_` before `ListView::make_empty()` notifies (`widgets/outline_list_view.cpp:361-365`). The hook therefore sees `full_list_count_items() == 0` while `count_items() > 0`.
    - Contrast: its own `take_item` deselects first and notifies at the end (`:993-1018`).
  - Fix: clear both lists after the base call, or notify at the end. **behavior** (only a hook that reads both counts notices).

- [x] 35. [widgets/list_view.cpp:1503] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): the old item comes back deselected. Test `ListViewTest.EveryChangeOfTheSelectionNotifiesOnceLast`.
  - `ListView::replace_item` returns the old item still selected: `do_replace_item` never deselects it (`widgets/list_view.cpp:1503-1545`).
    - Contrast: `remove_item` documents and returns a deselected item (`widgets/list_view.hpp:151`).
  - Fix: deselect before returning. **behavior**.

- [x] 36. [widgets/list_item.hpp:63] {P2} {Compatibility: **source**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): the four setters are private, `ListView` and `OutlineListView` friends (**source**). Test `ListViewTest.TheTypeAndTheExceptedRangeLimitTheSelection`.
  - `ListItem` exposes `select()`, `deselect()`, `set_expanded()` and `set_outline_level()` publicly (`widgets/list_item.hpp:63-65`, `:107`, `:113`).
    - Calling them on an item in a list bypasses the list's `first_selected_` cache: `current_selection()` returns -1 while the item is drawn selected (`widgets/list_view.cpp:932`).
    - Contrast: `Row` in `ColumnListView` keeps these read-only (`widgets/column_list_view.hpp:159-162`).
  - Fix: make the setters private, with `ListView` and `OutlineListView` as friends. **source**: callers that set the state on a free item must use the list.

- [x] 37. [widgets/tab_view.cpp:510] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #438 (`fix/api-p2-lists`): an index out of range returns at once; `remove_tab` selects the next tab itself. Tests `TabViewTest.TabsAreAddedRemovedAndReplaced` and `RemovingTheSelectedFirstTabSelectsTheNextOne`.
  - `TabView::select(out of range)` is documented to "keep the selection" (`widgets/tab_view.hpp:189`), but it does more (`widgets/tab_view.cpp:510-536`, `:555-562`):
    - it re-runs deselect and select on the current tab and moves the focus tab;
    - with no selection, `set_focus_tab(-1)` wraps and focuses the last tab.
  - Fix: return at once for an index out of range. **behavior**.

#### gfx, text, look, locale, platform, print

- [x] 38. [text/font_text_system.cpp:449] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): `code_points` returns `std::nullopt` for an unknown font, as `glyph_outline` does. Test `FontTextSystemTest.GlyphOutlinesComeFromTheFont`.
  - `FontTextSystem` treats an unknown `FontId` in two ways:
    - `glyph_outline` returns `std::nullopt`;
    - `code_points` (through `font()`) silently returns the cmap of the plain font (`text/font_text_system.cpp:449-467`, `:819-838`, `:1260-1273`).
    - The base documentation (`text/text_system.hpp:405`) says that `std::nullopt` means "cannot tell".
    - Effect: `Font::includes_block` can answer for the wrong font.
  - Fix: return `std::nullopt` for an unknown id. **behavior**.

- [x] 39. [gfx/backend_registry.cpp:85] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): the suggested contract for both: a name given or set must exist (`not_found`); without one, the candidates are tried by priority; `preferred = {}` for both. The factory signatures stay (no **source** change for third-party backends). Tests `BackendRegistryTest.SelectsByNameAndPriority`, `TheEnvironmentChoosesTheBackend` and `WithoutANameTheNextBackendIsTriedWhenOneFails`.
  - `BackendRegistry::create_preferred` and `PlatformRegistry::create_preferred` disagree (`gfx/backend_registry.cpp:85-100` vs `platform/platform_registry.cpp:83-112`):
    - **Unknown name.** The backend version silently falls back to the highest priority for an unknown name from the argument or from `NGUI_BACKEND`. The platform version returns `not_found` without a fallback.
    - **Failing factory.** If the chosen backend factory fails, the backend version returns `not_supported` and does not try the next one. Without a name, the platform version tries every candidate until one works.
    - **Factory signature.** `std::unique_ptr` (`nullptr` = failure) vs `std::expected`.
    - **Default argument.** Only the platform version has `preferred = {}`.
  - Fix: one contract for both. The suggestion: an explicit name must exist (`not_found`); without a name, try the candidates by priority. **behavior** for both, depending on the side chosen. Aligning the factory signatures is **source** for third-party backends or platforms.

- [x] 40. [gfx/bitmap.cpp:212] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): `floor` for the points and `ceil` for the size, documented. Test `BitmapTest.FractionalPartsRoundAsTheConstructor`.
  - `Bitmap` rounds float pixel values in three ways:
    - the constructor rounds sizes up with `ceil` (`gfx/bitmap.cpp:43-44`);
    - `import_bits(..., Point from, Point to, Size size)` truncates toward zero (`:212` and the casts of the size), undocumented: -0.5 becomes 0, and a size of 1.9 becomes 1;
    - `Region::contains(Point)` deliberately switched from Haiku's truncation to `floor`, because truncation is wrong for negative values (`gfx/region.hpp` class documentation, `.cpp:219-222`).
  - Fix: `floor` for positions and `ceil` for sizes in `import_bits`, documented. **behavior**.

- [x] 41. [gfx/bitmap.cpp:59] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): the constructor refuses every negative value but -1. Same test.
  - `any_bytes_per_row` (-1) is handled differently: the `Bitmap` constructor accepts any negative value as "padded rows" (`gfx/bitmap.cpp:59`), while both `import_bits` overloads accept only exactly -1 and refuse other negative values (`:172`, `:200`).
  - Fix: refuse every negative value except -1 in the constructor as well. **behavior**.

- [x] 42. [gfx/path.cpp:100] {P2} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): decided: documented as geometric bounds; callers outset them by the stroke before joining them. `Rect::operator|` stays (**none**).
  - `Path::bounds()` and `Polygon::frame()` build a half-open `Rect` from the extreme points (`gfx/path.cpp:100-112`, `gfx/polygon.cpp:45-57`). `Shape::bounds()` inherits this, and `gfx/polygon.hpp:38` calls the result "half-open". The consequences:
    - a horizontal or vertical line, or a single point, gives `is_empty() == true`;
    - `Rect::operator|` then ignores those bounds completely;
    - the maximum point is outside its own bounds (`contains` is `false`).
  - For continuous geometry the extremes are the right bounds, so this matters mainly for the union of bounds and for the empty test.
  - Fix: document that these are geometric bounds, and let `operator|` include zero-area rectangles that come from geometry, or give the bounds a minimum size of 0 that is not "empty". To be decided. **behavior**.

- [x] 43. [print/print_job.cpp:263] {P2} {Compatibility: **behavior**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): every field is normalized where it is stored, also for the print panel's result. Test `PrintJobTest.SettingsAreKeptAsTheGettersReadThem`.
  - `PrintJob::set_settings` normalizes inconsistently (`print/print_job.cpp:263-309`):
    - it corrects `copies` and `scale` when they are set;
    - it corrects `first_page` and `last_page` only in their getters, so `settings().first_page` can be 0 while `first_page()` returns 1;
    - margins are never validated.
  - Fix: normalize every field in `set_settings`. **behavior**.

- [x] 44. [look/palette.cpp:232] {P2} {✔} {Compatibility: **none**}
  - **Fix:** PR #439 (`fix/api-p2-gfx`): a role out of range asserts and is ignored; `get` returns transparent black (ADR-138). Test `PaletteTest.AnUnknownRoleThrowsNothing`.
  - `Palette::get` and `Palette::set` use `.at()`, so a `ColorRole` value out of range (only possible through a cast) throws `std::out_of_range` across the API, against N2.2 ("No exception crosses the API").
  - Fix: check and return a default color or ignore the call. **none** for valid callers.

### 🟡 P3 – sibling operations with different contracts

#### Failure handling

- [x] 45. [widgets/list_view.cpp:599] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #444 (`fix/api-p3-ownership`): `Menu::add_list()` and `ColumnListView::add_rows()` check every element first and add all or none; an empty batch succeeds, in `OutlineListView::add_list()` too.
  - A batch add has four failure behaviors:
    - `ListView::add_list` is all or nothing (`widgets/list_view.cpp:599-606`);
    - `OutlineListView::add_list` skips `nullptr` and returns `false` only for an empty vector (`widgets/outline_list_view.hpp:104-116`), while the base returns `true` for an empty vector;
    - `Menu::add_list` stops at the first failure and destroys the rest (`widgets/menu.cpp:486-494`);
    - `ColumnListView::add_rows` skips the failing row and goes on (`widgets/column_list_view.cpp:794-807`).
  - Fix: one contract, for example "all or nothing; an empty vector succeeds". **behavior** for three of the four.

- [x] 46. [widgets/slider.cpp:907] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): `Slider::set_limits()` asserts and keeps reversed limits and draws anew for new ones; `ScrollBar` keeps Haiku's 0 .. 0 for a reversed range, recorded in ADR-141 as the one exception; `ChannelControl` and the spinners already refused.
  - `min > max` is handled in four ways:
    - `Slider::set_limits` ignores it silently (`widgets/slider.cpp:907`);
    - `ChannelControl::set_limits` returns `invalid_argument` (`widgets/channel_control.cpp:453`);
    - `ScrollBar::set_range` turns it into 0..0 (`widgets/scroll_bar.cpp:764`);
    - `Spinner` and `DecimalSpinner` accept it (finding 27).
  - In addition, `Slider::set_limits` does not invalidate when the value stays the same, although the thumb position depends on the range.
  - Fix: one contract for every range setter. **behavior**; if all of them are to return `std::expected`, **source** for `Slider`, `ScrollBar` and the spinners.

- [x] 47. [layout/layout.cpp:134] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #444 (`fix/api-p3-ownership`): `Layout`/`GroupLayout`/`SplitLayout`/`SplitView`, `ColumnListView::add_row()`/`add_rows()` and `move_column()` refuse an index out of range (`index == count` appends); `Menu::remove_items()` answers as `ListView::remove_items()`. `GridLayout` keeps placing by cell.
  - An index out of range is handled differently by siblings:
    - **refuse** (the item is destroyed): `ListView::add_item`, `Menu::add_item`, `ListView::move_item`, `Menu::move_item`;
    - **append silently:** `Layout::add_item(index)` (`layout/layout.cpp:134`) and `ColumnListView::add_row` (`widgets/column_list_view.hpp:653-654`);
    - **ignore the index** (documented): `GridLayout::add_item(index, …)`;
    - **clamp:** `OutlineListView::add_item` (finding 33) and `ColumnListView::move_column` (`widgets/column_list_view.cpp:569`).
  - Range removal:
    - `ListView::remove_items` refuses a negative index and returns `true` for a count of 0 (`widgets/list_view.cpp:707-714`).
    - `Menu::remove_items` clamps a negative index to 0, so `remove_items(-2, 3)` removes item 0; it returns `false` when nothing was removed (`widgets/menu.cpp:535-547`, `.hpp:169`).
  - `View::add_child(child, before)` fails and destroys the child when `before` is not a child.
  - Fix: one contract (suggested: refuse, and allow `index == count` as "append"). **behavior**.

- [x] 48. [layout/layout_item.hpp:66] {P3} {Compatibility: **source**}
  - **Fix:** PR #444 (`fix/api-p3-ownership`): ADR-138: a refused object is destroyed. `LayoutItem::take_view()` is documented as the one exception; `CardView`/`GridView`/`GroupView::set_layout()` say that `nullptr` keeps their layout.
  - What happens to a passed `std::unique_ptr` on failure:
    - **destroyed, with `nullptr` or `false` as the result:** `View::add_child` (`view.cpp:106-119`), `Layout::add_view`/`add_item`, `GridLayout::add_*`, `Window::open_popup` (`window.cpp:2253`), `ListView::add_item`, `Menu::add_item`;
    - **returned on failure, with the inverse convention (`nullptr` on success):** `LayoutItem::take_view` (`layout/layout_item.hpp:66`);
    - **a layout of the wrong type is destroyed:** `CardView`, `GridView` and `GroupView::set_layout`, whereas `View::set_layout(nullptr)` removes the current layout.
  - `ColumnListView::add_row` and `add_column` refuse a row or column that belongs to a list (`widgets/column_list_view.cpp:776-779`, `:547-550`). Since the argument is destroyed on return, a caller who got there through double ownership already holds a dangling pointer; the documentation says so (`.hpp:647-649`). `ListView` and `Menu` have no such check.
  - Fix:
    - Decide whether failure hands the object back. If it does, results become `std::expected<T*, std::pair<Error, std::unique_ptr<T>>>` or similar: **source**.
    - Otherwise only `take_view` is the exception, and it should be documented as such: **none**.

- [x] 49. [widgets/column_list_view.cpp:526] {P3} {Compatibility: **source**}
  - **Fix:** PR #444 (`fix/api-p3-ownership`): `Tab::set_view()`, `ColumnListView::add_status_view()`, `Row::set_field()`, `GroupBox::set_label(view)` and `Alert::set_icon()` return the replaced object; `Separator` draws its string only without a label view.
  - Replacing a contained object treats the old one differently:
    - **returns it:** `ListView::replace_item`, `ScrollView::set_target` (`widgets/scroll_view.hpp:141`), `Separator::set_label(std::unique_ptr<View>)` (a label string and a label view can then exist at the same time, `widgets/separator.cpp:238-267`);
    - **destroys it:** `Tab::set_view`, `ColumnListView::add_status_view` (`widgets/column_list_view.cpp:526`), `Row::set_field`, `GroupBox::set_label(std::unique_ptr<View>)` (string and view exclude each other, `widgets/group_box.cpp:158`).
  - Icons:
    - `Alert::set_icon(std::unique_ptr<Bitmap>)` takes ownership and returns `void`;
    - `Control::set_icon(const Bitmap*)` copies and returns `std::expected`;
    - `Notification::set_icon` returns `invalid_argument` for an invalid bitmap (`notification.hpp:136`).
  - Fix: setters of an owned object return the old one. **source** for the setters that return `void` today.

- [x] 50. [widgets/outline_list_view.hpp:117] {P3} {Compatibility: **source**}
  - **Fix:** PR #444 (`fix/api-p3-ownership`): `OutlineListView::remove_subtree()` returns the item with its subitems in full-list order; `add_list()` puts them back.
  - Removing a tree node: `OutlineListView::remove_item` destroys the sub-items (`widgets/outline_list_view.hpp:117-127`), while `ColumnListView::remove_row` returns the row with its sub-rows (`widgets/column_list_view.hpp:669`). Both are documented, but they are opposite.
  - Fix: return the subtree in `OutlineListView` as well (for example as a vector). **source**.

#### Notifications

- [x] 51. [widgets/spinner.cpp:222] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): `Spinner`/`DecimalSpinner::set_value()` invoke no longer, steps and taken text do; `ColorControl` and `ColorWell` get a modification message for the drag and the open picker and invoke once at the end. `ScrollBar::value_changed()` stays the scrolling mechanism.
  - A programmatic change notifies in some controls and not in others:
    - **`invoke()`:** `Spinner::set_value` and `DecimalSpinner::set_value` (`widgets/spinner.cpp:222`, `widgets/decimal_spinner.cpp:294`), also through `set_min_value`, `set_range` and scripting;
    - **the `value_changed` hook:** `ScrollBar::set_value` (`widgets/scroll_bar.cpp:709`);
    - **two modification messages:** `TextField::set_text` (finding 25);
    - **nothing:** `Slider`, `ChannelControl`, `ColorControl`, `ColorWell`, and the toggle controls.
  - During a drag:
    - `Slider` and `ChannelSlider` send the modification message while dragging and the message at the end;
    - `ColorControl` sends its main message on every mouse move (`widgets/color_control.cpp:821`);
    - `ColorWell` sends it on every picker change (`widgets/color_well.cpp:311`);
    - the spinners have no modification message at all.
  - Fix: one rule. The suggestion: programmatic setters never send; user input sends the modification message during the interaction and the message at the end. **behavior**.

- [x] 52. [widgets/column_list_view.cpp:448] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): `ColumnListView::selection_changed()` is a pure hook; the message is sent after it.
  - The `selection_changed()` hook has two meanings.
    - In `ListView` it is a pure hook, and the message is sent separately (`widgets/list_view.hpp:331`).
    - In `ColumnListView` the hook itself sends the message (`widgets/column_list_view.hpp:503`, `.cpp:448-452`), so an override that does not call the base silently drops the message there.
  - Fix: send the message outside the hook in `ColumnListView`. **behavior** for overrides that relied on suppressing the message.

- [x] 53. [application.cpp:676] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): The color scheme, accent, blending and command key act on a change only; a new command key posts `msg_command_key_changed`, so windows and open menus measure and draw anew; the any-thread setters say so.
  - Process-wide settings notify differently:
    - `set_blending` posts `msg_blending_changed` only when the value changes;
    - `set_color_scheme` and `set_accent_color` always recompute;
    - `Palette::set_current` drops unchanged values;
    - `set_command_key` notifies nobody, although menus draw the key's symbol. Unverified whether an open menu goes stale.
  - The any-thread functions `set_blending`, `set_command_key` and `set_window_frames` are thread-safe through atomics, but they are not documented as callable from any thread, unlike `set_color_scheme`.
  - Fix: notify on change only, everywhere; document which functions may be called from any thread. **behavior**.

- [x] 54. [layout/two_dimensional_layout.cpp:246] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): `set_insets()`, the `GridLayout` column and row setters and `View::set_explicit_*()` compare first; `set_view_bitmap()` is documented as always drawing anew.
  - Some setters invalidate even when nothing changed.
    - The spacing, orientation and splitter-size setters invalidate only on a change.
    - `set_insets` (`layout/two_dimensional_layout.cpp:246ff`, `layout/split_layout.cpp:133`), the `GridLayout` column and row setters, `View::set_explicit_*` and `set_view_bitmap` always invalidate.
  - Fix: invalidate only on a change. **behavior** (fewer layout passes, no functional difference).

#### Error codes, sentinels and input domains

- [x] 55. [window.cpp:1479] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #446 (`fix/api-p3-errors`): A messenger that is no window is `not_found` everywhere (the window itself stays `invalid_argument`), a file that cannot be read `io_error`, `pop_specifier()` without a specifier `bad_script_syntax`; `Clipboard::commit(true)` reports a change meanwhile as the new `ErrorCode::conflict`.
  - The same condition gets different error codes:
    - **"The messenger is no window":** `invalid_argument` from `send_behind`, `add_to_subset` and `remove_from_subset` (`window.cpp:1479-1595`); `not_found` from `snapshot`, `record` and `capture_frame(Messenger)` (`window.cpp:4607`).
    - **"File cannot be read":** `io_error` from `Catalog::load` and `test::read_png`; `not_found` from `TextSystem::add_font`, `Font::load_font` and `LookRegistry::load_plugin`.
    - **"No specifier left":** `bad_script_syntax` from `get_current_specifier`, `invalid_argument` from `pop_specifier` (`message.cpp:1355`, `:1384`, as in Haiku).
    - **`Clipboard::commit(true)`:** `invalid_argument` both for "changed meanwhile" and for "not locked", so a caller cannot tell a conflict from misuse.
  - Fix: one code per condition; for the clipboard conflict, a code of its own. **behavior** (callers that test `error().code` see another code).

- [x] 56. [gfx/extension/backend.hpp:186] {P3} {Compatibility: **behavior** / **source**}
  - **Fix:** PR #446 (`fix/api-p3-errors`): The new `ErrorCode::already_exists` for every duplicate: the registries and `add_to_registry()` return `std::expected<void, Error>`, `load_plugin()`, `add_font()`/`load_font()` and `Message::rename()` use it; `Backend::add_font()` returns `std::expected` and keeps a font it has, `remove_fonts()` clears them for another text system.
  - A duplicate registration is reported in three ways:
    - **`false`:** `BackendRegistry`, `PlatformRegistry` and `LookRegistry::add`;
    - **`invalid_argument`:** `LookRegistry::load_plugin`, `TextSystem::add_font`, `Font::load_font`;
    - **silent replacement, with a `bool` result:** `Backend::add_font` (`gfx/extension/backend.hpp:186-195`).
  - `error.hpp:41` says that "every fallible function returns `std::expected`"; the `bool` results (`add`, `ImageRegistry::retain`, `Backend::add_font`) contradict that.
  - Fix: `std::expected` with one code for "already registered". **source** for the `bool` functions; **behavior** for `Backend::add_font`, which no longer replaces silently.

- [x] 57. [gfx/image_registry.hpp:69] {P3} {Compatibility: **source**}
  - **Fix:** PR #446 (`fix/api-p3-errors`): `ImageRegistry::reference_count()` and `backend_image()` give `std::optional`, `retain()` and `release()` `std::expected` with `not_found`; `add()` documents `out_of_range`. `Region::rect_at()` (Haiku's empty rectangle) and `TextLayout::line_at()` (a reference, clamped) stay as documented.
  - A failed lookup has four forms in `ImageRegistry` alone:
    - `std::optional` (`pixel_size`, `pixels`);
    - `0` (`reference_count`, `backend_image`);
    - `false` (`retain`);
    - silence (`release`) (`gfx/image_registry.hpp:69-97`).
  - The documentation of `add()` omits its `out_of_range` error (handles exhausted).
  - Elsewhere: the registries return `std::expected` with `not_found`; `Region::rect_at` returns an empty rectangle (`gfx/region.cpp:190-198`); `TextLayout::line_at` clamps (`text/text_layout.cpp:94-97`).
  - Fix: `std::optional` for every lookup that is expected to miss. **source**.

- [x] 58. [accessibility/accessibility.hpp:191] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): `AccessibleInfo::level` and `AccessibleItem::parent` are `std::optional<std::int32_t>`, as `row_index` is; `ChannelControl::value_for` returns `std::optional<std::int32_t>`. `selected_option` (-1), `Alert::shortcut` (0), `TextLayout::draw(last_line = -1)` and `PrintSettings::last_page` stay as they are (D4: -1 and 0 are no legal values there).
  - "None" is said with -1, 0 and `std::optional`, even within one structure:
    - `AccessibleInfo::level` uses 0 (`accessibility/accessibility.hpp:191`), `row_index` and its siblings use `std::optional` (`:197`), and `AccessibleItem::parent` uses -1 (`:229`).
    - `ChannelControl::value_for` returns -1 for a missing channel (`widgets/channel_control.cpp:283`), but -1 is a legal value once the limits are negative.
    - `OptionControl::selected_option` returns -1, while `Alert::shortcut` returns 0.
    - `StatusBar::update` and `Label::truncation` use `std::optional`.
    - `TextLayout::draw(last_line = -1)` means "the last line", while `PrintSettings::last_page = INT32_MAX` means "all pages".
  - CONVENTION section 6: "expected absence is `std::optional`".
  - Fix: `std::optional` at least where -1 is a legal value (`value_for`) and within `AccessibleInfo`. **source**. See also section 6, D4.

- [x] 59. [widgets/option_control.hpp] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): `OptionControl::option_at` returns `std::optional<Option>` (const, `[[nodiscard]]`), `remove_option_at` returns `out_of_range`; `ChannelControl::get_limits` and `get_limits_for` accept `nullptr` as the other out-parameter getters; `set_value_for` and `set_value(span)` clamp, as `set_value(int)` does. Tests in `SeparatorOptionTest`, `ChannelControlTest`, `ChannelSliderTest`.
  - A bad index is reported in four ways within one interface:
    - `OptionControl::get_option_at` returns `bool`, and is neither `const` nor `[[nodiscard]]`;
    - `remove_option_at` ignores it silently;
    - `add_option_at` returns `std::expected` with `out_of_range`.
  - Out-parameter getters treat `nullptr` differently: `Slider::get_limits`, `Spinner::range` and `ScrollBar::get_range` accept it, while `ChannelControl::get_limits` and the pointer overload of `get_limits_for` return `invalid_argument` (`widgets/channel_control.cpp:383`).
  - `ChannelControl::set_value_for` and `set_value(span)` drop values out of range silently and still report success (`widgets/channel_control.cpp:500-505`), while `set_value(int)` and `set_all_value` clamp. This is documented as Haiku's behavior; `ChannelSlider` clamps beforehand to work around it (`widgets/channel_slider.cpp:551`).
  - Fix: `std::expected` or `std::optional` everywhere in `OptionControl`; clamp in `set_value_for`. **source** / **behavior**.

- [x] 60. [application.cpp:892] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): per category (ADR-138, D2): impossible values are asserted and ignored (`Font::set_size`, `set_false_bold_width`, `add_common_filter(nullptr)`); conditions of the run time return `std::expected` (`Application::set_cursor`, `Font::set_face`); a remover that hands nothing back says `not_found` (`Looper::remove_handler`, `Window::remove_shortcut`), one that hands back ownership keeps `nullptr`; `View` documents its rule without a window. Tests `FontTest.SizesThatCannotBeLaidOutAreProgrammingErrors`, `LooperTest.AFilterOfNullptrIsAProgrammingError`, `WindowMiscTest.CommandQAsksTheApplicationUnlessItsShortcutIsRemoved`, `CursorTest.TheViewUnderTheMouseChoosesTheCursor`.
  - Invalid input to a setter is either ignored silently or reported:
    - `Application::set_cursor` drops an invalid `Cursor` silently (`application.cpp:892`, `void`), while `Notification::set_icon` returns `invalid_argument`;
    - `Looper::add_handler(nullptr)` returns `void`, `remove_handler` returns `bool`, and `add_common_filter(nullptr)` returns `nullptr`;
    - in `Font`: `set_family_and_style` returns `std::expected`, `set_size` ignores the value, `set_false_bold_width` clamps it to 0, and `set_face` does nothing (`text/font.hpp:141-170`).
  - "Not in a window" in `View`:
    - `snapshot` and `record` return `invalid_argument` (`view.cpp:1065`);
    - `drag_message`, `make_focus`, `set_mouse_event_mask` and `delayed_invalidate` do nothing;
    - `is_printing` and `is_focus` return `false`.
  - Removing something that is absent: `remove_from_subset` returns an error, `remove_child` returns `nullptr`, `remove_shortcut` does nothing.
  - Fix: decide per category (see section 6, D2). **source** where `void` becomes `std::expected`.

- [x] 61. [messenger.hpp:43] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): one `ngui::infinite_timeout` (`clock.hpp`) replaces the two copies; `remote::Client` takes `Clock::Time`; `Notification::send` takes `std::optional<Clock::Time>` (std::nullopt: the system's default); a negative duration is a programming error: asserted, then ignored by a setter (both `set_pulse_rate`) and taken as 0 by a wait. `MessageRunner` keeps `invalid_argument`.
  - Timeouts and durations come in two types, and a negative value has four meanings:
    - `Messenger` and `Locker` use `std::chrono::microseconds` with `infinite_timeout = max()`, each with its own copy of that constant (`messenger.hpp:43`, `locker.hpp:49`);
    - `remote::Client::connect` and `send` use `std::chrono::milliseconds`, where a negative value means "no limit" (`remote/remote_control.hpp:131`, `:142`);
    - a negative `Clock::Time` is the system default for `Notification::send`, is clamped to 0 (which stops the pulse) by `Application::set_pulse_rate` (`application.cpp:676`), is `invalid_argument` for `MessageRunner`, and is treated as 0 by `ManualClock::advance`.
  - Fix:
    - One shared `ngui::infinite_timeout` constant: **source**, if the old names go.
    - One meaning for negative values: **behavior**.
    - The remote client on `std::chrono::microseconds` or on a generic duration: **source**, or **none** with a template or overload.

- [x] 62. [invoker.hpp:82] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): `Messenger` overloads for the reply target of `Messenger::send_message(command, …)`, `Looper::post_message` and `Invoker::set_handler_for_reply`, the `Handler*` overloads stay; `Notification::set_on_click_message(const Message*)` takes `nullptr` for none, `clear_on_click_message()` is gone.
  - Reply targets come in two types:
    - `send_message(uint32, Handler* reply_to)`, `Looper::post_message(…, Handler* reply_to)` and `Invoker::set_handler_for_reply(Handler*)` take a `Handler*`;
    - `send_message(msg, const Messenger& reply_to)` takes a `Messenger`, and `Invoker::handler_for_reply()` returns a `Messenger` (`invoker.hpp:82`, `:86`).
  - "No message" is set in two ways: `Invoker::set_message(std::unique_ptr)` takes `nullptr`, while `Notification` copies the message in and needs a separate `clear_on_click_message()` (`notification.hpp:123`, `:125`), although its `set_icon` in the same class takes `nullptr` for "none".
  - Fix: `Messenger` for reply targets (keep the `Handler*` overloads as convenience); `std::unique_ptr<Message>` or `std::optional<Message>` with `nullptr`/`std::nullopt` in `Notification`. **source** for `Notification`; **none** if the `Handler*` overloads stay.

- [x] 63. [gfx/icon_utils.cpp:206] {P3} {Compatibility: **behavior** / **source**}
  - **Fix:** PR #446 (`fix/api-p3-errors`): `get_type_icon()` falls back only for a missing icon and passes other errors through; the `get_*_icon()` functions and `MimeType::get_icon()` take `Bitmap&`.
  - `IconUtils` siblings report errors differently (`gfx/icon_utils.cpp:206-229`):
    - `get_type_icon` turns every failure into `not_found`, a missing renderer and a `nullptr` bitmap included;
    - `get_system_icon` passes `not_supported` and `invalid_argument` through.
  - The `get_*_icon` functions take `Bitmap*`, while `VectorIconRenderer::render` takes `Bitmap&`.
  - Fix: pass the codes through (**behavior**); `Bitmap&` (**source**).

- [x] 64. [gfx/canvas.cpp:144] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #441 (`fix/api-p3-small`): one rule: empty input (an empty rectangle or `Path`, no lines) has no effect and counts nothing; after `finish()` every call, `translate()` included, does nothing and counts nothing. Specification 6.2 and `Paint`'s documentation corrected. Tests `CanvasTest.InvalidInputIsDropped`, `EmptyRectanglesHaveNoEffect`, `ClipsAndStateAreCheckedToo`.
  - `Canvas`:
    - `translate()` is the only state operation without the `builder_ == nullptr` check (`gfx/canvas.cpp:144`), so after `finish()` it still counts discards;
    - an empty span (`draw_lines`) counts as invalid, but an empty `Path` is dropped without counting;
    - the documentation of `Paint` says that `draw_lines` and `draw_image` ignore the gradient, but neither function takes a `Paint`.
  - Fix: one rule for calls after `finish()` and for empty input; correct the documentation. **behavior** (diagnostic counters only).

#### Remaining contract differences

- [x] 65. [view.cpp:1570] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #445 (`fix/api-p3-notifications`): `View::resize_to_preferred()` uses the layout within the view's limits; a grid column or row out of range weighs 0, as items of `GroupLayout` and `SplitView`.
  - `View::resize_to_preferred` uses `get_preferred_size()`, whose default is the current bounds; for a view with a layout it is therefore a no-op (`view.cpp:1570`). `Window::resize_to_preferred` uses the layout's preferred size, clamped to its min and max (`window.cpp:826`).
    - Inherited from Haiku, but not documented.
  - `GroupLayout::item_weight` and `SplitView::item_weight` return 0 for an index out of range, while `GridLayout::column_weight` and `row_weight` return 1, the default weight.
  - Fix: use the layout in `View::resize_to_preferred`; return one value for a weight out of range. **behavior**.

- [x] 66. [layout/split_layout.cpp:284] {P3} {✔} {Compatibility: **none**}
  - **Fix:** PR #441 (`fix/api-p3-small`): both clamp first. Tests `SplitViewTest.ItemsAtAnIndexWeightsAndCollapsing` (up to `INT32_MAX`) and `TextLayoutTest.TheCaretMovesByGraphemes` (`SIZE_MAX`).
  - `SplitView::set_collapsible(first, last, bool)` loops `for (i = first; i <= last; i++)` (`layout/split_layout.cpp:282-289`). With `last == INT32_MAX` the counter overflows, which is undefined behavior, and huge ranges run billions of empty iterations. The documentation says that indices out of range "are skipped".
  - `TextLayout::next_boundary` does not clamp `offset`, while `previous_boundary` and every other method that takes an offset do (`text/text_layout.cpp:392-400` vs `:402-411`). Only `offset == SIZE_MAX` matters: `offset + 1` wraps to 0 and the first boundary is returned.
  - Fix: clamp the range or the offset to the item count or text length first. **none**.

- [x] 67. [layout/abstract_layout.cpp:90] {P3} {✔} {Compatibility: **none**}
  - **Fix:** PR #441 (`fix/api-p3-small`): `{0, 0, 0, 0}`. Test `AbstractLayoutTest.OwnedLayoutsActOnTheirViewNestedOnesOnThemselves`.
  - There are two frames for "not laid out yet": `AbstractLayout`'s `DataProxy` starts with `{-1, -1, 0, 0}`, which is a *valid* 1×1 rectangle in half-open terms (`layout/abstract_layout.cpp:90`). It is probably an unconverted copy of Haiku's inclusive "invalid" rectangle (N2.1 asks for every inclusive calculation to be checked). `SpaceLayoutItem` starts with `{0, 0, 0, 0}`.
  - Fix: `{0, 0, 0, 0}` or an explicitly empty rectangle. **none**.

- [x] 68. [autolock.hpp:17] {P3} {Compatibility: **none**}
  - **Fix:** PR #441 (`fix/api-p3-small`): the documentation corrected: a `Locker` always locks; a `Looper` refuses only another thread (ADR-138, #435). The `bool` results stay for `Autolock` and Haiku code (**none**).
  - The documentation promises a failure that cannot happen: `autolock.hpp:17` says that locking "may fail" with loopers, and `Clipboard::lock` documents a `false` result, but `Locker::lock()`, and with it `Looper::lock`, always returns `true`.
  - Fix: correct the documentation, or remove the `bool` result (**source**).

- [x] 69. [gfx/backend_registry.hpp] {P3} {Compatibility: **source**}
  - **Fix (part):** PR #447 (`fix/api-p3-reshaping`): `LocaleRoster::get_default()` returns a reference; `Catalog::load`, `LocaleRoster::load_catalog` and `catalog_directories` use `std::filesystem::path`.
  - **Fix:** PR #448 (`fix/api-p4-names`): `Palette::light()` (`get_default()` before), the counterpart of `dark()`; `IconUtils::get_file_icon()` takes a `std::filesystem::path`. `PrintService::get_default()` and `VectorIconRenderer::get_default()` stay pointers: they are nullptr until one is set.
  - The process-wide objects are reached in four ways:
    - a reference: the registries, and `TextSystem::get_default` (a placeholder, never null);
    - a pointer that is never null: `LocaleRoster::get_default` (`locale/locale_roster.hpp:45`);
    - a pointer that can be null: `PrintService` (`print/print_job.hpp:161`), `VectorIconRenderer` (`gfx/icon_utils.hpp:83`).
  - "Default" has two meanings: `Palette::get_default()` is the built-in light palette, and what is shown now is `Palette::current()`; for `TextSystem`, `get_default()` *is* the current one.
  - Paths: `Font::load_font`, `load_plugin` and `set_system_icon_directory` take `std::filesystem::path`; `Catalog::load`, `LocaleRoster::load_catalog` and `IconUtils::get_file_icon` take UTF-8 `std::string_view`/`std::string`.
  - Fix: a reference for objects that are never null; `std::filesystem::path` for paths, as ADR-076 does for dialogs. **source**.

- [x] 70. [layout/split_view.hpp:149] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): `SplitView::add_view(child, weight)` and `add_item(item, weight)`, as `GroupLayout` and `SplitLayout` name them; `View` has `convert_from_window(Rect)`, `convert_to_screen(Rect)` and `convert_from_screen(Rect)`. Test `ViewTest.WithoutAWindowConversionsStopAtTheRoot`.
  - `SplitView::add_child` returns different types under one name: the inherited `add_child(std::unique_ptr<View>)` returns `View*`, and `add_child(child, weight)` (`layout/split_view.hpp:149`) returns `LayoutItem*`. `GroupLayout` names the same operation `add_view(child, weight)`.
  - The conversions are asymmetric: `View` has `convert_to_window(Rect)` but no `convert_from_window(Rect)`, and only point versions of `convert_to_screen`/`convert_from_screen` (`view.hpp:346-383`). `Window` has rectangle versions in both directions.
  - Fix: rename to `add_view(child, weight)`, as `GroupLayout` does (**source**); add the missing overloads (**none**).

- [x] 71. [text/font.hpp] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): return values: `Font::height()`, `family()`, `style()`, `truncate_string()` returning the text; `TextLayout`/`TextView::point_at(offset)` with `caret_height(offset)`; `View::font()`, `font_height()`, `mouse()` (`MouseState`); `insets()` as `gfx::Insets` (moved from look); `Window::size_limits()` (`SizeLimits`); `PrintJob::resolution()` (`print::Resolution`); `sort_items` of `ListView`, `OutlineListView` and `Menu` takes a `std::function`. `LayoutBuilder::get_layout(T**)` stays: it hands the layout out in the middle of a chain whose return value is the builder.
  - Out-parameters stand next to returned values for the same kind of data:
    - **out-parameters:** `Font::get_height`, `get_family_and_style`, `truncate_string`, `TextLayout::point_at(float* height)`, `PrintJob::get_resolution`, `View::get_mouse`, `get_font`, `get_insets`, `get_size_limits`, `get_layout(T**)`;
    - **returned values:** `Font::get_truncated_strings`, `explicit_min_size()`, `spacing()`.
  - CONVENTION section 6 (F.20): "return results instead of output parameters".
  - `ListView::sort_items` takes a function pointer `int (*)(const ListItem*, const ListItem*)` (`widgets/list_view.hpp:347`), against N2.6 (`std::function` for callbacks).
  - Fix: return values or structs; `std::function` or a template. **source**.

- [x] 72. [widgets/check_box.cpp:229] {P3} {Compatibility: **behavior**}
  - **Fix:** PR #441 (`fix/api-p3-small`): `Button` and `RadioButton` store `control_on` for any value but `control_off`, as `Switch`; `ColorControl` clears the low byte, as `ColorWell`. Tests `RadioButtonTest.TwoStateControlsStoreOnOrOff`, `ColorControlTest.TheValueIsThePackedColor`.
  - Value normalization differs:
    - `CheckBox` maps unknown values to "on" (`widgets/check_box.cpp:229`), and `Switch` maps any non-zero value to "on" (`widgets/switch.cpp:160`);
    - `RadioButton` (`widgets/radio_button.cpp:136`) and `Button` store any value;
    - `ColorWell` masks the low byte (`widgets/color_well.cpp:160`), while `ColorControl` stores the value raw (`:377`).
  - Fix: normalize in every two-state control. **behavior**.

- [x] 73. [application.cpp:1056] {P3} {Compatibility: **none**}
  - **Fix:** PR #441 (`fix/api-p3-small`): confirmed: Haiku's `BApplication::ResolveSpecifier()` passes 0 too (`Application.cpp:741`), so the application always compares the commands of its own entries. Kept and commented (**none**).
  - Scripting: `Application::resolve_specifier` passes the index 0 to `find_match` (`application.cpp:1056`), while `Looper` passes the real index. Haiku does the same, so this is probably intended (unverified). Kept for completeness; no fix proposed until it is confirmed.

- [x] 74. [widgets/tab_view.hpp] {P3} {Compatibility: **source**}
  - **Fix:** PR #447 (`fix/api-p3-reshaping`): `ColumnListView::next_selected(Row* after)`; `TabView::selection()` stays, a tab view has one selected tab and no selection to walk.
  - `ListItem`, `Row` and the selection getters:
    - `current_selection(int nth)` returns an index, while `current_selection(Row* after)` returns a `Row*`;
    - `TabView::selection()` vs `current_selection()`.
  - Listed under P3 rather than P4, because the overload of one name returns two kinds of results.
  - Fix: `ColumnListView::next_selected(Row* after)`. **source**.

#### Feature toggles

- [x] 75. [./CMakePresets.json] {P3} {✔} {Compatibility: **none**; build interface: **behavior**}
  - **Fix:** PR #442 (`fix/api-p3-toggles`): the suggested fix: the CMake options are the only switch, `libngui/cmake/NguiVcpkgFeatures.cmake` derives the vcpkg features from them before the first `project()` (in the workspace and in a standalone libngui), the presets set only the options. Features named directly stay for consumers of an installation; one whose option is off gives a CMake warning. Checked by configuring the presets `skia`, `bench`, `fuzz-skia` and `ci`, and a standalone libngui.
  - Every optional component has two switches that must agree, and nothing makes them agree:
    - the vcpkg manifest feature, which decides what vcpkg builds and installs (`./vcpkg.json`, set through `VCPKG_MANIFEST_FEATURES`);
    - the CMake option `LIBNGUI_WITH_*`, which decides what is built from it (`./libngui/CMakeLists.txt:56-71`).
  - The pairs are:

    | vcpkg feature | CMake option |
    |---|---|
    | `skia` | `LIBNGUI_WITH_SKIA` |
    | `blend2d` | `LIBNGUI_WITH_BLEND2D` |
    | `text` | `LIBNGUI_WITH_TEXT` |
    | `svg` | `LIBNGUI_WITH_SVG` |
    | `sdl3` | `LIBNGUI_WITH_SDL3` |
    | `accessibility` | `LIBNGUI_WITH_ACCESSKIT` |
    | `bench` | `NEWGUI_BUILD_BENCHMARKS` |
    | `tests` | `LIBNGUI_BUILD_TESTS` (default ON at top level) / `LIBNGUI_BUILD_TESTKIT` |

  - Every preset in `./CMakePresets.json` sets both lists by hand: `base`, `tidy`, `docs`, `fuzz-skia`, `skia`, `skia-msvc` and `bench`.
  - What a mismatch does:
    - **Option without feature:** configuration stops at `find_package(... REQUIRED)`, for example `unofficial-skia` (`./libngui/CMakeLists.txt:624`). The message names the missing CMake package, not the vcpkg feature.
    - **Feature without option:** vcpkg builds the dependency (Skia alone takes many minutes), and NewGUI ignores it silently.
  - The names differ for two of the pairs: `accessibility` vs `ACCESSKIT`, and `bench` vs `BUILD_BENCHMARKS`.
  - The only cross-checks between the switches are that AccessKit needs SDL3 (`./libngui/CMakeLists.txt:82`) and that the demo names a missing component and its option (`./ngui_demo/CMakeLists.txt:26-28`). Neither looks at the vcpkg features.
  - Contrast: the installed package derives its dependencies from the installed targets (`./libngui/cmake/libngui-config.cmake.in`). There the information exists once.
  - Fix: let the CMake options be the only switch, and derive the vcpkg features from them before `project()` (append to `VCPKG_MANIFEST_FEATURES`, which the vcpkg toolchain reads at `project()`). The presets then set only the options.
    - Alternative: derive the options' defaults from `VCPKG_MANIFEST_FEATURES`.
    - **API:** none.
    - **Build interface:** behavior. A caller who sets only `VCPKG_MANIFEST_FEATURES` gets the component only with the alternative.

- [x] 76. [application.cpp:238] {P3} {✔} {Compatibility: **behavior**}
  - **Fix:** PR #442 (`fix/api-p3-toggles`): the suggested helpers in `environment.cpp`: `environment_choice()` (case-insensitive), `environment_switch()` (`1`/`true`/`yes`/`on`) and `warn_unknown_value()` (once per variable, `ngui: NGUI_X = "…": unknown, not …; ignored`), used by every variable with words or a switch, the test kit included (its copy is gone). Names of looks, backends and platforms stay exact. Tests `EnvironmentTest.*`, `ApplicationSettingsTest.TheEnvironmentChoosesFramesColorsAndBlending`, `SnapshotTest.SettingsComeFromEnvironmentAndFlag`.
  - An unknown or misspelled value of an environment variable has five different effects. Each variable is read and parsed by hand at its own place, all through `ngui::details::environment_variable()` (`environment.cpp:22`):
    - **ignored silently:**
      - `NGUI_WINDOW_FRAMES`, `NGUI_COLOR_SCHEME`, `NGUI_ACCENT_COLOR` (also a malformed `#rrggbb`), `NGUI_BLENDING`, `NGUI_COMMAND_KEY` (`application.cpp:238-307`);
      - `NGUI_RENDERER` (anything but `gpu`, `platform/sdl3/sdl_platform.cpp:1715`);
      - `NGUI_REMOTE_CONTROL` and `NGUI_TRACE_FRAME` (anything but `1`, so `true` or `yes` switch nothing on, `application.cpp:359`, `frame_trace.cpp:20`);
    - **a warning on stderr and the fallback "be":** `NGUI_CONTROL_LOOK` (`look/look_registry.cpp:187-204`, `application.cpp:224`); `NGUI_LOOK_PATH` warns for each plugin;
    - **an error:** `NGUI_PLATFORM` makes `Application::use_platform({})` fail with `not_found` (`platform/platform_registry.cpp:86-90`);
    - **a silent fallback** to the backend of highest priority: `NGUI_BACKEND` (`gfx/backend_registry.cpp:90-96`, finding 39);
    - **switched off:** `NGUI_UPDATE_SNAPSHOTS` with any value but `1` turns updating *off* (`test/snapshot.cpp:135-136`), so `NGUI_UPDATE_SNAPSHOTS=true` silently does the opposite of what it says. The command-line flag `--update-snapshots` is read afterwards and wins (`test/gtest_main.cpp:17`).
  - Every comparison is case-sensitive (`Dark` and `GPU` are unknown).
  - The test kit reads the environment through a copy of the helper of its own (`test/snapshot.cpp:98-114`). Probably intended: the test kit is a library of its own, and `details::environment_variable` is not exported from a shared `libngui`. But the copy is not marked as such.
  - Fix:
    - One helper for enumerated values in `environment.cpp`, which parses case-insensitively and accepts `1`/`true`/`yes`/`on` for switches.
    - On an unknown value it warns once on stderr in the form `NGUI_CONTROL_LOOK` already uses (`ngui: NGUI_X = "…": unknown; using …`).
    - `NGUI_BACKEND` and `NGUI_PLATFORM` behave the same way (see finding 39).
    - **behavior**: values that were ignored silently now produce a warning; values that differ only in case now take effect.

### 🟢 P4 – cosmetic

- [x] 77. [.clang-tidy:73] {P4} {✔} {Compatibility: **warnings**}
  - **Fix:** PR #440 (`fix/api-nodiscard`): D1 (a) as ADR-137: 435 more declarations of the library's headers carry `[[nodiscard]]`, every `std::expected` and `std::unique_ptr` result, overrides included; the `.clang-tidy` comment and `CONVENTION.md` say so. The Linux builds (GCC and Clang) found one caller that discarded a result, a test.
  - `[[nodiscard]]` contradicts itself:
    - `.clang-tidy:73-76` says the API deliberately does not declare `[[nodiscard]]` on `std::expected` ("as Haiku discards a status_t");
    - `CONVENTION.md:549` asks for it "on functions whose result must not be ignored (error codes, factory functions)";
    - in practice 56 of 405 `std::expected` results carry it (section 3).
  - It is applied at random:
    - `Messenger::send_message`: 2 of 4 overloads (`messenger.hpp:82`, `:108` without it; `:88`, `:95` with it);
    - the base virtual `TextSystem::add_font` has it, the override in `FontTextSystem` does not (`text/font_text_system.hpp:172-184`);
    - `window.hpp` has none at all, whereas `view.hpp` has 54;
    - in the widgets, 1 of 66 `std::expected` results has it (`ChannelControl::get_limits_for(span)`, `widgets/channel_control.hpp:223`), while its pointer overload, which leaves the out-parameters unwritten on failure, does not;
    - `PopUpMenu::go`, `Alert::go`, `FilePanel::show`;
    - every `remove_*` that returns a `std::unique_ptr`, and the factories `SpaceLayoutItem::create_glue`/`create_*_strut`, `LinearGradient::create`, `DisplayList::deserialize`;
    - `index_of(const ListItem*)` lacks it, while `index_of(Point)` has it (`widgets/list_view.hpp:205`, `:209`).
    - The pattern matches clang-tidy's `modernize-use-nodiscard` heuristic (no pointer or reference parameters) rather than meaning.
  - libstdc++ does not mark `std::expected` itself as `[[nodiscard]]`, so on GCC and Clang only the marked 56 warn; MSVC warns for all of them (C4834).
  - Fix: see section 6, D1. **warnings**.

- [x] 78. [widgets/slider.hpp] {P4} {Compatibility: **source**}
  - **Fix:** PR #448 (`fix/api-p4-names`): `set_range()`/`range()` on `Slider`, `ChannelControl` (`set_range_for()`/`range_for()` per channel), `Spinner`, `DecimalSpinner` and `ScrollBar`; `range()` returns `widgets::Range<T>`. `ColorControl::set_color()`/`color()`; `ChannelSlider` and `ChannelControl` take `frame`, `message` and `resizing_mode`.
  - One concept has two names in the controls:
    - "limits" vs "range": `Slider` and `ChannelControl` use `set_limits`/`get_limits`; `Spinner`, `DecimalSpinner` and `ScrollBar` use `set_range`. The getters are spelled three ways: `get_limits`, `range()`, `get_range()`.
    - Color: `ColorWell` has `set_color`/`color()`, while `ColorControl` has `set_value(Color)`/`value_as_color()`.
    - `ChannelSlider` names its parameters `area`, `resize_mode` and `model` instead of `frame`, `resizing_mode` and `message`.
  - Fix: rename (with deprecated aliases for a transition period, if wanted). **source**.

- [x] 79. [widgets/column_list_view.hpp:692] {P4} {Compatibility: **source**}
  - **Fix:** PR #448 (`fix/api-p4-names`): `make_empty()` everywhere (`ColumnListView::clear()` before), as `ListView`, `Message`, `Region` and `Gradient` name it; `ListView::selection_mode()`/`set_selection_mode()`. `Menu` gains `make_empty()`, `has_item()`, `replace_item()` and `add_list()` without an index. Test `MenuItemTest.MenusHaveTheListFunctionsOfListView`.
  - One concept has two names in the lists:
    - `ListView::make_empty` vs `ColumnListView::clear` (`widgets/list_view.hpp:227` vs `widgets/column_list_view.hpp:692`);
    - `list_type`/`set_list_type` vs `selection_mode`/`set_selection_mode` over the same `ListViewType` (`widgets/list_view.hpp:193` vs `widgets/column_list_view.hpp:481-486`).
  - Missing in `Menu`: `make_empty`, `has_item`, `replace_item`, and an `add_list` without an index.
  - Fix: one name each (**source**); add the missing functions (**none**).

- [x] 80. [gfx/path.hpp] {P4} {Compatibility: **source**}
  - **Fix:** PR #448 (`fix/api-p4-names`): `Path::offset_by()`, `Polygon::bounds()`, `Region::bounds()`, `Shape::cubic_to()` with `ShapeIterator::iterate_cubic_to()`, `Path::fill_rule()`, and the parameter `face_index` of `Font::load_font()`. `LookRegistry::ids()` stays: a look is known by its id and has no priority to order by; its documentation says so.
  - One concept has two names in gfx and text:
    - moving: `Path::translate` vs `Rect::offset_by`/`Region::offset_by`;
    - bounding box: `Path::bounds`/`Shape::bounds` vs `Polygon::frame`/`Region::frame`;
    - curve: `Path::cubic_to` vs `Shape::bezier_to`;
    - getter and setter: `Path::rule()` vs `set_fill_rule()`;
    - face index parameter: `face_index` (`TextSystem`) vs `index` (`Font::load_font`);
    - identifiers: `ids()` (`LookRegistry`, in registration order) vs `names()` (the other registries, by priority).
  - Fix: rename. **source** (parameter names are **none**).

- [x] 81. [gfx/int_rect.hpp] {P4} {Compatibility: **none**}
  - **Fix:** PR #448 (`fix/api-p4-names`): `IntRect::contains()`, `intersects()`, `&` and `|`; `Region::intersect_with(IntRect)`; `Message::set_messenger()`, `get_message()`/`set_message()`, `get_strings()`/`set_strings()`. Tests `IntRectTest.ContainsIntersectsAndCombinesAsRect`, `RegionTest.IntersectingWithARectangleKeepsWhatLiesInIt`, `MessageTest.MessengersMessagesAndStringsCanBeSet`.
  - Missing operations between similar types:
    - `IntRect` has no `contains`, `intersects`, `&` or `|`, although it is the rectangle of `Region`;
    - `Region::intersect_with` has no `IntRect` overload, while `include` and `exclude` have one.
  - `Message`'s typed function families are incomplete: `messenger` has no `set_`; `message` has no `get_` or `set_`; `strings` has only `add` and `find`.
  - Fix: add them. **none** (additions only).

- [x] 82. [widgets/switch.hpp] {P4} {Compatibility: **none**}
  - **Fix:** PR #448 (`fix/api-p4-names`): `Switch(label, message)`; `ColorControl` with a layout constructor, resizing mode and flags; `ScrollBar` with a resizing mode and flags; `ChannelControl` and `ChannelSlider` navigable, `ChannelSlider` with the keys of `Slider` (the arrows across the grooves choose the channel); `Alert::set_text()` not const. `OptionControl` and `OptionPopUp` stay not navigable: the keyboard reaches the menu field. Tests `SwitchStepperTest.ALabelAloneMakesASwitch`, `ColorControlTest.ALayoutAndFlagsCanBeGiven`, `ScrollBarTest.AResizingModeAndFlagsCanBeGiven`, `ChannelSliderTest.KeysStepTheValueAndChooseTheChannel`.
  - Constructor sets and default flags differ:
    - the constructor `(label, message = nullptr)` exists only for `Button`, `CheckBox` and `RadioButton`; `Switch`, documented as "as CheckBox", lacks it;
    - `ColorControl` has only `(Point, layout, cell_size, name, message)`: no frame or layout constructor and no flags;
    - `ScrollBar` takes no flags and no resizing mode;
    - `OptionControl`, `OptionPopUp`, `ChannelControl` and `ChannelSlider` are not navigable by default, and `ChannelSlider` has no keyboard handling at all, while `Slider` is navigable and supports the arrows, Home and End;
    - `Alert::set_text` is declared `const` (`widgets/alert.hpp:113`).
  - Fix: add the constructors (**none**); change the defaults (**behavior**); remove `const` from `set_text` (**none** for callers, **ABI**: the mangled name changes).

- [x] 83. [layout/card_view.hpp:27] {P4} {✔} {Compatibility: **source**}
  - **Fix:** PR #448 (`fix/api-p4-names`): every public constructor callable with one argument is `explicit` (google-explicit-constructor), except `Flags(E)` and the builders' conversion operators. File and format bytes are `std::byte` (icons, `VectorIconRenderer`, cursors), pixel channels stay `std::uint8_t`; UTF-8 text is `std::string`/`std::string_view` (`ShapedText::text`, `GlyphRun::text`, `Op::text()`).
  - Implicit constructors:
    - `CardView(std::string_view name = "")` (`layout/card_view.hpp:27`), `GridView(float horizontal_spacing = …)` (`layout/grid_view.hpp:30`) and `GroupView(layout::Orientation = …)` (`layout/group_view.hpp:29`) can be called with one argument but are not `explicit`, against CONVENTION C.46.
    - So `GroupView g = layout::Orientation::vertical;` and implicit conversions in calls compile.
  - Mixed byte and UTF-8 types:
    - icons take `std::span<const std::uint8_t>`, while fonts and PNG take `std::byte`;
    - `ImageRegistry::pixels` returns `std::vector<std::uint8_t>`;
    - text input is `std::string_view`, while `ShapedText::text` and `GlyphRun::text` are `std::u8string`/`std::u8string_view`.
  - Fix: `explicit` (**source** for copy-initialization only); one byte type (**source**).

### ❔ Open questions

- Q1. Does `Slider::key_up` (`widgets/slider.cpp:228`) invoke a second time after the Enter or Space of finding 4? **Answered (PR #425):** yes. Each press and each release invoked, five times for Space and Enter after one change by End.
- Q2. Does an open menu go stale after `set_command_key` (finding 53)? **Answered (2026-12-17):** yes. The menus read the key when they measure (`widgets/menu.cpp:210-220`) and when they draw (`widgets/menu_item.cpp:617`, `widgets/menu_symbols.cpp:245`); `set_command_key` only stores it (`application.cpp:734`). An open menu draws the other symbol in the old width until it is laid out anew. Fixed with finding 53.
- Q3. Does Haiku's `ListView::Select(index, extend = true)` select several items in single-selection mode (finding 30)? If yes, the finding is a deviation to be decided, not an unmarked one. **Answered (2026-12-17):** yes. Haiku's `_Select(index, extend)` and `_Select(from, to, extend)` never read `fListType` (`src/kits/interface/ListView.cpp:1719-1800`). Decided: NewGUI keeps a single-selection list at one item, as `ColumnListView` does, marked as a deviation (ADR-012).
- Q4. Haiku's `Show()`/`Hide()` count: can the level go negative in Haiku (show, show, hide)? `Window::show()` and `View::show()` stop at level 0, so "nested, as in Haiku" may be inaccurate. **Answered (2026-12-17):** yes. `BView::Show()` and `BWindow::Show()` decrement `fShowLevel` without a bound (`src/kits/interface/View.cpp:1088`, `Window.cpp:2622`), so after show, show, hide the view is still shown. NewGUI's stop at 0 is a deviation; its documentation says so.
- Q5. Is the restart in `enable_remote_control` (finding 10) intentional because of the shared endpoint path? **Answered (2026-12-17):** yes, and on purpose: enabling again gives a new token, which `RemoteControlTest.ConnectionsNeedTheToken` checks. The fix of finding 10 keeps that and starts a server in *another* directory before the old one goes.
- Q6. (Added 2026-12-16 with PR #425.) `Slider::key_up()` invokes whenever the thumb moved since the last key changed the value, also after a programmatic `set_value()` (`initial_location_` is not updated there): `set_value(40)` followed by the release of any key sends the message. Haiku does the same. Is this to be kept? **Decided (2026-12-17):** no. A programmatic setter sends no message (ADR-140), so `set_value()` also moves the position `key_up()` compares with; marked as a deviation.

---

## 6. Systemic patterns and decisions needed

A pattern shows how a risk is distributed; only the listed findings are confirmed.

1. **A fix for Haiku that reached one sibling only** (findings 4, 21, 26, 40, 30).
   - `ChannelSlider` and `ColorControl` handle Enter themselves, `Slider` does not.
   - `DecimalSpinner` keeps a bad text value, `Spinner` does not.
   - `Region` uses `floor`, `Bitmap` truncates.

   This continues pattern 3 of the defect analysis of 2026-12-06 ("fixes that covered the reported trigger but not its siblings"). A check for future deviations: when ADR-012 records a deviation, search for the same code in the sibling classes.
2. **Constructors that skip the setters' checks** (findings 2, 3, 11, 23, 41).
   - `Slider`, `ScrollBar`, `ChannelControl`, `MessageRunner` and `Bitmap` validate in the setter, not in the constructor.

   Routing the constructor through the setter (or a shared normalizer) closes the whole class.
3. **Notification by class** (findings 13-15, 25, 31-32, 51-54).

   Whether a change sends a message, calls a hook, invalidates or relayouts depends on the class. `ColumnListView`, the newest code, is the most consistent and can serve as the model.
4. **No common failure contract** (findings 45-50, 55-60).

Decisions needed before unifying. Each would best be recorded as an ADR, because each changes many declarations at once:

Decided on 2026-12-17: D1 (a), ADR-137; D2 (b), ADR-138; D3 as suggested, failure destroys the object, ADR-138;
D4 (a), ADR-139; D5, ADR-140, with the split that Haiku also makes: a control's value setter sends nothing, a
change of a list's selection always notifies; D6, ADR-141: `set_range()`/`range()`, a constructor swaps a reversed
pair, a setter refuses it.

| | Decision | Options | Compatibility |
|---|---|---|---|
| **D1** | `[[nodiscard]]` on `std::expected` results | (a) on all of them and on every ownership result and factory, `.clang-tidy` comment removed; (b) on none, `CONVENTION.md:549` changed to say so, the 56 existing ones removed for consistency | (a) **warnings**: every caller that ignores a result today gets a warning, and with `-Werror` an error, including NewGUI's own demo and tests; (b) **none** |
| **D2** | Failure contract of `void` functions with bad input | (a) everything fallible returns `std::expected`, as `error.hpp:41` claims; (b) "a programming error asserts and is ignored, a runtime condition returns `std::expected`", written down and applied | (a) **source** for about 30 functions; (b) **behavior** only |
| **D3** | Index out of range and batch add | one rule: refuse (and destroy, or hand back, see finding 48), `index == count` appends, a batch is all or nothing | **behavior**; **source** if failure hands the object back |
| **D4** | Index type and "none" | (a) keep `std::int32_t` with -1, and add the exception to CONVENTION section 6 (which asks for `std::size_t` and `std::optional`); (b) `std::size_t` and `std::optional` | (a) **none**; (b) **source** and **ABI** for about 250 parameters and 22 sentinels, the largest break in this report |
| **D5** | Notification by programmatic setters | for example "a programmatic setter never sends; user input sends; hooks come last" | **behavior** |
| **D6** | Ranges | one name (`set_range`/`range()`) and one rule for `min > max` | **source** for the renaming; **behavior** for the rule |

## 7. API compatibility and versioning

- **State:** `libngui` is at 0.1.0 (`./libngui/CMakeLists.txt:27`, the workspace in `./CMakeLists.txt:16`, `./vcpkg.json` `version-semver` 0.1.0). Only the pre-releases `v0.1.0-rc.1` and `v0.1.0-rc.2` exist. Until 0.1.0 is released, source and ABI breaks cost little.
- **Detection:** the installed package configuration declares `COMPATIBILITY SameMajorVersion` (`./libngui/CMakeLists.txt:1258`), and the shared library has `SOVERSION ${PROJECT_VERSION_MAJOR}` (`:143`, `:593`). With major 0:
  - `find_package(libngui 0.1)` also accepts 0.2, 0.3 and so on;
  - every 0.x build has the soname `liblibngui.so.0` (or the platform's equivalent).

  A **source** or **ABI** change inside 0.x is therefore detected neither by CMake nor by the dynamic loader: an application built against 0.1 loads a 0.2 library with a broken ABI. `./docs/RELEASE.md:18-21` asks to raise the package version "when their API changes", but under `SameMajorVersion` a raise of the minor version does not express a break.
- **Decided (2026-12-17), ADR-142:** while the major version is 0, `SameMinorVersion` and `SOVERSION 0.<minor>`;
  from 1.0 recommendation 3.
- **Recommendation (not part of the analysis):**
  1. Make the **source** and **ABI** fixes of this report (D1–D4 and the P4 renamings) together, before 0.1.0 is released, so that the first release starts with the unified API.
  2. For 0.x, use `SameMinorVersion` and a soname with the minor version (`SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}` while the major version is 0), so that breaks inside 0.x are detected; or document that 0.x guarantees no compatibility.
  3. From 1.0, a change of the **source** or **ABI** class needs a new major version; **behavior** changes need a release note; **warnings** changes a note for callers that build with `-Werror`.

## 8. Next steps (not part of the analysis)

1. One pull request for the six P1 findings, each with a test that fails without the fix. All of them are **none** or **behavior**.
2. Decisions D1–D6 (section 6), each as an ADR.
3. The P2 findings by subsystem, one pull request each, after D3 and D5.
4. The **source** changes (P3/P4) in one block, together with the versioning change from section 7, before 0.1.0.
