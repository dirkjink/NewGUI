/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/widgets/list_item.hpp>

namespace ngui::widgets {

/*! A list item that shows a line of text (Haiku's BStringItem). */
class NGUI_EXPORT StringItem : public ListItem {
 public:
  explicit StringItem(std::string_view text, std::uint32_t outline_level = 0,
                      bool expanded = true);
  /*!< An item showing \a text. */
  ~StringItem() override;
  /*!< Destroys the item. */

  void draw_item(BView* owner, look::DrawContext& context, gfx::Rect frame,
                 const gfx::Color& text_color, bool complete = false) override;
  /*!< The text, on the selection color if selected,
       unless the look draws the list's rows
       (ControlLook::list_rows_by_look(), 18.17), the look's
       list_row_text_inset() from the left. */
  virtual void set_text(std::string_view text);
  /*!< The text it shows. */
  const std::string& text() const;
  /*!< The text. */
  void update(BView* owner, const text::TextSystem& text,
              const text::Font* font) override;
  /*!< As wide as the text plus the look's
       list_row_text_inset(), a line and 4 pixels high, or
       higher by the look's list_row_height() with the text
       in the middle (18.17). */

 protected:
  float baseline_offset() const;
  /*!< From its top to the text's baseline. */

 private:
  static float text_inset(const BView* owner, const text::TextSystem& text);

  std::string text_;
  float baseline_offset_ = 0;
};

}  // namespace ngui::widgets
