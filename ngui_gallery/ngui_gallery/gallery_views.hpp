/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the gallery adds to NewGUI: Haiku's icons drawn for the device pixels
// of the window they are in (a list item, a toolbar button, the head of the
// inspector, a column of names), and the frame a screenshot shows the window
// in. ToolButton, InfoHeader and NameColumn are what gallery_window.ngui
// names through "using gallery 1": as ADR-146 asks of such types, they take
// the window's IconCache through set_icons() and are valid without it,
// drawing no icon.

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/string_item.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace ngui_gallery_app {

/// Haiku's icons by name, drawn once per size in device pixels. Belongs to one
/// window's thread, as the views that share it.
class IconCache {
 public:
  /// The icon \a name (Haiku's file name without ".svg") \a side logical
  /// pixels wide at \a scale; nullptr if there is no such icon.
  const ngui::gfx::Bitmap* get(std::string_view name, float side, float scale);

  /// Draws the icon \a name into \a where, which is square; nothing if there is
  /// no such icon.
  void draw(ngui::look::DrawContext& context, std::string_view name,
            ngui::gfx::Rect where, float alpha = 1.0F);

 private:
  std::map<std::string, std::unique_ptr<ngui::gfx::Bitmap>, std::less<>> icons_;
};

/// A line of a list with an icon before its text (a place in the sidebar); a
/// heading without one.
class IconItem : public ngui::widgets::StringItem {
 public:
  IconItem(std::string_view text, std::string icon, std::uint32_t level,
           std::shared_ptr<IconCache> icons);

  void draw_item(ngui::View* owner, ngui::look::DrawContext& context,
                 ngui::gfx::Rect frame, const ngui::gfx::Color& text_color,
                 bool complete) override;

 private:
  std::string icon_;
  std::shared_ptr<IconCache> icons_;
};

/// A square button of a toolbar that shows an icon instead of a label.
class ToolButton : public ngui::widgets::Button {
 public:
  /// A button named \a name that shows Haiku's icon \a icon and sends
  /// \a message.
  ToolButton(std::string_view name, std::string icon,
             std::unique_ptr<ngui::Message> message);

  /// Where it takes its icon from; without, it shows none.
  void set_icons(std::shared_ptr<IconCache> icons);

  void draw(ngui::look::DrawContext& context) override;
  ngui::gfx::Size min_size() override;
  ngui::gfx::Size max_size() override;
  ngui::gfx::Size preferred_size() override;

 private:
  std::string icon_;
  std::shared_ptr<IconCache> icons_;
};

/// The head of the inspector: the chosen file's icon, large, with its name and
/// its kind.
class InfoHeader : public ngui::View {
 public:
  /// An empty head named \a name.
  explicit InfoHeader(std::string_view name);

  /// Where it takes the file's icon from; without, it shows none.
  void set_icons(std::shared_ptr<IconCache> icons);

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
  std::string icon_;
  std::shared_ptr<IconCache> icons_;
  ngui::text::Font title_font_;
};

/// A name in the table, with the icon of its file.
class NameField : public ngui::widgets::StringField {
 public:
  NameField(std::string_view name, std::string_view icon);

  /// Haiku's icon of the file.
  [[nodiscard]] const std::string& icon() const { return icon_; }

 private:
  std::string icon_;
};

/// The column of the names: a NameField's icon, then the name as StringColumn
/// draws it.
class NameColumn : public ngui::widgets::StringColumn {
 public:
  /// A column titled \a title, \a width wide, from \a min_width to
  /// \a max_width.
  NameColumn(std::string_view title, float width, float min_width,
             float max_width);

  /// Where it takes the icons from; without, it shows none.
  void set_icons(std::shared_ptr<IconCache> icons);

  void draw_field(ngui::widgets::Field* field, ngui::View* owner,
                  ngui::look::DrawContext& context, ngui::gfx::Rect rect,
                  const ngui::gfx::Color& text_color) override;
  float get_preferred_width(ngui::widgets::Field* field,
                            ngui::View* parent) const override;

 private:
  std::shared_ptr<IconCache> icons_;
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

 private:
  std::string title_;
  ngui::gfx::Color desktop_;
};

}  // namespace ngui_gallery_app
