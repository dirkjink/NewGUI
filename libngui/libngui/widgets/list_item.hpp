/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ListItem: an item of a ListView.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>

#include <cmath>
#include <cstdint>
#include <string>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::look {
struct DrawContext;
}  // namespace ngui::look

namespace ngui::text {
class TextSystem;
class Font;
}  // namespace ngui::text

namespace ngui::widgets {

/// An item of a ListView (Haiku's BListItem): its height and width, whether it
/// is selected and enabled, and for OutlineListView its level and whether it is
/// expanded. Subclasses draw it (draw_item()) and measure it (update()).
///
/// Differences to Haiku: DrawItem() draws into a DrawContext (its font is the
/// list's) and gets the text color the list chose (Haiku: the owner's high
/// color); update() gets the text system and the list's font. No archiving.
/// Selection, expansion and level are changed through the list only
/// (Select(), Deselect(), SetExpanded() and SetOutlineLevel() were public).
class LIBNGUI_EXPORT ListItem {
 public:
  /// An item at \a outline_level.
  /// \param outline_level Its level in an outline; 0 for the top level.
  /// \param expanded Whether its subitems show (OutlineListView).
  explicit ListItem(std::uint32_t outline_level = 0, bool expanded = true);
  /// Destroys the item.
  virtual ~ListItem();
  ListItem(const ListItem&) = delete;
  ListItem& operator=(const ListItem&) = delete;
  ListItem(ListItem&&) = delete;
  ListItem& operator=(ListItem&&) = delete;

  /// Its height in pixels.
  /// \return Its height, in logical pixels; 0 until set or measured.
  [[nodiscard]] float height() const;
  /// Its width.
  /// \return Its width, in logical pixels; 0 until set or measured.
  [[nodiscard]] float width() const;
  /// Whether it is selected.
  /// \return Whether it is selected; false at first.
  [[nodiscard]] bool is_selected() const;

  /// A disabled item cannot be selected.
  /// \param on true to enable it, false to disable it.
  virtual void set_enabled(bool on);
  /// Whether it is enabled.
  /// \return Whether it is enabled; true at first.
  [[nodiscard]] bool is_enabled() const;

  /// Its height in pixels.
  /// \param height The new height, in logical pixels.
  void set_height(float height);
  /// Its width.
  /// \param width The new width, in logical pixels.
  void set_width(float width);

  /// Draws it into \a frame of \a owner; \a complete asks for the background
  /// too. Called while the list walks its items: it must not add, remove or
  /// move items of \a owner, nor expand or collapse one (a change is posted as
  /// a message instead).
  /// \param owner The list it is drawn in.
  /// \param context The canvas, look and environment to draw with; its font is
  /// the list's.
  /// \param frame Where to draw it, in \a owner's coordinates.
  /// \param text_color The text color the list chose.
  /// \param complete true to draw the background too.
  virtual void draw_item(View* owner, look::DrawContext& context,
                         gfx::Rect frame, const gfx::Color& text_color,
                         bool complete = false) = 0;
  /// Measures it for \a owner: the owner's width and the height of a line of
  /// \a font, the list's (View::set_font()); nullptr for the plain one. As high
  /// as the look makes such a row (ControlLook::list_row_height(), 18.17).
  /// Called while the list walks its items, as draw_item(): it must not add,
  /// remove or move items of \a owner, nor expand or collapse one.
  /// \param owner The list it is in; not nullptr.
  /// \param text The text system to measure with.
  /// \param font The list's font; nullptr for the plain one.
  virtual void update(View* owner, const text::TextSystem& text,
                      const text::Font* font);

  /// NewGUI: what a screen reader calls it. An item that draws a text of its
  /// own returns that text here (StringItem does).
  /// \return The name, UTF-8; empty by default.
  [[nodiscard]] virtual std::string accessible_name() const;

  /// Whether its subitems show (OutlineListView).
  /// \return Whether its subitems show; as given to the constructor, true by
  /// default.
  [[nodiscard]] bool is_expanded() const;
  /// Its level in an outline.
  /// \return Its level; 0 for the top level.
  [[nodiscard]] std::uint32_t outline_level() const;

 private:
  friend class ListView;
  friend class OutlineListView;

  // NewGUI: the selection, the expansion and the level are the list's to
  // change (ListView::select(), OutlineListView::expand(), the level given
  // to the constructor); public, they bypassed the list's bookkeeping, so
  // that current_selection() missed an item drawn selected (API
  // consistency analysis 2026-12-16T15-02-14, finding 36). Haiku's were public.
  void select();
  void deselect();
  void set_expanded(bool expanded);
  void set_outline_level(std::uint32_t level);

  static std::uint64_t next_serial();
  [[nodiscard]] bool has_subitems() const;
  [[nodiscard]] bool is_item_visible() const;
  void set_item_visible(bool visible);
  [[nodiscard]] float top() const { return top_; }
  [[nodiscard]] float bottom() const {
    return top_ + std::ceil(height_) - 1.0F;
  }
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
  // NewGUI: unique in the process, never reused, so
  // that an item is found again after a hook that may
  // have destroyed it: a new item may get its address
  const std::uint64_t serial_ = next_serial();
};

}  // namespace ngui::widgets
