# ADR-155: One header tests the build target

**Status:** Accepted  
**Date:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-129 (the check that compiles every public header), ADR-144 (the layout check), ADR-145 (scripts
taken over from the template), ADR-052 (look plugins, whose build key names the compiler), template cmake-canonical,
[decision 0004](https://github.com/dirkjink/cmake-canonical/blob/main/docs/decisions/0004-platform-code.md) and its
rules PLAT-1 to PLAT-6

## Context

58 files of `libngui` tested the macros of the compiler and the platform in about 170 places, in several spellings
(`#ifdef _WIN32`, `#if defined(__unix__) && !defined(__APPLE__)`). Such a test fails silently: a mistyped name is
false, the code takes the other branch and compiles. The macros have traps that every place has to know: Clang
defines `__GNUC__`, clang-cl defines `_MSC_VER`, `__APPLE__` also holds for iOS. An operating system nobody thought
of compiled as "not Windows".

The template cmake-canonical has had rules for this since 2026-12-21, and a check in its layout checker.

## Decision

**`<libngui/details/platform_config.hpp>` is the only file of the package that tests these macros** (PLAT-4). It
stops the build with `#error` on an operating system, a compiler or a standard library it does not know. Every other
file, the tests included, reads a flag (PLAT-5):

```cpp
#include <libngui/details/platform_config.hpp>

#if LIBNGUI_IS(OS_WINDOWS)
```

| Group | Flags |
| --- | --- |
| Operating system | `OS_LINUX`, `OS_MACOS`, `OS_WINDOWS`, `OS_FREEBSD` |
| Compiler | `COMPILER_GCC`, `COMPILER_CLANG`, `COMPILER_MSVC` |
| C++ standard library | `STDLIB_LIBSTDCXX`, `STDLIB_LIBCXX`, `STDLIB_MSVC` (also MSVC's C runtime) |
| C library | `LIBC_GLIBC` |

The flags are function-like macros. A mistyped flag, or a file without the header, does not compile.

- **In `details/` and installed**, not in `private/`: the public header `look_plugin.hpp` needs flags, and the
  functional tests build against an installation. It is no part of the API.
- **It includes `<version>`,** the one difference in form from the template's header: the standard library names
  itself in its own headers only.
- **FreeBSD** is recognized because the code has a path for it. No CI builds it.
- **What stays:** feature tests (`__has_include`, `__cpp_lib_*`), sanitizer macros and `NDEBUG` name no target. The
  switches of the build (`LIBNGUI_WITH_…`) stay as they are.
- **Not taken over: PLAT-1 to PLAT-3,** a directory for each platform chosen by a switch `LIBNGUI_PLATFORM`.
  NewGUI's platform code lies in files of its own that `CMakeLists.txt` adds for the target.

The tests `libngui.details.platform_config.*` compare the flags with what CMake found, show that a mistyped flag, a
missing include and an unknown target do not compile, and with Clang compile the header for each target it knows
(PLAT-6).

Two smaller rules of the template come with it:

- **`IndentPPDirectives: AfterHash`:** a nested directive is indented after the `#`.
- **CMK-19:** the sources generated from icons and fonts are written to `generated/` in the build tree, at the path
  of their input (`generated/data/fonts/NotoSans-Regular.ttf.cpp`).

## Consequences

**Positive:**

- A mistake in a condition stops the build instead of choosing the wrong branch.
- A new platform stops at one place that says so.
- A Linux build with Clang checks the branches of the header for macOS and Windows.

**Negative:**

- NetBSD, OpenBSD, Android and iOS, which fell into a branch by chance before, do not compile. None was supported.
- Every file with a condition includes one more header, and the header includes `<version>`.

**Neutral:**

- The build key of look plugins has the same text as before.
