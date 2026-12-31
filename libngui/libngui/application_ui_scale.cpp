// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The size of the interface on top of the display's scaling (ADR-165): the
// setting (Application::set_ui_scale()) and what it does.

#include <libngui/application.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/application_link.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/foundation/decimal_text.hpp>
#include <libngui/private/foundation/environment.hpp>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <optional>
#include <string>

namespace ngui {

void Application::set_ui_scale(float scale) {
  if (!std::isfinite(scale)) {
    return;
  }
  (void)platform::details::exchange_ui_scale(
      std::clamp(scale, min_ui_scale, max_ui_scale));
  details::apply_ui_scale();
}

float Application::ui_scale() { return platform::details::ui_scale(); }

namespace details {

void ui_scale_from_environment() {
  const std::optional<std::string> text = environment_variable("NGUI_UI_SCALE");
  if (!text.has_value() || text->empty()) {
    return;
  }
  const std::optional<double> scale = decimal_from_text(*text);
  if (!scale.has_value() || *scale < Application::min_ui_scale ||
      *scale > Application::max_ui_scale) {
    warn_unknown_value("NGUI_UI_SCALE", *text, "a number from 0.5 to 4");
    return;
  }
  Application::set_ui_scale(static_cast<float>(*scale));
}

void apply_ui_scale() {
  // one thread at a time reads and hands over, so that of two that set it at
  // once the platform hears the last value last
  static std::mutex lock;
  const std::scoped_lock guard(lock);
  const PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    platform->set_ui_scale(Application::ui_scale());
  }
}

}  // namespace details

}  // namespace ngui
