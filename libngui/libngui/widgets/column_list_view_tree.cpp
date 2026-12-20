/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of ColumnListView that handles the tree of rows: Row, the view hooks
// and the key navigation, the cache of visible rows, sorting, attaching and
// taking rows, the selection, focus moves and clicks on titles. The other parts
// are in column_list_view.cpp and the other column_list_view_*.cpp files.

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

Row::Row() : height_(details::plain_row_height()) {}

Row::Row(float height) : height_(details::non_negative(height)) {}

Row::~Row() {
  // The subrows are taken apart here, level by level: left to the members'
  // destructors, each level of the tree would be a level of the stack, and
  // deep trees must not exhaust it.
  std::vector<std::unique_ptr<Row>> pending = std::move(children_);
  while (!pending.empty()) {
    const std::unique_ptr<Row> row = std::move(pending.back());
    pending.pop_back();
    std::ranges::move(row->children_, std::back_inserter(pending));
    row->children_.clear();
  }
}

bool Row::has_latch() const { return !children_.empty(); }

std::int32_t Row::count_fields() const {
  return static_cast<std::int32_t>(fields_.size());
}

Field* Row::get_field(std::int32_t logical_field_index) {
  if (logical_field_index < 0 || logical_field_index >= count_fields()) {
    return nullptr;
  }
  return fields_[static_cast<std::size_t>(logical_field_index)].get();
}

const Field* Row::get_field(std::int32_t logical_field_index) const {
  if (logical_field_index < 0 || logical_field_index >= count_fields()) {
    return nullptr;
  }
  return fields_[static_cast<std::size_t>(logical_field_index)].get();
}

std::unique_ptr<Field> Row::set_field(std::unique_ptr<Field> field,
                                      std::int32_t logical_field_index) {
  if (logical_field_index < 0) {
    return nullptr;
  }

  const auto index = static_cast<std::size_t>(logical_field_index);
  if (index >= fields_.size()) {
    fields_.resize(index + 1);
  }
  // NewGUI: the old field goes back to the caller (ADR-138; Haiku deleted it)
  std::unique_ptr<Field> old = std::exchange(fields_[index], std::move(field));
  invalidate();
  return old;
}

float Row::height() const { return height_; }

bool Row::is_expanded() const { return is_expanded_; }

bool Row::is_selected() const { return is_selected_; }

void Row::invalidate() {
  if (list_ != nullptr) {
    list_->invalidate_row(this);
  }
}

void ColumnListView::refresh() {
  if (sorting()) {
    sort_all();
  } else {
    rows_changed();
  }
}

void ColumnListView::make_focus(bool focus) {
  if (is_focus() == focus) {
    return;
  }

  View::make_focus(focus);
  invalidate();
  row_view_->invalidate();
}

void ColumnListView::draw(look::DrawContext& context) {
  if (border_style_ == BorderStyle::none) {
    return;
  }

  look::ControlStateFlags flags;
  if (is_focus() && window() != nullptr && window()->is_active()) {
    flags |= look::ControlState::focused;
  }

  gfx::Rect rect = bounds();
  const gfx::Rect vertical = vertical_scroll_bar_->frame();
  const gfx::Rect horizontal = horizontal_scroll_bar_ != nullptr
                                   ? horizontal_scroll_bar_->frame()
                                   : gfx::Rect{0, 0, 0, 0};
  look().draw_scroll_view_frame(
      context, rect, vertical, horizontal,
      context.palette.get(look::ColorRole::panel_background), border_style_,
      flags);
}

void ColumnListView::attached_to_window() {
  View::attached_to_window();
  if (!messenger().is_valid()) {
    set_target(Messenger(window()));
  }
  // the window's look may make the rows higher
  visible_rows_valid_ = false;
  layout_children();
}

void ColumnListView::all_attached() {
  View::all_attached();
  // NewGUI: the bars ask the window's look whether they lie over the rows
  // (18.15), so after they are attached
  layout_children();
}

void ColumnListView::message_received(Message* message) {
  // NewGUI: the new look may lay the bars over the rows (18.15) and make
  // the rows higher
  if (message->what == msg_look_changed) {
    visible_rows_valid_ = false;
    layout_children();
  }
  View::message_received(message);
}

