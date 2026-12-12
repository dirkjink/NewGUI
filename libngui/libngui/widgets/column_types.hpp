/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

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

/*! A column with a title (Haiku's BTitledColumn, an own implementation
    after its API): draw_title() draws the title, get_column_name() gives it.
    draw_string() draws text in a field as the derived columns do: aligned,
    with a margin, on the baseline of the plain font centered vertically. */
class LIBNGUI_EXPORT TitledColumn : public Column {
 public:
  TitledColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);
  /*!< A column titled \a title. */

  void draw_title(View* owner, look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override;
  /*!< The title, shortened to fit. */
  void get_column_name(std::string* into) const override;
  /*!< The title. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< For the title (\a field nullptr): its width and
       the margins; otherwise the column's width. */

  void draw_string(std::string_view string, View* owner,
                   look::DrawContext& context, gfx::Rect rect,
                   const gfx::Color& color);
  /*!< Draws \a string in \a rect as described above. */
  void set_title(std::string_view title);
  /*!< Sets the title. */
  const std::string& title() const;
  /*!< The title. */

  static constexpr float text_margin = 8.0f;
  /*!< The space left and right of text. */

 private:
  std::string title_;
};

/*! A field with a string (Haiku's BStringField). */
class LIBNGUI_EXPORT StringField : public Field {
 public:
  explicit StringField(std::string_view string);
  /*!< A field with \a string. */

  void set_string(std::string_view string);
  /*!< Sets the string. */
  const std::string& string() const;
  /*!< The string. */

 private:
  std::string string_;
};

/*! A column of BStringFields (Haiku's BStringColumn): each string is
    shortened to fit the column; they sort without regard to the case of
    ASCII letters, then by bytes.

    Differences to Haiku: the shortened string is not kept in the field
    (Haiku's SetClippedString() and HasClippedString() do not exist).
*/
class LIBNGUI_EXPORT StringColumn : public TitledColumn {
 public:
  StringColumn(std::string_view title, float width, float min_width,
               float max_width,
               text::TruncationMode truncate = text::TruncationMode::middle,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);
  /*!< A column titled \a title, shortening strings with
       \a truncate. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The string, shortened to fit. */
  int compare_fields(Field* field1, Field* field2) override;
  /*!< Compares the strings as described above. */
  bool accepts_field(const Field* field) const override;
  /*!< Whether \a field is a StringField. */
  void get_field_text(Field* field, std::string* into) const override;
  /*!< The string. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< The width of the string and the margins (of the
       title for nullptr). */

 private:
  text::TruncationMode truncate_;
};

/*! A field with a point in time (Haiku's BDateField). */
class LIBNGUI_EXPORT DateField : public Field {
 public:
  explicit DateField(std::time_t time);
  /*!< A field with \a time. */

  void set_unix_time(std::time_t time);
  /*!< Sets the time. */
  std::time_t unix_time() const;
  /*!< The time, in seconds since 1970 (UTC). */

 private:
  std::time_t time_;
};

/*! A column of BDateFields (Haiku's BDateColumn): each time in the local
    time zone, written as the user's locale writes it (DateFormat,
    TimeFormat), as long as it fits: the long date with the time, the short
    date with the time, the short date, then the short date shortened. They
    sort by time. */
class LIBNGUI_EXPORT DateColumn : public TitledColumn {
 public:
  DateColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);
  /*!< A column titled \a title. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The longest form that fits. */
  int compare_fields(Field* field1, Field* field2) override;
  /*!< Earlier first. */
  bool accepts_field(const Field* field) const override;
  /*!< Whether \a field is a DateField. */
  void get_field_text(Field* field, std::string* into) const override;
  /*!< The longest form. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< The width of the longest form and the margins. */

 private:
  std::string format_time(std::time_t time, int form) const;

  locale::DateFormat date_format_;
  locale::TimeFormat time_format_;
};

/*! A field with a size in bytes (Haiku's BSizeField). */
class LIBNGUI_EXPORT SizeField : public Field {
 public:
  explicit SizeField(std::uint64_t size);
  /*!< A field with \a size bytes. */

  void set_size(std::uint64_t size);
  /*!< Sets the size. */
  std::uint64_t size() const;
  /*!< The size in bytes. */

