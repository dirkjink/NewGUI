/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/column_types.hpp>

#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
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
  const std::uint64_t kMiB = static_cast<std::uint64_t>(1024 * 1024);

  // When / Then
  EXPECT_EQ(widgets::SizeColumn::format_size(0), "0 bytes");
  EXPECT_EQ(widgets::SizeColumn::format_size(1023), "1023 bytes");
  EXPECT_EQ(widgets::SizeColumn::format_size(1536),
            number.format(1.5, 2) + " KiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(5 * kMiB),
            number.format(5.0, 2) + " MiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(3584 * kMiB),
            number.format(3.5, 2) + " GiB");
  EXPECT_EQ(widgets::SizeColumn::format_size(3 * kMiB * kMiB * 1024),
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
  auto& list = static_cast<widgets::ColumnListView&>(
      *window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", follow_left_top, ViewFlags{})));
  auto date =
      std::make_unique<widgets::DateColumn>("Date", 100.0f, 20.0f, 400.0f);
  auto size =
      std::make_unique<widgets::SizeColumn>("Size", 100.0f, 20.0f, 400.0f);
  auto integer =
      std::make_unique<widgets::IntegerColumn>("Count", 100.0f, 20.0f, 400.0f);
  auto graph =
      std::make_unique<widgets::GraphColumn>("Done", 100.0f, 20.0f, 400.0f);
  auto bitmap =
      std::make_unique<widgets::BitmapColumn>("Icon", 100.0f, 20.0f, 400.0f);
  widgets::Column* dateColumn = date.get();
  widgets::Column* sizeColumn = size.get();
  widgets::Column* integerColumn = integer.get();
  widgets::Column* graphColumn = graph.get();
  widgets::Column* bitmapColumn = bitmap.get();
  list.add_column(std::move(date), 0);
  list.add_column(std::move(size), 1);
  list.add_column(std::move(integer), 2);
  list.add_column(std::move(graph), 2);
  list.add_column(std::move(bitmap), 3);
  auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 10},
                                            gfx::ColorSpace::rgba32);
  const std::time_t times[] = {2'000'000'000, 1'000'000'000, 1'500'000'000};
  const std::uint64_t sizes[] = {10, 30'000, 2'000};
  const std::int32_t counts[] = {-5, 7, 3};
  for (int i = 0; i < 3; i++) {
    auto row = std::make_unique<widgets::Row>();
    row->set_field(std::make_unique<widgets::DateField>(times[i]), 0);
    row->set_field(std::make_unique<widgets::SizeField>(sizes[i]), 1);
    row->set_field(std::make_unique<widgets::IntegerField>(counts[i]), 2);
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
  widgets::DateField dateField(times[0]);
  widgets::SizeField sizeField(30'000);
  widgets::IntegerField integerField(-1234);
  widgets::BitmapField bitmapField(icon);
  widgets::StringField stringField("x");

  // When
  list.set_sort_column(dateColumn, false, true);
  const std::vector<std::int64_t> byDate = order(0);
  list.set_sort_column(sizeColumn, false, false);
  const std::vector<std::int64_t> bySize = order(1);
  list.set_sort_column(integerColumn, false, true);
  const std::vector<std::int64_t> byCount = order(2);

  // Then
  EXPECT_EQ(byDate, (std::vector<std::int64_t>{1'000'000'000, 1'500'000'000,
                                               2'000'000'000}));
  EXPECT_EQ(bySize, (std::vector<std::int64_t>{30'000, 2'000, 10}));
  EXPECT_EQ(byCount, (std::vector<std::int64_t>{-5, 3, 7}));
  EXPECT_EQ(dateColumn->get_preferred_width(nullptr, &list), 4 * 7 + 16);
  const std::string longest =
      locale::DateFormat().format(times[0],
                                  locale::DateFormatStyle::long_form) +
      " " +
      locale::TimeFormat().format(times[0],
                                  locale::TimeFormatStyle::short_form);
  EXPECT_EQ(dateColumn->get_preferred_width(&dateField, &list),
            7 * static_cast<float>(longest.size()) + 16);
  EXPECT_EQ(
      sizeColumn->get_preferred_width(&sizeField, &list),
      7 * static_cast<float>(widgets::SizeColumn::format_size(30'000).size()) +
          16);
  EXPECT_EQ(integerColumn->get_preferred_width(&integerField, &list),
            7 * static_cast<float>(
                    locale::NumberFormat().format(std::int64_t{-1234}).size()) +
                16);
  EXPECT_EQ(bitmapColumn->get_preferred_width(&bitmapField, &list), 12 + 16);
  EXPECT_TRUE(dateColumn->accepts_field(&dateField));
  EXPECT_FALSE(dateColumn->accepts_field(&sizeField));
  EXPECT_TRUE(sizeColumn->accepts_field(&sizeField));
  EXPECT_FALSE(sizeColumn->accepts_field(&integerField));
  EXPECT_TRUE(integerColumn->accepts_field(&integerField));
  EXPECT_TRUE(graphColumn->accepts_field(&integerField));
  EXPECT_FALSE(integerColumn->accepts_field(&stringField));
  EXPECT_TRUE(bitmapColumn->accepts_field(&bitmapField));
  EXPECT_FALSE(bitmapColumn->accepts_field(&stringField));
  EXPECT_EQ(bitmapColumn->compare_fields(&bitmapField, &bitmapField), 0);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
