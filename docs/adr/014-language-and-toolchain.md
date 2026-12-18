# ADR-014: C++23, compilers and namespace

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-015 (the `std::expected` API that sets the compiler floor), ADR-010 (the names inside the
namespace), ADR-097 (warning-free build on these compilers), ADR-105 (English ADRs beside German documents)

## Context

NewGUI needs a language level, a set of supported compilers and a namespace before the first line of code. The
API rules (ADR-015) use `std::expected<T, ngui::Error>` throughout, which is a C++23 library feature, and the
library is to build on Linux, Windows and macOS.

Not every compiler that claims C++23 provides `std::expected` with every standard library: Clang 17 and 18
report `__cpp_concepts` as `201907L`, while libstdc++ 13 and 14 require `202002L` before they offer
`std::expected` (PR #9, checked on Ubuntu 24.04 in a container: Clang 17 and 18 fail, Clang 19.1 and 20.1 build
and run). The sources gave no reason for leaving out C++ modules; the addendum below records it.

## Decision

| Topic | Decision |
|---|---|
| Language | **C++23, without modules**; every target gets `cxx_std_23` without compiler extensions: libngui's through `ngui_configure_target()`, the programs and tests through `ngui::ngui` and the presets (ADR-144) |
| Compilers | **GCC 13** or newer, **Clang 19** or newer, **MSVC 2022** (17.x), on macOS **Xcode's Clang 16** or newer |
| Namespace | **`ngui`**, submodules as nested namespaces (`ngui::gfx`, `ngui::test` …) |
| Header guard | `#pragma once` |
| Language in code | US English for names and comments, as in Haiku; project documents in German |

- `CMakeLists.txt` stops with "NewGUI requires GCC 13 or newer" or "NewGUI requires Clang 19 or newer" instead of
  failing later on `std::expected` (PR #9).
- The Linux CI matrix builds with GCC 13 and 14 and with Clang 19 and 20 from the Ubuntu archive, since the
  runner image ships only Clang 16 to 18; Windows builds with MSVC 2022, macOS (`macos-15`, Apple Silicon) with
  Xcode's Clang. The fuzz workflow uses Clang 20.
- Known gaps of libc++ are worked around in the code rather than raising the floor: it has no
  `std::atomic<std::shared_ptr>`, and before LLVM 20 no `std::from_chars` for floating-point numbers
  (`CONVENTIONS.md` section 1); NewGUI parses such numbers itself where needed (PR #151, PR #171).

## Consequences

**Positive:**

- `std::expected`, `std::span` and the other C++23 library types are available everywhere the API uses them.
- An unsupported compiler fails at configure time with a clear message.

**Negative:**

- Clang 17 and 18 are excluded, including the Clang versions of Ubuntu 24.04's default runner image; CI installs
  newer ones.
- Hand-written number parsing exists only because of libc++ gaps.

**Neutral:**

- Only GCC and Clang versions are enforced in CMake; the MSVC and Xcode floors are documented, not checked.
- Recorded in PR #1, PR #9, `CONVENTIONS.md` section 1 and the specification section 1 (K1, draft 0.7).

## Addendum: why no modules (2026-12-06)

The decision left out C++20 modules without saying why. The reasons, as the tools stand in December 2026:

- **The compiler floor.** GCC 13, the oldest supported GCC, has only experimental module support (`-fmodules-ts`).
  CMake's module scanning needs GCC 14 or newer (Clang 16 and MSVC 2022 17.4 or newer); Xcode's Clang is not among
  the compilers it documents. Modules would raise the floor this ADR sets.
- **The build.** CMake builds modules from 3.28 on (NewGUI requires 3.27) and only with the Ninja and Visual Studio
  generators; `import std` is still experimental in CMake. Few vcpkg ports ship modules.
- **Distribution.** A compiled module interface (BMI) fits only the compiler and flags it was built with, so a library
  cannot ship one: every user compiles the interface again, and users without modules still need the headers. A
  module could only be offered next to the headers, never instead of them.
- **Macros.** A module exports no macros. `B_TRANSLATE()` (`Catalog.h`) and the snapshot macros of the test kit
  (`EXPECT_LAYOUT_SNAPSHOT()` … in `test/GTest.h`) have to stay in headers either way.
- **Tools.** Doxygen and clang-tidy handle module syntax only partly; the documentation build treats Doxygen warnings
  as errors.

Modules would bring two things headers cannot:

- **Real encapsulation.** Names a module does not export are invisible to its importers; a `detail` namespace would be
  hidden instead of hidden by agreement.
- **Immunity to the user's macros.** A module is compiled on its own, so a macro defined before the import cannot
  break it. With headers it can: `<X11/Xlib.h>` defines `None`, which public enumerations of NewGUI use as a value,
  so including Xlib before a NewGUI header fails to compile.

**Way forward:** headers stay the primary interface. Once the compiler floor allows it, an optional module can sit on
top of them, as {fmt} offers one: a `ngui.cppm` that includes the headers and exports the public names with
`export using`, so that users with a recent compiler write `import ngui;` and everyone else keeps `#include`. That
would be its own ADR; it changes neither the headers nor the names in them.
