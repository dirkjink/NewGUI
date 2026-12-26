// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The gallery's one window: a file browser with a sidebar, a table of files
// and an inspector, made only of NewGUI's controls, so that one look at it
// shows how the library looks. Its toolbar switches the look and the light or
// dark colors of the application.

#include <libngui/app_defs.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/message.hpp>
#include <libngui/window.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ngui::widgets {
class ColorWell;
class ColumnListView;
class Label;
class OptionPopUp;
}  // namespace ngui::widgets

namespace ngui_gallery_app {

class DesktopFrame;
class InfoHeader;

/// Sets the desktop of a screenshot window: "white" (bool) for white, else
/// black. Answered with msg_desktop_set once it is drawn so.
inline constexpr std::uint32_t msg_set_desktop = ngui::four_char_code("GDSK");
/// The answer to msg_set_desktop.
inline constexpr std::uint32_t msg_desktop_set = ngui::four_char_code("GDSD");

/// How the window shows itself.
enum class Presentation : std::uint8_t {
  /// As a window on the screen, of the size given.
  window,
  /// As a screenshot: of a fixed size, on a desktop, in the frame of its look
  /// (DesktopFrame).
  screenshot
};

/// The gallery's window.
class GalleryWindow : public ngui::Window {
 public:
  /// A window at \a frame; a screenshot takes its size from its content.
  GalleryWindow(ngui::gfx::Rect frame, Presentation presentation);
  ~GalleryWindow() override;
  GalleryWindow(const GalleryWindow&) = delete;
  GalleryWindow& operator=(const GalleryWindow&) = delete;
  GalleryWindow(GalleryWindow&&) = delete;
  GalleryWindow& operator=(GalleryWindow&&) = delete;

  void message_received(ngui::Message* message) override;
  void dispatch_message(ngui::Message* message, ngui::Handler* target) override;

 private:
  // The parts of the window, left to right.
  std::unique_ptr<ngui::View> make_toolbar();
  static std::unique_ptr<ngui::View> make_sidebar();
  std::unique_ptr<ngui::View> make_files();
  std::unique_ptr<ngui::View> make_inspector();

  // The toolbar's look and colors as the application has them.
  void show_look_and_colors();
  // The menu item "Sounds": marked while they are on, disabled without a
  // player.
  void show_sounds();
  // The chosen file in the inspector's head and the status line.
  void show_selection();

  std::vector<std::string> looks_;
  ngui::widgets::MenuItem* sounds_item_ = nullptr;
  ngui::widgets::OptionPopUp* look_popup_ = nullptr;
  ngui::widgets::OptionPopUp* colors_popup_ = nullptr;
  ngui::widgets::OptionPopUp* accent_popup_ = nullptr;
  ngui::widgets::ColorWell* accent_well_ = nullptr;
  ngui::widgets::ColumnListView* files_ = nullptr;
  InfoHeader* header_ = nullptr;
  ngui::widgets::Label* status_ = nullptr;
  DesktopFrame* desktop_ = nullptr;
};

}  // namespace ngui_gallery_app
