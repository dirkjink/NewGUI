/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <mutex>
#include <optional>

#include <libngui/platform/extension/platform.hpp>

namespace ngui::details {

// The mouse cursor of the process (Haiku's ServerApp: its application
// cursor, the cursor of the view under the mouse, the hide level and the
// obscured state). Shows the result on platform::extension::current(), only
// when it changes. Thread-safe.
class CursorState {
 public:
  static CursorState& get_default();

  void set_app_cursor(const platform::extension::CursorSpec& cursor);
  // The cursor of the view under the mouse; std::nullopt for none
  // (the application cursor is shown).
  void set_view_cursor(
      const std::optional<platform::extension::CursorSpec>& cursor);
  void hide();
  void show();
  void obscure();
  // The mouse moved: an obscured cursor shows again.
  void mouse_moved();
  bool is_hidden() const;
  // platform::extension::current() changed: the cursor is shown on the new one
  // (a new platform may have the old one's address).
  void platform_changed();

  platform::extension::CursorSpec shown() const;
  bool is_visible() const;

 private:
  void apply();

  mutable std::mutex lock_;
  platform::extension::CursorSpec app_;
  std::optional<platform::extension::CursorSpec> view_;
  int hide_level_ = 0;
  bool obscured_ = false;
  // what the platform shows
  platform::extension::Platform* shown_on_ = nullptr;
  std::optional<platform::extension::CursorSpec> shown_;
  std::optional<bool> visible_;
};

}  // namespace ngui::details
