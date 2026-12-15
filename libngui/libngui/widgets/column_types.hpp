/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The columns of a ColumnListView: titled, string, date, size, integer,
/// graph and bitmap columns.

#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <string_view>

#include <libngui/export.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/column_list_view.hpp>

namespace ngui::widgets {

/// A column with a title (Haiku's BTitledColumn, an own implementation after
/// its API): draw_title() draws the title, get_column_name() gives it.
/// draw_string() draws text in a field as the derived columns do: aligned, with
/// a margin, on the baseline of the plain font centered vertically.
class LIBNGUI_EXPORT TitledColumn : public Column {
 public:
  /// A column titled \a title.
  TitledColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The title, shortened to fit.
  void draw_title(View* owner, look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override;
  /// The title.
  void get_column_name(std::string* into) const override;
  /// For the title (\a field nullptr): its width and the margins; otherwise the
  /// column's width.
  float get_preferred_width(Field* field, View* parent) const override;

  /// Draws \a string in \a rect as described above.
  void draw_string(std::string_view string, View* owner,
                   look::DrawContext& context, gfx::Rect rect,
                   const gfx::Color& color);
  /// Sets the title.
  void set_title(std::string_view title);
  /// The title.
  [[nodiscard]] const std::string& title() const;

  /// The space left and right of text.
  static constexpr float text_margin = 8.0F;

 private:
  std::string title_;
};

/// A field with a string (Haiku's BStringField).
class LIBNGUI_EXPORT StringField : public Field {
 public:
  /// A field with \a string.
  explicit StringField(std::string_view string);

  /// Sets the string.
  void set_string(std::string_view string);
  /// The string.
  [[nodiscard]] const std::string& string() const;

 private:
  std::string string_;
};

/// A column of BStringFields (Haiku's BStringColumn): each string is shortened
/// to fit the column; they sort without regard to the case of ASCII letters,
/// then by bytes.
///
/// Differences to Haiku: the shortened string is not kept in the field (Haiku's
/// SetClippedString() and HasClippedString() do not exist).
class LIBNGUI_EXPORT StringColumn : public TitledColumn {
 public:
  /// A column titled \a title, shortening strings with \a truncate.
  StringColumn(std::string_view title, float width, float min_width,
               float max_width,
               text::TruncationMode truncate = text::TruncationMode::middle,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The string, shortened to fit.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Compares the strings as described above.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a StringField.
  bool accepts_field(const Field* field) const override;
  /// The string.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the string and the margins (of the title for nullptr).
  float get_preferred_width(Field* field, View* parent) const override;

 private:
  text::TruncationMode truncate_;
};

/// A field with a point in time (Haiku's BDateField).
class LIBNGUI_EXPORT DateField : public Field {
 public:
  /// A field with \a time.
  explicit DateField(std::time_t time);

  /// Sets the time.
  void set_unix_time(std::time_t time);
  /// The time, in seconds since 1970 (UTC).
  [[nodiscard]] std::time_t unix_time() const;

 private:
  std::time_t time_;
};

/// A column of BDateFields (Haiku's BDateColumn): each time in the local time
/// zone, written as the user's locale writes it (DateFormat, TimeFormat), as
/// long as it fits: the long date with the time, the short date with the time,
/// the short date, then the short date shortened. They sort by time.
class LIBNGUI_EXPORT DateColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  DateColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);

  /// The longest form that fits.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Earlier first.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a DateField.
  bool accepts_field(const Field* field) const override;
  /// The longest form.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the longest form and the margins.
  float get_preferred_width(Field* field, View* parent) const override;

 private:
  [[nodiscard]] std::string format_time(std::time_t time, int form) const;

  locale::DateFormat date_format_;
  locale::TimeFormat time_format_;
};

/// A field with a size in bytes (Haiku's BSizeField).
class LIBNGUI_EXPORT SizeField : public Field {
 public:
  /// A field with \a size bytes.
  explicit SizeField(std::uint64_t size);

  /// Sets the size.
  void set_size(std::uint64_t size);
  /// The size in bytes.
  [[nodiscard]] std::uint64_t size() const;

 private:
  std::uint64_t size_;
};

/// A column of BSizeFields (Haiku's BSizeColumn): "512 bytes", "1.50 KiB", ...
/// up to TiB, with two decimals in the user's locale (NumberFormat). They sort
/// by size.
class LIBNGUI_EXPORT SizeColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  SizeColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);

  /// The size, shortened to fit.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Smaller first.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a SizeField.
  bool accepts_field(const Field* field) const override;
  /// The size as drawn.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the size and the margins.
  float get_preferred_width(Field* field, View* parent) const override;

  /// \a size as the column writes it.
  static std::string format_size(std::uint64_t size);
};

/// A field with an integer (Haiku's BIntegerField).
class LIBNGUI_EXPORT IntegerField : public Field {
 public:
  /// A field with \a value.
  explicit IntegerField(std::int32_t value);

  /// Sets the value.
  void set_value(std::int32_t value);
  /// The value.
  [[nodiscard]] std::int32_t value() const;

 private:
  std::int32_t value_;
};

/// A column of BIntegerFields (Haiku's BIntegerColumn): each number in the
/// user's locale (NumberFormat); they sort by value.
class LIBNGUI_EXPORT IntegerColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  IntegerColumn(std::string_view title, float width, float min_width,
                float max_width,
                layout::HorizontalAlignment alignment =
                    layout::HorizontalAlignment::left);

  /// The number, shortened to fit.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Smaller first.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a IntegerField.
  bool accepts_field(const Field* field) const override;
  /// The number as drawn.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the number and the margins.
  float get_preferred_width(Field* field, View* parent) const override;

 private:
  locale::NumberFormat number_format_;
};

/// A column that shows BIntegerFields of 0 to 100 as a bar (Haiku's
///  GraphColumn): filled in the control highlight color as far as the value,
/// with the value and "%" centered on it.
class LIBNGUI_EXPORT GraphColumn : public IntegerColumn {
 public:
  /// A column titled \a title.
  GraphColumn(std::string_view title, float width, float min_width,
              float max_width,
              layout::HorizontalAlignment alignment =
                  layout::HorizontalAlignment::center);

  /// The bar with the value; values outside 0 to 100 are drawn as the nearest.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// The value and "%".
  void get_field_text(Field* field, std::string* into) const override;
};

/// A field with a bitmap (Haiku's BBitmapField).
///
/// Differences to Haiku: the field shares the bitmap (Haiku: it points to one
/// the application keeps).
class LIBNGUI_EXPORT BitmapField : public Field {
 public:
  /// A field with \a bitmap (may be nullptr).
  explicit BitmapField(std::shared_ptr<const gfx::Bitmap> bitmap);

  /// Sets the bitmap.
  void set_bitmap(std::shared_ptr<const gfx::Bitmap> bitmap);
  /// The bitmap, or nullptr.
  [[nodiscard]] const gfx::Bitmap* bitmap() const;

 private:
  std::shared_ptr<const gfx::Bitmap> bitmap_;
};

/// A column of BBitmapFields (Haiku's BBitmapColumn): each bitmap aligned
/// horizontally, centered vertically and scaled down if it does not fit. They
/// do not sort (compare_fields() gives 0).
class LIBNGUI_EXPORT BitmapColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  BitmapColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The bitmap.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// 0.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a BitmapField.
  bool accepts_field(const Field* field) const override;
  /// The width of the bitmap and the margins.
  float get_preferred_width(Field* field, View* parent) const override;
};

}  // namespace ngui::widgets
