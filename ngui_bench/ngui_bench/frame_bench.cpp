/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a frame of the CPU path costs (specification 24.12), by window size
// and scale, for a window as applications have them: a form, a list and a
// text, laid out to fill it.
//
// - Frame/Full: everything invalidated, until the frame is presented:
//   recording all views, rastering, presenting the whole window.
// - Frame/Small: one check box toggled, until the frame is presented: one
//   view recorded, the window rastered (as Window does), a small area
//   presented.
// - Raster/<backend>: the window's display list rendered into an offscreen
//   surface of the same size, nothing else.
// - Present: the platform taking the frame; the headless platform copies
//   all its pixels whatever area changed, as a window system's blit of the
//   whole window would.
//
// The device sizes are 640 × 480, 1920 × 1080 and 3840 × 2160, each at scale
// 1 and 2 (a window of half the logical size). Times are per frame.

#include <ngui_bench/clip_bench.hpp>
#include <ngui_bench/dispatch_bench.hpp>

#include <benchmark/benchmark.h>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#ifdef NGUI_BENCH_WITH_BLEND2D
#  include <libngui/gfx/blend2d_backend.hpp>
#endif

namespace ngui_bench_app {

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_invalidate_all = four_char_code("BAll");
constexpr std::uint32_t msg_toggle = four_char_code("BTgl");

// The device sizes measured.
struct DeviceSize {
  int width;
  int height;
};

constexpr auto sizes =
    std::to_array<DeviceSize>({{.width = 640, .height = 480},
                               {.width = 1920, .height = 1080},
                               {.width = 3840, .height = 2160}});
constexpr auto scales = std::to_array<float>({1, 2});

constexpr const char* paragraph =
    "The Interface Kit draws views into windows; "
    "each view records what it draws once and keeps the list until it is "
    "invalidated. A window rasters the lists of its views into its surface "
    "and hands the changed areas to the window system. ";

// A window as applications have them, laid out to fill its frame: a box
// with a form, a list beside a text, a slider below.
class TypicalWindow : public Window {
 public:
  explicit TypicalWindow(gfx::Size logical)
      : Window(gfx::Rect{0, 0, logical.w, logical.h}, "Bench",
               WindowLook::titled, WindowFlag::not_resizable) {
    (void)use_backend(std::make_unique<gfx::SkiaBackend>());

    auto form =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<> form_builder(form.get());
    form_builder.set_insets(layout::use_half_item_insets);
    form_builder.add(std::make_unique<widgets::TextField>(
        "name", "Name:", "Haiku", nullptr));
    form_builder.add(std::make_unique<widgets::TextField>(
        "place", "Place:", "Earth", nullptr));
    auto check = std::make_unique<widgets::CheckBox>(
        "check", "Save automatically", nullptr);
    check_ = check.get();
    form_builder.add(std::move(check));
    auto pop_up = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* label : {"Small", "Medium", "Large"}) {
      pop_up->add_item(std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(2)));
    }
    pop_up->item_at(1)->set_marked(true);
    form_builder.add(std::make_unique<widgets::MenuField>(
        "size", "Size:", std::move(pop_up)));
    form_builder.add_group(layout::Orientation::horizontal)
        .add_glue()
        .add(std::make_unique<widgets::Button>("cancel", "Cancel", nullptr))
        .add(std::make_unique<widgets::Button>("ok", "OK", nullptr))
        .end();
    auto box = std::make_unique<widgets::GroupBox>("form box");
    box->set_label("Settings");
    box->add_child(std::move(form));

