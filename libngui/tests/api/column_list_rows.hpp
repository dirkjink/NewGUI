/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of ColumnListView share: the messages of their windows,
// the heights of rows and titles with the fixed text system, rows made of
// strings and their names, a list with its window, and a list that
// counts what it is told.

#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::test {

inline constexpr std::uint32_t msg_ask = four_char_code("ASK ");

inline constexpr std::uint32_t msg_selected = four_char_code("sel ");

inline constexpr std::uint32_t msg_invoked = four_char_code("inv ");

// With the fixed text system: rows of 13 + 4 pixels, titles of 13 + 6.
inline constexpr float row_height = 17;

inline constexpr float titles_height = 19;

// A row with the strings of fields 0, 1 ...
inline std::unique_ptr<widgets::Row> make_row(
    std::initializer_list<std::string_view> strings) {
  auto row = std::make_unique<widgets::Row>();
  std::int32_t index = 0;
  for (const std::string_view string : strings) {
    (void)row->set_field(std::make_unique<widgets::StringField>(string),
                         index++);
  }
  return row;
}

inline std::string name_of(const widgets::Row* row, std::int32_t field = 0) {
  if (row == nullptr) {
    return "-";
  }
  const auto* string =
      dynamic_cast<const widgets::StringField*>(row->get_field(field));
  return string != nullptr ? string->string() : "?";
}

// The names of the top level rows (and with \a parent its subrows).
inline std::vector<std::string> names(const widgets::ColumnListView& list,
                                      widgets::Row* parent = nullptr) {
  std::vector<std::string> names;
  names.reserve(static_cast<std::size_t>(list.count_rows(parent)));
  for (std::int32_t i = 0; i < list.count_rows(parent); i++) {
    names.push_back(name_of(list.row_at(i, parent)));
  }
  return names;
}

inline std::string selected_names(const widgets::ColumnListView& list) {
  std::string names;
  for (widgets::Row* row = list.next_selected(); row != nullptr;
       row = list.next_selected(row)) {
    names += (names.empty() ? "" : ",") + name_of(row);
  }
  return names;
}

// A list of 300 × 200 with the columns "Name" (100 pixels, field 0) and
// "Size" (60 pixels, field 1), in a window of 400 × 300.
class ListFixture {
 public:
  ListFixture() : window_({0, 0, 400, 300}, "columns") {
    text::TextSystem::set_default(&text_);
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
        ViewFlag::navigable);
    list_ = dynamic_cast<widgets::ColumnListView*>(
        window_.add_child(std::move(list)));
    auto name =
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F);
    name_ = name.get();
    list_->add_column(std::move(name), 0);
    auto size =
        std::make_unique<widgets::StringColumn>("Size", 60.0F, 20.0F, 400.0F);
    size_ = size.get();
    list_->add_column(std::move(size), 1);
  }

  ~ListFixture() { text::TextSystem::set_default(nullptr); }
  ListFixture(const ListFixture&) = delete;
  ListFixture& operator=(const ListFixture&) = delete;
  ListFixture(ListFixture&&) = delete;
  ListFixture& operator=(ListFixture&&) = delete;

  widgets::ColumnListView& list() { return *list_; }

  widgets::Column* name() const { return name_; }

  widgets::Column* size() const { return size_; }

 private:
  test::FixedTextSystem text_;
  Window window_;
  widgets::ColumnListView* list_ = nullptr;
  widgets::Column* name_ = nullptr;
  widgets::Column* size_ = nullptr;
};

// A ColumnListView that counts selection_changed().
class CountingList : public widgets::ColumnListView {
 public:
  CountingList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                follow_left_top, ViewFlags{}) {}

  void selection_changed() override {
    changes_++;
    widgets::ColumnListView::selection_changed();
  }

  int changes() const { return changes_; }

 private:
  int changes_ = 0;
};

// \a view recorded anew, as a dump.
inline std::string recorded(View& view) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  view.invalidate();
  return gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

}  // namespace ngui::test
