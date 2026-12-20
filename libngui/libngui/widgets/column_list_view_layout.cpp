/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of ColumnListView that handles the layout: Column, the size hints,
// the child views and scroll bars, the geometry of rows, fields and titles, and
// the colors. The other parts are in column_list_view.cpp and the other
// column_list_view_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/private/column_list_view_private.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// What the titles add to a line of the plain font.
constexpr float title_extra = 6.0F;

// The rows preferred_size() makes room for.
constexpr float preferred_rows = 8.0F;

// How much darker than the background the line below a row is.
constexpr float row_divider_tint = 1.07F;

float border_size_of(BorderStyle border) {
  switch (border) {
    case BorderStyle::fancy:
      return 2.0F;
    case BorderStyle::plain:
      return 1.0F;
    case BorderStyle::none:
      break;
  }
  return 0.0F;
}

}  // namespace

Column::Column(float width, float min_width, float max_width,
               layout::HorizontalAlignment alignment)
    : min_width_(details::non_negative(min_width)),
      max_width_(std::max(details::non_negative(max_width), min_width_)),
      alignment_(alignment) {
  width_ = std::clamp(details::non_negative(width), min_width_, max_width_);
}

Column::~Column() = default;

float Column::width() const { return width_; }

void Column::set_width(float width) {
  // NewGUI: no finite number keeps the old width (ADR-138); NaN passes the
  // clamp
  if (!std::isfinite(width)) {
    return;
  }
  width = std::clamp(width, min_width_, max_width_);
  if (width == width_) {
    return;
  }

  width_ = width;
  if (list_ != nullptr) {
    list_->rows_changed();
  }
}

float Column::min_width() const { return min_width_; }

float Column::max_width() const { return max_width_; }

void Column::draw_title(View* /* owner*/, look::DrawContext& /* context*/,
                        gfx::Rect /* rect*/, const gfx::Color& /* textColor*/) {
}

void Column::draw_field(Field* /* field*/, View* /* owner*/,
                        look::DrawContext& /* context*/, gfx::Rect /* rect*/,
                        const gfx::Color& /* textColor*/) {}

int Column::compare_fields(const Field* /* field1*/, const Field* /* field2*/) {
  return 0;
}

void Column::mouse_moved(ColumnListView* /* parent*/, Row* /* row*/,
                         Field* /* field*/, gfx::Rect /* field_rect*/,
                         gfx::Point /* point*/, MouseButtons /* buttons*/,
                         MouseTransit /* transit*/) {}

void Column::mouse_down(ColumnListView* /* parent*/, Row* /* row*/,
                        Field* /* field*/, gfx::Rect /* field_rect*/,
                        gfx::Point /* point*/, MouseButtons /* buttons*/) {}

void Column::mouse_up(ColumnListView* /* parent*/, Row* /* row*/,
                      Field* /* field*/) {}

void Column::get_column_name(std::string* into) const {
  if (into != nullptr) {
    into->clear();
  }
}

void Column::get_field_text(Field* /* field*/, std::string* into) const {
  if (into != nullptr) {
    into->clear();
  }
}

float Column::get_preferred_width(Field* /* field*/, View* /* parent*/) const {
  return width_;
}

bool Column::is_visible() const { return visible_; }

void Column::set_visible(bool visible) {
  if (list_ != nullptr) {
    list_->set_column_visible(this, visible);
  } else {
    visible_ = visible;
  }
}

bool Column::wants_events() const { return wants_events_; }

void Column::set_wants_events(bool wants) { wants_events_ = wants; }

bool Column::show_heading() const { return show_heading_; }

void Column::set_show_heading(bool show) {
  show_heading_ = show;
  if (list_ != nullptr) {
    list_->rows_changed();
  }
}

layout::HorizontalAlignment Column::alignment() const { return alignment_; }

void Column::set_alignment(layout::HorizontalAlignment alignment) {
  alignment_ = alignment;
  if (list_ != nullptr) {
    list_->rows_changed();
  }
}

std::int32_t Column::logical_field_num() const { return field_id_; }

bool Column::accepts_field(const Field* /* field*/) const { return true; }

gfx::Size ColumnListView::min_size() {
  const float border = border_size_of(border_style_);
  const text::TextSystem& text = text::TextSystem::get_default();
  const float scroll_bar =
      bars_overlay()
          ? 0.0F
          : look().scroll_bar_width(text, layout::Orientation::vertical);
  const float horizontal = bottom_row_height();
  const float status =
      status_view_ != nullptr ? status_view_->frame().width() : 0.0F;
  return layout::LayoutUtils::compose_size(
      explicit_min_size(),
      {(2 * border) + latch_width_ + scroll_bar + status +
           (2 * details::text_margin),
       (2 * border) + title_height() + default_row_height() + horizontal});
}

