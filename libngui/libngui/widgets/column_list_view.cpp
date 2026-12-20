/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/column_list_view.hpp>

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

float details::column_text_baseline(const gfx::Rect& rect,
                                    const text::FontHeight& height) {
  return std::round(rect.y0 +
                    ((rect.height() - height.ascent - height.descent) / 2) +
                    height.ascent);
}

Field::Field() = default;

Field::~Field() = default;

ColumnListView::ColumnListView(gfx::Rect frame, std::string_view name,
                               ResizingMode resizing_mode, ViewFlags flags,
                               BorderStyle border,
                               bool show_horizontal_scroll_bar)
    : View(frame, name, resizing_mode,
           flags | ViewFlag::will_draw | ViewFlag::frame_events) {
  init(border, show_horizontal_scroll_bar);
}

ColumnListView::ColumnListView(std::string_view name, ViewFlags flags,
                               BorderStyle border,
                               bool show_horizontal_scroll_bar)
    : View(name, flags | ViewFlag::will_draw | ViewFlag::frame_events) {
  init(border, show_horizontal_scroll_bar);
}

ColumnListView::~ColumnListView() {
  // the child views go with ~View(); they must not look at the rows then
  focus_row_ = nullptr;
  anchor_row_ = nullptr;
  if (row_view_ != nullptr) {
    row_view_->forget_row(nullptr);
  }
}

void ColumnListView::expand_or_collapse(Row* row, bool expand) {
  // A row of another list is that list's to change: it would not update
  // its rows. A row outside any list keeps the state until it is added.
  if (row == nullptr || row->is_expanded_ == expand ||
      (row->list_ != nullptr && !owns(row))) {
    return;
  }

  row->is_expanded_ = expand;
  if (row->list_ == nullptr) {
    return;
  }

  bool selection_changed = false;
  if (!expand) {
    selection_changed = deselect_subtree(row, false);
    if (focus_row_ != nullptr && focus_row_ != row &&
        details::is_in_subtree(focus_row_, row, &Row::parent_)) {
      focus_row_ = row;
    }
    if (anchor_row_ != nullptr && anchor_row_ != row &&
        details::is_in_subtree(anchor_row_, row, &Row::parent_)) {
      anchor_row_ = row;
    }
  }

  rows_changed();
  if (selection_changed) {
    notify_selection();
  }
}

std::expected<void, Error> ColumnListView::invoke(const Message* message) {
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }

  Message clone = *message;
  (void)clone.add_int64("when", Clock::get_default().now().count());
  (void)clone.add_pointer("source", this);
  return Invoker::invoke(&clone);
}

void ColumnListView::item_invoked() { (void)invoke(); }

bool ColumnListView::initiate_drag(gfx::Point /* where*/,
                                   bool /* was_selected*/) {
  return false;
}

void ColumnListView::message_dropped(Message* message, gfx::Point /* where*/) {
  // NewGUI: on to the parents and the window (Haiku: nothing)
  message_received(message);
}

void ColumnListView::set_invocation_message(std::unique_ptr<Message> message) {
  set_message(std::move(message));
}

Message* ColumnListView::invocation_message() const { return message(); }

std::uint32_t ColumnListView::invocation_command() const { return command(); }

Row* ColumnListView::focus_row() const { return focus_row_; }

void ColumnListView::set_focus_row(std::int32_t index, bool select) {
  set_focus_row(row_at(index), select);
}

void ColumnListView::set_focus_row(Row* row, bool select) {
  if (row != nullptr && visible_index_of(row) < 0) {
    return;
  }

  focus_row_ = row;
  anchor_row_ = row;
  row_view_->invalidate();
  if (select && row != nullptr && select_only(row)) {
    notify_selection();
  }
}

void ColumnListView::set_mouse_tracking_enabled(bool enabled) {
  mouse_tracking_ = enabled;
}

ListViewType ColumnListView::selection_mode() const { return selection_mode_; }

void ColumnListView::set_selection_mode(ListViewType mode) {
  selection_mode_ = mode;
  if (mode == ListViewType::single_selection) {
    Row* first = next_selected();
    if (first != nullptr && select_only(first)) {
      notify_selection();
    }
  }
}

