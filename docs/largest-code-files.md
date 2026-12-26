# The 20 largest code files

This table lists the 20 source files with the most lines of code, without the three files that
[ADR-149](adr/149-file-size-limit.md) exempts from its limit of 1,000 lines; those have [a table of their
own](#exempt-files). Comments and blank lines are not counted. A further table lists [the ten directories with the most
files](#the-ten-directories-with-the-most-files). It is a snapshot: it describes commit `11271243` (2026-12-26) and is
not updated automatically.

## How it was counted

- Tool: [tokei](https://github.com/XAMPPRocky/tokei) 14.0.0, run in the repository root. tokei respects
  `.gitignore`, so build trees (`build/`, `vcpkg_installed/`) and the generated site pages are not counted.
  It also skips hidden directories, here the scripts and test fixtures in `.github/`.
- Languages: C++, C++ Header, Objective-C++, Python and CMake. Data and markup are left out: JSON (such as
  `docs/naming/api-names.json`), SVG icons, Markdown, translation catalogs and YAML.
- "Code" is tokei's code column. A line that holds code and a trailing comment counts as code. A line that holds only a
  comment (Doxygen blocks included) counts as a comment.
- The exempt files are those that `.github/file-size-allowlist.txt` names.
- Totals for these languages: 208,370 lines of code in 1,036 files. The 20 files of the first table hold 18,657 of
  them (9.0 %), the three exempt files 3,152 (1.5 %).

The ranking can be reproduced with:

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
|  8 | [`libngui/libngui/gfx/skia/skia_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/skia/skia_backend.cpp)                         | library         |  950 |       90 |     76 |
|  9 | [`libngui/libngui/layout/split_layout.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/layout/split_layout.cpp)                             | library         |  949 |      177 |    200 |
| 10 | [`ngui_demo/ngui_demo/ngui_demo.cpp`](https://github.com/dirkjink/NewGUI/blob/main/ngui_demo/ngui_demo/ngui_demo.cpp)                                         | demo            |  937 |      117 |     55 |
| 11 | [`libngui/libngui/widgets/slider.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/slider.cpp)                                       | library         |  918 |      126 |    188 |
| 12 | [`libngui/tests/api/print_job_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/print_job_test.cpp)                                   | functional test |  913 |      251 |     87 |
| 13 | [`libngui/tests/api/outline_list_view_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/outline_list_view_test.cpp)                   | functional test |  911 |      325 |     98 |
| 14 | [`ngui_gallery/ngui_gallery/gallery_window.cpp`](https://github.com/dirkjink/NewGUI/blob/main/ngui_gallery/ngui_gallery/gallery_window.cpp)                   | gallery         |  910 |       58 |     52 |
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

|  # | Directory                                                                                                               | Files |   Code |
|---:|-------------------------------------------------------------------------------------------------------------------------|------:|-------:|
|  1 | [`libngui/tests/api`](https://github.com/dirkjink/NewGUI/tree/main/libngui/tests/api)                                   |   130 | 46,459 |
|  2 | [`libngui/libngui/widgets`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/widgets)                       |    95 | 26,919 |
|  3 | [`libngui/libngui`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui)                                       |    54 |  9,767 |
|  4 | [`libngui/libngui/gfx`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/gfx)                               |    54 |  7,219 |
|  5 | [`libngui/libngui/layout`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/layout)                         |    41 |  7,618 |
|  6 | [`libngui/libngui/widgets/private`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/widgets/private)       |    34 |  4,173 |
|  7 | [`libngui/tests/support`](https://github.com/dirkjink/NewGUI/tree/main/libngui/tests/support)                           |    31 |  1,850 |
|  8 | [`libngui/libngui/text`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/text)                             |    25 |  5,919 |
|  9 | [`libngui/libngui/look`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/look)                             |    23 |  4,270 |
| 10 | [`libngui/libngui/private/foundation`](https://github.com/dirkjink/NewGUI/tree/main/libngui/libngui/private/foundation) |    21 |  1,772 |

The ten hold 508 of the 1,036 files (49 %), which lie in 103 directories. Of directories with
the same number of files, the one with more lines of code comes first. `libngui/libngui/platform/sdl3/private` has 21
files too, but 699 lines of code, and just misses the table.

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
- Compared with the previous table (commit `fd0f47be`, 2026-12-22), `ngui_gallery/ngui_gallery/gallery_window.cpp`
  (place 14) and `libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp` (place 20) are new; `list_rows_test.cpp` and
  `menu_tracker.cpp` are no longer listed.
- The functional tests of the API are the largest directory by files and by lines of code: 130 files with 22 % of all
  lines.
- The largest files of the languages that are not in the table are `libngui/data/icons/haiku/tools/iom2svg.py` (Python,
  836), `libngui/CMakeLists.txt` (CMake, 736) and `libngui/libngui/platform/sdl3/macos/cocoa_drag_drop.mm`
  (Objective-C++, 340).
