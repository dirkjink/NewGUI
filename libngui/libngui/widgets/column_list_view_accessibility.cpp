/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of ColumnListView that handles the accessible tree of the list: its
// rows, titles and actions. The other parts are in column_list_view.cpp and the
// other column_list_view_*.cpp files.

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