void ColumnListView::deselect(Row* row) {
  if (row == nullptr || !owns(row) || !row->is_selected_) {
    return;
  }

  row->is_selected_ = false;
  notify_selection();
}

void ColumnListView::add_to_selection(Row* row) {
  if (row == nullptr || visible_index_of(row) < 0 || row->is_selected_) {
    return;
  }

  if (selection_mode_ == ListViewType::single_selection) {
    (void)select_only(row);
  } else {
    row->is_selected_ = true;
  }
  notify_selection();
}

void ColumnListView::deselect_all() {
  if (select_only(nullptr)) {
    notify_selection();
  }
}

Row* ColumnListView::next_selected(Row* after) const {
  const std::vector<VisibleRow>& rows = visible_rows();
  std::size_t start = 0;
  if (after != nullptr) {
    const std::int32_t index = visible_index_of(after);
    if (index < 0) {
      return nullptr;
    }
    start = static_cast<std::size_t>(index) + 1;
  }

  for (std::size_t i = start; i < rows.size(); i++) {
    if (rows[i].row->is_selected_) {
      return rows[i].row;
    }
  }
  return nullptr;
}

void ColumnListView::selection_changed() {}

void ColumnListView::set_selection_message(std::unique_ptr<Message> message) {
  selection_message_ = std::move(message);
}

Message* ColumnListView::selection_message() const {
  return selection_message_.get();
}

std::uint32_t ColumnListView::selection_command() const {
  return selection_message_ != nullptr ? selection_message_->what : 0;
}

void ColumnListView::set_sorting_enabled(bool enabled) {
  if (sorting_enabled_ == enabled) {
    return;
  }

  sorting_enabled_ = enabled;
  if (enabled) {
    sort_all();
  } else {
    rows_changed();
  }
}

bool ColumnListView::sorting_enabled() const { return sorting_enabled_; }

void ColumnListView::set_sort_column(Column* column, bool add, bool ascending) {
  if (column == nullptr || column->list_ != this) {
    return;
  }

  if (!add) {
    sort_columns_.clear();
  }
  column->sort_ascending_ = ascending;
  if (std::ranges::find(sort_columns_, column) == sort_columns_.end()) {
    sort_columns_.push_back(column);
  }

  sort_all();
}

void ColumnListView::clear_sort_columns() {
  sort_columns_.clear();
  rows_changed();
}

std::int32_t ColumnListView::count_sort_columns() const {
  return static_cast<std::int32_t>(sort_columns_.size());
}

Column* ColumnListView::sort_column_at(std::int32_t index) const {
  if (index < 0 || index >= count_sort_columns()) {
    return nullptr;
  }
  return sort_columns_[static_cast<std::size_t>(index)];
}

bool ColumnListView::is_sort_ascending(const Column* column) {
  return column != nullptr && column->sort_ascending_;
}

std::unique_ptr<View> ColumnListView::add_status_view(
    std::unique_ptr<View> view) {
  if (view == nullptr) {
    return nullptr;
  }

  // NewGUI: the old one goes back to the caller, as from every setter of
  // an owned object (ADR-138; it was destroyed)
  std::unique_ptr<View> old = remove_status_view();
  view->set_resizing_mode(follow_left_top);
  status_view_ = add_child(std::move(view));
  layout_children();
  return old;
}

std::unique_ptr<View> ColumnListView::remove_status_view() {
  if (status_view_ == nullptr) {
    return nullptr;
  }

  std::unique_ptr<View> view = remove_child(status_view_);
  status_view_ = nullptr;
  layout_children();
  return view;
}

void ColumnListView::add_column(std::unique_ptr<Column> column,
                                std::int32_t logical_field_index) {
  if (column == nullptr || logical_field_index < 0 ||
      column->list_ != nullptr) {
    return;
  }

  column->field_id_ = logical_field_index;
  column->list_ = this;
  columns_.push_back(std::move(column));
  rows_changed();
}

