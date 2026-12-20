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

namespace {

// The space left of text in a field (as TitledColumn::text_margin).
constexpr float text_margin = 8.0F;

// What the titles add to a line of the plain font.
constexpr float title_extra = 6.0F;

// The rows preferred_size() makes room for.
constexpr float preferred_rows = 8.0F;

// How much darker than the background the line below a row is.
constexpr float row_divider_tint = 1.07F;

// A line of the plain font and 4 pixels, as StringItem's.
float plain_row_height() {
  const text::FontHeight height =
      text::TextSystem::get_default().height(text::FontRole::plain);
  return std::ceil(height.ascent) + std::ceil(height.descent) +
         std::ceil(height.leading) + 4;
}

// \a value where it is positive, otherwise 0: also for NaN, which a clamp
// by std::max() would let through.
float non_negative(float value) { return value > 0.0F ? value : 0.0F; }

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

// Whether row is root or lies below it.
bool is_in_subtree(const Row* row, const Row* root, Row* const Row::* parent) {
  for (const Row* current = row; current != nullptr;
       current = current->*parent) {
    if (current == root) {
      return true;
    }
  }
  return false;
}

}  // namespace

float details::column_text_baseline(const gfx::Rect& rect,
                                    const text::FontHeight& height) {
  return std::round(rect.y0 +
                    ((rect.height() - height.ascent - height.descent) / 2) +
                    height.ascent);
}

Field::Field() = default;

Field::~Field() = default;

Row::Row() : height_(plain_row_height()) {}

Row::Row(float height) : height_(non_negative(height)) {}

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

Column::Column(float width, float min_width, float max_width,
               layout::HorizontalAlignment alignment)
    : min_width_(non_negative(min_width)),
      max_width_(std::max(non_negative(max_width), min_width_)),
      alignment_(alignment) {
  width_ = std::clamp(non_negative(width), min_width_, max_width_);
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
                         gfx::Point /* point*/, std::int32_t /* buttons*/,
                         MouseTransit /* transit*/) {}

void Column::mouse_down(ColumnListView* /* parent*/, Row* /* row*/,
                        Field* /* field*/, gfx::Rect /* field_rect*/,
                        gfx::Point /* point*/, std::int32_t /* buttons*/) {}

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
        is_in_subtree(focus_row_, row, &Row::parent_)) {
      focus_row_ = row;
    }
    if (anchor_row_ != nullptr && anchor_row_ != row &&
        is_in_subtree(anchor_row_, row, &Row::parent_)) {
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
  if (is_in_subtree(parent2, first.get(), &Row::parent_) ||
      is_in_subtree(parent1, second.get(), &Row::parent_)) {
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
  return {rect.x0 + text_margin, details::column_text_baseline(rect, height)};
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
      {(2 * border) + latch_width_ + scroll_bar + status + (2 * text_margin),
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

void ColumnListView::rows_changed() {
  visible_rows_valid_ = false;
  fix_scroll_bars();
  title_view_->invalidate();
  row_view_->invalidate();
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
  horizontal_scroll_bar_->set_steps(text_margin, bounds.width());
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
  return look().list_row_height(plain_row_height());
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
      focus_row_ != nullptr && is_in_subtree(focus_row_, row, &Row::parent_);
  if (anchor_row_ != nullptr &&
      is_in_subtree(anchor_row_, row, &Row::parent_)) {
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
  return ModifierFlags::from_raw(static_cast<std::uint32_t>(
      current != nullptr ? current->get_int32("modifiers", 0) : 0));
}

}  // namespace ngui::widgets
