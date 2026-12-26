// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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
  // integer their text, a graph the percentage it draws ("45%"), a bitmap its
  // width, each with the margins. A column accepts only its own kind of field;
  // the graph column takes integer fields.
  // Why it matters: Each column type must order and fit its data the way it
  // shows it.
  //
  // Given
  test::FixedTextSystem fixed;
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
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
  const widgets::Column* graph_column = graph.get();
  widgets::Column* bitmap_column = bitmap.get();
  list.add_column(std::move(date), 0);
  list.add_column(std::move(size), 1);
  list.add_column(std::move(integer), 2);
  list.add_column(std::move(graph), 2);
  list.add_column(std::move(bitmap), 3);
  const auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 10},
                                                  gfx::ColorSpace::rgba32);
  const auto times =
      std::to_array<std::time_t>({2'000'000'000, 1'000'000'000, 1'500'000'000});
  const auto sizes = std::to_array<std::uint64_t>({10, 30'000, 2'000});
  const auto counts = std::to_array<std::int32_t>({-5, 7, 3});
  for (std::size_t i = 0; i < 3; i++) {
    auto row = std::make_unique<widgets::Row>();
    (void)row->set_field(std::make_unique<widgets::DateField>(times.at(i)), 0);
    (void)row->set_field(std::make_unique<widgets::SizeField>(sizes.at(i)), 1);
    (void)row->set_field(std::make_unique<widgets::IntegerField>(counts.at(i)),
                         2);
    (void)row->set_field(std::make_unique<widgets::BitmapField>(icon), 3);
    ASSERT_TRUE(list.add_row(std::move(row)));
  }
  const auto order = [&list](std::int32_t field) {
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
  widgets::IntegerField percent_field(45);
  EXPECT_EQ(graph_column->get_preferred_width(&percent_field, &list),
            (7 * 3) + 16);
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
}

// The rows of \a list recorded anew, as a dump.
std::string recorded_rows(widgets::ColumnListView& list) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  list.scroll_view()->invalidate();
  return gfx::dump_text(*list.scroll_view()->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

// The glyphs of \a text as the dump writes them with the fixed text
// system: each byte its own glyph, 7 pixels after the one before.
std::string run_of(const std::string& text) {
  std::string run = "glyphs=";
  for (std::size_t i = 0; i < text.size(); i++) {
    run += std::format("{}{}@({} 0)", i == 0 ? "" : ",",
                       static_cast<unsigned char>(text[i]), 7 * i);
  }
  return run + "\n";
}

// A list of 1200 × 100 without latches in a window, with the fixed text
// system for the duration of a test.
class TypesFixture {
 public:
  TypesFixture() : window_({0, 0, 1300, 300}, "columns") {
    text::TextSystem::set_default(&text_);
    list_ = dynamic_cast<widgets::ColumnListView*>(
        window_.add_child(std::make_unique<widgets::ColumnListView>(
            gfx::Rect{0, 0, 1200, 100}, "list", follow_left_top, ViewFlags{})));
    list_->set_latch_width(0);
    list_->set_sorting_enabled(false);
  }

  ~TypesFixture() { text::TextSystem::set_default(nullptr); }
  TypesFixture(const TypesFixture&) = delete;
  TypesFixture& operator=(const TypesFixture&) = delete;
  TypesFixture(TypesFixture&&) = delete;
  TypesFixture& operator=(TypesFixture&&) = delete;

  widgets::ColumnListView& list() { return *list_; }

  // Adds \a column for field \a field and gives it back.
  template <typename T>
  T* add(std::unique_ptr<T> column, std::int32_t field) {
    T* added = column.get();
    list_->add_column(std::move(column), field);
    return added;
  }

 private:
  test::FixedTextSystem text_;
  Window window_;
  widgets::ColumnListView* list_ = nullptr;
};

TEST(ColumnTypesTest, DatesTakeTheLongestFormThatFits) {
  // What is tested: Three date columns for the same date: as wide as its
  //   long form with the time and the margins (16), as its short form
  //   with the time, and as its short date alone; the rows drawn; then
  //   the date changed with set_unix_time() and drawn again; the text
  //   assistive technology gets.
  // Success criteria: Each column draws the longest form that fits: the
  //   long date with the time, the short one with the time, the short
  //   date alone. After set_unix_time() the new date is drawn. The field
  //   text is the long form with the time.
  // Why it matters: Narrow date columns must still show the date, not a
  //   truncated long form.
  //
  // Given
  TypesFixture fixture;
  const std::time_t first = 1'000'000'000;
  const std::time_t second = 1'500'000'000;
  const locale::DateFormat dates;
  const locale::TimeFormat times;
  const auto forms = [&dates, &times](std::time_t time) {
    return std::to_array<std::string>(
        {dates.format(time, locale::DateFormatStyle::long_form) + " " +
             times.format(time, locale::TimeFormatStyle::short_form),
         dates.format(time, locale::DateFormatStyle::short_form) + " " +
             times.format(time, locale::TimeFormatStyle::short_form),
         dates.format(time, locale::DateFormatStyle::short_form)});
  };
  const std::array<std::string, 3> before = forms(first);
  const std::array<std::string, 3> after = forms(second);
  const auto width_of = [](const std::string& text) {
    return (7 * static_cast<float>(text.size())) + 16;
  };
  for (const std::string& form : before) {
    fixture.add(std::make_unique<widgets::DateColumn>("Date", width_of(form),
                                                      5.0F, 1000.0F),
                0);
  }
  auto row = std::make_unique<widgets::Row>();
  (void)row->set_field(std::make_unique<widgets::DateField>(first), 0);
  widgets::ColumnListView& list = fixture.list();
  ASSERT_TRUE(list.add_row(std::move(row)));
  auto* field = dynamic_cast<widgets::DateField*>(list.row_at(0)->get_field(0));
  ASSERT_NE(field, nullptr);

  // When
  const std::string drawn = recorded_rows(list);
  field->set_unix_time(second);
  const std::string drawn_after = recorded_rows(list);
  std::string text;
  list.column_at(0)->get_field_text(field, &text);
  list.column_at(0)->get_field_text(field, nullptr);

  // Then
  for (const std::string& form : before) {
    EXPECT_NE(drawn.find(run_of(form)), std::string::npos) << form;
  }
  EXPECT_NE(drawn_after.find(run_of(after[2])), std::string::npos);
  EXPECT_EQ(field->unix_time(), second);
  EXPECT_EQ(text, after[0]);
}

TEST(ColumnTypesTest, BitmapsAreAlignedAndLeftOutWhereTheyCannotBe) {
  // What is tested: Four bitmap columns 50 pixels wide aligned right,
  //   center, left and use_full_width, and one only the margins (16)
  //   wide, over a row with a 12 × 10 bitmap and a row whose field has no
  //   bitmap; the rows drawn; then the bitmap of the first row replaced
  //   with set_bitmap() by a 20 × 10 one; the widths the columns want for
  //   their title and the fields.
  // Success criteria: The bitmap is drawn at its size centered in the
  //   row's height, a margin (8) from the right or left edge or centered;
  //   use_full_width is drawn as left. The column without room and the
  //   field without a bitmap draw nothing. After set_bitmap() the new
  //   bitmap is drawn. A bitmap column wants its title's width without a
  //   field, the bitmap's width with one and only the margins without a
  //   bitmap.
  // Why it matters: Icons in tables must line up as their column says and
  //   never spill into the next column.
  //
  // Given
  TypesFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  const auto aligns = std::to_array<layout::HorizontalAlignment>(
      {layout::HorizontalAlignment::right, layout::HorizontalAlignment::center,
       layout::HorizontalAlignment::left,
       layout::HorizontalAlignment::use_full_width});
  const widgets::BitmapColumn* first = nullptr;
  for (const layout::HorizontalAlignment align : aligns) {
    const widgets::BitmapColumn* column =
        fixture.add(std::make_unique<widgets::BitmapColumn>("Icon", 50.0F, 5.0F,
                                                            100.0F, align),
                    0);
    if (first == nullptr) {
      first = column;
    }
  }
  fixture.add(
      std::make_unique<widgets::BitmapColumn>("Tiny", 16.0F, 5.0F, 100.0F), 0);
  const auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 10},
                                                  gfx::ColorSpace::rgba32);
  const auto wide = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 20, 10},
                                                  gfx::ColorSpace::rgba32);
  auto with = std::make_unique<widgets::Row>();
  (void)with->set_field(std::make_unique<widgets::BitmapField>(icon), 0);
  auto without = std::make_unique<widgets::Row>();
  (void)without->set_field(std::make_unique<widgets::BitmapField>(nullptr), 0);
  ASSERT_TRUE(list.add_row(std::move(with)));
  ASSERT_TRUE(list.add_row(std::move(without)));
  auto* field =
      dynamic_cast<widgets::BitmapField*>(list.row_at(0)->get_field(0));
  ASSERT_NE(field, nullptr);
  widgets::BitmapField empty(nullptr);

  // When
  const std::string drawn = recorded_rows(list);
  field->set_bitmap(wide);
  const std::string drawn_wide = recorded_rows(list);
  const float for_title = first->get_preferred_width(nullptr, &list);
  const float for_field = first->get_preferred_width(field, &list);
  const float for_empty = first->get_preferred_width(&empty, &list);

  // Then
  const auto count = [](const std::string& dump, const std::string& needle) {
    std::size_t found = 0;
    for (std::size_t at = dump.find(needle); at != std::string::npos;
         at = dump.find(needle, at + 1)) {
      found++;
    }
    return found;
  };
  EXPECT_EQ(count(drawn, "DrawImage"), 4U);
  EXPECT_NE(drawn.find("dst=[30 4 42 14]"), std::string::npos);
  EXPECT_NE(drawn.find("dst=[69 4 81 14]"), std::string::npos);
  EXPECT_NE(drawn.find("dst=[108 4 120 14]"), std::string::npos);
  EXPECT_NE(drawn.find("dst=[158 4 170 14]"), std::string::npos);
  EXPECT_NE(drawn_wide.find("dst=[22 4 42 14]"), std::string::npos);
  EXPECT_EQ(field->bitmap(), wide.get());
  EXPECT_EQ(for_title, (4 * 7) + 16);
  EXPECT_EQ(for_field, 20 + 16);
  EXPECT_EQ(for_empty, 16);
}

