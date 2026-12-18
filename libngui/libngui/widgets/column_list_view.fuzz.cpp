/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/window.hpp>

namespace {

// A row of 0 to 15.5 pixels with its key as field 0 and, for some keys,
// as field 1.
std::unique_ptr<ngui::widgets::Row> make_row(std::uint8_t key) {
  auto row =
      std::make_unique<ngui::widgets::Row>(static_cast<float>(key % 32) / 2.0F);
  (void)row->set_field(std::make_unique<ngui::widgets::StringField>(
                           std::string(1, char('a' + (key % 26)))),
                       0);
  if ((key & 0x40) != 0) {
    (void)row->set_field(
        std::make_unique<ngui::widgets::StringField>(std::to_string(key / 8)),
        1);
  }
  return row;
}

struct Shown {
  ngui::widgets::Row* row;
  ngui::widgets::Row* parent;
  bool visible;
};

// All rows depth first, with their parents and whether they are shown.
void collect(const ngui::widgets::ColumnListView& list,
             ngui::widgets::Row* parent, bool visible,
             std::vector<Shown>* rows) {
  for (std::int32_t i = 0; i < list.count_rows(parent); i++) {
    ngui::widgets::Row* row = list.row_at(i, parent);
    rows->push_back({row, parent, visible});
    collect(list, row, visible && row->is_expanded(), rows);
  }
}

// Swaps two rows, each under its own parent.
void swap_rows(ngui::widgets::ColumnListView& list, ngui::widgets::Row* some,
               ngui::widgets::Row* other) {
  if (some != nullptr && other != nullptr) {
    ngui::widgets::Row* some_parent = nullptr;
    ngui::widgets::Row* other_parent = nullptr;
    (void)list.find_parent(some, &some_parent, nullptr);
    (void)list.find_parent(other, &other_parent, nullptr);
    (void)list.swap_rows(list.index_of(some), list.index_of(other), some_parent,
                         other_parent);
  }
}

// Saves and loads the state, fits, hides or moves the columns or sets the
// latch width, as the operation byte says.
void change_columns(ngui::widgets::ColumnListView& list, std::uint8_t op,
                    std::uint8_t arg) {
  if ((op & 0x40) != 0) {
    ngui::Message state;
    list.save_state(&state);
    list.move_column(list.column_at(0), 1);
    list.load_state(state);
  } else if ((op & 0x80) != 0) {
    if ((arg & 1) != 0) {
      list.resize_all_columns_to_preferred();
    } else {
      list.resize_column_to_preferred(arg % 3);
    }
  } else if ((op & 0x10) != 0) {
    list.set_column_visible(arg % 2, !list.is_column_visible(arg % 2));
  } else if ((op & 0x20) != 0) {
    list.move_column(list.column_at(arg % 2), (arg / 2) % 3);
  } else {
    list.set_latch_width(static_cast<float>(arg % 24));
  }
}

// Applies the operation op with its argument arg to the list; some and
// other are rows of the list or null.
void apply(ngui::widgets::ColumnListView& list, std::uint8_t op,
           std::uint8_t arg, ngui::widgets::Row* some,
           ngui::widgets::Row* other) {
  switch (op % 16) {
    case 0:
      (void)list.add_row(make_row(arg));
      break;
    case 1:
      (void)list.add_row(make_row(arg), static_cast<std::int32_t>(op / 16) - 1,
                         (op & 0x80) != 0 ? other : nullptr);
      break;
    case 2:
      (void)list.remove_row(some);
      break;
    case 3:
      list.expand_or_collapse(some, (arg & 1) == 0);
      break;
    case 4:
      list.add_to_selection(some);
      break;
    case 5:
      if ((op & 0x10) != 0) {
        list.deselect_all();
      } else {
        list.deselect(some);
      }
      break;
    case 6:
      swap_rows(list, some, other);
      break;
    case 7:
      if (some != nullptr) {
        (void)some->set_field(std::make_unique<ngui::widgets::StringField>(
                                  std::string(1, char('a' + (arg % 7)))),
                              (op & 0x10) != 0 ? 1 : 0);
        list.update_row(some);
      }
      break;
    case 8:
      list.set_sort_column(list.column_at(arg % 2), (op & 0x10) != 0,
                           (arg & 2) != 0);
      break;
    case 9:
      if ((op & 0x10) != 0) {
        list.clear_sort_columns();
      } else {
        list.set_sorting_enabled(!list.sorting_enabled());
      }
      break;
    case 10: {
      const auto keys = std::to_array<char>(
          {ngui::keys::up_arrow, ngui::keys::down_arrow, ngui::keys::left_arrow,
           ngui::keys::right_arrow, ngui::keys::home, ngui::keys::end,
           ngui::keys::page_up, ngui::keys::page_down, ngui::keys::space});
      list.key_down(std::string(1, keys.at(arg % keys.size())));
      break;
    }
    case 11:
      list.set_focus_row(some, (op & 0x10) != 0);
      break;
    case 12:
      list.set_selection_mode(
          (arg & 1) != 0 ? ngui::widgets::ListViewType::single_selection
                         : ngui::widgets::ListViewType::multiple_selection);
      break;
    case 13: {
      const std::vector<ngui::widgets::Row*> rows = {some, other};
      (void)list.remove_rows(rows);
      break;
    }
    case 14:
      change_columns(list, op, arg);
      break;
    case 15:
      if (arg == 0) {
        list.clear();
      } else {
        list.scroll_to(some);
      }
      break;
    default:
      break;
  }
}

// Checks that the rows lie where the tree says and returns the shown rows
// that are selected, in order.
std::vector<ngui::widgets::Row*> check_rows(
    const ngui::widgets::ColumnListView& list, const std::vector<Shown>& rows) {
  std::vector<ngui::widgets::Row*> selected;
  float top = 0;
  for (const Shown& shown : rows) {
    ngui::gfx::Rect rect{};
    LIBNGUI_FUZZ_CHECK(list.get_row_rect(shown.row, &rect) == shown.visible);
    ngui::widgets::Row* parent = nullptr;
    const bool has_parent = list.find_parent(shown.row, &parent, nullptr);
    LIBNGUI_FUZZ_CHECK(has_parent == (shown.parent != nullptr));
    LIBNGUI_FUZZ_CHECK(parent == shown.parent);
    LIBNGUI_FUZZ_CHECK(list.row_at(list.index_of(shown.row), shown.parent) ==
                       shown.row);
    if (!shown.visible) {
      LIBNGUI_FUZZ_CHECK(!shown.row->is_selected());
      LIBNGUI_FUZZ_CHECK(list.focus_row() != shown.row);
      continue;
    }
    LIBNGUI_FUZZ_CHECK(rect.y0 == top);
    if (shown.row->height() > 0) {
      LIBNGUI_FUZZ_CHECK(list.row_at(ngui::gfx::Point{1, top}) == shown.row);
    }
    top += shown.row->height();
    if (shown.row->is_selected()) {
      selected.push_back(shown.row);
    }
  }
  return selected;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(ColumnListView) {
  // What is tested: A column list view of 200 × 120 with two string
  // columns in a window, changed by arbitrary bytes taken in pairs: an
  // operation and its argument, which adds rows (at the end, anywhere,
  // under another row), removes one or several, expands, collapses,
  // selects, deselects, swaps rows, changes and updates a field, sorts by
  // either column, clears the sort columns, toggles sorting, presses the
  // keys, sets the focus row, switches the selection mode, hides and
  // moves columns, saves and loads the state, fits the columns to their
  // fields, sets the latch width and clears the list; rows of 0 to
  // 15.5 pixels, some without the second field.
  // Success criteria: No crash, leak or sanitizer report; after every
  // operation each row of the tree is shown exactly when all its parents
  // are expanded, the shown rows lie one below the other from 0 and are
  // found there by row_at(); find_parent() and index_of() agree with the
  // tree; only shown rows are selected, current_selection() lists exactly
  // them in order, at most one in a single selection list; the focus row
  // is shown or none.
  // Why it matters: The list owns a tree of rows and keeps pointers into
  // it (focus, anchor, the pressed latch); when they drift, rows are
  // lost, drawn wrongly or used after they were freed.
  //
  // Given
  ngui::Window window({0, 0, 300, 200}, "fuzz");
  auto& list = dynamic_cast<ngui::widgets::ColumnListView&>(
      *window.add_child(std::make_unique<ngui::widgets::ColumnListView>(
          ngui::gfx::Rect{0, 0, 200, 120}, "list", ngui::follow_left_top,
          ngui::ViewFlags{})));
  list.add_column(
      std::make_unique<ngui::widgets::StringColumn>("A", 60.0F, 10.0F, 200.0F),
      0);
  list.add_column(
      std::make_unique<ngui::widgets::StringColumn>("B", 60.0F, 10.0F, 200.0F),
      1);

  for (std::size_t i = 0; i + 1 < data.size(); i += 2) {
    const std::uint8_t op = data[i];
    const std::uint8_t arg = data[i + 1];
    std::vector<Shown> before;
    collect(list, nullptr, true, &before);
    ngui::widgets::Row* some =
        before.empty() ? nullptr : before[arg % before.size()].row;
    ngui::widgets::Row* other =
        before.empty() ? nullptr
                       : before[(op / 16U + arg / 16U) % before.size()].row;

    // When
    apply(list, op, arg, some, other);

    // Then
    std::vector<Shown> rows;
    collect(list, nullptr, true, &rows);
    const std::vector<ngui::widgets::Row*> selected = check_rows(list, rows);

    std::vector<ngui::widgets::Row*> reported;
    for (ngui::widgets::Row* row = list.current_selection();
         row != nullptr && reported.size() <= rows.size();
         row = list.current_selection(row)) {
      reported.push_back(row);
    }
    LIBNGUI_FUZZ_CHECK(reported == selected);
    if (list.selection_mode() ==
        ngui::widgets::ListViewType::single_selection) {
      LIBNGUI_FUZZ_CHECK(selected.size() <= 1);
    }
  }
}
