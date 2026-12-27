// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// What the gallery adds to NewGUI: Haiku's icons drawn for the device pixels
// of the window they are in (a toolbar button, the head of the inspector), and
// the frame a screenshot shows the window in. ToolButton and InfoHeader are
// what gallery_window.ngui names through "using gallery 1".

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui_gallery_app {

/// A square button of a toolbar that shows an icon instead of a label.
class ToolButton : public ngui::widgets::Button {
 public:
  /// A button named \a name that shows Haiku's icon \a icon and sends
  /// \a message.
  ToolButton(std::string_view name, std::string_view icon,
             std::unique_ptr<ngui::Message> message);

  ngui::gfx::Size min_size() override;
  ngui::gfx::Size max_size() override;
  ngui::gfx::Size preferred_size() override;
};

/// The head of the inspector: the chosen file's icon, large, with its name and
/// its kind.
class InfoHeader : public ngui::View {
 public:
  /// An empty head named \a name.
  explicit InfoHeader(std::string_view name);

  /// Shows the file \a name of the kind \a kind with the icon \a icon.
  void set_file(std::string_view name, std::string_view kind,
                std::string_view icon);

  void draw(ngui::look::DrawContext& context) override;
  ngui::gfx::Size min_size() override;
  ngui::gfx::Size max_size() override;
  ngui::gfx::Size preferred_size() override;

 private:
  std::string name_;
  std::string kind_;
  std::optional<ngui::gfx::Icon> icon_;
  ngui::text::Font title_font_;
};

/// The window as a screenshot shows it: on a desktop, in the frame its look
/// draws (Haiku's tab, the look's decorator) and with a shadow. Its only child
/// is the window's content, which it surrounds with the frame and a margin of
/// desktop.
///
/// The desktop is a single color; drawn once on black and once on white, the
/// two snapshots give the window's own colors and its transparency (see
/// cut_out()).
class DesktopFrame : public ngui::layout::GroupView {
 public:
  /// A frame titled \a title, measured for \a look.
  DesktopFrame(std::string_view title, const ngui::look::ControlLook& look);

  /// The color of the desktop around the window.
  void set_desktop(const ngui::gfx::Color& color);

  void draw(ngui::look::DrawContext& context) override;
  /// The window once more, its content cut to the frame's round corners
  /// (WindowDecorator::content_shape()), as a real window does it; only in a
  /// look whose frame has them. Drawn anew when the desktop is invalidated, not
  /// when the content is: call set_desktop() before a snapshot.
  void draw_after_children(ngui::look::DrawContext& context) override;

 private:
  std::string title_;
  ngui::gfx::Color desktop_;
};

}  // namespace ngui_gallery_app