void ColumnListView::move_column(Column* column, std::int32_t index) {
  const auto found = std::ranges::find_if(
      columns_, [column](const std::unique_ptr<Column>& each) {
        return each.get() == column;
      });
  if (found == columns_.end()) {
    return;
  }

  // NewGUI: an index out of range is refused, not clamped (ADR-138)
  if (index < 0 || std::cmp_greater_equal(index, columns_.size())) {
    return;
  }
  const auto from =
      static_cast<std::size_t>(std::distance(columns_.begin(), found));
  const auto to = static_cast<std::size_t>(index);
  std::unique_ptr<Column> moved = std::move(columns_[from]);
  columns_.erase(columns_.begin() + static_cast<std::ptrdiff_t>(from));
  columns_.insert(columns_.begin() + static_cast<std::ptrdiff_t>(to),
                  std::move(moved));
  rows_changed();
}

std::unique_ptr<Column> ColumnListView::remove_column(Column* column) {
  const auto found = std::ranges::find_if(
      columns_, [column](const std::unique_ptr<Column>& each) {
        return each.get() == column;
      });
  if (found == columns_.end()) {
    return nullptr;
  }

  std::unique_ptr<Column> removed = std::move(*found);
  columns_.erase(found);
  std::erase(sort_columns_, column);
  title_view_->forget_column(column);
  row_view_->forget_column(column);
  removed->list_ = nullptr;
  rows_changed();
  return removed;
}

std::int32_t ColumnListView::count_columns() const {
  return static_cast<std::int32_t>(columns_.size());
}

Column* ColumnListView::column_at(std::int32_t index) const {
  if (index < 0 || index >= count_columns()) {
    return nullptr;
  }
  return columns_[static_cast<std::size_t>(index)].get();
}

Column* ColumnListView::column_at(gfx::Point point) const {
  float left = latch_width_;
  for (const std::unique_ptr<Column>& column : columns_) {
    if (!column->visible_) {
      continue;
    }
    if (point.x >= left && point.x < left + column->width_) {
      return column.get();
    }
    left += column->width_;
  }
  return nullptr;
}

void ColumnListView::set_column_visible(Column* column, bool visible) {
  // A column of another list is that list's to change, as for rows
  // (expand_or_collapse()): it would not update its rows. A column outside
  // any list keeps the state until it is added.
  if (column == nullptr ||
      (column->list_ != nullptr && column->list_ != this)) {
    return;
  }
  if (column->list_ == nullptr) {
    column->visible_ = visible;
    return;
  }
  if (column->visible_ == visible) {
    return;
  }

  column->visible_ = visible;
  rows_changed();
}

void ColumnListView::set_column_visible(std::int32_t index, bool visible) {
  set_column_visible(column_at(index), visible);
}

bool ColumnListView::is_column_visible(std::int32_t index) const {
  const Column* column = column_at(index);
  return column != nullptr && column->visible_;
}

void ColumnListView::set_column_flags(ColumnFlags flags) {
  column_flags_ = flags;
}

ColumnFlags ColumnListView::column_flags() const { return column_flags_; }

void ColumnListView::resize_column_to_preferred(std::int32_t index) {
  Column* column = column_at(index);
  if (column == nullptr) {
    return;
  }

  // the title in the titles' font (Haiku: the rows')
  float width = column->show_heading_
                    ? column->get_preferred_width(nullptr, title_view_)
                    : 0.0F;
  const bool indented = column == first_visible_column();

  // all rows, also hidden ones: expanding must not cut fields off
  struct Pending {
    Row* row;
    std::int32_t level;
  };
  std::vector<Pending> pending;
  pending.reserve(rows_.size());
  for (std::unique_ptr<Row> const& row : rows_) {
    pending.push_back({row.get(), 0});
  }
  while (!pending.empty()) {
    const Pending current = pending.back();
    pending.pop_back();
    Field* field = current.row->get_field(column->field_id_);
    if (field != nullptr && column->accepts_field(field)) {
      float field_width = column->get_preferred_width(field, row_view_);
      if (indented) {
        field_width += static_cast<float>(current.level) * latch_width_;
      }
      width = std::max(width, field_width);
    }
    for (std::unique_ptr<Row> const& child : current.row->children_) {
      pending.push_back({child.get(), current.level + 1});
    }
  }

  column->set_width(width);
}

