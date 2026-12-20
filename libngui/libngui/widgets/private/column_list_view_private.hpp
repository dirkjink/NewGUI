/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the translation units of ColumnListView share (column_list_view.cpp,
// column_list_view_*.cpp): the views it is made of and some helpers.

#include <libngui/clock.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace ngui::widgets::details {

// The titles of a ColumnListView: scrolled horizontally with the rows. A
// click on a title sorts by its column; dragging its right edge resizes it
// (a double click there fits it), dragging the title moves the column or,
// off the titles, hides it; a secondary click opens the menu of columns.
class ColumnTitleView : public View {
 public:
  explicit ColumnTitleView(widgets::ColumnListView* master);

  void draw(look::DrawContext& context) override;
  void mouse_down(gfx::Point where) override;
  void mouse_up(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  // A press ends here, as with a release.
  void detached_from_window() override;
  void message_received(Message* message) override;

  // A column is being removed: forget it.
  void forget_column(const widgets::Column* column);

  // The message of the items of the menu of columns, with the pointer
  // "column", which is looked up among the list's columns when it arrives.
  static constexpr std::uint32_t toggle_column = 0x5f43544c;  // '_CTL'

 private:
  [[nodiscard]] widgets::Column* edge_at(float x) const;
  void draw_heading(look::DrawContext& context, widgets::Column& column,
                    const gfx::Rect& title_rect, const gfx::Color& text,
                    bool primary);
  void open_menu(gfx::Point where);
  void update_cursor(gfx::Point where);

  widgets::ColumnListView* master_;
  widgets::Column* pressed_ = nullptr;
  bool pressed_inside_ = false;
  bool moving_ = false;
  float drag_start_ = 0;
  widgets::Column* resizing_ = nullptr;
  float resize_offset_ = 0;
  widgets::Column* last_edge_ = nullptr;
  std::optional<Clock::Time> last_edge_time_;
  bool resize_cursor_ = false;
};

// The rows of a ColumnListView, the target of its scroll bars.
class ColumnRowView : public View {
 public:
  explicit ColumnRowView(widgets::ColumnListView* master);

  void draw(look::DrawContext& context) override;
  void mouse_down(gfx::Point where) override;
  void mouse_up(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  // A press ends here, as with a release.
  void detached_from_window() override;
  void frame_resized(float new_width, float new_height) override;
  void message_received(Message* message) override;

  // A row is being removed: forget it (nullptr: all rows).
  void forget_row(const widgets::Row* row);
  // A column is being removed: forget it.
  void forget_column(const widgets::Column* column);

 private:
  [[nodiscard]] bool highlighted() const;
  [[nodiscard]] static look::ControlStateFlags row_state(
      const std::vector<widgets::ColumnListView::VisibleRow>& rows,
      std::vector<widgets::ColumnListView::VisibleRow>::const_iterator shown,
      bool highlighted);
  void draw_row_latch(look::DrawContext& context,
                      const widgets::ColumnListView::VisibleRow& shown);
  void draw_fields(look::DrawContext& context,
                   const widgets::ColumnListView::VisibleRow& shown,
                   const gfx::Rect& bounds, const gfx::Color& field_text_color);

  widgets::ColumnListView* master_;
  widgets::Row* latch_row_ = nullptr;
  bool latch_pressed_ = false;
  widgets::Column* event_column_ = nullptr;
  widgets::Row* event_row_ = nullptr;
  widgets::Row* last_click_row_ = nullptr;
  std::optional<Clock::Time> last_click_time_;
  gfx::Point last_click_point_{};
  // The row pressed on, which may be dragged: where, whether
  // initiate_drag() was called and whether it began a drag, and
  // whether the click selects the row alone only when the button
  // goes up (it was selected with others)
  widgets::Row* pressed_row_ = nullptr;
  gfx::Point press_point_{};
  bool drag_tried_ = false;
  bool dragging_ = false;
  bool select_on_release_ = false;
};

// The baseline of a line of a font of \a height centered vertically in rect.
[[nodiscard]] float column_text_baseline(const gfx::Rect& rect,
                                         const text::FontHeight& height);

// The horizontal scroll bar: scrolls the titles along with the rows.
class ColumnScrollBar : public widgets::ScrollBar {
 public:
  ColumnScrollBar(View* target, View* titles);

  void value_changed(float new_value) override;

 private:
  View* titles_;
};

// The space left of text in a field (as TitledColumn::text_margin).
inline constexpr float text_margin = 8.0F;

// A line of the plain font and 4 pixels, as StringItem's.
inline float plain_row_height() {
  const text::FontHeight height =
      text::TextSystem::get_default().height(text::FontRole::plain);
  return std::ceil(height.ascent) + std::ceil(height.descent) +
         std::ceil(height.leading) + 4;
}

// \a value where it is positive, otherwise 0: also for NaN, which a clamp
// by std::max() would let through.
inline float non_negative(float value) { return value > 0.0F ? value : 0.0F; }

// Whether row is root or lies below it.
inline bool is_in_subtree(const Row* row, const Row* root,
                          Row* const Row::* parent) {
  for (const Row* current = row; current != nullptr;
       current = current->*parent) {
    if (current == root) {
      return true;
    }
  }
  return false;
}

}  // namespace ngui::widgets::details