TEST(ColumnTypesTest, ValuesChangeInTheirFieldsAndNarrowColumnsStayEmpty) {
  // What is tested: A string, a size, an integer and a graph column with
  //   their titles changed by set_title(), over a row with "abc", 2048
  //   bytes and 50; the fields changed with set_string(), set_size() and
  //   set_value() to "xyz", 10 bytes and 150; the rows drawn; the field
  //   texts and preferred widths without a field; then the string and the
  //   graph column made 9 pixels wide and the rows drawn again; a titled
  //   column of its own measured without a view.
  // Success criteria: The columns draw and report the changed values; the
  //   graph shows values above 100 as 100%. Without a field the columns
  //   want their new title's width with the margins (16). Columns narrower
  //   than their margins draw no text and no graph. A titled column wants
  //   its width for a field and measures its title in the default text
  //   system without a view.
  // Why it matters: Applications update rows in place and users shrink
  //   columns to nothing.
  //
  // Given
  TypesFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  auto* string = fixture.add(
      std::make_unique<widgets::StringColumn>("S", 100.0F, 5.0F, 400.0F), 0);
  auto* size = fixture.add(
      std::make_unique<widgets::SizeColumn>("Z", 100.0F, 5.0F, 400.0F), 1);
  auto* integer = fixture.add(
      std::make_unique<widgets::IntegerColumn>("I", 100.0F, 5.0F, 400.0F), 2);
  auto* graph = fixture.add(
      std::make_unique<widgets::GraphColumn>("G", 100.0F, 5.0F, 400.0F), 2);
  auto row = std::make_unique<widgets::Row>();
  (void)row->set_field(std::make_unique<widgets::StringField>("abc"), 0);
  (void)row->set_field(std::make_unique<widgets::SizeField>(2048), 1);
  (void)row->set_field(std::make_unique<widgets::IntegerField>(50), 2);
  ASSERT_TRUE(list.add_row(std::move(row)));
  widgets::Row* added = list.row_at(0);
  auto* string_field = dynamic_cast<widgets::StringField*>(added->get_field(0));
  auto* size_field = dynamic_cast<widgets::SizeField*>(added->get_field(1));
  auto* integer_field =
      dynamic_cast<widgets::IntegerField*>(added->get_field(2));
  ASSERT_NE(string_field, nullptr);
  ASSERT_NE(size_field, nullptr);
  ASSERT_NE(integer_field, nullptr);
  const widgets::TitledColumn titled("Title", 50.0F, 10.0F, 100.0F);
  const locale::NumberFormat numbers;

  // When
  string->set_title("Name");
  size->set_title("Bytes");
  integer->set_title("Count");
  graph->set_title("Done");
  string_field->set_string("xyz");
  size_field->set_size(10);
  integer_field->set_value(150);
  const std::string drawn = recorded_rows(list);
  std::string integer_text;
  integer->get_field_text(integer_field, &integer_text);
  integer->get_field_text(integer_field, nullptr);
  std::string graph_text;
  graph->get_field_text(integer_field, &graph_text);
  graph->get_field_text(integer_field, nullptr);
  const float size_title = size->get_preferred_width(nullptr, &list);
  const float integer_title = integer->get_preferred_width(nullptr, &list);
  string->set_width(9);
  graph->set_width(9);
  const std::string narrow = recorded_rows(list);
  const float titled_field = titled.get_preferred_width(string_field, nullptr);
  const float titled_title = titled.get_preferred_width(nullptr, nullptr);

  // Then
  EXPECT_EQ(string->title(), "Name");
  EXPECT_EQ(graph->title(), "Done");
  EXPECT_NE(drawn.find(run_of("xyz")), std::string::npos);
  EXPECT_NE(drawn.find(run_of("10 bytes")), std::string::npos);
  EXPECT_NE(drawn.find(run_of(numbers.format(std::int64_t{150}))),
            std::string::npos);
  EXPECT_NE(drawn.find(run_of("100%")), std::string::npos);
  EXPECT_EQ(integer_text, numbers.format(std::int64_t{150}));
  EXPECT_EQ(graph_text, "100%");
  EXPECT_EQ(size_title, (5 * 7) + 16);
  EXPECT_EQ(integer_title, (5 * 7) + 16);
  EXPECT_EQ(narrow.find(run_of("xyz")), std::string::npos);
  EXPECT_EQ(narrow.find(run_of("100%")), std::string::npos);
  EXPECT_NE(narrow.find(run_of("10 bytes")), std::string::npos);
  EXPECT_EQ(titled_field, 50);
  EXPECT_EQ(titled_title, (5 * 7) + 16);
}