 private:
  std::uint64_t size_;
};

/*! A column of BSizeFields (Haiku's BSizeColumn): "512 bytes", "1.50 KiB",
    ... up to TiB, with two decimals in the user's locale (NumberFormat).
    They sort by size. */
class LIBNGUI_EXPORT SizeColumn : public TitledColumn {
 public:
  SizeColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);
  /*!< A column titled \a title. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The size, shortened to fit. */
  int compare_fields(Field* field1, Field* field2) override;
  /*!< Smaller first. */
  bool accepts_field(const Field* field) const override;
  /*!< Whether \a field is a SizeField. */
  void get_field_text(Field* field, std::string* into) const override;
  /*!< The size as drawn. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< The width of the size and the margins. */

  static std::string format_size(std::uint64_t size);
  /*!< \a size as the column writes it. */
};

/*! A field with an integer (Haiku's BIntegerField). */
class LIBNGUI_EXPORT IntegerField : public Field {
 public:
  explicit IntegerField(std::int32_t value);
  /*!< A field with \a value. */

  void set_value(std::int32_t value);
  /*!< Sets the value. */
  std::int32_t value() const;
  /*!< The value. */

 private:
  std::int32_t value_;
};

/*! A column of BIntegerFields (Haiku's BIntegerColumn): each number in the
    user's locale (NumberFormat); they sort by value. */
class LIBNGUI_EXPORT IntegerColumn : public TitledColumn {
 public:
  IntegerColumn(std::string_view title, float width, float min_width,
                float max_width,
                layout::HorizontalAlignment alignment =
                    layout::HorizontalAlignment::left);
  /*!< A column titled \a title. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The number, shortened to fit. */
  int compare_fields(Field* field1, Field* field2) override;
  /*!< Smaller first. */
  bool accepts_field(const Field* field) const override;
  /*!< Whether \a field is a IntegerField. */
  void get_field_text(Field* field, std::string* into) const override;
  /*!< The number as drawn. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< The width of the number and the margins. */

 private:
  locale::NumberFormat number_format_;
};

/*! A column that shows BIntegerFields of 0 to 100 as a bar (Haiku's
     GraphColumn): filled in the control highlight color as far as the value,
    with the value and "%" centered on it. */
class LIBNGUI_EXPORT GraphColumn : public IntegerColumn {
 public:
  GraphColumn(std::string_view title, float width, float min_width,
              float max_width,
              layout::HorizontalAlignment alignment =
                  layout::HorizontalAlignment::center);
  /*!< A column titled \a title. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The bar with the value; values outside 0 to 100
       are drawn as the nearest. */
  void get_field_text(Field* field, std::string* into) const override;
  /*!< The value and "%". */
};

/*! A field with a bitmap (Haiku's BBitmapField).

    Differences to Haiku: the field shares the bitmap (Haiku: it points to
    one the application keeps).
*/
class LIBNGUI_EXPORT BitmapField : public Field {
 public:
  explicit BitmapField(std::shared_ptr<const gfx::Bitmap> bitmap);
  /*!< A field with \a bitmap (may be nullptr). */

  void set_bitmap(std::shared_ptr<const gfx::Bitmap> bitmap);
  /*!< Sets the bitmap. */
  const gfx::Bitmap* bitmap() const;
  /*!< The bitmap, or nullptr. */

 private:
  std::shared_ptr<const gfx::Bitmap> bitmap_;
};

/*! A column of BBitmapFields (Haiku's BBitmapColumn): each bitmap aligned
    horizontally, centered vertically and scaled down if it does not fit.
    They do not sort (compare_fields() gives 0). */
class LIBNGUI_EXPORT BitmapColumn : public TitledColumn {
 public:
  BitmapColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);
  /*!< A column titled \a title. */

  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /*!< The bitmap. */
  int compare_fields(Field* field1, Field* field2) override;
  /*!< 0. */
  bool accepts_field(const Field* field) const override;
  /*!< Whether \a field is a BitmapField. */
  float get_preferred_width(Field* field, View* parent) const override;
  /*!< The width of the bitmap and the margins. */
};

}  // namespace ngui::widgets