    auto list = std::make_unique<widgets::ListView>("list");
    for (int i = 1; i <= 200; i++) {
      list->add_item(
          std::make_unique<widgets::StringItem>("Item " + std::to_string(i)));
    }
    auto list_scroll = std::make_unique<widgets::ScrollView>(
        "list scroll", std::move(list), ViewFlags{}, false, true);
    auto text = std::make_unique<widgets::TextView>("text");
    std::string content;
    for (int i = 0; i < 60; i++) {
      content += paragraph + std::string(i % 4 == 3 ? "\n" : "");
    }
    text->set_text(content);
    auto text_scroll = std::make_unique<widgets::ScrollView>(
        "text scroll", std::move(text), ViewFlags{}, false, true);
    auto split =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    layout::builder::Split<>(split.get())
        .add(std::move(list_scroll), 1.0F)
        .add(std::move(text_scroll), 2.0F);

    layout::builder::Group<>(this, layout::Orientation::vertical)
        .set_insets(layout::use_window_insets)
        .add(std::move(box))
        .add(std::move(split), 1.0F)
        .add(std::make_unique<widgets::Slider>(
            "slider", "Value", nullptr, 0, 100,
            layout::Orientation::horizontal));
  }

  void message_received(Message* message) override {
    if (message->what == msg_invalidate_all) {
      // every view records anew, from the window's top view down (its
      // children's parent), so the whole window is drawn
      View* top = child_at(0) != nullptr ? child_at(0)->parent() : nullptr;
      invalidate_all(top != nullptr ? top : child_at(0));
      return;
    }
    if (message->what == msg_toggle) {
      check_->set_value(check_->value() == widgets::control_on
                            ? widgets::control_off
                            : widgets::control_on);
      return;
    }
    Window::message_received(message);
  }

 private:
  static void invalidate_all(View* view) {
    if (view == nullptr) {
      return;
    }
    view->invalidate();
    for (std::int32_t i = 0; i < view->count_children(); i++) {
      invalidate_all(view->child_at(i));
    }
  }

  widgets::CheckBox* check_ = nullptr;
};

// An application on the headless platform at \a scale with a typical window
// of \a size device pixels, shown and drawn.
class Scene {
 public:
  Scene(DeviceSize size, float scale) : app_("application/x-vnd.ngui-bench") {
    platform::HeadlessPlatform::Options options;
    options.scale = scale;
    options.screen = {static_cast<float>(size.width) / scale,
                      static_cast<float>(size.height) / scale};
    (void)app_.use_platform(
        std::make_unique<platform::HeadlessPlatform>(options));
    driver_ = std::make_unique<test::Driver>(app_);
    auto window = std::make_unique<TypicalWindow>(
        gfx::Size{static_cast<float>(size.width) / scale,
                  static_cast<float>(size.height) / scale});
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~Scene() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    driver_.reset();
  }

  Scene(const Scene&) = delete;
  Scene& operator=(const Scene&) = delete;
  Scene(Scene&&) = delete;
  Scene& operator=(Scene&&) = delete;

  [[nodiscard]] platform::HeadlessWindow* platform_window() const {
    for (platform::HeadlessWindow* window : driver_->platform().windows()) {
      if (!window->is_popup()) {
        return window;
      }
    }
    return nullptr;
  }

  // Sends \a what and waits until the window presented a new frame; the
  // time from sending to the frame.
  [[nodiscard]] std::chrono::duration<double> frame(std::uint32_t what) const {
    const platform::HeadlessWindow* window = platform_window();
    const std::size_t before = window->count_frames();
    const auto start = std::chrono::steady_clock::now();
    (void)window_.send_message(what);
    while (window->count_frames() == before) {
      std::this_thread::yield();
    }
    return std::chrono::steady_clock::now() - start;
  }

  [[nodiscard]] const Messenger& window() const { return window_; }

 private:
  Application app_;
  std::unique_ptr<test::Driver> driver_;
  Messenger window_;
};

std::string name(const char* kind, DeviceSize size, float scale) {
  return std::string(kind) + "/" + std::to_string(size.width) + "x" +
         std::to_string(size.height) + "@" +
         std::to_string(static_cast<int>(scale));
}

