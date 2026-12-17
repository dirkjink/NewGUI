# ngui-bench

The benchmarks of NewGUI's CPU path, with [Google Benchmark](https://github.com/google/benchmark): what a frame costs
from recording the views to presenting the pixels, by window size and scale, and what a clip of many rectangles costs
in each backend. It is a measuring tool for NewGUI's own development, so it is not installed.

## Build and run

The workspace builds it with the preset `bench` (Release, Skia and Blend2D, vcpkg feature `bench`):

```sh
cmake --workflow --preset bench
build/bench/ngui_bench/ngui-bench
```

It runs on the headless platform with the bundled fonts, so it needs neither a window system nor installed fonts.

On its own, the package builds against an installed libngui that was built with `LIBNGUI_WITH_SKIA`,
`LIBNGUI_WITH_TEXT` and `LIBNGUI_BUILD_TESTKIT`, and with Google Benchmark found by CMake:

```sh
cmake -S ngui_bench -B build/ngui_bench -G Ninja -DCMAKE_PREFIX_PATH=<prefix>
cmake --build build/ngui_bench
```

The Blend2D benchmarks are there only if libngui has Blend2D (`ngui::blend2d`).

## What it measures

The window of the frame benchmarks is like an application's: a form, a list and a text, laid out to fill it. The
device sizes are 640 × 480, 1920 × 1080 and 3840 × 2160, each at scale 1 and 2; at scale 2 the window is logically half
as large. Times are per frame.

| Benchmark | Measures |
|---|---|
| `Frame/Full/<size>@<scale>` | everything invalidated, until the frame is presented: recording all views, rasterizing, presenting the whole window |
| `Frame/Small/<size>@<scale>` | one check box toggled, until the frame is presented: one view recorded, the window rasterized, a small area presented |
| `Raster/Skia/…`, `Raster/SkiaLinear/…`, `Raster/Blend2D/…` | the window's display list rendered into an offscreen surface of the same size, nothing else; `SkiaLinear` blends in linear light |
| `Present/<size>@<scale>` | the platform taking the frame; the headless platform copies all its pixels, as a window system's blit of the whole window would |
| `Clip/Skia/<n>`, `Clip/Blend2D/<n>` | 448 drawing operations in 8 × 8 cells, clipped to `n` horizontal strips (1 to 256) of about the same pixels |

The clip benchmarks show the difference between the backends: Skia clips to the region once, Blend2D clips only to
rectangles and draws every operation once per rectangle.

## Options

Google Benchmark's options apply. A few useful ones:

```sh
# only some benchmarks, by regular expression
build/bench/ngui_bench/ngui-bench --benchmark_filter='^Frame/Small/'
# list them without running
build/bench/ngui_bench/ngui-bench --benchmark_list_tests
# as the docs workflow runs them: medians of three repetitions, as JSON
build/bench/ngui_bench/ngui-bench --benchmark_repetitions=3 \
  --benchmark_report_aggregates_only=true \
  --benchmark_out=build/bench/bench.json --benchmark_out_format=json
```

## Results

The docs workflow runs the benchmarks for each deployed commit and writes the page "CPU path performance" of the docs
site with `.github/scripts/generate-benchmark-page.py`. The numbers are reported, not checked against limits: shared
CI runners vary too much for that. To make the same page from a local run:

```sh
python3 .github/scripts/generate-benchmark-page.py build/bench/bench.json cpu-path.md
```