void ColumnListView::resize_all_columns_to_preferred() {
  for (std::int32_t i = 0; i < count_columns(); i++) {
    resize_column_to_preferred(i);
  }
}

Row* ColumnListView::row_at(std::int32_t index, Row* parent) const {
  if (parent != nullptr && !owns(parent)) {
    return nullptr;
  }

  const std::vector<std::unique_ptr<Row>>& rows = *siblings(parent);
  if (index < 0 || std::cmp_greater_equal(index, rows.size())) {
    return nullptr;
  }
  return rows[static_cast<std::size_t>(index)].get();
}

Row* ColumnListView::row_at(gfx::Point point) const {
  const VisibleRow* row = visible_row_at(point.y);
  return row != nullptr ? row->row : nullptr;
}

bool ColumnListView::get_row_rect(const Row* row, gfx::Rect* rect) const {
  const std::int32_t index = visible_index_of(row);
  if (index < 0) {
    return false;
  }

  if (rect != nullptr) {
    const VisibleRow& shown = visible_rows()[static_cast<std::size_t>(index)];
    *rect = {0, shown.top, std::max(content_width(), row_view_->bounds().x1),
             shown.top + shown.height};
  }
  return true;
}

bool ColumnListView::find_parent(const Row* row, Row** parent,
                                 bool* is_visible) const {
  if (row == nullptr || !owns(row) || row->parent_ == nullptr) {
    return false;
  }

  if (parent != nullptr) {
    *parent = row->parent_;
  }
  if (is_visible != nullptr) {
    *is_visible = visible_index_of(row->parent_) >= 0;
  }
  return true;
}

