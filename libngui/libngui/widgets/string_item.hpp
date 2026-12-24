/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief StringItem: a list item that shows a line of text.

#include <libngui/export.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/widgets/list_item.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A list item that shows a line of text (Haiku's BStringItem) and, if it has
/// one, an icon before it (NewGUI).
class LIBNGUI_EXPORT StringItem : public ListItem {
 public:
  /// An item showing \a text.
  /// \param text The line of text to show, UTF-8; copied.
  /// \param outline_level Its level in an OutlineListView; 0 is the top level.
  /// \param expanded Whether its subitems show in an OutlineListView.
  explicit StringItem(std::string_view text, std::uint32_t outline_level = 0,
                      bool expanded = true);

  /// The icon and the text, on the selection color if selected, unless the look
  /// draws the list's rows (ControlLook::list_rows_by_look(), 18.17), the
  /// look's list_row_text_inset() from the left.
  /// \param owner The list that draws it; must not be nullptr.
  /// \param context The canvas, look, font and text system to draw with.
  /// \param frame The item's row, in \a owner's coordinates.
  /// \param text_color The color the list chose for the text.
  /// \param complete Whether to fill the background of an unselected item too,
  /// in the list's view color.
  void draw_item(View* owner, look::DrawContext& context, gfx::Rect frame,
                 const gfx::Color& text_color, bool complete = false) override;
  /// The text it shows.
  /// \param text The new text, UTF-8; copied. The size changes at the next
  /// update().
  virtual void set_text(std::string_view text);
  /// The text.
  /// \return The text, UTF-8; empty if none.
  [[nodiscard]] const std::string& text() const;
  /// The text.
  /// \return As text().
  [[nodiscard]] std::string accessible_name() const override;
  /// NewGUI: the icon before the text.
  /// \param icon The icon; std::nullopt for none. The size changes at the next
  /// update().
  void set_icon(std::optional<gfx::Icon> icon);
  /// NewGUI: the icon before the text.
  /// \return The icon; std::nullopt for none.
  [[nodiscard]] const std::optional<gfx::Icon>& icon() const;
  /// As wide as the icon and the text plus the look's list_row_text_inset(), a
  /// line and 4 pixels high, as high as the icon and 2 pixels, or higher by the
  /// look's list_row_height() with the text in the middle (18.17).
  /// \param owner The list the item is in; its look gives insets and row
  /// height.
  /// \param text The text system to measure with.
  /// \param font The list's font; nullptr for the plain font.
  void update(View* owner, const text::TextSystem& text,
              const text::Font* font) override;

 protected:
  /// From its top to the text's baseline.
  /// \return The distance in logical pixels, as the last update() measured it.
  [[nodiscard]] float baseline_offset() const;

 private:
  [[nodiscard]] static float text_inset(const View& owner,
                                        const text::TextSystem& text);

  // the room the icon takes before the text
  [[nodiscard]] float icon_space(const View& owner,
                                 const text::TextSystem& text) const;

  std::string text_;
  std::optional<gfx::Icon> icon_;
  float baseline_offset_ = 0;
};

}  // namespace ngui::widgets