void ColumnListView::window_activated(bool active) {
  View::window_activated(active);
  invalidate();
  row_view_->invalidate();
}

void ColumnListView::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);
  layout_children();
}

void ColumnListView::key_down(std::string_view bytes) {
  if (bytes.empty()) {
    View::key_down(bytes);
    return;
  }

  const ModifierFlags modifiers = this->modifiers();
  const std::vector<VisibleRow>& rows = visible_rows();
  const auto last = static_cast<std::int32_t>(rows.size()) - 1;
  const std::int32_t focus = visible_index_of(focus_row_);

  switch (bytes[0]) {
    case keys::up_arrow:
      move_focus(focus < 0 ? 0 : focus - 1, modifiers);
      break;

    case keys::down_arrow:
      move_focus(focus < 0 ? 0 : focus + 1, modifiers);
      break;

    case keys::page_up:
    case keys::page_down:
      move_focus_by_page(bytes[0] == keys::page_up, rows, focus, modifiers);
      break;

    case keys::home:
      move_focus(0, modifiers);
      break;

    case keys::end:
      move_focus(last, modifiers);
      break;

    case keys::left_arrow:
      on_left_arrow(modifiers);
      break;

    case keys::right_arrow:
      on_right_arrow(focus, modifiers);
      break;

    case keys::space:
      toggle_focus_selection();
      break;

    case keys::enter:
      if (next_selected() != nullptr) {
        item_invoked();
      }
      break;

    default:
      View::key_down(bytes);
      break;
  }
}

// Page Up (\a up) and Page Down: moves the focus a page of \a rows from
// \a focus.
void ColumnListView::move_focus_by_page(bool up,
                                        const std::vector<VisibleRow>& rows,
                                        std::int32_t focus,
                                        ModifierFlags modifiers) {
  if (rows.empty()) {
    return;
  }
  const auto last = static_cast<std::int32_t>(rows.size()) - 1;
  const float page = row_view_->bounds().height();
  const float from = focus < 0 ? 0 : rows[static_cast<std::size_t>(focus)].top;
  const float y = up ? from - page : from + page;
  const VisibleRow* target = visible_row_at(y);
  std::int32_t index = y < 0 ? 0 : last;
  if (target != nullptr) {
    index = visible_index_of(target->row);
  }
  move_focus(index, modifiers);
}

// The left arrow: collapses the focus row, else moves the focus to its
// parent.
void ColumnListView::on_left_arrow(ModifierFlags modifiers) {
  if (focus_row_ == nullptr) {
    return;
  }
  if (focus_row_->has_latch() && focus_row_->is_expanded_) {
    expand_or_collapse(focus_row_, false);
  } else if (focus_row_->parent_ != nullptr) {
    move_focus(visible_index_of(focus_row_->parent_), modifiers);
  }
}

// The right arrow: expands the focus row, else moves the focus to its first
// child.
void ColumnListView::on_right_arrow(std::int32_t focus,
                                    ModifierFlags modifiers) {
  if (focus_row_ == nullptr || !focus_row_->has_latch()) {
    return;
  }
  if (!focus_row_->is_expanded_) {
    expand_or_collapse(focus_row_, true);
  } else {
    move_focus(focus + 1, modifiers);
  }
}

// Space: toggles the focus row's selection (selects it alone in a single
// selection list).
void ColumnListView::toggle_focus_selection() {
  if (focus_row_ == nullptr) {
    return;
  }
  anchor_row_ = focus_row_;
  if (selection_mode_ == ListViewType::multiple_selection) {
    focus_row_->is_selected_ = !focus_row_->is_selected_;
    notify_selection();
  } else if (select_only(focus_row_)) {
    notify_selection();
  }
}

void ColumnListView::rows_changed() {
  visible_rows_valid_ = false;
  fix_scroll_bars();
  title_view_->invalidate();
  row_view_->invalidate();
}