std::int32_t ColumnListView::index_of(const Row* row) const {
  if (row == nullptr || !owns(row)) {
    return -1;
  }

  const std::vector<std::unique_ptr<Row>>& siblings =
      *this->siblings(row->parent_);
  for (std::size_t i = 0; i < siblings.size(); i++) {
    if (siblings[i].get() == row) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

std::int32_t ColumnListView::count_rows(Row* parent) const {
  if (parent != nullptr && !owns(parent)) {
    return 0;
  }
  return static_cast<std::int32_t>(siblings(parent)->size());
}

bool ColumnListView::add_row(std::unique_ptr<Row> row, Row* parent) {
  return add_row(std::move(row), count_rows(parent), parent);
}

bool ColumnListView::add_row(std::unique_ptr<Row> row, std::int32_t index,
                             Row* parent) {
  // NewGUI: an index out of range is refused, count_rows(parent) appends
  // (ADR-138; it appended before)
  if (row == nullptr || row->list_ != nullptr ||
      (parent != nullptr && !owns(parent)) || index < 0 ||
      index > count_rows(parent)) {
    return false;
  }

  Row* added = row.get();
  attach(added, parent);
  if (sorting()) {
    sort_rows(added->children_);
  }

  std::vector<std::unique_ptr<Row>>& siblings = *this->siblings(parent);
  const std::int32_t at = insert_index(siblings, added, index);
  siblings.insert(siblings.begin() + at, std::move(row));
  rows_changed();
  return true;
}

bool ColumnListView::add_rows(std::vector<std::unique_ptr<Row>> rows,
                              std::int32_t index, Row* parent) {
  // NewGUI: all or nothing, as ListView::add_list() (ADR-138); it skipped a row
  // it could not add. These are what make add_row() fail.
  if ((parent != nullptr && !owns(parent)) || index < 0 ||
      index > count_rows(parent) ||
      std::ranges::any_of(rows, [](const std::unique_ptr<Row>& row) {
        return row == nullptr || row->list_ != nullptr;
      })) {
    return false;
  }
  for (std::unique_ptr<Row>& row : rows) {
    (void)add_row(std::move(row), index++, parent);
  }
  return true;
}

std::unique_ptr<Row> ColumnListView::remove_row(Row* row) {
  bool selection_changed = false;
  std::unique_ptr<Row> removed = take_row(row, &selection_changed);
  if (removed != nullptr) {
    rows_changed();
  }
  if (selection_changed) {
    notify_selection();
  }
  return removed;
}

std::vector<std::unique_ptr<Row>> ColumnListView::remove_rows(
    const std::vector<Row*>& rows) {
  std::vector<std::unique_ptr<Row>> removed;
  bool selection_changed = false;
  for (Row* row : rows) {
    std::unique_ptr<Row> taken = take_row(row, &selection_changed);
    if (taken != nullptr) {
      removed.push_back(std::move(taken));
    }
  }

  if (!removed.empty()) {
    rows_changed();
  }
  if (selection_changed) {
    notify_selection();
  }
  return removed;
}

void ColumnListView::update_row(Row* row) {
  if (row == nullptr || !owns(row)) {
    return;
  }

  if (sorting()) {
    std::vector<std::unique_ptr<Row>>& siblings = *this->siblings(row->parent_);
    const auto found = std::ranges::find_if(
        siblings,
        [row](const std::unique_ptr<Row>& each) { return each.get() == row; });
    std::unique_ptr<Row> owned = std::move(*found);
    siblings.erase(found);
    const std::int32_t at = insert_index(siblings, row, 0);
    siblings.insert(siblings.begin() + at, std::move(owned));
  }
  rows_changed();
}

bool ColumnListView::swap_rows(std::int32_t index1, std::int32_t index2,
                               Row* parent1, Row* parent2) {
  if ((parent1 != nullptr && !owns(parent1)) ||
      (parent2 != nullptr && !owns(parent2))) {
    return false;
  }

  std::vector<std::unique_ptr<Row>>& rows1 = *siblings(parent1);
  std::vector<std::unique_ptr<Row>>& rows2 = *siblings(parent2);
  if (index1 < 0 || std::cmp_greater_equal(index1, rows1.size()) ||
      index2 < 0 || std::cmp_greater_equal(index2, rows2.size())) {
    return false;
  }

  std::unique_ptr<Row>& first = rows1[static_cast<std::size_t>(index1)];
  std::unique_ptr<Row>& second = rows2[static_cast<std::size_t>(index2)];
  if (first == second) {
    return true;
  }
  // a row cannot move below itself
  if (details::is_in_subtree(parent2, first.get(), &Row::parent_) ||
      details::is_in_subtree(parent1, second.get(), &Row::parent_)) {
    return false;
  }

  std::swap(first, second);
  first->parent_ = parent1;
  second->parent_ = parent2;

  visible_rows_valid_ = false;
  const bool selection_changed = deselect_hidden();
  rows_changed();
  if (selection_changed) {
    notify_selection();
  }
  return true;
}

void ColumnListView::make_empty() {
  const bool had_selection = next_selected() != nullptr;
  row_view_->forget_row(nullptr);
  focus_row_ = nullptr;
  anchor_row_ = nullptr;
  rows_.clear();
  rows_changed();
  if (had_selection) {
    notify_selection();
  }
}

void ColumnListView::invalidate_row(Row* /* row*/) {
  // the row view is recorded as a whole
  row_view_->invalidate();
}

void ColumnListView::scroll_to(const Row* row) {
  gfx::Rect rect{};
  if (!get_row_rect(row, &rect)) {
    return;
  }

  const gfx::Rect bounds = row_view_->bounds();
  if (rect.y0 < bounds.y0) {
    row_view_->scroll_to({bounds.x0, rect.y0});
  } else if (rect.y1 > bounds.y1) {
    row_view_->scroll_to(
        {bounds.x0, std::min(rect.y0, rect.y1 - bounds.height())});
  }
}

void ColumnListView::set_font(const text::Font& font,
                              text::FontModeFlags mode) {
  View::set_font(font, mode);
  set_font(ColumnListViewFont::row, font, mode);
  set_font(ColumnListViewFont::header, font, mode);
}

void ColumnListView::set_font(ColumnListViewFont which, const text::Font& font,
                              text::FontModeFlags mode) {
  if (which == ColumnListViewFont::row) {
    row_view_->set_font(font, mode);
  } else {
    title_view_->set_font(font, mode);
    invalidate_layout();
    layout_children();
  }
  invalidate();
}

text::Font ColumnListView::font(ColumnListViewFont which) const {
  return which == ColumnListViewFont::row ? row_view_->font()
                                          : title_view_->font();
}

void ColumnListView::set_color(ColumnListViewColor which, gfx::Color color) {
  const auto index = static_cast<std::size_t>(which);
  assert(index < colors_.size() &&
         "ColumnListView::set_color(): unknown color");
  if (index >= colors_.size()) {
    return;
  }
  colors_.at(index) = color;
  invalidate();
  title_view_->invalidate();
  row_view_->invalidate();
}

void ColumnListView::reset_colors() {
  colors_.fill(std::nullopt);
  invalidate();
  title_view_->invalidate();
  row_view_->invalidate();
}

gfx::Color ColumnListView::color(ColumnListViewColor which) const {
  return color_in(which, look::Palette::current());
}

gfx::Point ColumnListView::suggest_text_position(const Row* row,
                                                 const Column* column) const {
  if (column == nullptr) {
    column = first_visible_column();
  }

  const gfx::Rect rect = get_field_rect(row, column);
  if (rect.is_empty()) {
    return {0, 0};
  }
  text::FontHeight height{};
  height = row_view_->font_height();
  return {rect.x0 + details::text_margin,
          details::column_text_baseline(rect, height)};
}

gfx::Rect ColumnListView::get_field_rect(const Row* row,
                                         const Column* column) const {
  const std::int32_t index = visible_index_of(row);
  if (index < 0 || column == nullptr || column->list_ != this ||
      !column->visible_) {
    return {};
  }
  return field_rect(visible_rows()[static_cast<std::size_t>(index)], column);
}

void ColumnListView::set_latch_width(float width) {
  // NewGUI: no finite number keeps the old width (ADR-138)
  if (!std::isfinite(width)) {
    return;
  }
  latch_width_ = std::max(width, 0.0F);
  rows_changed();
}

float ColumnListView::latch_width() const { return latch_width_; }

void ColumnListView::draw_latch(View* view, look::DrawContext& context,
                                gfx::Rect frame, LatchType type,
                                Row* /* row*/) {
  if (type == LatchType::none) {
    return;
  }

  // a square as large as the font, centered
  const float font_size = context.font != nullptr
                              ? context.font->size()
                              : context.text.font_size(text::FontRole::plain);
  const float size = std::min({font_size, frame.width(), frame.height()});
  const float left = std::floor(frame.x0 + ((frame.width() - size) / 2));
  const float top = std::floor(frame.y0 + ((frame.height() - size) / 2));
  const gfx::Rect latch = {left, top, left + size, top + size};

  // NewGUI (18.17): the look's latch, by default Haiku's arrow
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  view->look().draw_list_latch(
      context, latch, base, type != LatchType::closed,
      type == LatchType::pressed
          ? look::ControlStateFlags(look::ControlState::clicked)
          : look::ControlStateFlags{},
      look::ListKind::columns);
}

void ColumnListView::draw_row_background(View* view, look::DrawContext& context,
                                         gfx::Rect frame, Row* /* row*/,
                                         std::int32_t /* shown_index*/,
                                         look::ControlStateFlags state) {
  const look::ControlLook& look = view->look();
  if (look.list_rows_by_look()) {
    look.draw_list_row(
        context, frame,
        color_in(ColumnListViewColor::background, context.palette), state,
        look::ListKind::columns);
    return;
  }
  if (!state.has(look::ControlState::activated)) {
    return;
  }

  const ColumnListViewColor which =
      state.has(look::ControlState::focused)
          ? ColumnListViewColor::selection
          : ColumnListViewColor::non_focus_selection;
  context.canvas.fill_rect(
      frame, gfx::Paint{.color = color_in(which, context.palette)});
}

void ColumnListView::save_state(Message* state) const {
  if (state == nullptr) {
    return;
  }

  for (const std::unique_ptr<Column>& column : columns_) {
    (void)state->add_int32("columnID", column->field_id_);
    (void)state->add_float("columnWidth", column->width_);
    (void)state->add_bool("columnVisible", column->visible_);
  }
  for (const Column* column : sort_columns_) {
    (void)state->add_int32("sortID", column->field_id_);
    (void)state->add_bool("sortAscending", column->sort_ascending_);
  }
  (void)state->add_bool("sortingEnabled", sorting_enabled_);
}

void ColumnListView::load_state(const Message& state) {
  auto find = [this](std::int32_t id, std::size_t from) -> std::size_t {
    for (std::size_t i = from; i < columns_.size(); i++) {
      if (columns_[i]->field_id_ == id) {
        return i;
      }
    }
    return columns_.size();
  };

  // the named columns first, in their order
  std::size_t placed = 0;
  for (std::int32_t i = 0; auto id = state.find_int32("columnID", i); i++) {
    const std::size_t found = find(*id, placed);
    if (found == columns_.size()) {
      continue;
    }

    std::unique_ptr<Column> column = std::move(columns_[found]);
    columns_.erase(columns_.begin() + static_cast<std::ptrdiff_t>(found));
    // a width that is no finite number keeps the column's (ADR-138)
    if (auto width = state.find_float("columnWidth", i);
        width && std::isfinite(*width)) {
      column->width_ =
          std::clamp(*width, column->min_width_, column->max_width_);
    }
    if (auto visible = state.find_bool("columnVisible", i)) {
      column->visible_ = *visible;
    }
    columns_.insert(columns_.begin() + static_cast<std::ptrdiff_t>(placed),
                    std::move(column));
    placed++;
  }

  if (state.find_int32("sortID", 0).has_value()) {
    sort_columns_.clear();
    for (std::int32_t i = 0; auto id = state.find_int32("sortID", i); i++) {
      const std::size_t found = find(*id, 0);
      if (found == columns_.size()) {
        continue;
      }
      Column* column = columns_[found].get();
      if (std::ranges::find(sort_columns_, column) != sort_columns_.end()) {
        continue;
      }
      column->sort_ascending_ =
          state.find_bool("sortAscending", i).value_or(true);
      sort_columns_.push_back(column);
    }
  }
  if (auto enabled = state.find_bool("sortingEnabled")) {
    sorting_enabled_ = *enabled;
  }

  sort_all();
}

View* ColumnListView::scroll_view() const { return row_view_; }

void ColumnListView::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }

  const bool tree = std::ranges::any_of(
      rows_,
      [](const std::unique_ptr<Row>& row) { return !row->children_.empty(); });
  info->role = tree ? accessibility::AccessibleRole::tree_table
                    : accessibility::AccessibleRole::table;
  info->row_count = static_cast<std::int32_t>(visible_rows().size()) + 1;
  info->column_count = count_visible_columns();
}

