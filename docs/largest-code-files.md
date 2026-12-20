# The 20 largest code files

This table lists the 20 source files with the most lines of code. Comments and blank lines are not counted. It is a
snapshot: it describes commit `ab05326f` (2026-12-20) and is not updated automatically.

## How it was counted

- Tool: [tokei](https://github.com/XAMPPRocky/tokei) 14.0.0, run in the repository root. tokei respects
  `.gitignore`, so build trees (`build/`, `vcpkg_installed/`) and the generated site pages are not counted.
- Languages: C++, C++ Header, Objective-C++, Python and CMake. Data and markup are left out: JSON (such as
  `docs/naming/api-names.json`), SVG icons, Markdown, translation catalogs and YAML.
- "Code" is tokei's code column. A line that holds code and a trailing comment counts as code. A line that holds only a
  comment (Doxygen blocks included) counts as a comment.
- Totals for these languages: 197,450 lines of code in 779 files. The 20 files below hold 39,229 of them (19.9 %).

The ranking can be reproduced with:

```sh
tokei --output json --types 'C++,C++ Header,Objective-C++,Python,CMake' . \
  | jq -r '[to_entries[] | select(.key != "Total") | .value.reports[]
           | {code: .stats.code, name}] | sort_by(-.code) | .[:20][]
           | "\(.code)\t\(.name)"'
```

## Table

Kind: *library* is production code of `libngui`, *unit test* is a `*.test.cpp` next to the code, *functional test*
is a file under `libngui/tests/`.

| #  | File                                                                                                         | Kind            |  Code | Comments | Blanks |
|---:|--------------------------------------------------------------------------------------------------------------|-----------------|------:|---------:|-------:|
|  1 | [`libngui/libngui/window.cpp`](../libngui/libngui/window.cpp)                                                 | library         | 4,544 |      739 |    411 |
|  2 | [`libngui/libngui/widgets/text_view.cpp`](../libngui/libngui/widgets/text_view.cpp)                           | library         | 3,700 |      483 |    628 |
|  3 | [`libngui/libngui/look/haiku/haiku_control_look.cpp`](../libngui/libngui/look/haiku/haiku_control_look.cpp)   | library         | 3,136 |      279 |    585 |
|  4 | [`libngui/libngui/look/be/be_control_look.cpp`](../libngui/libngui/look/be/be_control_look.cpp)               | library         | 2,355 |      288 |    491 |
|  5 | [`libngui/libngui/platform/sdl3/sdl_platform.cpp`](../libngui/libngui/platform/sdl3/sdl_platform.cpp)         | library         | 2,238 |      358 |    147 |
|  6 | [`libngui/tests/api/column_list_view_test.cpp`](../libngui/tests/api/column_list_view_test.cpp)               | functional test | 2,090 |      632 |    195 |
|  7 | [`libngui/tests/skia/text_skia_test.cpp`](../libngui/tests/skia/text_skia_test.cpp)                           | functional test | 2,030 |      633 |    155 |
|  8 | [`libngui/libngui/widgets/menu.test.cpp`](../libngui/libngui/widgets/menu.test.cpp)                           | unit test       | 1,874 |      586 |    195 |
|  9 | [`libngui/libngui/widgets/column_list_view.cpp`](../libngui/libngui/widgets/column_list_view.cpp)             | library         | 1,867 |       79 |    295 |
| 10 | [`libngui/libngui/view.cpp`](../libngui/libngui/view.cpp)                                                     | library         | 1,735 |      230 |    259 |
| 11 | [`libngui/libngui/look/flat/flat_control_look.cpp`](../libngui/libngui/look/flat/flat_control_look.cpp)       | library         | 1,659 |      200 |    311 |
| 12 | [`libngui/libngui/widgets/list_view.cpp`](../libngui/libngui/widgets/list_view.cpp)                           | library         | 1,503 |      185 |    293 |
| 13 | [`libngui/tests/api/list_view_test.cpp`](../libngui/tests/api/list_view_test.cpp)                             | functional test | 1,497 |      539 |    162 |
| 14 | [`libngui/libngui/widgets/menu.cpp`](../libngui/libngui/widgets/menu.cpp)                                     | library         | 1,440 |      184 |    290 |
| 15 | [`libngui/libngui/message.cpp`](../libngui/libngui/message.cpp)                                               | library         | 1,347 |       76 |    130 |
| 16 | [`libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp`](../libngui/tests/sdl3/sdl_x11_drag_drop_test.cpp)           | functional test | 1,301 |      274 |     87 |
| 17 | [`libngui/libngui/remote/recording.test.cpp`](../libngui/libngui/remote/recording.test.cpp)                   | unit test       | 1,265 |      356 |     95 |
| 18 | [`libngui/tests/api/view_test.cpp`](../libngui/tests/api/view_test.cpp)                                       | functional test | 1,222 |      515 |    178 |
| 19 | [`libngui/tests/api/text_view_test.cpp`](../libngui/tests/api/text_view_test.cpp)                             | functional test | 1,219 |      459 |    116 |
| 20 | [`libngui/tests/api/window_test.cpp`](../libngui/tests/api/window_test.cpp)                                   | functional test | 1,207 |      399 |    152 |

## Observations

- Eleven of the 20 files are library code and nine are tests: two unit tests and seven functional tests. Place 21 is
  another functional test, `libngui/tests/api/text_view_api_test.cpp`, with 1,193 lines of code.
- All 20 are C++ translation units. The largest file of each other language falls below place 20:
  `libngui/CMakeLists.txt` (CMake, 1,087), `libngui/libngui/layout/layout_builder.hpp` (header, 1,040),
  `libngui/data/icons/haiku/tools/iom2svg.py` (Python, 836) and `libngui/libngui/platform/sdl3/cocoa_drag_drop.mm`
  (Objective-C++, 301).
- The three largest library files are the ones the
  [architecture review of 2026-12-20](assessment/ARCHITECTURE_REVIEW-2026-12-20T00-54-23.md) names as collection
  points: `Window` and `TextView` (pattern P1), and the ported Haiku look, whose drawing functions repeat across the
  looks (finding 18). `sdl_platform.cpp` in fifth place is its finding 5.
- The generated MIME table `libngui/libngui/mime_table.cpp` (1,074 lines of code) is not in the table.
