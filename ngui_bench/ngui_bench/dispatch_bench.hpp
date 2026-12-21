/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

namespace ngui_bench_app {

// Registers Dispatch/<kind>/<n>: a message that every view of a window of
// n views hears (ADR-150).
void register_dispatch_benchmarks();

}  // namespace ngui_bench_app
