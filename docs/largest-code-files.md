# The 20 largest code files

This table lists the 20 source files with the most lines of code. Comments and blank lines are not counted. It is a
snapshot: it describes commit `23576518` (2026-12-22) and is not updated automatically.

## How it was counted

- Tool: [tokei](https://github.com/XAMPPRocky/tokei) 14.0.0, run in the repository root. tokei respects
  `.gitignore`, so build trees (`build/`, `vcpkg_installed/`) and the generated site pages are not counted.
- Languages: C++, C++ Header, Objective-C++, Python and CMake. Data and markup are left out: JSON (such as
  `docs/naming/api-names.json`), SVG icons, Markdown, translation catalogs and YAML.
- "Code" is tokei's code column. A line that holds code and a trailing comment counts as code. A line that holds only a
  comment (Doxygen blocks included) counts as a comment.
- Totals for these languages: 202,894 lines of code in 921 files. The 20 files below hold 19,244 of them (9.5 %).

The ranking can be reproduced with:

```sh
tokei --output json --types 'C++,C++ Header,Objective-C++,Python,CMake' . \
  | jq -r '[to_entries[] | select(.key != "Total") | .value.reports[]
           | {code: .stats.code, name}] | sort_by(-.code) | .[:20][]
           | "\(.code)\t\(.name)"'
```

## Table

Kind: *library* is production code of `libngui`, *functional test* is a file under `libngui/tests/`, *unit test* is a
`*.test.cpp` next to the code, *demo* is code of `ngui_demo`.

| #  | File                                                                                                    | Kind               |  Code | Comments | Blanks |
|---:|---------------------------------------------------------------------------------------------------------|--------------------|------:|---------:|-------:|
|  1 | [`libngui/libngui/mime_table.cpp`](../libngui/libngui/mime_table.cpp)                                   | library, generated | 1,074 |        7 |      6 |
|  2 | [`libngui/libngui/layout/layout_builder.hpp`](../libngui/libngui/layout/layout_builder.hpp)             | library            | 1,040 |      824 |     76 |
|  3 | [`libngui/tests/api/text_view_keys_test.cpp`](../libngui/tests/api/text_view_keys_test.cpp)             | functional test    | 1,022 |      468 |    125 |
|  4 | [`libngui/libngui/gfx/skia/skia_backend.cpp`](../libngui/libngui/gfx/skia/skia_backend.cpp)             | library            |   993 |       94 |     77 |
|  5 | [`libngui/tests/api/menu_tracking_test.cpp`](../libngui/tests/api/menu_tracking_test.cpp)               | functional test    |   989 |      304 |     91 |
|  6 | [`ngui_demo/ngui_demo/ngui_demo.cpp`](../ngui_demo/ngui_demo/ngui_demo.cpp)                             | demo               |   988 |      120 |     62 |
|  7 | [`libngui/libngui/widgets/tab_view.cpp`](../libngui/libngui/widgets/tab_view.cpp)                       | library            |   977 |      109 |    161 |
|  8 | [`libngui/tests/api/accessibility_test.cpp`](../libngui/tests/api/accessibility_test.cpp)               | functional test    |   968 |      214 |     58 |
|  9 | [`libngui/libngui/widgets/scroll_bar.cpp`](../libngui/libngui/widgets/scroll_bar.cpp)                   | library            |   966 |      159 |    190 |
| 10 | [`libngui/libngui/text/text_layout.cpp`](../libngui/libngui/text/text_layout.cpp)                       | library            |   963 |      191 |    122 |
| 11 | [`libngui/tests/api/view_hook_test.cpp`](../libngui/tests/api/view_hook_test.cpp)                       | functional test    |   960 |      416 |    162 |
| 12 | [`libngui/libngui/widgets/outline_list_view.cpp`](../libngui/libngui/widgets/outline_list_view.cpp)     | library            |   953 |      121 |    172 |
| 13 | [`libngui/libngui/layout/split_layout.cpp`](../libngui/libngui/layout/split_layout.cpp)                 | library            |   945 |      181 |    202 |
| 14 | [`libngui/libngui/widgets/menu_bar.test.cpp`](../libngui/libngui/widgets/menu_bar.test.cpp)             | unit test          |   937 |      293 |     91 |
| 15 | [`libngui/libngui/widgets/slider.cpp`](../libngui/libngui/widgets/slider.cpp)                           | library            |   928 |      124 |    192 |
| 16 | [`libngui/tests/api/print_job_test.cpp`](../libngui/tests/api/print_job_test.cpp)                       | functional test    |   921 |      253 |     87 |
| 17 | [`libngui/tests/api/tab_view_test.cpp`](../libngui/tests/api/tab_view_test.cpp)                         | functional test    |   917 |      272 |     78 |
| 18 | [`libngui/libngui/application.cpp`](../libngui/libngui/application.cpp)                                 | library            |   912 |      137 |     91 |
| 19 | [`libngui/libngui/gfx/blend2d/blend2d_backend.cpp`](../libngui/libngui/gfx/blend2d/blend2d_backend.cpp) | library            |   904 |       81 |     73 |
| 20 | [`libngui/libngui/gfx/svg_export_backend.cpp`](../libngui/libngui/gfx/svg_export_backend.cpp)           | library            |   887 |       60 |     35 |

## Observations

- Twelve of the 20 files are library code and six are functional tests; the other two are the demo and one unit test,
  `libngui/libngui/widgets/menu_bar.test.cpp` in place 14.
- They are the same 20 files as in the previous table (commit `482d5b76`, 2026-12-22). Five of them grew with the
  answers to the open questions of the defect analyses: `menu_bar.test.cpp` by 54 lines of code (place 20 before),
  `view_hook_test.cpp` by 28, `scroll_bar.cpp` by 8, `outline_list_view.cpp` by 5 and `tab_view.cpp` by 4.
- Three files have more than 1,000 lines of code (places 1 to 3). They are the three that
  [ADR-149](adr/149-file-size-limit.md) exempts from its limit: the generated MIME table, a public header whose
  templates refer to each other, and a test file at the limit.
- The next one below the limit is `libngui/libngui/gfx/skia/skia_backend.cpp` with 993 lines of code.
- The largest files of the languages that are not in the table are `libngui/data/icons/haiku/tools/iom2svg.py` (Python,
  836), `libngui/CMakeLists.txt` (CMake, 688; 1,192 before its parts moved to `libngui/cmake/`) and
  `libngui/libngui/platform/sdl3/cocoa_drag_drop.mm` (Objective-C++, 340).
