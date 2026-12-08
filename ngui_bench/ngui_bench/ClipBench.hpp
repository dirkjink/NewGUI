/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#ifndef NGUI_BENCH_CLIP_BENCH_H
#define NGUI_BENCH_CLIP_BENCH_H


namespace ngui_bench_app {


// Registers Clip/<backend>/<n>: a list like a window of controls under a
// clip of n rectangles (specification 14.2, open point 24.7). Needs the
// default text system.
void RegisterClipBenchmarks();


} // namespace ngui_bench_app


#endif // NGUI_BENCH_CLIP_BENCH_H
