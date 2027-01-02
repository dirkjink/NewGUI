# Conventions

The most important conventions of this workspace on one page. Most of them
are the rules of the template
[cmake-canonical](https://github.com/dirkjink/cmake-canonical): each line
sums up rules of its
[specification](https://dirkjink.github.io/cmake-canonical/spec/) and cites
their IDs, and where this page and the specification differ, the
specification applies. The reasons are in the template's
[guide](https://dirkjink.github.io/cmake-canonical/guide/); what checks each
rule is in
[enforcement](https://dirkjink.github.io/cmake-canonical/spec/enforcement/).
NewGUI's deviations and its own rules are in the section
[NewGUI](#newgui) below, and they take precedence.

The sections 1 to 10 that this page had before are now rules of the
specification; the "Former IDs" section at the end of each spec file
translates their numbers, as ADRs and older documents still cite them.

## Layout

```
<workspace>/                  # the root: composes, defines no target
├── CMakeLists.txt  CMakePresets.json  vcpkg.json  vcpkg-configuration.json
├── libngui/                  # a package: one library (lib<name>) or one program
│   ├── CMakeLists.txt  .clang-format  LICENSE
│   ├── libngui/              # sources, headers, *.test.cpp, *.fuzz.cpp side by side
│   │   ├── widgets/          # a nested namespace: ngui::widgets
│   │   ├── <area>/details/   # installed, no API promise
│   │   └── <area>/private/   # never installed
│   ├── cmake/  data/  docs/  fuzz/corpus/
│   └── tests/                # functional tests: a project of their own
├── ngui_hey/  ngui_replay/  ngui_demo/  ngui_bench/   # the program packages
├── vcpkg-ports/              # overlay ports
└── build/                    # everything a build creates; ignored
```

- Every directory at workspace level is a package or a special directory
  ([LAY-1](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-1)).
- A package holds one library or one program and configures, builds,
  tests and installs on its own
  ([LAY-2](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-2)).
- Sources and headers live side by side in `<pkg>/<pkg>/`, not in
  `include/` and `src/`
  ([LAY-3](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-3));
  `details/` is installed, `private/` never
  ([LAY-4](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-4)).
- Packages share no CMake code, and no path leaves its directory: no
  `CMAKE_SOURCE_DIR`, no `..`, no `include()` from outside
  ([LAY-5](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-5),
  [LAY-6](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-6)).
- A workspace only adds its packages, producers before consumers
  ([LAY-9](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-9) to
  [LAY-11](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-11)).
  NewGUI has no nested workspaces.
- The directories of NewGUI's packages: [N5.1](#n51-directories).

## CMake

- `cmake_minimum_required(VERSION 3.28...4.4)`, an in-source guard, then
  `project()` with a `VERSION`
  ([CMK-1](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-1) to
  [CMK-3](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-3)).
- Only `target_*` commands with `PUBLIC`, `PRIVATE` or `INTERFACE`; no
  directory-wide commands, no `file(GLOB)`, the standard through
  `target_compile_features()`
  ([CMK-4](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-4) to
  [CMK-6](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-6)).
- Names ([CMK-7](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-7)):
  package and target `libngui`, export `ngui::ngui`, macros `LIBNGUI_*`,
  test switch `LIBNGUI_BUILD_TESTS`, unit test `libngui.gfx.region.test`
  from its path.
- Headers go into file sets and are installed only through them; the
  installation with its package configuration is the contract
  ([CMK-9](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-9),
  [CMK-14](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-14),
  [CMK-15](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-15)).
- A package uses another only by its export name:
  `if(NOT TARGET ngui::ngui) find_package(libngui … CONFIG REQUIRED) endif()`
  ([CMK-13](https://dirkjink.github.io/cmake-canonical/spec/cmake/#cmk-13)).
- NewGUI's build settings: [N5.2](#n52-build).

## Presets

- Build policy (warnings, `-Werror`, static or shared, sanitizers,
  coverage) lives in presets, never in a `CMakeLists.txt`
  ([PRE-1](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-1)).
  NewGUI has one workspace, so its policy presets are in
  `CMakePresets.json`; the policy file is needed once nested workspaces
  exist ([PRE-3](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-3)).
- The template's presets `dev`, `shared`, `ci`, `multi`, `tidy`, `asan`,
  `docs` and `fuzz`, and NewGUI's `ci-msvc`, `shared-msvc`, `skia`,
  `skia-msvc`, `bench`, `fuzz-skia` and `tsan`; `ci`, `docs` and CI treat warnings
  as errors ([PRE-4](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-4),
  [PRE-6](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-6),
  [N5.2](#n52-build)).
- The presets set the flags of C as they do those of C++, and the workspace
  enables both languages; a package enables only those it uses
  ([PRE-10](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-10)).
- Personal settings go into `CMakeUserPresets.json`; `VCPKG_ROOT` comes
  from the environment
  ([PRE-7](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-7),
  [PRE-9](https://dirkjink.github.io/cmake-canonical/spec/presets/#pre-9)).

## Code

- **C++23** in NewGUI ([N1](#n1-deviations-from-the-template)); C23 for
  packages in C, of which there is none; without compiler extensions
  ([CODE-1](https://dirkjink.github.io/cmake-canonical/spec/code/#code-1),
  [CODE-2](https://dirkjink.github.io/cmake-canonical/spec/code/#code-2)).
- Files: `.cpp`, `.hpp`, `.test.cpp`, `.fuzz.cpp`, `.cppm`, in C `.c`, `.h`,
  `.test.c`, `.fuzz.c`, named
  `lower_case`; headers use `#pragma once` and compile on their own
  ([CODE-3](https://dirkjink.github.io/cmake-canonical/spec/code/#code-3) to
  [CODE-6](https://dirkjink.github.io/cmake-canonical/spec/code/#code-6)).
- Includes always as `<libngui/widgets/button.hpp>`, never with `""`, in
  five groups: own header, same package, other packages, standard library,
  system ([CODE-9](https://dirkjink.github.io/cmake-canonical/spec/code/#code-9),
  [CODE-10](https://dirkjink.github.io/cmake-canonical/spec/code/#code-10)).
- clang-format decides the formatting
  ([CODE-12](https://dirkjink.github.io/cmake-canonical/spec/code/#code-12),
  [CODE-38](https://dirkjink.github.io/cmake-canonical/spec/code/#code-38)).
- Names: types `PascalCase`, everything else `lower_case`, private members
  `lower_case_`, macros `UPPER_CASE` with the package prefix
  ([CODE-13](https://dirkjink.github.io/cmake-canonical/spec/code/#code-13)).
- Namespaces: `ngui` for `libngui`, one nested level per public
  subdirectory (`ngui::widgets`), internals in `details`, programs in
  `<name>_app`
  ([CODE-14](https://dirkjink.github.io/cmake-canonical/spec/code/#code-14) to
  [CODE-19](https://dirkjink.github.io/cmake-canonical/spec/code/#code-19)).
- RAII and no `new`/`delete`, the rule of zero, `explicit`, `override`,
  `enum class`, `nullptr`, no C-style casts, `[[nodiscard]]` on results
  that must not be ignored
  ([CODE-22](https://dirkjink.github.io/cmake-canonical/spec/code/#code-22) to
  [CODE-28](https://dirkjink.github.io/cmake-canonical/spec/code/#code-28));
  NewGUI's API rules: [N2](#n2-api-rules).
- US English; comments say why; the public API is documented with `///`;
  a TODO reads `TODO(<issue or phase>): <next action>`
  ([CODE-34](https://dirkjink.github.io/cmake-canonical/spec/code/#code-34) to
  [CODE-37](https://dirkjink.github.io/cmake-canonical/spec/code/#code-37)).
- File headers: [N4](#n4-file-headers).
- Only `<libngui/details/platform_config.hpp>` tests the macros of the
  compiler and the platform; code reads its flags with
  `#if LIBNGUI_IS(OS_WINDOWS)`, never with `#ifdef`
  ([PLAT-4](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-4),
  [PLAT-5](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-5),
  ADR-155).

## Tests

- Unit tests are `*.test.cpp` files next to the code
  ([TEST-1](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-1));
  functional tests in `tests/` use only the public API and pass against
  the installation
  ([TEST-3](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-3)).
- GoogleTest; no sleeping, no wall-clock time, no network
  ([TEST-5](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-5),
  [TEST-6](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-6)).
  Local sockets between a test and the code it tests (`AF_UNIX`, the remote
  control's) are not a network in this sense: nothing leaves the machine and no
  other machine is needed.
- Every test opens with a rationale block
  ([TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7)):

  ```cpp
  // What is tested: …
  // Success criteria: …
  // Why it matters: …
  ```

- Code that reads outside data has a fuzz target `*.fuzz.cpp` with a
  corpus, and a failing input found joins the corpus with its fix
  ([TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8),
  [TEST-9](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-9)).
- Snapshots, NewGUI's fuzz macros and the API reference:
  [N6](#n6-tests-evidence-and-api-documentation).

## Quality

- Warnings `-Wall -Wextra -Wpedantic -Wconversion …` are set once, in the
  presets; builds are reproducible
  ([QA-1](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-1),
  [QA-2](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-2)).
- Every clang-tidy finding is an error; a suppression names its check
  (`NOLINT(<check>)`) and its reason
  ([QA-3](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-3),
  [QA-5](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-5)).
- Tests pass under AddressSanitizer and UndefinedBehaviorSanitizer, and
  every file passes codespell
  ([QA-7](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-7),
  [QA-8](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-8)).

## Dependencies

- One vcpkg manifest, none per package; the registry is pinned in
  `vcpkg-configuration.json`
  ([DEP-1](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-1),
  [DEP-6](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-6);
  [docs/VCPKG.md](docs/VCPKG.md)).
- Prebuilt through `find_package` first, then a git submodule, FetchContent
  last and pinned
  ([DEP-8](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-8),
  [DEP-10](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-10)).
  NewGUI has no submodules.
- No third-party code is copied in, apart from ported code with its
  notices ([DEP-19](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-19),
  [N4](#n4-file-headers)).
- A port is changed only through an overlay port
  ([DEP-26](https://dirkjink.github.io/cmake-canonical/spec/dependencies/#dep-26);
  `vcpkg-ports/`).

## Repository and release

- `main` changes only through pull requests with passing checks
  ([REPO-4](https://dirkjink.github.io/cmake-canonical/spec/repository/#repo-4));
  actions are pinned by commit SHA
  ([REPO-1](https://dirkjink.github.io/cmake-canonical/spec/repository/#repo-1)).
- Linux, Windows and macOS, unlike the template, which prefers Linux and
  supports no other platform at present
  ([TOOL-2](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-2),
  [N1](#n1-deviations-from-the-template)).
- A release is the workspace at a tag `vX.Y.Z`, the same version as the
  top-level `project()` and `vcpkg.json`; packages keep versions of their
  own ([REL-1](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-1) to
  [REL-3](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-3);
  [docs/RELEASE.md](docs/RELEASE.md)).
- The template's rules are cited by their ID (`CODE-9`), never by a section
  title ([rule IDs](https://dirkjink.github.io/cmake-canonical/spec/#rule-ids));
  NewGUI's by their section here (`N2.4`).

---

## NewGUI

NewGUI follows the template [cmake-canonical](https://github.com/dirkjink/cmake-canonical)
in its layout, build, tests and infrastructure. Much of its code was ported
from Haiku's Interface Kit in Haiku's coding style (the port phase, ADR-010).
[ADR-134](docs/adr/134-names-of-the-template.md) ends that phase: the code is
converted to these conventions in stages, one pull request each, in this order:
formatting (done), file names and header directories (done), names per
area (done), then the full clang-tidy check list, one check group at a
time (done). The table of the new names is
[docs/naming/api-names.md](docs/naming/api-names.md).

The section numbers N1 to N6 are NewGUI's; the template's rules are cited
by their IDs.

### N1. Deviations from the template

| Topic | NewGUI | Why |
| --- | --- | --- |
| C++ standard ([CODE-1](https://dirkjink.github.io/cmake-canonical/spec/code/#code-1)) | **C++23** (`cxx_std_23`, `PUBLIC`), without modules | `std::expected` is the error type of the API (N2.2) |
| Compilers ([TOOL-2](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-2), [TOOL-5](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-5)) | GCC 13 or newer, Clang 19 or newer, MSVC 2022 (17.x), on macOS Xcode's Clang (16 or newer) | Windows and macOS are platforms of NewGUI. Clang 17 and 18 get no `std::expected` from the GNU standard library (they report `__cpp_concepts` as `201907L`, the library requires `202002L`); before LLVM 20 libc++ has no `std::from_chars` for floating-point numbers, and no release so far has `std::atomic<std::shared_ptr>` (libc++'s status page, checked 2026-12-22) (the code that follows from the two is marked `Workaround (libc++`, ADR-148) |
| Formatting ([CODE-12](https://dirkjink.github.io/cmake-canonical/spec/code/#code-12)) | also the Objective-C++ sources of the macOS platform (`.mm`); `.in` templates are not formatted | clang-format formats Objective-C++ with the same rules; it breaks CMake's `@VAR@` placeholders |
| Include order ([CODE-10](https://dirkjink.github.io/cmake-canonical/spec/code/#code-10), [CODE-38](https://dirkjink.github.io/cmake-canonical/spec/code/#code-38)) | the list of `.clang-format` knows NewGUI's dependencies: third-party headers without a directory of their own (`<png.h>`, `<lunasvg.h>`, `<hb.h>`, …) and Skia's `"include/…"` count as third-party, X11 and the macOS frameworks as system headers; `<winsock2.h>` and `<windows.h>` sort first among the system headers; the package's test helpers in quotes (`"support/…"`) belong to the package | ADR-143: Xlib defines `Bool`, `Status` and `None` as macros and so comes last; `<afunix.h>` needs `<winsock2.h>`, `<ole2.h>` and `<shellapi.h>` need `<windows.h>` |
| Releases ([REL-1](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-1)) | [docs/RELEASE.md](docs/RELEASE.md), the template's procedure without submodules | NewGUI has none |
| Directories ([CODE-16](https://dirkjink.github.io/cmake-canonical/spec/code/#code-16)) | the sources of a platform or an implementation keep a directory of their own below their area (`platform/sdl3/` with `linux/`, `macos/`, `windows/` and `null/`, `gfx/skia/`, `gfx/blend2d/`, `look/be/`, `look/flat/`, `look/haiku/`), with their internal headers in its `private/`; the core's `window/` and `view/` hold the further sources of `Window` and `View`, `widgets/text_view/` and `widgets/column_list_view/` those of these classes, `gfx/svg_export/` and `gfx/dump/` the sources of the SVG export and of the text dump, never a public header | these directories sort files and open no namespace, as the template's `posix/`; ADR-157 for those of a class or a topic |
| `misc-no-recursion` ([QA-3](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-3)) | off | views, menus and layouts are trees, DisplayLists and Messages nest, the plural forms are parsed by recursive descent (about 100 functions); where the input comes from outside, a fixed depth limit bounds the recursion and the fuzz targets check it |
| `readability-redundant-member-init` ([QA-3](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-3)) | off | it removes the `{}` of members such as `std::string title{};`; without it, a designated initializer that leaves the member out makes GCC warn (`-Wmissing-field-initializers`) |
| `modernize-use-std-print` ([QA-3](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-3)) | off | `std::print` needs `<print>`, which the libstdc++ of GCC 13, the oldest compiler above, does not have |
| Platform macro names | no name in a public header is a macro of `<windows.h>` (without `WIN32_LEAN_AND_MEAN` and `NOMINMAX`) or of Xlib; `std::min`, `std::max` and `max()` members are put in parentheses there: `(std::max)(a, b)` | ADR-129; the target `ngui_platform_macro_check` (`libngui/tests/platform_macros/`) compiles every public header after these headers. Xlib's types `Window` and `Cursor` have the names of `ngui::Window` and `ngui::Cursor`; the API reference page "NewGUI and the platform's headers" says how to write them |
| Platform code ([PLAT-1](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-1) to [PLAT-4](https://dirkjink.github.io/cmake-canonical/spec/platform/#plat-4)) | no switch `LIBNGUI_PLATFORM` and no directory per platform; the platform configuration header lies in `details/`, includes `<version>` and has flags for the standard library | ADR-155: the platform sources are files of their own that `CMakeLists.txt` adds for the target; a public header and the functional tests read the flags |
| Programs | namespace `<package>_app` (`ngui_hey_app`); `main()` only calls `<package>_app::run()` | [CODE-19](https://dirkjink.github.io/cmake-canonical/spec/code/#code-19) asks for the namespace; `run()` keeps `main()` free of logic |
| Threads ([CODE-29](https://dirkjink.github.io/cmake-canonical/spec/code/#code-29)) | `std::thread`, not `std::jthread` | ADR-148: before LLVM 20, libc++ has `std::jthread` only with `-fexperimental-library`, and Xcode 16 brings such a libc++; looper threads are detached by design (ADR-019), the two joined workers join in their owner's destructor |
| clang-tidy over the workspace ([QA-4](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-4)) | the job "Preset tidy" lints what a Linux build compiles; sources only Windows or macOS compile are outside it | ADR-148: they are covered by the warnings-as-errors builds of their platforms and by clang-format; a lint job per platform is not added so far; the reason, a Linux run of over an hour, is gone since clang-tidy 23, and the question is open |
| Checks of `main` ([QA-9](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-9)) | at night and weekly, not on every push | ADR-097: pull requests, which are checked before the merge, need the runners |
| Indices ([CODE-27](https://dirkjink.github.io/cmake-canonical/spec/code/#code-27)) | item indices are `std::int32_t`, with -1 for "none" or "the end" as each function documents; `std::optional` only where -1 is a legal value; byte offsets into text are `std::size_t` | ADR-139: about 250 parameters of the ported classes keep Haiku's index arithmetic |

### N2. API rules

These rules concern meaning and signatures, so a tool cannot change them
later. They apply to all code, ported code included.

1. **Geometry and color** come from `ngui::gfx`: `Point`, `Size`, `Rect`
   (half-open, specification 4.1), `Color`. Haiku's `BPoint`, `BSize`,
   `BRect` and `rgb_color` are not ported for the public API or for new code.
   Ported code is converted where they occur, and every calculation with
   inclusive bounds (`right - left + 1`, `right--` …) is checked
   (specification 17).
2. **Errors** are `std::expected<T, ngui::Error>`, not `status_t`. No
   exception crosses the API, in either direction: a hook or a callback of
   the application does not throw, and a callback that a C library calls is
   `noexcept` (ADR-151). Running out of memory is not an error to handle:
   code need not stay consistent after a `std::bad_alloc` (ADR-151).
3. **Ownership is explicit:** `std::unique_ptr` for exclusive ownership,
   `std::shared_ptr` only for truly shared ownership (look objects,
   specification L4/L10). A function that transfers ownership shows it in its
   signature.
4. **Concurrency:** between windows, only messages. No access to the views of
   another window, no locking from outside.
   **Loopers belong to their thread** (G3, for `Window` and `Application`
   alike): `Looper::run(std::unique_ptr<Looper>)` hands the looper to its
   thread and returns a `Messenger`. The thread destroys the looper when its
   loop ends. Other threads end it with `msg_quit_requested` through the
   messenger; `quit()`, `lock()`, `add_handler()` and `post_message()` belong
   to the looper's own thread or to the time before `run()`. Haiku's
   `new BLooper`, `delete this` in `Quit()` and `LockLooper()` from other
   threads do not exist.
   **The application belongs to `main`** (ADR-020):
   `MyApp app(signature, argc, argv); return app.run();`. `run()` blocks the
   main thread with the application's loop. There is no global pointer like
   Haiku's `be_app`; other threads reach the application through
   `app_messenger()`, the counterpart of `be_app_messenger`.
5. **Enumerations** are `enum class`. Sets of flags are `XxxFlag` plus
   `XxxFlags = Flags<XxxFlag>` (specification L5). Where one value is a
   thing with a name of its own, the enumeration takes that name without
   `Flag`: `Modifier` with `ModifierFlags`, `Border` with `BorderFlags`. The
   enumeration is singular, the set ends in `Flags`. Haiku's `B_` constants
   become enumerators: `B_SHIFT_KEY` → `Modifier::shift`.
6. **Types in signatures** come from the standard library: `std::string` and
   `std::string_view` for `BString`, `std::vector` and `std::span` for `BList`
   and `BObjectList`, `std::function` for callbacks.
7. **Dropped:** archiving (`Archive`, `Instantiate`, constructors from archive
   messages), replicants, `_Reserved*` slots, `Perform()` hooks and every
   other means of binary compatibility with BeOS.
8. **K5, the same name only with the same meaning.** A Haiku name is used
   only for an element that behaves as Haiku's does; with changed semantics
   it gets a new name (`BRect` → `gfx::Rect`, half-open; `BControlLook` →
   `ControlLook`, another interface; `status_t` → `std::expected`). After the
   switch the documentation comment names the Haiku original and its
   differences.
9. **`[[nodiscard]]`** on every result that reports failure or hands over
   ownership: `std::expected`, `std::unique_ptr`, lookups (ADR-137). A
   result ignored on purpose is cast to `(void)`. The job `nodiscard` checks
   the public headers (`.github/scripts/check-nodiscard.py`), since
   clang-tidy's `modernize-use-nodiscard` skips classes with a `mutable`
   member.
10. **Failure:** a runtime condition returns `std::expected`; a programming
    error (wrong thread, `nullptr` where an object is required, a handler of
    another looper) asserts and is ignored; a value outside its domain is
    normalized as documented. An index out of range is refused,
    `index == count` appends; a batch is all or nothing; an object handed
    in is destroyed when the call fails; a setter that replaces an owned
    object returns the old one (ADR-138).
11. **Notifications:** a control's value setter sends no message; user
    input does. A change of a list's selection always calls the hook and
    sends the selection message once, as the last step. Settings notify on
    change only (ADR-140). Ranges are `set_range()`/`range()`; a
    constructor swaps a reversed pair, a setter refuses it (ADR-141).
12. **`const`** reaches what an object owns: a lookup of a child, an item or a
    message is a pair, `T* f()` and `const T* f() const`, without a
    `const_cast`. A reference to something else (`View::window()`) stays
    `T* f() const` (ADR-162).

### N3. Code ported from Haiku

Code ported from Haiku, the looks and the window frames included, follows
every rule of this document, names and clang-tidy checks included. It draws
with `gfx::Canvas`; lines that Haiku names by their pixels are drawn with
`gfx/private/pixel_line.hpp`. Comments name the Haiku original they were
ported from. The layer that once offered Haiku's drawing calls is gone
(ADR-153).

### N4. File headers

Every file states its copyright holders and its license in SPDX lines
([LIC-1](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-1),
[LIC-2](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-2),
ADR-158); `reuse lint` checks it. The header is the first comment of the file,
after a `#!` line if there is one. Markdown, JSON, data and `vcpkg-ports/` have
no header: `REUSE.toml` states theirs, and a new kind of file without comments
gets its entry there. `LICENSES/` holds the text of every license named, and
every package a copy of `LICENSE`, which it installs
([LIC-3](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-3),
[LIC-4](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-4)).

**New file:**

```cpp
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT
```

**File ported from Haiku.** Haiku's notice and its list of authors are kept
([LIC-5](https://dirkjink.github.io/cmake-canonical/spec/licensing/#lic-5)):
one line per holder, one per author who is no holder in this file. A comment of
its own below the header names the source and the starting commit:

```cpp
// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Button.cpp (commit b1d497bb69)
```

`reuse annotate` is not used on such files: it drops text it does not know.
A holder or license new to the libraries also goes into
`libngui/LICENSE-THIRD-PARTY.txt`, which an installation carries.

**File ported in parts.** A file that contains any code ported from Haiku
carries this header too, however much of it is new, with `in parts` after the
commit; a comment at each ported part names it. A file of parts from several
sources names each. No Haiku notice goes into a file that only behaves as
Haiku does: its comments name Haiku in prose, without "Ported from". Code that
Haiku has in the public domain (`hey`) needs no notice, only its origin.

**Code Haiku itself took over** (so far only `RegionSupport` from X11,
`libngui/libngui/gfx/private/region_support.cpp` and
`libngui/libngui/gfx/private/region_support.hpp`): the original notices are
kept verbatim below the header, whose license line is that of these notices,
not `MIT`:

```cpp
// SPDX-FileCopyrightText: 1987, 1988, 1998 The Open Group
// SPDX-FileCopyrightText: 1987, 1988 Digital Equipment Corporation, Maynard, Massachusetts. All Rights Reserved
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT-open-group AND HPND

// Ported from Haiku: src/kits/interface/RegionSupport.cpp (commit b1d497bb69),
// which takes it from X11. The original notices follow and also cover
// NewGUI's changes: ...
```

### N5. Directories and build

#### N5.1 Directories

The workspace follows [P1204R0](https://wg21.link/P1204R0); the root
`CMakeLists.txt` only puts the packages together, each also builds on its
own. A summary is in [docs/project-structure.md](docs/project-structure.md).

| Directory | Contents |
| --- | --- |
| `libngui/` | the library package with all libraries (core, `remote`, `text`, `svg`, `skia`, `blend2d`, `sdl3`, `testkit`) |
| `libngui/libngui/` | headers and sources side by side: the core in the directory itself, each namespace in the subdirectory of its name (`widgets/`, `gfx/`, `layout/` …), its `extension` in `<area>/extension/`; included as `<libngui/widgets/button.hpp>` |
| `libngui/libngui/window/`, `libngui/libngui/view/`, `libngui/libngui/widgets/text_view/`, `libngui/libngui/widgets/column_list_view/` | further sources of the class with that name and their unit tests; no namespace and no public header (ADR-157) |
| `libngui/libngui/gfx/svg_export/`, `libngui/libngui/gfx/dump/` | sources of the SVG export and of the text dump with their unit tests and fuzz targets; the public headers stay in `gfx/` (ADR-157) |
| `libngui/libngui/platform/sdl3/linux/`, `macos/`, `windows/`, `null/` | what the SDL platform does with one system's own API, with its unit tests, and the empty stand-ins for where a part is missing; no namespace (ADR-157) |
| `libngui/libngui/**/private/` | internal headers of the directory above, in its namespace's `details`, that of `window/` in the core's; not installed, and no public header includes them. In the core's and those of `widgets/` and `gfx/`, their sources, unit tests and fuzz targets as well (ADR-157) |
| `libngui/libngui/private/foundation/` | the internal helpers that know no other area, in `ngui::details` (ADR-157) |
| `libngui/libngui/details/` | the platform configuration header, installed for a public header and the functional tests; no part of the API (ADR-155) |
| `libngui/libngui/remote/details/` | public headers that only the workspace's tools need (`remote/details/hey.hpp`) |
| `libngui/libngui/**/<name>.test.cpp` | unit tests next to the code, one program per file (`libngui.<path>.<name>.test`); they may include internal headers |
| `libngui/libngui/**/<name>.fuzz.cpp` | fuzz targets next to the code (N6) |
| `libngui/tests/<group>/` | functional tests through the public API, one program per group (`libngui-tests.<group>`), with `snapshots/`, `data/` and shared helpers; they also build against an installation |
| `libngui/fuzz/` | the scaffolding of the fuzz targets and their corpora (`fuzz/corpus/<target>/`) |
| `libngui/cmake/` | parts of the build file (`libngui-*.cmake`: SDL3, the optional libraries, unit tests, fuzz targets, installation, API reference), CMake modules (`Ngui*.cmake`) and the package configuration |
| `libngui/data/`, `libngui/docs/` | fonts and icons, Doxygen pages |
| `ngui_hey/`, `ngui_replay/`, `ngui_demo/`, `ngui_gallery/`, `ngui_showcase/`, `ngui_bench/` | the programs `ngui-hey`, `ngui-replay`, the demo `ngui-demo`, the gallery `ngui-gallery`, the showcase `ngui-showcase` and the benchmarks `ngui-bench`, sources in `<package>/<package>/`; the demo brings its translations in `data/po/` and `data/locale/` |
| `vcpkg-ports/` | vcpkg overlay ports (`vcpkg-ports/README.md`) |
| `docs/` | the project documents and the sources of the docs site; only `README.md`, `LICENSE`, `CONTRIBUTING.md`, `CONVENTION.md` and `SECURITY.md` stay in the root |

Generated headers (`libngui/version.hpp` from
`libngui/libngui/version.hpp.in`) are created in the build directory and not
checked in.

#### N5.2 Build

- **CMake** 3.28 or newer with presets, generator Ninja; the preset `tidy`
  needs 3.30 ([docs/TOOLSET.md](docs/TOOLSET.md)). Local settings go into
  `CMakeUserPresets.json`, which is not checked in.
- **Dependencies** only through the vcpkg manifest with a pinned baseline
  ([docs/VCPKG.md](docs/VCPKG.md)). A new baseline is a change of its own.
  Dependencies of the tests only are in the feature `tests`.
- **libngui's targets** get their settings through `ngui_configure_target()`
  (`libngui/cmake/NguiCompilerOptions.cmake`): C++23 without compiler
  extensions, with MSVC `/utf-8 /Zc:__cplusplus /permissive-`, with GCC and
  Clang `-ffile-prefix-map`. **The programs and libngui's tests** use no CMake
  code of libngui ([LAY-5](https://dirkjink.github.io/cmake-canonical/spec/layout/#lay-5), ADR-144): C++23 comes with
  `ngui::ngui`, the rest from the presets, which set `CMAKE_CXX_EXTENSIONS`
  off, the MSVC options in `ci-msvc`, `shared-msvc` and `skia-msvc`, and the
  source map in `ci`. Warnings, sanitizers and coverage come from the
  presets: `-Wall -Wextra -Wpedantic -Wconversion -Wdate-time -Wvla`
  (`WARNING_FLAGS` in the hidden preset `flags`) or `/W4`,
  warnings as errors in `ci`, `ci-msvc`, `shared-msvc`, `skia`,
  `skia-msvc`, `bench`, `docs`, `fuzz` and `fuzz-skia`, and in CI on the
  command line for `multi`, `shared`, `asan` and `tsan`. The
  packages' options are `LIBNGUI_*` (`LIBNGUI_WITH_SKIA`,
  `LIBNGUI_BUILD_TESTS` …).
- **Programs** link without symbol table and debug information in Release,
  each with its own link options (ADR-121).
- **SDL only in the platform layer** (ADR-072): only
  `libngui/libngui/platform/sdl3/` with its internal headers in `private/`
  and `libngui/tests/sdl3/` include
  SDL headers, never a public header. Only `libngui_sdl3_exposed` links SDL,
  and `PRIVATE`; besides its CMake file only those of the tests name SDL's
  targets. On Linux `ngui::sdl3` also makes SDL's symbols local
  (`libngui/cmake/NguiHideSdl.cmake`, ADR-120). The job `sdl-boundary` checks
  the includes and the CMake files (`.github/scripts/check-sdl-boundary.py`).
- **The areas have a fixed order** (ADR-152): a file includes headers of its
  own area and of areas before it. Where the code runs against that, the
  direction is turned round, or the exception and its reason stand in
  `.github/scripts/check-area-order.py`, which the job `area-order` runs.
- **At most 1,000 lines of code per C++ file** (ADR-149), counted with
  tokei (comment and blank lines not counted); the aim for a split file is
  800. The files not split yet, and three that stay above the limit, are
  named in `.github/file-size-allowlist.txt`; a file split below the limit
  leaves the list in the same commit. A further translation unit of a
  class is `<class>_<topic>.cpp` next to `<class>.cpp`. The job `file-size`
  checks it (`.github/scripts/check-file-sizes.py`).
- **Export macros** (ADR-131): every library builds with hidden visibility.
  A class in a public header with members in a source file or with virtual
  functions carries the macro of its library (`class LIBNGUI_EXPORT Button`;
  `LIBNGUI_SKIA_EXPORT`, `LIBNGUI_TEXT_EXPORT` … from `<libngui/Export*.hpp>`), and
  so does a free function defined in a source file. Templates, inline
  functions and classes entirely in the header have none. An internal
  function another library of the package needs carries the macro in its
  private header, with a comment naming the user. Only the shared builds
  (`shared`, `shared-msvc`) show a missing macro.
- **Tests** with GoogleTest, registered through `gtest_discover_tests`; the
  preset `ci` fails if it finds no tests. Unit tests run with the static
  library only; the functional tests also against the shared library
  (preset `shared`) and an installation (job `standalone`).
- **Before every commit:** `cmake --workflow --preset ci`; on Windows
  `ci-msvc`.
- **Reproducible builds:** the same commit and compiler give byte-identical
  artifacts in any location, with debug information, also when an
  application includes NewGUI through `add_subdirectory()` (ADR-098).
  `ngui_configure_target()` therefore sets `-ffile-prefix-map` for libngui's
  source, build and vcpkg directories, except in the coverage build; the
  template sets such flags in presets only, which do not reach an including
  application. The programs are NewGUI's own and take the map from the
  preset `ci`. The job `reproducible` builds in two locations and compares
  the checksums: the libraries without the preset's map, the tools with
  it.
- **SBOM and vulnerability scan:** the SBOM (SPDX 2.3) merges the documents
  vcpkg writes per port, without the feature `tests` and vcpkg's helper
  ports (`.github/scripts/vcpkg-sbom.py`). `.github/scripts/osv-scan.py`
  checks the upstream sources against OSV, on every pull request, on `main`
  at night and weekly. An exception needs a reason and an expiry date in
  `osv-scanner.toml`.
- **Preset `docs`:** an instrumented build (`--coverage`) with all backends,
  SDL3 and AccessKit, a test run with JUnit output and the API reference with
  Doxygen (`LIBNGUI_BUILD_API_DOCS`, target `libngui_api_docs`), from which
  the docs workflow builds the site.

### N6. Tests, evidence and API documentation

- **Rationale blocks** as in [TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7).
- **Snapshots** (specification 20.5) with `ngui::testkit` and the macros of
  `<libngui/test/gtest.hpp>`: `LIBNGUI_EXPECT_LIST_SNAPSHOT` compares the dump of a
  DisplayList, `LIBNGUI_EXPECT_IMAGE_SNAPSHOT` a rendered image with the tolerances
  of 21.2 (`Tolerance::exact()`, `anti_aliased()`, `gradient()`, `text()`).
  The references are in `libngui/tests/snapshots/<Look>/<Scheme>/` as
  `<TestSuite>_<Name>.<Look>.<Scheme>.<Backend>.<scale>x.<extension>`, one
  directory per look and in it one per color scheme (`light/`, `dark/`);
  snapshots without a look are in `none/` as
  `<TestSuite>_<Name>.none.<Backend>.<scale>x.<extension>`. A failed
  comparison writes an HTML report to `build/<preset>/snapshot-report/`, in
  CI the artifact `snapshot-report-<job>`.
  - New or changed references: `NGUI_UPDATE_SNAPSHOTS=1 ctest --preset
    <preset>` (or `--update-snapshots`). A reference within the tolerance is
    not rewritten. Every changed reference is reviewed in the pull request
    like code.
  - NewGUI makes its references itself, for the 1:1 ports too; screenshots
    of Haiku are no references (specification 21.3, 24.11).
- **Fuzzing:** code that reads data from outside or computes bounds (region,
  images, fonts, serialized DisplayLists …) gets a fuzz target
  `<Name>.fuzz.cpp` next to the code, with `LIBNGUI_FUZZ_TARGET(Name) { … }`
  from `libngui/fuzz/fuzz_target.hpp`; the body checks invariants with
  `LIBNGUI_FUZZ_CHECK` and has a rationale block. The target is named after the
  file and its path (`libngui.gfx.region.fuzz`) and runs
  - in every test run as the test `libngui.<path>.<Name>.fuzz`, linked with
    `libngui/fuzz/regression_main.cpp`, which replays the empty input and
    every file in `libngui/fuzz/corpus/<target>/`. Every target has a
    corpus: a missing, empty or unreadable one fails the test and the
    nightly job, so a renamed target cannot replay nothing and pass;
  - nightly in `fuzz.yml` with libFuzzer, AddressSanitizer and
    UndefinedBehaviorSanitizer (preset `fuzz`, Clang). Targets that draw
    with Skia build with the preset `fuzz-skia`.

  A finding (artifact `fuzz-finding-<target>`) goes into the corpus first,
  then the code is fixed. Targets are found by their file names.
- **API reference:** every element of the public headers is documented,
  every function with `\param` and `\return`; Doxygen fails on an
  undocumented one or a missing tag ([CODE-36](https://dirkjink.github.io/cmake-canonical/spec/code/#code-36)). Namespaces and the
  main page are in `libngui/docs/*.dox`.
- **Comments (ADR-148):**
  - Thread and ownership statements use the terms of the API reference
    pages "Threads" and "Ownership and lifetime" (`libngui/docs/libngui.dox`):
    thread-safe, from any thread, on the looper's (window's) thread, on the
    main thread, taken over, owned by. A class of a looper states its rule
    once in the class block and names the exceptions.
  - A reference whose target matters is a `\ref`, which the documentation
    build checks; other names are written qualified
    (`ControlState::disabled`). A comment names a symbol, not a file, and
    cites an ADR or a rule ID. Where none records the decision, it names the
    test that pins the case, and only failing that an analysis of
    `docs/assessment/`, by the full stamp of its file ("defect analysis
    2026-12-19T12-40-14, finding 3"): a date alone no longer names one.
    Public documentation describes the API as it is, differences from Haiku
    as such (N2.8), not its own history.
  - `Workaround (<tool or library, version>):` marks code that exists for a
    defect or gap elsewhere and says when it can go; `Invariant:` marks a
    rule across functions that no type states (a lock order, what a lock
    guards). `NewGUI:` and `Haiku:` mark a difference from Haiku and what
    the original does.
  - A member comment stands above its member. No section banners (a
    `#pragma mark` or a rule line; a one-line label of a group of members is
    none), no commented-out code. A `TODO` names an issue: `TODO(#123): next action`.

