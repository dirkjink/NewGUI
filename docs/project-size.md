# Project size

How large NewGUI is: [the number of code files and lines of code over everything](#all-code-files), [how they divide
into productive code and test code](#productive-code-and-test-code), [the 20 largest files](#the-20-largest-files) and
[the ten directories with the most files](#the-ten-directories-with-the-most-files).
The three files that [ADR-149](adr/149-file-size-limit.md) exempts from its limit of 1,000 lines have [a table of their
own](#exempt-files). The page is a snapshot: it describes commit `1e742380` (2026-12-27) and is not updated
automatically.

## All code files

| Language      |     Files |        Code | Share of the code |   Comments |     Blanks |
|---------------|----------:|------------:|------------------:|-----------:|-----------:|
| C++           |       620 |     177,571 |            84.3 % |     42,469 |     22,878 |
| C++ Header    |       386 |      25,361 |            12.0 % |     24,586 |      6,005 |
| CMake         |        37 |       3,407 |             1.6 % |        821 |        268 |
| Python        |        13 |       2,652 |             1.3 % |        166 |        433 |
| Objective-C++ |        13 |       1,760 |             0.8 % |        356 |        244 |
| **Total**     | **1,069** | **210,751** |         **100 %** | **68,398** | **29,828** |

The table without the shares can be reproduced with:

```sh
tokei --types 'C++,C++ Header,Objective-C++,Python,CMake' .
```

## Productive code and test code

The same files by what they are for. For every 100 lines of productive code there are 87 lines of test code. The shares
are rounded, so that they do not add up exactly.

| Kind                |     Files |        Code | Share of the code |   Comments |     Blanks |
|---------------------|----------:|------------:|------------------:|-----------:|-----------:|
| **Productive code** |   **642** | **109,710** |        **52.1 %** | **35,180** | **17,948** |
| Library             |       612 |     102,499 |            48.6 % |     34,218 |     17,288 |
| Programs            |        30 |       7,211 |             3.4 % |        962 |        660 |
| **Test code**       |   **386** |  **95,591** |        **45.4 %** | **32,517** | **11,232** |
| Functional tests    |       271 |      74,630 |            35.4 % |     25,363 |      8,745 |
| Unit tests          |        67 |      16,987 |             8.1 % |      6,228 |      2,000 |
| Fuzz tests          |        42 |       3,406 |             1.6 % |        839 |        413 |
| Benchmarks          |         6 |         568 |             0.3 % |         87 |         74 |
| **Build and tools** |    **41** |   **5,450** |         **2.6 %** |    **701** |    **648** |
| **Total**           | **1,069** | **210,751** |         **100 %** | **68,398** | **29,828** |

- *Library*: `libngui/libngui/` without its tests. The test kit in `libngui/libngui/test/` counts here, because
  applications use it for their own tests.
- *Programs*: `ngui_demo`, `ngui_gallery`, `ngui_showcase`, `ngui_hey` and `ngui_replay`.
- *Functional tests*: everything under `libngui/tests/`, helpers and test programs included.
- *Unit tests*: the `*.test.cpp` and `*.test.mm` files next to the code.
- *Fuzz tests*: the `*.fuzz.cpp` files next to the code and `libngui/fuzz/`.
- *Benchmarks*: `ngui_bench`.
- *Build and tools*: the build files outside the directories above (`CMakeLists.txt` of the root and of `libngui`,
  `libngui/cmake/`, `vcpkg-ports/`) and the Python scripts that make icons, cursors, sounds and the MIME table or
  belong to an ADR.

## How it was counted

- Tool: [tokei](https://github.com/XAMPPRocky/tokei) 14.0.0, run in the repository root. tokei respects
  `.gitignore`, so build trees (`build/`, `vcpkg_installed/`) and the generated site pages are not counted.
  It also skips hidden directories, here the scripts and test fixtures in `.github/`.
- Languages: C++, C++ Header, Objective-C++, Python and CMake. Data and markup are left out: JSON (such as
  `docs/naming/api-names.json`), SVG icons, Markdown, translation catalogs and YAML.
- "Code" is tokei's code column. A line that holds code and a trailing comment counts as code. A line that holds only a
  comment (Doxygen blocks included) counts as a comment.
- The exempt files are those that `.github/file-size-allowlist.txt` names.
- The 20 largest files hold 18,691 of all lines of code (8.9 %), the three exempt files 3,152 (1.5 %).

The ranking of the files can be reproduced with:

```sh
tokei --output json --types 'C++,C++ Header,Objective-C++,Python,CMake' . \
  | jq -r '[to_entries[] | select(.key != "Total") | .value.reports[]
           | {code: .stats.code, name: (.name | ltrimstr("./"))}]
           | sort_by(-.code) | .[] | "\(.code)\t\(.name)"' \
  | grep -vFf <(sed 's/#.*//; s/ *$//; /^$/d' .github/file-size-allowlist.txt) \
  | head -n 20
```

## The 20 largest files

Kind: *library* is production code of `libngui`, *functional test* is a file under `libngui/tests/`, *unit test* is a
`*.test.cpp` next to the code, *demo* is code of `ngui_demo`, *gallery* code of `ngui_gallery`.

|  # | File                                                                                                                                                          | Kind            | Code | Comments | Blanks |
|---:|---------------------------------------------------------------------------------------------------------------------------------------------------------------|-----------------|-----:|---------:|-------:|
|  1 | [`libngui/tests/api/menu_tracking_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/menu_tracking_test.cpp)                           | functional test |  990 |      302 |     91 |
|  2 | [`libngui/libngui/text/text_layout.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/text/text_layout.cpp)                                   | library         |  981 |      189 |    124 |
|  3 | [`libngui/tests/api/accessibility_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/accessibility_test.cpp)                           | functional test |  980 |      209 |     58 |
|  4 | [`libngui/libngui/widgets/tab_view.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/tab_view.cpp)                                   | library         |  974 |      113 |    161 |
|  5 | [`libngui/libngui/application.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/application.cpp)                                             | library         |  964 |      138 |    100 |
|  6 | [`libngui/tests/api/view_hook_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/view_hook_test.cpp)                                   | functional test |  963 |      414 |    162 |
|  7 | [`libngui/libngui/widgets/outline_list_view.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/outline_list_view.cpp)                 | library         |  960 |      112 |    178 |
|  8 | [`ngui_demo/ngui_demo/ngui_demo.cpp`](https://github.com/dirkjink/NewGUI/blob/main/ngui_demo/ngui_demo/ngui_demo.cpp)                                         | demo            |  952 |      119 |     55 |
|  9 | [`libngui/libngui/gfx/skia/skia_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/skia/skia_backend.cpp)                         | library         |  950 |       90 |     76 |
| 10 | [`libngui/libngui/layout/split_layout.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/layout/split_layout.cpp)                             | library         |  949 |      177 |    200 |
| 11 | [`ngui_gallery/ngui_gallery/gallery_window.cpp`](https://github.com/dirkjink/NewGUI/blob/main/ngui_gallery/ngui_gallery/gallery_window.cpp)                   | gallery         |  929 |       59 |     53 |
| 12 | [`libngui/libngui/widgets/slider.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/slider.cpp)                                       | library         |  918 |      126 |    188 |
| 13 | [`libngui/tests/api/print_job_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/print_job_test.cpp)                                   | functional test |  913 |      251 |     87 |
| 14 | [`libngui/tests/api/outline_list_view_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/outline_list_view_test.cpp)                   | functional test |  911 |      325 |     98 |
| 15 | [`libngui/tests/api/tab_view_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/tab_view_test.cpp)                                     | functional test |  906 |      270 |     78 |
| 16 | [`libngui/libngui/widgets/menu_bar.test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/menu_bar.test.cpp)                         | unit test       |  905 |      291 |     85 |
| 17 | [`libngui/libngui/gfx/blend2d/blend2d_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/blend2d/blend2d_backend.cpp)             | library         |  899 |       82 |     72 |
| 18 | [`libngui/libngui/gfx/svg_export/svg_export_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/svg_export/svg_export_backend.cpp) | library         |  891 |       60 |     35 |
| 19 | [`libngui/libngui/widgets/scroll_bar.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/scroll_bar.cpp)                               | library         |  884 |      154 |    172 |
| 20 | [`libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp)                 | functional test |  872 |      212 |     59 |

## Exempt files

These files may have more than 1,000 lines of code: the MIME table is generated, the templates of the public header
refer to each other, and the test file is at the limit.

| # | File                                                                                                                                                  | Kind               |  Code | Comments | Blanks |
|--:|-------------------------------------------------------------------------------------------------------------------------------------------------------|--------------------|------:|---------:|-------:|
| 1 | [`libngui/libngui/private/foundation/mime_table.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/private/foundation/mime_table.cpp) | library, generated | 1,074 |        5 |      6 |
| 2 | [`libngui/libngui/layout/layout_builder.hpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/layout/layout_builder.hpp)                 | library            | 1,040 |      821 |     78 |
| 3 | [`libngui/tests/api/text_view_keys_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/text_view_keys_test.cpp)                 | functional test    | 1,038 |      478 |    128 |

## The ten directories with the most files

The files of the languages above, counted in the directory that holds them: a subdirectory counts on its own. "Code" is
the sum of their lines of code.

|  # | Directory                                                                                                                     | Files |   Code |
|---:|-------------------------------------------------------------------------------------------------------------------------------|------:|-------:|
|  1 | [`libngui/tests/api`](https://github.com/dirkjink/NewGUI/tree/main/libngui/tests/api)                                         |   132 | 46,943 |
|  2 | [`libngui/libngui/widgets`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/widgets)                             |    95 | 26,952 |
|  3 | [`libngui/libngui`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui)                                             |    54 |  9,807 |
|  4 | [`libngui/libngui/gfx`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/gfx)                                     |    54 |  7,219 |
|  5 | [`libngui/libngui/layout`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/layout)                               |    41 |  7,618 |
|  6 | [`libngui/libngui/widgets/private`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/widgets/private)             |    34 |  4,173 |
|  7 | [`libngui/tests/support`](https://github.com/dirkjink/NewGUI/tree/main/libngui/tests/support)                                 |    31 |  1,850 |
|  8 | [`libngui/libngui/text`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/text)                                   |    25 |  5,919 |
|  9 | [`libngui/libngui/platform/sdl3/private`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/platform/sdl3/private) |    25 |    780 |
| 10 | [`libngui/libngui/look`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/look)                                   |    23 |  4,270 |

The ten hold 514 of the 1,069 files (48 %), which lie in 106 directories. Of directories with the same number of files,
the one with more lines of code comes first. `libngui/libngui/private/foundation` with 21 files just misses the table.

The same tokei output gives this ranking:

```sh
tokei --output json --types 'C++,C++ Header,Objective-C++,Python,CMake' . \
  | jq -r '[to_entries[] | select(.key != "Total") | .value.reports[]
           | {code: .stats.code, dir: (.name | ltrimstr("./") | split("/")[:-1] | join("/"))}]
           | group_by(.dir) | map({dir: .[0].dir, files: length, code: (map(.code) | add)})
           | sort_by(-.files, -.code) | .[:10][] | "\(.files)\t\(.code)\t\(.dir)"'
```

## How CI checks the size

The job "File size" of the build workflow (`.github/workflows/build.yml`) runs on every change and is part of the
required check "Build". It installs tokei 14.0.0 and runs `.github/scripts/check-file-sizes.py`, which counts the C++,
C++ header and Objective-C++ files (without `vcpkg-ports/`) and fails for

- a file with more than 1,000 lines of code that `.github/file-size-allowlist.txt` does not name, and
- a file on that list that is at or below the limit, gone or renamed, or listed twice, so that no stale entry stays.

Each violation is reported at the file or at its line in the list. Python and CMake files are counted for the ranking
above but are not checked. With tokei installed, the same check runs locally:
`python3 .github/scripts/check-file-sizes.py`. [ADR-149](adr/149-file-size-limit.md) gives the reasons and says how a
file is split.

## Observations

- Ten of the 20 files are library code and seven are functional tests; the other three are the demo, the gallery and one
  unit test, `libngui/libngui/widgets/menu_bar.test.cpp` in place 16.
- Without the exempt files no file is above the limit. The largest is `libngui/tests/api/menu_tracking_test.cpp`, 10
  lines of code below it.
- Compared with the previous count (commit `11271243`, 2026-12-26), the same 20 files are listed; the demo (place 8) and
  the gallery (place 11) moved up. Of the directories, `libngui/libngui/platform/sdl3/private` (place 9) is new and
  `libngui/libngui/private/foundation` is no longer listed.
- The functional tests of the API are the largest directory by files and by lines of code: 132 files with 22 % of all
  lines.
- The largest files of the languages that are not in the table are `libngui/data/icons/haiku/tools/iom2svg.py` (Python,
  836), `libngui/CMakeLists.txt` (CMake, 749) and `libngui/libngui/platform/sdl3/macos/cocoa_drag_drop.mm`
  (Objective-C++, 340).