gfx::Size ColumnListView::preferred_size() {
  const float border = border_size_of(border_style_);
  const text::TextSystem& text = text::TextSystem::get_default();
  const float scroll_bar =
      bars_overlay()
          ? 0.0F
          : look().scroll_bar_width(text, layout::Orientation::vertical);
  const float horizontal = bottom_row_height();
  return layout::LayoutUtils::compose_size(
      explicit_preferred_size(),
      {(2 * border) + content_width() + scroll_bar,
       (2 * border) + title_height() + (preferred_rows * default_row_height()) +
           horizontal});
}

gfx::Size ColumnListView::max_size() {
  return layout::LayoutUtils::compose_size(
      explicit_max_size(), {layout::size_unlimited, layout::size_unlimited});
}

void ColumnListView::do_layout() { layout_children(); }

void ColumnListView::init(BorderStyle border, bool show_horizontal_scroll_bar) {
  border_style_ = border;
  set_view_color(look::ColorRole::panel_background);

  row_view_ = dynamic_cast<details::ColumnRowView*>(
      add_child(std::make_unique<details::ColumnRowView>(this)));
  title_view_ = dynamic_cast<details::ColumnTitleView*>(
      add_child(std::make_unique<details::ColumnTitleView>(this)));

  vertical_scroll_bar_ = dynamic_cast<widgets::ScrollBar*>(
      add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 14, 14}, "vertical", row_view_, 0.0F, 0.0F,
          layout::Orientation::vertical)));
  vertical_scroll_bar_->set_resizing_mode(follow_left_top);
  if (show_horizontal_scroll_bar) {
    horizontal_scroll_bar_ = dynamic_cast<widgets::ScrollBar*>(add_child(
        std::make_unique<details::ColumnScrollBar>(row_view_, title_view_)));
    horizontal_scroll_bar_->set_resizing_mode(follow_left_top);
  }

  layout_children();
}

void ColumnListView::layout_children() {
  const gfx::Rect bounds = this->bounds();
  const float border = border_size_of(border_style_);
  const text::TextSystem& text = text::TextSystem::get_default();
  const float scroll_bar =
      look().scroll_bar_width(text, layout::Orientation::vertical);
  const float horizontal =
      horizontal_scroll_bar_ != nullptr
          ? look().scroll_bar_width(text, layout::Orientation::horizontal)
          : 0.0F;
  const float title_height = this->title_height();
  const float left = border;
  const float top = border;
  const float right = bounds.width() - border;
  const float bottom = bounds.height() - border;
  const float bar_height =
      std::max(bottom - horizontal - top - title_height, 0.0F);
  // NewGUI: the rows under the bars when the look lays them over the
  // content, as a ScrollView's target (18.15); the bars keep their place,
  // drawn over the rows (they are later children)
  const bool overlay = bars_overlay();
  const float rows_height =
      std::max(bottom - bottom_row_height() - top - title_height, 0.0F);
  const float rows_right = overlay ? right : right - scroll_bar;

  title_view_->move_to({left, top});
  title_view_->resize_to(std::max(right - left, 0.0F), title_height);
  row_view_->move_to({left, top + title_height});
  row_view_->resize_to(std::max(rows_right - left, 0.0F), rows_height);
  vertical_scroll_bar_->move_to({right - scroll_bar, top + title_height});
  vertical_scroll_bar_->resize_to(scroll_bar, bar_height);

  const float status =
      status_view_ != nullptr ? status_view_->frame().width() : 0.0F;
  if (status_view_ != nullptr) {
    status_view_->move_to({left, bottom - horizontal});
    status_view_->resize_to(status, horizontal);
  }
  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->move_to({left + status, bottom - horizontal});
    horizontal_scroll_bar_->resize_to(
        std::max(right - scroll_bar - left - status, 0.0F), horizontal);
  }

  fix_scroll_bars();
  invalidate();
}

// NewGUI: whether the look lays the scroll bars over the rows (18.15).
bool ColumnListView::bars_overlay() const {
  return vertical_scroll_bar_ != nullptr && vertical_scroll_bar_->is_overlay();
}

// The room below the rows: the horizontal bar's, unless it lies over the
// rows; with a status view beside it the row stays.
float ColumnListView::bottom_row_height() const {
  if (horizontal_scroll_bar_ == nullptr ||
      (bars_overlay() && status_view_ == nullptr)) {
    return 0;
  }
  return look().scroll_bar_width(text::TextSystem::get_default(),
                                 layout::Orientation::horizontal);
}

