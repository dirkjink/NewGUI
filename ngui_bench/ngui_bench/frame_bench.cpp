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

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <benchmark/benchmark.h>

#include <ngui_bench/clip_bench.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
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
#ifdef NGUI_BENCH_WITH_BLEND2D
#include <libngui/gfx/blend2d_backend.hpp>
#endif
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/font_text_system.hpp>

namespace ngui_bench_app {

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t kInvalidateAll = four_char_code("BAll");
constexpr std::uint32_t kToggle = four_char_code("BTgl");

// The device sizes measured.
struct DeviceSize {
  int width;
  int height;
};

constexpr DeviceSize kSizes[] = {{640, 480}, {1920, 1080}, {3840, 2160}};
constexpr float kScales[] = {1, 2};

constexpr const char* kParagraph =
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
    layout::builder::Group<> formBuilder(form.get());
    formBuilder.set_insets(layout::use_half_item_insets);
    formBuilder.add(std::make_unique<widgets::TextField>(
        "name", "Name:", "Haiku", nullptr));
    formBuilder.add(std::make_unique<widgets::TextField>(
        "place", "Place:", "Earth", nullptr));
    auto check = std::make_unique<widgets::CheckBox>(
        "check", "Save automatically", nullptr);
    fCheck = check.get();
    formBuilder.add(std::move(check));
    auto popUp = std::make_unique<widgets::PopUpMenu>("size");
    for (const char* label : {"Small", "Medium", "Large"}) {
      popUp->add_item(std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(2)));
    }
    popUp->item_at(1)->set_marked(true);
    formBuilder.add(std::make_unique<widgets::MenuField>(
        "size", "Size:", std::move(popUp)));
    formBuilder.add_group(layout::Orientation::horizontal)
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
    auto listScroll = std::make_unique<widgets::ScrollView>(
        "list scroll", std::move(list), ViewFlags{}, false, true);
    auto text = std::make_unique<widgets::TextView>("text");
    std::string content;
    for (int i = 0; i < 60; i++) {
      content += kParagraph + std::string(i % 4 == 3 ? "\n" : "");
    }
    text->set_text(content);
    auto textScroll = std::make_unique<widgets::ScrollView>(
        "text scroll", std::move(text), ViewFlags{}, false, true);
    auto split =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    layout::builder::Split<>(split.get())
        .add(std::move(listScroll), 1.0f)
        .add(std::move(textScroll), 2.0f);

    layout::builder::Group<>(this, layout::Orientation::vertical)
        .set_insets(layout::use_window_insets)
        .add(std::move(box))
        .add(std::move(split), 1.0f)
        .add(std::make_unique<widgets::Slider>("slider", "Value", nullptr, 0,
                                               100,
                                               layout::Orientation::horizontal))
        .end();
  }

  void message_received(Message* message) override {
    if (message->what == kInvalidateAll) {
      // every view records anew, from the window's top view down (its
      // children's parent), so the whole window is drawn
      View* top = child_at(0) != nullptr ? child_at(0)->parent() : nullptr;
      _InvalidateAll(top != nullptr ? top : child_at(0));
      return;
    }
    if (message->what == kToggle) {
      fCheck->set_value(fCheck->value() == widgets::control_on
                            ? widgets::control_off
                            : widgets::control_on);
      return;
    }
    Window::message_received(message);
  }

 private:
  static void _InvalidateAll(View* view) {
    if (view == nullptr) {
      return;
    }
    view->invalidate();
    for (std::int32_t i = 0; i < view->count_children(); i++) {
      _InvalidateAll(view->child_at(i));
    }
  }

  widgets::CheckBox* fCheck = nullptr;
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
    fDriver = std::make_unique<test::Driver>(app_);
    auto window = std::make_unique<TypicalWindow>(
        gfx::Size{static_cast<float>(size.width) / scale,
                  static_cast<float>(size.height) / scale});
    window->show();
    fWindow = *Looper::run(std::move(window));
    (void)fDriver->wait_for_idle();
  }

  ~Scene() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    fDriver.reset();
  }

  Scene(const Scene&) = delete;
  Scene& operator=(const Scene&) = delete;

  platform::HeadlessWindow* PlatformWindow() const {
    for (platform::HeadlessWindow* window : fDriver->platform().windows()) {
      if (!window->is_popup()) {
        return window;
      }
    }
    return nullptr;
  }

  // Sends \a what and waits until the window presented a new frame; the
  // time from sending to the frame.
  std::chrono::duration<double> frame(std::uint32_t what) const {
    const platform::HeadlessWindow* window = PlatformWindow();
    const std::size_t before = window->count_frames();
    const auto start = std::chrono::steady_clock::now();
    (void)fWindow.send_message(what);
    while (window->count_frames() == before) {
      std::this_thread::yield();
    }
    return std::chrono::steady_clock::now() - start;
  }

  const Messenger& window() const { return fWindow; }

 private:
  Application app_;
  std::unique_ptr<test::Driver> fDriver;
  Messenger fWindow;
};

