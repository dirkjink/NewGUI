/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cmath>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/support_defs.hpp>

namespace ngui {
class BView;
}  // namespace ngui

namespace ngui::look {
struct DrawContext;
}  // namespace ngui::look

namespace ngui::text {
class TextSystem;
class Font;
}  // namespace ngui::text

namespace ngui::widgets {

/*! An item of a ListView (Haiku's BListItem): its height and width,
    whether it is selected and enabled, and for OutlineListView its level
    and whether it is expanded. Subclasses draw it (draw_item()) and measure
    it (update()).

    Differences to Haiku: DrawItem() draws into a DrawContext (its font is
    the list's) and gets the text color the list chose (Haiku: the owner's
    high color); update() gets the text system and the list's font. No
    archiving.
*/
class NGUI_EXPORT ListItem {
 public:
  explicit ListItem(std::uint32_t outline_level = 0, bool expanded = true);
  /*!< An item at \a outline_level. */
  virtual ~ListItem();
  /*!< Destroys the item. */
  ListItem(const ListItem&) = delete;
  ListItem& operator=(const ListItem&) = delete;

  float height() const;
  /*!< Its height in pixels. */
  float width() const;
  /*!< Its width. */
  bool is_selected() const;
  /*!< Whether it is selected. */
  void select();
  /*!< Marks it selected (the list does it). */
  void deselect();
  /*!< Marks it not selected. */

  virtual void set_enabled(bool enabled);
  /*!< A disabled item cannot be selected. */
  bool is_enabled() const;
  /*!< Whether it is enabled. */

  void set_height(float height);
  /*!< Its height in pixels. */
  void set_width(float width);
  /*!< Its width. */

  virtual void draw_item(BView* owner, look::DrawContext& context,
                         gfx::Rect frame, const gfx::Color& text_color,
                         bool complete = false) = 0;
  /*!< Draws it into \a frame of \a owner; \a complete
       asks for the background too. */
  virtual void update(BView* owner, const text::TextSystem& text,
                      const text::Font* font);
  /*!< Measures it for \a owner: the owner's width and
       the height of a line of \a font, the list's
       (BView::SetFont()); nullptr for the plain one. As
       high as the look makes such a row
       (ControlLook::list_row_height(), 18.17). */

  bool is_expanded() const;
  /*!< Whether its subitems show (OutlineListView). */
  void set_expanded(bool expanded);
  /*!< Whether its subitems show. */
  std::uint32_t outline_level() const;
  /*!< Its level in an outline. */
  void set_outline_level(std::uint32_t level);
  /*!< Its level in an outline. */

 private:
  friend class ListView;
  friend class OutlineListView;

  static std::uint64_t next_serial();
  bool has_subitems() const;
  bool is_item_visible() const;
  void set_item_visible(bool visible);
  float top() const { return top_; }
  float bottom() const { return top_ + std::ceil(height_) - 1.0f; }
  // Haiku's inclusive bottom
  void set_top(float top);

  float top_ = 0;
  float width_ = 0;
  float height_ = 0;
  std::uint32_t level_;
  bool selected_ = false;
  bool enabled_ = true;
  bool expanded_;
  bool has_subitems_ = false;
  bool visible_ = true;
  const std::uint64_t serial_ = next_serial();
  // NewGUI: unique in the process, never reused, so
  // that an item is found again after a hook that may
  // have destroyed it: a new item may get its address
};

}  // namespace ngui::widgets