void ColumnListView::fix_scroll_bars() {
  const gfx::Rect bounds = row_view_->bounds();

  const float height = content_height();
  if (height <= bounds.height()) {
    vertical_scroll_bar_->set_range(0, 0);
  } else {
    vertical_scroll_bar_->set_range(0, height - bounds.height());
    vertical_scroll_bar_->set_proportion(bounds.height() / height);
  }
  vertical_scroll_bar_->set_steps(std::ceil(default_row_height()),
                                  bounds.height());

  if (horizontal_scroll_bar_ == nullptr) {
    return;
  }

  const float width = content_width();
  if (width <= bounds.width()) {
    horizontal_scroll_bar_->set_range(0, 0);
  } else {
    horizontal_scroll_bar_->set_range(0, width - bounds.width());
    horizontal_scroll_bar_->set_proportion(bounds.width() / width);
  }
  horizontal_scroll_bar_->set_steps(details::text_margin, bounds.width());
}

float ColumnListView::content_width() const {
  float width = latch_width_;
  for (const std::unique_ptr<Column>& column : columns_) {
    if (column->visible_) {
      width += column->width_;
    }
  }
  return width;
}

float ColumnListView::content_height() const {
  const std::vector<VisibleRow>& rows = visible_rows();
  if (rows.empty()) {
    return 0;
  }
  return rows.back().top + rows.back().height;
}

float ColumnListView::column_left(const Column* column) const {
  float left = latch_width_;
  for (const std::unique_ptr<Column>& each : columns_) {
    if (!each->visible_) {
      continue;
    }
    if (each.get() == column) {
      return left;
    }
    left += each->width_;
  }
  return -1;
}

Column* ColumnListView::first_visible_column() const {
  for (const std::unique_ptr<Column>& column : columns_) {
    if (column->visible_) {
      return column.get();
    }
  }
  return nullptr;
}

gfx::Rect ColumnListView::latch_rect(const VisibleRow& row) const {
  const float left = static_cast<float>(row.level) * latch_width_;
  return {left, row.top, left + latch_width_, row.top + row.height};
}

gfx::Rect ColumnListView::field_rect(const VisibleRow& row,
                                     const Column* column) const {
  const float left = column_left(column);
  if (left < 0) {
    return {};
  }

  gfx::Rect rect = {left, row.top, left + column->width_, row.top + row.height};
  if (column == first_visible_column()) {
    rect.x0 = std::min(
        rect.x1, rect.x0 + (static_cast<float>(row.level) * latch_width_));
  }
  return rect;
}

float ColumnListView::title_height() const {
  // a line of the titles' font
  text::FontHeight height{};
  if (title_view_ != nullptr) {
    height = title_view_->font_height();
  } else {
    height = text::TextSystem::get_default().height(text::FontRole::plain);
  }
  // NewGUI (18.17): as high as the look makes it
  return look().column_title_height(std::ceil(height.ascent) +
                                    std::ceil(height.descent) +
                                    std::ceil(height.leading) + title_extra);
}

float ColumnListView::default_row_height() const {
  return look().list_row_height(details::plain_row_height());
}

gfx::Color ColumnListView::color_in(ColumnListViewColor which,
                                    const look::Palette& palette) const {
  const auto index = static_cast<std::size_t>(which);
  assert(index < colors_.size() && "ColumnListView::color(): unknown color");
  if (index >= colors_.size()) {
    return gfx::Color{0, 0, 0, 0};
  }
  const std::optional<gfx::Color>& set = colors_.at(index);
  if (set.has_value()) {
    return *set;
  }

  switch (which) {
    case ColumnListViewColor::background:
      return palette.get(look::ColorRole::list_background);
    case ColumnListViewColor::text:
      return palette.get(look::ColorRole::list_item_text);
    case ColumnListViewColor::row_divider:
      return look::tint_color(palette.get(look::ColorRole::list_background),
                              row_divider_tint);
    case ColumnListViewColor::selection:
      return palette.get(look::ColorRole::list_selected_background);
    case ColumnListViewColor::selection_text:
      return palette.get(look::ColorRole::list_selected_item_text);
    case ColumnListViewColor::non_focus_selection:
      return look::tint_color(
          palette.get(look::ColorRole::list_selected_background),
          look::lighten1_tint);
    case ColumnListViewColor::edit_background:
      return palette.get(look::ColorRole::document_background);
    case ColumnListViewColor::edit_text:
      return palette.get(look::ColorRole::document_text);
    case ColumnListViewColor::header_background:
      return palette.get(look::ColorRole::panel_background);
    case ColumnListViewColor::header_text:
      return palette.get(look::ColorRole::panel_text);
    case ColumnListViewColor::separator_line:
      return look::tint_color(palette.get(look::ColorRole::panel_background),
                              look::darken2_tint);
    case ColumnListViewColor::separator_border:
      return look::tint_color(palette.get(look::ColorRole::panel_background),
                              look::lighten2_tint);
  }
  return palette.get(look::ColorRole::list_background);
}

}  // namespace ngui::widgets