const std::vector<ColumnListView::VisibleRow>& ColumnListView::visible_rows()
    const {
  if (visible_rows_valid_) {
    return visible_rows_;
  }

  visible_rows_.clear();
  float top = 0;

  // depth first, without recursion: deep trees must not exhaust the stack
  struct Level {
    const std::vector<std::unique_ptr<Row>>* rows;
    std::size_t next;
  };
  std::vector<Level> stack = {{.rows = &rows_, .next = 0}};
  while (!stack.empty()) {
    Level& level = stack.back();
    if (level.next >= level.rows->size()) {
      stack.pop_back();
      continue;
    }

    Row* row = (*level.rows)[level.next++].get();
    // NewGUI (18.17): as high as the look makes the row
    const float height = look().list_row_height(row->height_);
    visible_rows_.push_back(
        {row, top, static_cast<std::int32_t>(stack.size()) - 1, height});
    top += height;
    if (row->is_expanded_ && !row->children_.empty()) {
      stack.push_back({&row->children_, 0});
    }
  }

  visible_rows_valid_ = true;
  return visible_rows_;
}

std::int32_t ColumnListView::visible_index_of(const Row* row) const {
  if (row == nullptr || row->list_ != this) {
    return -1;
  }

  const std::vector<VisibleRow>& rows = visible_rows();
  for (std::size_t i = 0; i < rows.size(); i++) {
    if (rows[i].row == row) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

const ColumnListView::VisibleRow* ColumnListView::visible_row_at(
    float y) const {
  const std::vector<VisibleRow>& rows = visible_rows();
  const auto after = std::ranges::upper_bound(rows, y, {}, &VisibleRow::top);
  if (after == rows.begin()) {
    return nullptr;
  }

  const VisibleRow& row = *std::prev(after);
  if (y >= row.top + row.height) {
    return nullptr;
  }
  return &row;
}

std::vector<std::unique_ptr<Row>>* ColumnListView::siblings(Row* parent) {
  return parent != nullptr ? &parent->children_ : &rows_;
}

const std::vector<std::unique_ptr<Row>>* ColumnListView::siblings(
    const Row* parent) const {
  return parent != nullptr ? &parent->children_ : &rows_;
}

bool ColumnListView::owns(const Row* row) const {
  return row != nullptr && row->list_ == this;
}

bool ColumnListView::sorting() const {
  return sorting_enabled_ && !sort_columns_.empty();
}

bool ColumnListView::row_less(const Row* a, const Row* b) const {
  for (Column* column : sort_columns_) {
    const Field* first = a->get_field(column->field_id_);
    const Field* second = b->get_field(column->field_id_);
    if (first != nullptr && !column->accepts_field(first)) {
      first = nullptr;
    }
    if (second != nullptr && !column->accepts_field(second)) {
      second = nullptr;
    }

    // missing fields last, in both directions
    if (first == nullptr || second == nullptr) {
      if (first == second) {
        continue;
      }
      return second == nullptr;
    }

    int order = column->compare_fields(first, second);
    if (!column->sort_ascending_) {
      order = -order;
    }
    if (order != 0) {
      return order < 0;
    }
  }
  return false;
}

void ColumnListView::sort_rows(std::vector<std::unique_ptr<Row>>& rows) {
  if (!sorting()) {
    return;
  }

  std::vector<std::vector<std::unique_ptr<Row>>*> pending = {&rows};
  while (!pending.empty()) {
    std::vector<std::unique_ptr<Row>>* list = pending.back();
    pending.pop_back();
    std::ranges::stable_sort(*list, [this](const std::unique_ptr<Row>& a,
                                           const std::unique_ptr<Row>& b) {
      return row_less(a.get(), b.get());
    });
    for (std::unique_ptr<Row>& row : *list) {
      if (!row->children_.empty()) {
        pending.push_back(&row->children_);
      }
    }
  }
}

void ColumnListView::sort_all() {
  sort_rows(rows_);
  rows_changed();
}

std::int32_t ColumnListView::insert_index(
    const std::vector<std::unique_ptr<Row>>& rows, const Row* row,
    std::int32_t index) const {
  if (sorting()) {
    const auto after = std::ranges::upper_bound(
        rows, row,
        [this](const Row* value, const Row* each) {
          return row_less(value, each);
        },
        [](const std::unique_ptr<Row>& each) -> const Row* {
          return each.get();
        });
    return static_cast<std::int32_t>(std::distance(rows.begin(), after));
  }

  const auto count = static_cast<std::int32_t>(rows.size());
  return index < 0 || index > count ? count : index;
}

void ColumnListView::attach(Row* row, Row* parent) {
  row->parent_ = parent;
  std::vector<Row*> pending = {row};
  while (!pending.empty()) {
    Row* current = pending.back();
    pending.pop_back();
    current->list_ = this;
    current->is_selected_ = false;
    for (std::unique_ptr<Row>& child : current->children_) {
      child->parent_ = current;
      pending.push_back(child.get());
    }
  }
}

std::unique_ptr<Row> ColumnListView::take_row(Row* row,
                                              bool* selection_changed) {
  if (row == nullptr || !owns(row)) {
    return nullptr;
  }

  const std::int32_t visible_index = visible_index_of(row);
  if (deselect_subtree(row, true)) {
    *selection_changed = true;
  }
  const bool focus_inside =
      focus_row_ != nullptr &&
      details::is_in_subtree(focus_row_, row, &Row::parent_);
  if (anchor_row_ != nullptr &&
      details::is_in_subtree(anchor_row_, row, &Row::parent_)) {
    anchor_row_ = nullptr;
  }

  std::vector<std::unique_ptr<Row>>& siblings = *this->siblings(row->parent_);
  const auto found = std::ranges::find_if(
      siblings,
      [row](const std::unique_ptr<Row>& each) { return each.get() == row; });
  std::unique_ptr<Row> removed = std::move(*found);
  siblings.erase(found);
  forget_subtree(row);
  row->parent_ = nullptr;
  visible_rows_valid_ = false;

  if (focus_inside) {
    focus_row_ = nullptr;
    fix_focus_after_hiding(visible_index);
  }
  return removed;
}

bool ColumnListView::deselect_hidden() {
  const std::vector<VisibleRow>& rows = visible_rows();
  std::unordered_set<const Row*> visible;
  for (const VisibleRow& row : rows) {
    visible.insert(row.row);
  }

  bool changed = false;
  std::vector<Row*> pending;
  pending.reserve(rows_.size());
  for (std::unique_ptr<Row> const& row : rows_) {
    pending.push_back(row.get());
  }
  while (!pending.empty()) {
    Row* row = pending.back();
    pending.pop_back();
    if (row->is_selected_ && !visible.contains(row)) {
      row->is_selected_ = false;
      changed = true;
    }
    for (std::unique_ptr<Row> const& child : row->children_) {
      pending.push_back(child.get());
    }
  }

  if (focus_row_ != nullptr && !visible.contains(focus_row_)) {
    focus_row_ = nullptr;
  }
  if (anchor_row_ != nullptr && !visible.contains(anchor_row_)) {
    anchor_row_ = nullptr;
  }
  return changed;
}

bool ColumnListView::deselect_subtree(Row* row, bool include_self) {
  bool changed = false;
  std::vector<Row*> pending;
  if (include_self) {
    pending.push_back(row);
  } else {
    for (std::unique_ptr<Row> const& child : row->children_) {
      pending.push_back(child.get());
    }
  }

  while (!pending.empty()) {
    Row* current = pending.back();
    pending.pop_back();
    if (current->is_selected_) {
      current->is_selected_ = false;
      changed = true;
    }
    for (std::unique_ptr<Row> const& child : current->children_) {
      pending.push_back(child.get());
    }
  }
  return changed;
}

void ColumnListView::forget_subtree(Row* row) {
  std::vector<Row*> pending = {row};
  while (!pending.empty()) {
    Row* current = pending.back();
    pending.pop_back();
    row_view_->forget_row(current);
    current->list_ = nullptr;
    for (std::unique_ptr<Row> const& child : current->children_) {
      pending.push_back(child.get());
    }
  }
}

void ColumnListView::fix_focus_after_hiding(std::int32_t visible_index) {
  const std::vector<VisibleRow>& rows = visible_rows();
  if (rows.empty() || visible_index < 0) {
    focus_row_ = nullptr;
    return;
  }

  const auto index =
      std::min(static_cast<std::size_t>(visible_index), rows.size() - 1);
  focus_row_ = rows[index].row;
}

bool ColumnListView::select_only(Row* row) {
  bool changed = false;
  for (const VisibleRow& shown : visible_rows()) {
    const bool selected = row != nullptr && shown.row == row;
    if (shown.row->is_selected_ != selected) {
      shown.row->is_selected_ = selected;
      changed = true;
    }
  }
  return changed;
}

bool ColumnListView::select_range(Row* from, Row* to, bool extend) {
  const std::int32_t first = visible_index_of(from);
  const std::int32_t second = visible_index_of(to);
  if (first < 0 || second < 0) {
    return false;
  }

  const std::int32_t low = std::min(first, second);
  const std::int32_t high = std::max(first, second);
  const std::vector<VisibleRow>& rows = visible_rows();
  bool changed = false;
  for (std::size_t i = 0; i < rows.size(); i++) {
    const auto index = static_cast<std::int32_t>(i);
    const bool inside = index >= low && index <= high;
    if (!inside && extend) {
      continue;
    }
    if (rows[i].row->is_selected_ != inside) {
      rows[i].row->is_selected_ = inside;
      changed = true;
    }
  }
  return changed;
}

void ColumnListView::notify_selection() {
  row_view_->invalidate();
  // NewGUI: the hook is a hook only and the message is sent after it, as
  // in ListView (ADR-140); the hook sent it, so an override that did not call
  // the base dropped it
  selection_changed();
  if (selection_message_ != nullptr) {
    (void)invoke(selection_message_.get());
  }
}

void ColumnListView::click_row(Row* row, ModifierFlags modifiers) {
  const bool multiple = selection_mode_ == ListViewType::multiple_selection;
  bool changed = false;
  if (multiple && modifiers.has(Modifier::shift) &&
      visible_index_of(anchor_row_) >= 0) {
    changed = select_range(anchor_row_, row, modifiers.has(Modifier::command));
  } else if (multiple && modifiers.has(Modifier::command)) {
    row->is_selected_ = !row->is_selected_;
    changed = true;
    anchor_row_ = row;
  } else {
    changed = select_only(row);
    anchor_row_ = row;
  }

  focus_row_ = row;
  row_view_->invalidate();
  if (changed) {
    notify_selection();
  }
}

void ColumnListView::move_focus(std::int32_t visible_index,
                                ModifierFlags modifiers) {
  const std::vector<VisibleRow>& rows = visible_rows();
  if (rows.empty()) {
    return;
  }

  const auto index = static_cast<std::size_t>(
      std::clamp(visible_index, 0, static_cast<std::int32_t>(rows.size()) - 1));
  Row* row = rows[index].row;

  bool changed = false;
  if (modifiers.has(Modifier::control)) {
    // only the focus moves (the window keeps keys with Command)
  } else if (selection_mode_ == ListViewType::multiple_selection &&
             modifiers.has(Modifier::shift)) {
    if (visible_index_of(anchor_row_) < 0) {
      anchor_row_ = focus_row_ != nullptr ? focus_row_ : row;
    }
    changed = select_range(anchor_row_, row, false);
  } else {
    changed = select_only(row);
    anchor_row_ = row;
  }

  focus_row_ = row;
  scroll_to(row);
  row_view_->invalidate();
  if (changed) {
    notify_selection();
  }
}

void ColumnListView::title_clicked(Column* column, ModifierFlags modifiers) {
  if (!sorting_enabled_ || column == nullptr) {
    return;
  }

  const bool sorted =
      std::ranges::find(sort_columns_, column) != sort_columns_.end();
  if (modifiers.has(Modifier::shift)) {
    set_sort_column(column, true, sorted ? !column->sort_ascending_ : true);
  } else if (sort_columns_.size() == 1 && sorted) {
    set_sort_column(column, true, !column->sort_ascending_);
  } else {
    set_sort_column(column, false, true);
  }
}

std::int32_t ColumnListView::index_of_column(const Column* column) const {
  for (std::size_t i = 0; i < columns_.size(); i++) {
    if (columns_[i].get() == column) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

std::int32_t ColumnListView::count_visible_columns() const {
  return static_cast<std::int32_t>(std::count_if(
      columns_.begin(), columns_.end(),
      [](const std::unique_ptr<Column>& column) { return column->visible_; }));
}

ModifierFlags ColumnListView::modifiers() const {
  // Haiku's modifiers(): those of the event being handled
  const Message* current =
      window() != nullptr ? window()->current_message() : nullptr;
  return current != nullptr ? modifiers_of(*current) : ModifierFlags{};
}

}  // namespace ngui::widgets
