// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

namespace ngui_bench_app {

// Registers Clip/<backend>/<n>: a list like a window of controls under a
// clip of n rectangles (specification 14.2, open point 24.7). Needs the
// default text system.
void register_clip_benchmarks();

}  // namespace ngui_bench_app
