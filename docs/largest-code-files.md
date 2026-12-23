# The 20 largest code files

This table lists the 20 source files with the most lines of code, without the three files that
[ADR-149](adr/149-file-size-limit.md) exempts from its limit of 1,000 lines; those have [a table of their
own](#exempt-files). Comments and blank lines are not counted. It is a snapshot: it describes commit `fd0f47be`
(2026-12-22) and is not updated automatically.

## How it was counted

- Tool: [tokei](https://github.com/XAMPPRocky/tokei) 14.0.0, run in the repository root. tokei respects
  `.gitignore`, so build trees (`build/`, `vcpkg_installed/`) and the generated site pages are not counted.
- Languages: C++, C++ Header, Objective-C++, Python and CMake. Data and markup are left out: JSON (such as
  `docs/naming/api-names.json`), SVG icons, Markdown, translation catalogs and YAML.
- "Code" is tokei's code column. A line that holds code and a trailing comment counts as code. A line that holds only a
  comment (Doxygen blocks included) counts as a comment.
- The exempt files are those that `.github/file-size-allowlist.txt` names.
- Totals for these languages: 202,894 lines of code in 921 files. The 20 files of the first table hold 18,697 of them
  (9.2 %), the three exempt files 3,136 (1.5 %).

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
`*.test.cpp` next to the code, *demo* is code of `ngui_demo`.

| #  | File                                                                                                    | Kind            | Code | Comments | Blanks |
|---:|---------------------------------------------------------------------------------------------------------|-----------------|-----:|---------:|-------:|
|  1 | [`libngui/libngui/gfx/skia/skia_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/skia/skia_backend.cpp)             | library         |  993 |       94 |     77 |
|  2 | [`libngui/tests/api/menu_tracking_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/menu_tracking_test.cpp)               | functional test |  989 |      304 |     91 |
|  3 | [`ngui_demo/ngui_demo/ngui_demo.cpp`](https://github.com/dirkjink/NewGUI/blob/main/ngui_demo/ngui_demo/ngui_demo.cpp)                             | demo            |  988 |      120 |     62 |
|  4 | [`libngui/libngui/widgets/tab_view.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/tab_view.cpp)                       | library         |  977 |      109 |    161 |
|  5 | [`libngui/tests/api/accessibility_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/accessibility_test.cpp)               | functional test |  968 |      214 |     58 |
|  6 | [`libngui/libngui/widgets/scroll_bar.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/scroll_bar.cpp)                   | library         |  966 |      159 |    190 |
|  7 | [`libngui/libngui/text/text_layout.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/text/text_layout.cpp)                       | library         |  963 |      191 |    122 |
|  8 | [`libngui/tests/api/view_hook_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/view_hook_test.cpp)                       | functional test |  960 |      416 |    162 |
|  9 | [`libngui/libngui/widgets/outline_list_view.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/outline_list_view.cpp)     | library         |  953 |      121 |    172 |
| 10 | [`libngui/libngui/layout/split_layout.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/layout/split_layout.cpp)                 | library         |  945 |      181 |    202 |
| 11 | [`libngui/libngui/widgets/menu_bar.test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/menu_bar.test.cpp)             | unit test       |  937 |      293 |     91 |
| 12 | [`libngui/libngui/widgets/slider.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/slider.cpp)                           | library         |  928 |      124 |    192 |
| 13 | [`libngui/tests/api/print_job_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/print_job_test.cpp)                       | functional test |  921 |      253 |     87 |
| 14 | [`libngui/tests/api/tab_view_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/tab_view_test.cpp)                         | functional test |  917 |      272 |     78 |
| 15 | [`libngui/libngui/application.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/application.cpp)                                 | library         |  912 |      137 |     91 |
| 16 | [`libngui/libngui/gfx/blend2d/blend2d_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/blend2d/blend2d_backend.cpp) | library         |  904 |       81 |     73 |
| 17 | [`libngui/libngui/gfx/svg_export/svg_export_backend.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/gfx/svg_export/svg_export_backend.cpp)           | library         |  887 |       60 |     35 |
| 18 | [`libngui/tests/api/list_rows_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/list_rows_test.cpp)                       | functional test |  866 |      241 |     93 |
| 19 | [`libngui/tests/api/outline_list_view_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/outline_list_view_test.cpp)       | functional test |  864 |      314 |     93 |
| 20 | [`libngui/libngui/widgets/private/menu_tracker.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/widgets/private/menu_tracker.cpp) | library         |  859 |      175 |    118 |

## Exempt files

These files may have more than 1,000 lines of code: the MIME table is generated, the templates of the public header
refer to each other, and the test file is at the limit.

| # | File                                                                                        | Kind               |  Code | Comments | Blanks |
|--:|---------------------------------------------------------------------------------------------|--------------------|------:|---------:|-------:|
| 1 | [`libngui/libngui/private/foundation/mime_table.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/private/foundation/mime_table.cpp)       | library, generated | 1,074 |        7 |      6 |
| 2 | [`libngui/libngui/layout/layout_builder.hpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/layout/layout_builder.hpp) | library            | 1,040 |      824 |     76 |
| 3 | [`libngui/tests/api/text_view_keys_test.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/tests/api/text_view_keys_test.cpp) | functional test    | 1,022 |      468 |    125 |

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

- Eleven of the 20 files are library code and seven are functional tests; the other two are the demo and one unit test,
  `libngui/libngui/widgets/menu_bar.test.cpp` in place 11.
- Without the exempt files no file is above the limit. The largest is `libngui/libngui/gfx/skia/skia_backend.cpp`, 7
  lines of code below it.
- The previous table (commit `23576518`, 2026-12-22) counted the exempt files among the 20. In their place,
  `list_rows_test.cpp`, `outline_list_view_test.cpp` and `menu_tracker.cpp` are listed now (places 18 to 20); no
  count changed.
- The largest files of the languages that are not in the table are `libngui/data/icons/haiku/tools/iom2svg.py` (Python,
  836), `libngui/CMakeLists.txt` (CMake, 688; 1,192 before its parts moved to `libngui/cmake/`) and
  `libngui/libngui/platform/sdl3/macos/cocoa_drag_drop.mm` (Objective-C++, 340).
