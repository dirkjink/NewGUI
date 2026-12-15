/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_types.hpp>

#include <array>
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;

TEST(ColumnTypesTest, SizesAreWrittenInBinaryUnits) {
  // What is tested: SizeColumn::format_size() of 0, 1023, 1536, 5 MiB,
  // 3 GiB + 512 MiB and 3 PiB.
  // Success criteria: Below 1024 the bytes as a whole number with
  // "bytes"; above it the value in the largest unit up to TiB with two
  // decimals as the user's locale writes them (NumberFormat), and the
  // unit.
  // Why it matters: Sizes in file lists must be short and readable.
  //
  // Given
  const locale::NumberFormat number;
  const auto mi_b = static_cast<std::uint64_t>(1024 * 1024);

  // When / Then
  EXPECT_EQ(widgets::SizeColumn::format_size(0), "0 bytes");
  EXPECT_EQ(widgets::SizeColumn::format_size(1023), "1023 bytes");
  EXPECT_EQ(widgets::SizeColumn::format_size(1536),
            number.format(1.5, 2) + " KiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(5 * mi_b),
            number.format(5.0, 2) + " MiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(3584 * mi_b),
            number.format(3.5, 2) + " GiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(3 * mi_b * mi_b * 1024),
            number.format(3072.0, 2) + " TiB");
}

TEST(ColumnTypesTest, FieldsSortAndMeasureByTheirValues) {
  // What is tested: With the fixed text system: a list with a date, a
  // size, an integer, a graph and a bitmap column and three rows; sorted
  // by each of the first three; the preferred widths of the titles and
  // of some fields; which fields each column accepts.
  // Success criteria: Dates sort by time, sizes and integers by value,
  // in both directions. A title wants its width and the margins (16), a
  // date its longest form (the long date and the time), a size and an
  // integer their text, a bitmap its width, each with the margins. A
  // column accepts only its own kind of field; the graph column takes
  // integer fields.
  // Why it matters: Each column type must order and fit its data the way
  // it shows it.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 400, 300}, "columns");
  auto& list = dynamic_cast<widgets::ColumnListView&>(
      *window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", follow_left_top, ViewFlags{})));
  auto date =
      std::make_unique<widgets::DateColumn>("Date", 100.0F, 20.0F, 400.0F);
  auto size =
      std::make_unique<widgets::SizeColumn>("Size", 100.0F, 20.0F, 400.0F);
  auto integer =
      std::make_unique<widgets::IntegerColumn>("Count", 100.0F, 20.0F, 400.0F);
  auto graph =
      std::make_unique<widgets::GraphColumn>("Done", 100.0F, 20.0F, 400.0F);
  auto bitmap =
      std::make_unique<widgets::BitmapColumn>("Icon", 100.0F, 20.0F, 400.0F);
  widgets::Column* date_column = date.get();
  widgets::Column* size_column = size.get();
  widgets::Column* integer_column = integer.get();
  widgets::Column* graph_column = graph.get();
  widgets::Column* bitmap_column = bitmap.get();
  list.add_column(std::move(date), 0);
  list.add_column(std::move(size), 1);
  list.add_column(std::move(integer), 2);
  list.add_column(std::move(graph), 2);
  list.add_column(std::move(bitmap), 3);
  auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 10},
                                            gfx::ColorSpace::rgba32);
  const auto times =
      std::to_array<std::time_t>({2'000'000'000, 1'000'000'000, 1'500'000'000});
  const auto sizes = std::to_array<std::uint64_t>({10, 30'000, 2'000});
  const auto counts = std::to_array<std::int32_t>({-5, 7, 3});
  for (std::size_t i = 0; i < 3; i++) {
    auto row = std::make_unique<widgets::Row>();
    row->set_field(std::make_unique<widgets::DateField>(times.at(i)), 0);
    row->set_field(std::make_unique<widgets::SizeField>(sizes.at(i)), 1);
    row->set_field(std::make_unique<widgets::IntegerField>(counts.at(i)), 2);
    row->set_field(std::make_unique<widgets::BitmapField>(icon), 3);
    ASSERT_TRUE(list.add_row(std::move(row)));
  }
  auto order = [&list](std::int32_t field) {
    std::vector<std::int64_t> values;
    for (std::int32_t i = 0; i < list.count_rows(); i++) {
      const widgets::Field* value = list.row_at(i)->get_field(field);
      if (const auto* time = dynamic_cast<const widgets::DateField*>(value)) {
        values.push_back(time->unix_time());
      } else if (const auto* bytes =
                     dynamic_cast<const widgets::SizeField*>(value)) {
        values.push_back(static_cast<std::int64_t>(bytes->size()));
      } else if (const auto* count =
                     dynamic_cast<const widgets::IntegerField*>(value)) {
        values.push_back(count->value());
      }
    }
    return values;
  };
  widgets::DateField date_field(times[0]);
  widgets::SizeField size_field(30'000);
  widgets::IntegerField integer_field(-1234);
  widgets::BitmapField bitmap_field(icon);
  widgets::StringField string_field("x");

  // When
  list.set_sort_column(date_column, false, true);
  const std::vector<std::int64_t> by_date = order(0);
  list.set_sort_column(size_column, false, false);
  const std::vector<std::int64_t> by_size = order(1);
  list.set_sort_column(integer_column, false, true);
  const std::vector<std::int64_t> by_count = order(2);

  // Then
  EXPECT_EQ(by_date, (std::vector<std::int64_t>{1'000'000'000, 1'500'000'000,
                                                2'000'000'000}));
  EXPECT_EQ(by_size, (std::vector<std::int64_t>{30'000, 2'000, 10}));
  EXPECT_EQ(by_count, (std::vector<std::int64_t>{-5, 3, 7}));
  EXPECT_EQ(date_column->get_preferred_width(nullptr, &list), (4 * 7) + 16);
  const std::string longest =
      locale::DateFormat().format(times[0],
                                  locale::DateFormatStyle::long_form) +
      " " +
      locale::TimeFormat().format(times[0],
                                  locale::TimeFormatStyle::short_form);
  EXPECT_EQ(date_column->get_preferred_width(&date_field, &list),
            (7 * static_cast<float>(longest.size())) + 16);
  EXPECT_EQ(size_column->get_preferred_width(&size_field, &list),
            (7 * static_cast<float>(
                     widgets::SizeColumn::format_size(30'000).size())) +
                16);
  EXPECT_EQ(
      integer_column->get_preferred_width(&integer_field, &list),
      (7 * static_cast<float>(
               locale::NumberFormat().format(std::int64_t{-1234}).size())) +
          16);
  EXPECT_EQ(bitmap_column->get_preferred_width(&bitmap_field, &list), 12 + 16);
  EXPECT_TRUE(date_column->accepts_field(&date_field));
  EXPECT_FALSE(date_column->accepts_field(&size_field));
  EXPECT_TRUE(size_column->accepts_field(&size_field));
  EXPECT_FALSE(size_column->accepts_field(&integer_field));
  EXPECT_TRUE(integer_column->accepts_field(&integer_field));
  EXPECT_TRUE(graph_column->accepts_field(&integer_field));
  EXPECT_FALSE(integer_column->accepts_field(&string_field));
  EXPECT_TRUE(bitmap_column->accepts_field(&bitmap_field));
  EXPECT_FALSE(bitmap_column->accepts_field(&string_field));
  EXPECT_EQ(bitmap_column->compare_fields(&bitmap_field, &bitmap_field), 0);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
