// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The desktop's interface fonts for the font roles: the setting
// (Application::set_system_fonts()) and what it does.

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/text/private/role_fonts.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui {

namespace {

std::atomic<SystemFonts>& system_fonts_setting() {
  static std::atomic<SystemFonts> value = SystemFonts::look;
  return value;
}
// Held while the fonts are chosen and set, so that the last one to run has
// read the newest settings. The platform does not wait for the main thread
// meanwhile (Platform::system_fonts()).
std::mutex& system_fonts_lock() {
  static std::mutex value;
  return value;
}
}  // namespace

void Application::set_system_fonts(SystemFonts fonts) {
  if (system_fonts_setting().exchange(fonts) == fonts) {
    return;
  }
  if (details::apply_system_fonts_now()) {
    details::post_to_windows(msg_look_changed);
  }
}

SystemFonts Application::system_fonts() { return system_fonts_setting(); }

namespace details {

void system_fonts_from_environment() {
  static constexpr std::array<std::string_view, 3> names = {"look", "on",
                                                            "off"};
  static constexpr std::array<SystemFonts, 3> values = {
      SystemFonts::look, SystemFonts::on, SystemFonts::off};
  if (const std::optional<std::size_t> fonts =
          environment_choice("NGUI_SYSTEM_FONTS", names)) {
    system_fonts_setting() = values.at(*fonts);
  }
}

bool apply_system_fonts(const platform::extension::Platform* platform) {
  const std::scoped_lock lock(system_fonts_lock());
  bool wanted = system_fonts_setting() == SystemFonts::on;
  if (system_fonts_setting() == SystemFonts::look) {
    const std::shared_ptr<const look::ControlLook> look =
        look::LookRegistry::get_default().current();
    wanted = look != nullptr && look->info().system_fonts;
  }
  if (!wanted) {
    return text::details::set_system_role_fonts({});
  }
  if (platform == nullptr) {
    return false;
  }
  platform::extension::SystemFontNames names = platform->system_fonts();
  return text::details::set_system_role_fonts(
      {.plain = std::move(names.plain), .fixed = std::move(names.fixed)});
}

bool apply_system_fonts_now() {
  const PlatformUse use;
  return apply_system_fonts(use.get());
}

}  // namespace details

}  // namespace ngui