void ColumnListView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }

  std::vector<Column*> columns;
  for (const std::unique_ptr<Column>& column : columns_) {
    if (column->visible_) {
      columns.push_back(column.get());
    }
  }
  accessibility::AccessibleInfo list_info;
  get_accessible_info(&list_info);
  const bool tree = list_info.role == accessibility::AccessibleRole::tree_table;

  // the titles: a row of column headers
  add_accessible_titles(*items, columns);

  // the rows, with a cell for each column
  const std::vector<VisibleRow>& rows = visible_rows();
  const float width = std::max(content_width(), row_view_->bounds().x1);
  for (std::size_t k = 0; k < rows.size(); k++) {
    const VisibleRow& shown = rows[k];
    Row* row = shown.row;
    const auto row_item = static_cast<std::int32_t>(items->size());
    items->push_back(accessible_row(shown, k, tree, width));

    for (std::size_t j = 0; j < columns.size(); j++) {
      accessibility::AccessibleItem cell;
      cell.info.role = accessibility::AccessibleRole::cell;
      Field* field = row->get_field(columns[j]->field_id_);
      if (field != nullptr && columns[j]->accepts_field(field)) {
        columns[j]->get_field_text(field, &cell.info.name);
      }
      cell.info.row_index = static_cast<std::int32_t>(k) + 1;
      cell.info.column_index = static_cast<std::int32_t>(j);
      cell.frame = row_view_->convert_to_parent(field_rect(shown, columns[j]));
      cell.parent = row_item;
      items->push_back(std::move(cell));
    }
  }
}

