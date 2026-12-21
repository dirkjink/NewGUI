/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a message that every view of a window hears costs (ADR-150): the walk
// over the views of the window, whose hooks may take views out of it.
//
// - Dispatch/Activated/<n>: msg_window_activated to a window of n views, in
//   groups of 20; each view hears that the window is not active.
// - Dispatch/Removing/<n>: the same, and the first view's window_activated()
//   takes the last view out and puts it back, so that the walk looks the
//   views left up among the window's views.
//
// The window does not run: the message is dispatched on the calling thread.
// Times are per message.

#include <ngui_bench/dispatch_bench.hpp>

#include <benchmark/benchmark.h>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace ngui_bench_app {

using namespace ngui;

namespace {

constexpr std::int32_t group_size = 20;

// The first view of the window: its window_activated() takes the window's
// last view out and puts it back.
class Remover : public View {
 public:
  explicit Remover(View* group)
      : View(gfx::Rect{0, 0, 10, 10}, "remover"), group_(group) {}

  void window_activated(bool /*active*/) override {
    View* last = group_->child_at(group_->count_children() - 1);
    std::unique_ptr<View> removed = last->remove_self();
    (void)group_->add_child(std::move(removed));
  }

 private:
  View* group_;
};

void dispatch_benchmark(benchmark::State& state, std::int32_t count,
                        bool removing) {
  Window window({0, 0, 400, 300}, "Dispatch");
  View* last_group = nullptr;
  for (std::int32_t i = 0; i < count; i += group_size) {
    last_group = window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 400, 300}, "group"));
    for (std::int32_t j = 0; j < group_size; j++) {
      (void)last_group->add_child(
          std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "view"));
    }
  }
  if (removing && last_group != nullptr) {
    (void)window.child_at(0)->add_child(std::make_unique<Remover>(last_group),
                                        window.child_at(0)->child_at(0));
  }
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", false);
  for ([[maybe_unused]] auto _ : state) {
    window.dispatch_message(&activated, &window);
  }
  state.counters["views"] = static_cast<double>(count);
}

}  // namespace

void register_dispatch_benchmarks() {
  for (const std::int32_t count : {100, 1000, 10000}) {
    benchmark::RegisterBenchmark("Dispatch/Activated/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   dispatch_benchmark(state, count, false);
                                 })
        ->Unit(benchmark::kMicrosecond);
    benchmark::RegisterBenchmark("Dispatch/Removing/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   dispatch_benchmark(state, count, true);
                                 })
        ->Unit(benchmark::kMicrosecond);
  }
}

}  // namespace ngui_bench_app