std::string Name(const char* kind, DeviceSize size, float scale) {
  return std::string(kind) + "/" + std::to_string(size.width) + "x" +
         std::to_string(size.height) + "@" +
         std::to_string(static_cast<int>(scale));
}

void FrameBenchmark(benchmark::State& state, std::uint32_t what,
                    DeviceSize size, float scale) {
  const Scene scene(size, scale);
  for (auto _ : state) {
    state.SetIterationTime(scene.frame(what).count());
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

template <typename Backend>
void RasterBenchmark(benchmark::State& state, DeviceSize size, float scale,
                     gfx::extension::Blending blending) {
  const Scene scene(size, scale);
  const auto recorded = Window::record(scene.window()).get();
  if (!recorded.has_value()) {
    state.SkipWithError(recorded.error().message.c_str());
    return;
  }
  Backend backend;
  backend.set_blending(blending);
  for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
    (void)backend.add_font(font.id, font.data, font.face_index);
  }
  const gfx::extension::SurfaceRef surface = backend.create_offscreen_surface(
      {static_cast<float>(size.width), static_cast<float>(size.height)}, scale);
  for (auto _ : state) {
    backend.begin_frame(*surface, {1, 1, 1, 1});
    backend.render(**recorded, {0, 0});
    backend.end_frame(*surface);
    benchmark::DoNotOptimize(surface->pixels());
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

void PresentBenchmark(benchmark::State& state, DeviceSize size, float scale) {
  const Scene scene(size, scale);
  gfx::SkiaBackend backend;
  const gfx::extension::SurfaceRef surface = backend.create_offscreen_surface(
      {static_cast<float>(size.width), static_cast<float>(size.height)}, scale);
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  const std::vector<gfx::IntRect> areas = {{0, 0, size.width, size.height}};
  platform::HeadlessWindow* window = scene.PlatformWindow();
  for (auto _ : state) {
    benchmark::DoNotOptimize(window->present(*pixels, areas));
  }
  state.counters["pixels"] = static_cast<double>(size.width) * size.height;
}

void RegisterAll() {
  for (const DeviceSize size : kSizes) {
    for (const float scale : kScales) {
      benchmark::RegisterBenchmark(Name("Frame/Full", size, scale),
                                   [=](benchmark::State& state) {
                                     FrameBenchmark(state, kInvalidateAll, size,
                                                    scale);
                                   })
          ->UseManualTime()
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(Name("Frame/Small", size, scale),
                                   [=](benchmark::State& state) {
                                     FrameBenchmark(state, kToggle, size,
                                                    scale);
                                   })
          ->UseManualTime()
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(Name("Raster/Skia", size, scale),
                                   [=](benchmark::State& state) {
                                     RasterBenchmark<gfx::SkiaBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::encoded);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
      benchmark::RegisterBenchmark(Name("Raster/SkiaLinear", size, scale),
                                   [=](benchmark::State& state) {
                                     RasterBenchmark<gfx::SkiaBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::linear);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
#ifdef NGUI_BENCH_WITH_BLEND2D
      benchmark::RegisterBenchmark(Name("Raster/Blend2D", size, scale),
                                   [=](benchmark::State& state) {
                                     RasterBenchmark<gfx::Blend2DBackend>(
                                         state, size, scale,
                                         gfx::extension::Blending::encoded);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(20);
#endif
      benchmark::RegisterBenchmark(Name("Present", size, scale),
                                   [=](benchmark::State& state) {
                                     PresentBenchmark(state, size, scale);
                                   })
          ->Unit(benchmark::kMillisecond)
          ->Iterations(50);
    }
  }
}

int Main(int argc, char** argv) {
  gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  auto text = text::FontTextSystem::create_bundled();
  if (!text.has_value()) {
    std::fprintf(stderr, "%s\n", text.error().message.c_str());
    return 1;
  }
  text::TextSystem::set_default(text->get());
  RegisterAll();
  RegisterClipBenchmarks();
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

int main(int argc, char** argv) { return ngui_bench_app::Main(argc, argv); }