// get_accessible_items(): the row of titles and a column header for each of
// \a columns.
void ColumnListView::add_accessible_titles(
    std::vector<accessibility::AccessibleItem>& items,
    const std::vector<Column*>& columns) const {
  accessibility::AccessibleItem titles;
  titles.info.role = accessibility::AccessibleRole::row;
  titles.info.row_index = 0;
  titles.frame = title_view_->frame();
  items.push_back(std::move(titles));
  const gfx::Rect title_bounds = title_view_->bounds();
  for (std::size_t j = 0; j < columns.size(); j++) {
    accessibility::AccessibleItem header;
    header.info.role = accessibility::AccessibleRole::column_header;
    columns[j]->get_column_name(&header.info.name);
    header.info.row_index = 0;
    header.info.column_index = static_cast<std::int32_t>(j);
    if (sorting_enabled_) {
      header.info.actions |= accessibility::AccessibleAction::click;
    }
    const float left = column_left(columns[j]);
    header.frame = title_view_->convert_to_parent(gfx::Rect{
        left, title_bounds.y0, left + columns[j]->width_, title_bounds.y1});
    header.parent = 0;
    items.push_back(std::move(header));
  }
}

// get_accessible_items(): the item of the row \a shown, the \a k th visible
// one, \a width wide.
accessibility::AccessibleItem ColumnListView::accessible_row(
    const VisibleRow& shown, std::size_t k, bool tree, float width) const {
  const Row* row = shown.row;
  accessibility::AccessibleItem entry;
  entry.info.role = accessibility::AccessibleRole::row;
  entry.info.row_index = static_cast<std::int32_t>(k) + 1;
  if (tree) {
    entry.info.level = shown.level + 1;
  }
  if (row->is_selected_) {
    entry.info.states |= accessibility::AccessibleState::selected;
  }
  if (row == focus_row_) {
    entry.info.states |= accessibility::AccessibleState::focused;
  }
  entry.info.actions = accessibility::AccessibleAction::click |
                       accessibility::AccessibleAction::focus;
  if (row->has_latch()) {
    entry.info.states |= row->is_expanded_
                             ? accessibility::AccessibleState::expanded
                             : accessibility::AccessibleState::collapsed;
    entry.info.actions |= row->is_expanded_
                              ? accessibility::AccessibleAction::collapse
                              : accessibility::AccessibleAction::expand;
  }
  entry.frame = row_view_->convert_to_parent(
      gfx::Rect{0, shown.top, width, shown.top + shown.height});
  return entry;
}