void frame_benchmark(benchmark::State& state, std::uint32_t what,
                     DeviceSize size, float scale) {
  const Scene scene(size, scale);
  for ([[maybe_unused]] auto _ : state) {
    state.SetIterationTime(scene.frame(what).count());
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

template <typename Backend>
void raster_benchmark(benchmark::State& state, DeviceSize size, float scale,
                      gfx::extension::Blending blending) {
  const Scene scene(size, scale);
  const auto recorded = Window::record(scene.window()).get();
  if (!recorded.has_value()) {
    state.SkipWithError(recorded.error().message);
    return;
  }
  Backend backend;
  backend.set_blending(blending);
  for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
    (void)backend.add_font(font.id, font.data, font.face_index);
  }
  const gfx::extension::SurfaceRef surface = backend.create_offscreen_surface(
      {static_cast<float>(size.width), static_cast<float>(size.height)}, scale);
  for ([[maybe_unused]] auto _ : state) {
    backend.begin_frame(*surface, {1, 1, 1, 1});
    backend.render(**recorded, {0, 0});
    backend.end_frame(*surface);
    benchmark::DoNotOptimize(surface->pixels());
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

void present_benchmark(benchmark::State& state, DeviceSize size, float scale) {
  const Scene scene(size, scale);
  gfx::SkiaBackend backend;
  const gfx::extension::SurfaceRef surface = backend.create_offscreen_surface(
      {static_cast<float>(size.width), static_cast<float>(size.height)}, scale);
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  if (!pixels.has_value()) {
    state.SkipWithError("the surface has no pixels");
    return;
  }
  const std::vector<gfx::IntRect> areas = {
      {.x0 = 0, .y0 = 0, .x1 = size.width, .y1 = size.height}};
  platform::HeadlessWindow* window = scene.platform_window();
  for ([[maybe_unused]] auto _ : state) {
    benchmark::DoNotOptimize(window->present(*pixels, areas));
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

void register_all() {
  for (const DeviceSize size : sizes) {
    for (const float scale : scales) {
      benchmark::RegisterBenchmark(name("Frame/Full", size, scale),
                                   [=](benchmark::State& state) {
                                     frame_benchmark(state, msg_invalidate_all,
                                                     size, scale);
                                   })
          ->UseManualTime()
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(name("Frame/Small", size, scale),
                                   [=](benchmark::State& state) {
                                     frame_benchmark(state, msg_toggle, size,
                                                     scale);
                                   })
          ->UseManualTime()
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(name("Raster/Skia", size, scale),
                                   [=](benchmark::State& state) {
                                     raster_benchmark<gfx::SkiaBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::encoded);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(name("Raster/SkiaLinear", size, scale),
                                   [=](benchmark::State& state) {
                                     raster_benchmark<gfx::SkiaBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::linear);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
#ifdef NGUI_BENCH_WITH_BLEND2D
      benchmark::RegisterBenchmark(name("Raster/Blend2D", size, scale),
                                   [=](benchmark::State& state) {
                                     raster_benchmark<gfx::Blend2DBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::encoded);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
#endif
      benchmark::RegisterBenchmark(name("Present", size, scale),
                                   [=](benchmark::State& state) {
                                     present_benchmark(state, size, scale);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(50);
    }
  }
}

int run(int argc, char** argv) {
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  auto text = text::FontTextSystem::create_bundled();
  if (!text.has_value()) {
    std::fputs(std::format("{}\n", text.error().message).c_str(), stderr);
    return 1;
  }
  text::TextSystem::set_default(text->get());
  register_all();
  register_clip_benchmarks();
  register_dispatch_benchmarks();
  benchmark::Initialize(&argc, argv);
  if (benchmark::ReportUnrecognizedArguments(argc, argv)) {
    return 1;
  }
  benchmark::RunSpecifiedBenchmarks();
  benchmark::Shutdown();
  text::TextSystem::set_default(nullptr);
  return 0;
}

}  // namespace

}  // namespace ngui_bench_app

int main(int argc, char** argv) { return ngui_bench_app::run(argc, argv); }
