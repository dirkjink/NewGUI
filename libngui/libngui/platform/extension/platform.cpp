// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/extension/platform.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/rect.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <vector>

// What a platform that does not override them gets: the optional members of
// Platform and PlatformWindow do nothing or report not_supported.

namespace ngui::platform::extension {

void PlatformWindow::activate() {}

void PlatformWindow::set_always_on_top(bool /* on_top*/) {}

std::optional<gfx::Rect> PlatformWindow::outer_frame() const {
  return std::nullopt;
}

void PlatformWindow::set_decorated(bool /* decorated*/) {}

void PlatformWindow::minimize(bool /* minimize*/) {}

std::expected<void, Error> PlatformWindow::send_behind(
    PlatformWindow* /* other*/) {
  return failure(ErrorCode::not_supported,
                 "the window system does not restack windows");
}

void PlatformWindow::set_text_input_area(gfx::Rect /* rect*/,
                                         std::int32_t /* cursor*/) {}

void PlatformWindow::clear_composition() {}

bool PlatformWindow::is_accessibility_active() const { return false; }

bool PlatformWindow::draws_lists() const { return false; }

std::expected<void, Error> PlatformWindow::present_list(
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    gfx::DisplayListRef /* frame*/, const gfx::Color& /* clear*/) {
  return failure(ErrorCode::not_supported,
                 "the platform does not render lists");
}

std::expected<ShownFrame, Error> PlatformWindow::read_shown_frame() {
  return failure(ErrorCode::not_supported,
                 "the platform does not render lists");
}

bool PlatformWindow::can_drag_to_system() const { return false; }

std::expected<void, Error> PlatformWindow::start_system_drag(
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::vector<DragItem> /* items*/) {
  return failure(ErrorCode::not_supported,
                 "the platform has no drags to other applications");
}

bool PlatformWindow::has_system_menu_bar() const { return false; }

void
// The virtual's signature in platform.hpp.
// NOLINTBEGIN(performance-unnecessary-value-param)
PlatformWindow::set_system_menu_bar(std::vector<SystemMenuItem> /* menus*/) {}
// NOLINTEND(performance-unnecessary-value-param)

void PlatformWindow::set_frame_layout(const WindowFrameLayout& /* layout*/) {}

void PlatformWindow::set_materials(
    const std::vector<MaterialArea>& /* areas*/) {}

bool Platform::has_transparent_windows() const { return false; }

bool Platform::has_materials() const { return false; }

SystemColorScheme Platform::color_scheme() const {
  return SystemColorScheme::unknown;
}

SystemFontNames Platform::system_fonts() const { return {}; }

std::optional<gfx::Color> Platform::accent_color() const {
  return std::nullopt;
}

void PlatformWindow::update_accessibility(
    const accessibility::AccessibleTree& /* tree*/) {}

bool CursorSpec::operator==(const CursorSpec& other) const {
  if (image != nullptr || other.image != nullptr) {
    return image != nullptr && other.image != nullptr &&
           (image == other.image || *image == *other.image);
  }
  return system == other.system;
}

void Platform::run_queued_work() {}

void Platform::set_cursor(const CursorSpec& /* cursor*/) {}

void Platform::set_cursor_visible(bool /* visible*/) {}

void Platform::set_ui_scale(float /* scale*/) {}

std::expected<void, Error> Platform::show_file_dialog(
    const FileDialogSpec& /* spec*/,
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::function<void(FileDialogResult)> /* done*/) {
  return failure(ErrorCode::not_supported, "no file dialogs");
}

std::expected<void, Error> Platform::show_notification(
    const NotificationSpec& /* spec*/) {
  return failure(ErrorCode::not_supported, "no notifications");
}

void Platform::set_app_metadata(const AppMetadata& /* metadata*/) {}

std::expected<void, Error> Platform::set_clipboard(
    const ClipboardData& /* data*/) {
  return failure(ErrorCode::not_supported, "no clipboard");
}

std::expected<ClipboardData, Error> Platform::clipboard() const {
  return failure(ErrorCode::not_supported, "no clipboard");
}

}  // namespace ngui::platform::extension