std::expected<void, Error> ColumnListView::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& /* data*/) {
  std::vector<Column*> columns;
  for (const std::unique_ptr<Column>& column : columns_) {
    if (column->visible_) {
      columns.push_back(column.get());
    }
  }
  const auto per_row = static_cast<std::int32_t>(columns.size()) + 1;
  if (index < 0) {
    return failure(ErrorCode::not_found, "no such item");
  }

  // the titles' row and its column headers
  if (index < per_row) {
    if (index == 0 || action != accessibility::AccessibleAction::click ||
        !sorting_enabled_) {
      return failure(ErrorCode::not_supported,
                     "the item does not take this action");
    }
    title_clicked(columns[static_cast<std::size_t>(index - 1)], {});
    return {};
  }

  // a row or one of its cells
  const std::vector<VisibleRow>& rows = visible_rows();
  const auto shown = static_cast<std::size_t>((index - per_row) / per_row);
  if (shown >= rows.size()) {
    return failure(ErrorCode::not_found, "no such item");
  }
  Row* row = rows[shown].row;
  switch (action) {
    case accessibility::AccessibleAction::click:
      click_row(row, {});
      return {};
    case accessibility::AccessibleAction::focus:
      make_focus(true);
      set_focus_row(row);
      return {};
    case accessibility::AccessibleAction::expand:
    case accessibility::AccessibleAction::collapse:
      if (!row->has_latch()) {
        return failure(ErrorCode::not_supported, "the row has no subrows");
      }
      expand_or_collapse(row,
                         action == accessibility::AccessibleAction::expand);
      return {};
    default:
      return failure(ErrorCode::not_supported,
                     "the item does not take this action");
  }
}

}  // namespace ngui::widgets
