/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// SdlWindow, the window of SdlPlatform; sdl_window.cpp defines its
// members, and on macOS show_menus_of().

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform::details {

// A window of SdlPlatform. Its members only copy state under the window's
// lock or hand work to the main thread without waiting for it; only
// read_shown_frame() waits (on_main()).
class SdlWindow final : public extension::PlatformWindow {
 public:
  SdlWindow(std::shared_ptr<details::PlatformState> platform,
            std::shared_ptr<WindowState> state);
  ~SdlWindow() override;
  SdlWindow(const SdlWindow&) = delete;
  SdlWindow& operator=(const SdlWindow&) = delete;
  SdlWindow(SdlWindow&&) = delete;
  SdlWindow& operator=(SdlWindow&&) = delete;

  [[nodiscard]] bool can_drag_to_system() const override;
  std::expected<void, Error> start_system_drag(
      std::vector<extension::DragItem> items) override;
  [[nodiscard]] bool has_system_menu_bar() const override;
  void set_materials(
      const std::vector<extension::MaterialArea>& areas) override;
  void set_frame_layout(const extension::WindowFrameLayout& layout) override;
  void set_system_menu_bar(
      std::vector<extension::SystemMenuItem> menus) override;
  [[nodiscard]] bool draws_lists() const override;
  std::expected<void, Error> present_list(gfx::DisplayListRef frame,
                                          const gfx::Color& clear) override;
  std::expected<extension::ShownFrame, Error> read_shown_frame() override;
  void set_text_input_area(gfx::Rect rect, std::int32_t cursor) override;
  void activate() override;
  [[nodiscard]] bool is_accessibility_active() const override;
  void update_accessibility(const accessibility::AccessibleTree& tree) override;
  void clear_composition() override;
  void set_title(std::string_view title) override;
  void show() override;
  void hide() override;
  std::expected<void, Error> send_behind(
      extension::PlatformWindow* other) override;
  void set_always_on_top(bool on_top) override;
  void set_decorated(bool decorated) override;
  void minimize(bool minimize) override;
  void move_to(gfx::Point where) override;
  void set_size_limits(gfx::Size min, gfx::Size max) override;
  void resize_to(gfx::Size size) override;
  [[nodiscard]] gfx::Rect frame() const override;
  [[nodiscard]] std::optional<gfx::Rect> outer_frame() const override;
  [[nodiscard]] float scale() const override;
  [[nodiscard]] gfx::extension::NativeWindow native() const override;

  // What the platform keeps of the window.
  [[nodiscard]] const std::shared_ptr<WindowState>& state() const;
  void set_target(Messenger target) override;
  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override;

 private:
  template <typename Task>
  void run_on_main(Task task) {
    if (platform_->main_thread.on_main_thread()) {
      task();
    } else {
      platform_->main_thread.queue(std::move(task));
    }
  }

  std::shared_ptr<details::PlatformState> platform_;
  std::shared_ptr<WindowState> state_;
};

#if LIBNGUI_IS(OS_MACOS)
void show_menus_of(PlatformState& platform,
                   const std::shared_ptr<WindowState>& state, bool focused);
#endif

}  // namespace ngui::platform::details
