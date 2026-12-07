# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The benchmarks of the CPU path (specification 24.12): what a frame costs
# by window size and scale, from recording to presenting; what a clip of
# many rectangles costs (14.2, 24.7). Google Benchmark
# (vcpkg feature bench); run ngui_bench with --benchmark_out=<file>.json.

find_package(benchmark CONFIG REQUIRED)

add_executable(ngui_bench
    ClipBench.cpp
    FrameBench.cpp)
target_link_libraries(ngui_bench
    PRIVATE
        ngui::ngui
        ngui::skia
        ngui::testkit
        ngui::text
        benchmark::benchmark)
if(LIBNGUI_WITH_BLEND2D)
    target_link_libraries(ngui_bench PRIVATE ngui::blend2d)
    target_compile_definitions(ngui_bench PRIVATE NGUI_BENCH_WITH_BLEND2D=1)
endif()
ngui_configure_target(ngui_bench)
ngui_strip_in_release(ngui_bench)