TEST(ColumnTypesTest, EmptyTitlesAndLowRowsDrawWhatFits) {
  // What is tested: A string column with an empty title and no alignment
  //   set (unset), one titled "R" aligned right, a graph column and a
  //   bitmap column, over a row only 4 pixels high with "abc", 50 and a
  //   12 × 10 bitmap; titles and rows drawn; the names and field texts
  //   asked into nothing.
  // Success criteria: The empty title draws no text; "R" ends a margin (8)
  //   from the right edge of its column. In the low row the graph draws no
  //   bar, while the bitmap shrinks to the row's height. Asking into
  //   nothing does nothing.
  // Why it matters: Applications make compact rows and columns without
  //   titles; neither may draw outside its place.
  //
  // Given
  TypesFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  const auto* untitled =
      fixture.add(std::make_unique<widgets::StringColumn>(
                      "", 60.0F, 5.0F, 400.0F, text::TruncationMode::end,
                      layout::HorizontalAlignment::unset),
                  0);
  const auto* right =
      fixture.add(std::make_unique<widgets::StringColumn>(
                      "R", 60.0F, 5.0F, 400.0F, text::TruncationMode::end,
                      layout::HorizontalAlignment::right),
                  0);
  fixture.add(std::make_unique<widgets::GraphColumn>("G", 100.0F, 5.0F, 400.0F),
              1);
  fixture.add(
      std::make_unique<widgets::BitmapColumn>("B", 100.0F, 5.0F, 400.0F), 2);
  const auto icon = std::make_shared<gfx::Bitmap>(gfx::Rect{0, 0, 12, 10},
                                                  gfx::ColorSpace::rgba32);
  auto row = std::make_unique<widgets::Row>(4.0F);
  (void)row->set_field(std::make_unique<widgets::StringField>("abc"), 0);
  (void)row->set_field(std::make_unique<widgets::IntegerField>(50), 1);
  (void)row->set_field(std::make_unique<widgets::BitmapField>(icon), 2);
  ASSERT_TRUE(list.add_row(std::move(row)));
  widgets::Field* string_field = list.row_at(0)->get_field(0);
  widgets::SizeField size_field(10);
  const widgets::SizeColumn size("Z", 60.0F, 5.0F, 400.0F);
  View* titles = list.child_at(1);
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  titles->invalidate();

  // When
  const std::string titles_drawn = gfx::dump_text(*titles->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
  const std::string rows_drawn = recorded_rows(list);
  untitled->get_column_name(nullptr);
  untitled->get_field_text(string_field, nullptr);
  size.get_field_text(&size_field, nullptr);
  std::string name = "x";
  untitled->get_column_name(&name);

  // Then
  EXPECT_EQ(titles_drawn.find(run_of("")), std::string::npos);
  EXPECT_NE(titles_drawn.find("origin=(105 "), std::string::npos)
      << titles_drawn;
  EXPECT_EQ(rows_drawn.find(run_of("50%")), std::string::npos);
  EXPECT_NE(rows_drawn.find("dst=[228 0 233 4]"), std::string::npos)
      << rows_drawn;
  EXPECT_TRUE(name.empty());
  EXPECT_EQ(right->alignment(), layout::HorizontalAlignment::right);
}

}  // namespace
