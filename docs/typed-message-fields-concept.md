# Concept: typed message fields as templates

**Status:** decided on 2026-12-23 ([section 8](#8-decisions)): option A, in 0.2.0. Nothing is implemented yet. The
figures are as of `40002f5e`.

`Message` has the same seven functions for each of 20 item types. This document describes how one function template per
operation replaces them, what that costs the programs that use NewGUI, and what was decided.

## Contents

1. [The problem](#1-the-problem)
2. [The proposal](#2-the-proposal)
3. [Options](#3-options)
4. [What changes for a program](#4-what-changes-for-a-program)
5. [Points that need care](#5-points-that-need-care)
6. [Recommendation](#6-recommendation)
7. [Steps](#7-steps)
8. [Decisions](#8-decisions)
9. [Measurements](#9-measurements)

## 1. The problem

`message.hpp` has 1,728 lines, 1,150 of them comments. Most of it is one block, repeated per type:

```cpp
add_int32()   find_int32()   get_int32()   replace_int32() (twice)   has_int32()   set_int32()
add_string()  find_string()  get_string()  replace_string() (twice)  has_string()  set_string()
```

- 20 types with seven functions each are 140 exported functions with nearly the same comments.
- In `message.cpp` three macros (`LIBNGUI_MESSAGE_TYPED`, `_GET`, `_SET`) generate the bodies. The macros already say
  that the code is the same for every type; the header cannot say it.
- A new type needs seven more declarations with their comments, and a line for each macro.

The names come from Haiku (`AddInt32()`, `FindString()`), whose API is older than templates in everyday use.

## 2. The proposal

One template per operation. The caller always names the type:

```cpp
(void)message.add<std::int32_t>("count", 3);
(void)message.add<std::string>("path", "/home/anna/brief.txt");

const auto count = message.find<std::int32_t>("count");         // std::expected<std::int32_t, Error>
const auto path = message.find<std::string>("path");            // std::expected<std::string_view, Error>
const bool all = message.get<bool>("all", false);
```

| Today | Proposed |
|---|---|
| `add_int32(name, value)` | `add<std::int32_t>(name, value)` |
| `find_int32(name, index)` | `find<std::int32_t>(name, index)` |
| `get_int32(name, default_value)` | `get<std::int32_t>(name, default_value)` |
| `replace_int32(name, value)` | `replace<std::int32_t>(name, 0, value)` |
| `replace_int32(name, index, value)` | `replace<std::int32_t>(name, index, value)` |
| `has_int32(name, index)` | `has<std::int32_t>(name, index)` |
| `set_int32(name, value)` | `set<std::int32_t>(name, value)` |

Unchanged: `add_data()` and its siblings (their type is a value known only at run time), `add_strings()` and its
siblings (whole lists), the fields, the specifiers, and the flattened form. Results and errors stay the same.

A concept `MessageItem` limits `T` to the 20 types. Two aliases describe how items travel: strings go in and out as
`std::string_view`, scalars by value, everything else goes in by reference and comes out as a copy.

## 3. Options

| | Lines in `message.hpp` | Breaks programs | Code in the calling program |
|---|---|---|---|
| Today | 1,728 | – | – |
| **A** Templates declared in the header, instantiated in the library | 725 | yes | as today |
| **B** Templates defined in the header | 743 | yes | about 1.5 to 2 times as much in the test |
| **C** Names stay, repeated comments become `\copydoc` | 1,183 | no | as today |

- **A** keeps the bodies in `message.cpp`, with an explicit instantiation for each type. Only the 20 types link, which
  the concept already enforces when compiling.
- **B** needs no instantiations, but the bodies become part of the calling program: once per type and function, and
  again at each call where the compiler inlines them. The factor holds for a test that consists of such calls only; a
  whole program grows far less. The stronger objection is that a corrected body reaches a program only when it is
  recompiled, where A needs only a new shared library.
- **C** removes the repeated comments only. The 140 functions and the macros stay. Doxygen fills in the text; an editor
  that shows the raw comment shows only `\copydoc add_int32`. The type-specific wording ("the new point") is lost.

## 4. What changes for a program

Every call of a typed function has to be rewritten. The change is mechanical, because the old name states the type:
a script can replace `.add_int32(` by `.add<std::int32_t>(`. Three things it must watch:

- **Other classes with the same names.** `gfx::Region::set_size()`, `text::Font::set_size()`,
  `ColorControl::set_color()`, `Invoker::set_message()` and `Catalog::get_string()` are not meant. The script has to go
  by the type of the object, not by the name, at least for `set_` and `get_`.
- **`replace_` without an index** gets the index 0.
- **Templates.** Where the message's type depends on a template parameter, C++ demands `message.template add<T>(…)`.

In the repository that is about 2,050 calls in 165 files, `set_` not counted. The Liquid-Glass plugin has three. By
type, int32 (646), string (524), bool (247), float (149) and point (138) make up most of them.

The old names go at once, without a `[[deprecated]]` transition (decision 2). ADR-142 allows a break with a minor
version, and a program has to be rebuilt for it in any case.

## 5. Points that need care

- **No deduction.** `add("x", 3)` must not compile: it would silently store an int32 where the receiver may expect an
  int64 or a float. In the prototype it does not, because the parameter type is an alias that does not deduce `T`. A
  test has to hold this.
- **Narrowing.** `add<std::int8_t>("x", 300)` compiles with a warning, as `add_int8("x", 300)` does today.
- **Platform types.** `long` and `long long` are different types, and `std::int64_t` is one or the other depending on
  the platform. `add<long long>()` compiles on Windows and macOS but not on Linux. `long double` and other foreign types
  are rejected everywhere.
- **Views.** `find<std::string>()` returns a `std::string_view`, not a `std::string`. The lifetime rules of
  `find_string()` and `get_string()` are unchanged and have to stay in the comment.
- **Private names.** `Message` already has private templates `add()`, `find()` and `replace()` with a `TypeCode`
  parameter; they need other names.
- **Windows and hidden symbols.** Explicitly instantiated member templates have to be exported (ADR-131). That was not
  tried with MSVC, nor on macOS, and should be the first thing CI checks.
- **Searching.** Someone who knows Haiku and looks for `AddInt32` finds it only through the table of names, which has
  to be updated.

## 6. Recommendation

**Option A, in 0.2.0, together with the other breaking changes** (decided so, [section 8](#8-decisions)). It gives
the smallest header, one description per operation, and does not enlarge the programs. Rewriting about 2,050 calls is
worthwhile only if programs have to be adapted for 0.2.0 anyway, for example for a possible area `messaging/`.

If no breaking release is planned, option C is the better choice: it removes about a third of the header and breaks
nothing. Doing C first and A later is not worth it, because A replaces everything C touches.

## 7. Steps

1. Add the templates beside the named functions, with tests for all 20 types, for the rejected calls and for the shared
   library on Linux, Windows and macOS.
2. Rewrite the calls in the library, the tests, the demo and the benchmarks by script, one commit per area.
3. Remove the named functions and the macros.
4. Update the feature overview and the table of names, write an ADR, and publish the script for other programs.
5. Adapt the Liquid-Glass plugin.

## 8. Decisions

Decided on 2026-12-23, all as suggested:

| # | Question | Decision | Reason |
|---|---|---|---|
| 1 | Option A, B, C or no change? | **A** | smallest header, programs do not grow |
| 2 | Keep the old names as `[[deprecated]]`? | **No, remove them at once** | before 1.0, with a script at hand |
| 3 | When? | **In 0.2.0**, together with an area `messaging/` if that comes | programs are adapted once |
| 4 | Keep `replace` without an index? | **No** | one form less; index and value cannot be confused |

Whether there will be an area `messaging/` is not decided here.

## 9. Measurements

Prototypes of the three headers outside the repository, 2026-12-23. The test file has 360 calls (`add`, `find` and `has`
for six types), compiled with `-O2`; the time is the best of five runs. They were compiled, not linked, and no test of
the library ran against them.

| | GCC 13: time | GCC 13: code | Clang 20: time | Clang 20: code |
|---|---|---|---|---|
| Today | 854 ms | 21,691 bytes | 1,050 ms | 29,101 bytes |
| A | 872 ms | 21,691 bytes | 1,061 ms | 29,101 bytes |
| B | 1,290 ms | 43,562 bytes | 1,250 ms | 43,267 bytes |

Including the header alone takes 620 ms today and 637 ms with B (GCC 13), 811 ms and 831 ms (Clang 20): the shorter
header does not compile faster, since nearly all of the time goes into the standard library. The gain is for
readers, not for the build.

The calls were counted by name with `git grep`, so a few of them belong to other classes.
