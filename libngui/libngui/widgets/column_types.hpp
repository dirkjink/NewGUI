/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The columns of a ColumnListView: titled, string, date, size, integer,
/// graph and bitmap columns.

#include <libngui/export.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/column_list_view.hpp>

#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A column with a title (Haiku's BTitledColumn, an own implementation after
/// its API): draw_title() draws the title, get_column_name() gives it.
/// draw_string() draws text in a field as the derived columns do: aligned, with
/// a margin, on the baseline of the plain font centered vertically.
class LIBNGUI_EXPORT TitledColumn : public Column {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  TitledColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The title, shortened to fit.
  /// \param owner The view drawn in, the list's title view; not used, the font
  /// is \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The title's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color to draw the title in.
  void draw_title(View* owner, look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override;
  /// The title.
  /// \param into Receives the title; nothing happens for nullptr.
  void get_column_name(std::string* into) const override;
  /// For the title (\a field nullptr): its width and the margins; otherwise the
  /// column's width.
  /// \param field The field to measure, or nullptr for the title.
  /// \param parent The view whose font measures the title; nullptr for the
  /// default text system's plain font.
  /// \return For nullptr the width of the title plus twice text_margin, in
  /// pixels; otherwise the column's width.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;

  /// Draws \a string in \a rect as described above.
  /// \param string The text to draw, UTF-8; nothing is drawn for an empty one.
  /// \param owner The view drawn in; not used, the font is \a context's.
  /// \param context The canvas, font and text system to draw with.
  /// \param rect The field's rectangle; nothing is drawn if it is no wider than
  /// the margins.
  /// \param color The color to draw the text in.
  void draw_string(std::string_view string, View* owner,
                   look::DrawContext& context, gfx::Rect rect,
                   const gfx::Color& color);
  /// Sets the title.
  /// \param title The new title; may be empty. Not drawn anew by itself.
  void set_title(std::string_view title);
  /// The title.
  /// \return The title as given; empty for none.
  [[nodiscard]] const std::string& title() const;

  /// The space left and right of text.
  static constexpr float text_margin = 8.0F;

 private:
  std::string title_;
};

/// A field with a string (Haiku's BStringField) and, if it has one, an icon
/// before it (NewGUI).
class LIBNGUI_EXPORT StringField : public Field {
 public:
  /// A field with \a string.
  /// \param string The field's text, UTF-8.
  /// \param icon NewGUI: the icon before the text; the field keeps a copy.
  explicit StringField(std::string_view string,
                       std::optional<gfx::Icon> icon = std::nullopt);

  /// Sets the string.
  /// \param string The new text, UTF-8.
  void set_string(std::string_view string);
  /// The string.
  /// \return The text as given, not shortened.
  [[nodiscard]] const std::string& string() const;
  /// NewGUI: sets the icon before the text.
  /// \param icon The icon; std::nullopt for none.
  void set_icon(std::optional<gfx::Icon> icon);
  /// NewGUI: the icon before the text.
  /// \return The icon; std::nullopt for none.
  [[nodiscard]] const std::optional<gfx::Icon>& icon() const;

 private:
  std::string string_;
  std::optional<gfx::Icon> icon_;
};

/// A column of StringFields (Haiku's BStringColumn): each string is shortened
/// to fit the column; they sort without regard to the case of ASCII letters,
/// then by bytes. A field's icon is drawn at the left of the column, whatever
/// the alignment, and the string in the room after it.
///
/// Differences to Haiku: the shortened string is not kept in the field (Haiku's
/// SetClippedString() and HasClippedString() do not exist).
class LIBNGUI_EXPORT StringColumn : public TitledColumn {
 public:
  /// A column titled \a title, shortening strings with \a truncate.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param truncate Where a string too long for the column loses characters.
  /// \param alignment How the fields and the title are aligned in the column.
  StringColumn(std::string_view title, float width, float min_width,
               float max_width,
               text::TruncationMode truncate = text::TruncationMode::middle,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The icon, then the string, shortened to fit.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color to draw the text in.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Compares the strings as described above.
  /// \param field1 The first field, a StringField.
  /// \param field2 The second field, a StringField.
  /// \return Less than 0 if \a field1 comes first, more than 0 if \a field2
  /// does, 0 for equal strings.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a StringField.
  /// \param field The field to check; may be nullptr.
  /// \return true if \a field is a StringField, false otherwise (also for
  /// nullptr).
  [[nodiscard]] bool accepts_field(const Field* field) const override;
  /// The string.
  /// \param field The field, a StringField that accepts_field() accepted.
  /// \param into Receives the whole string; nothing happens for nullptr.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the icon, the string and the margins (of the title for
  /// nullptr).
  /// \param field The field to measure, a StringField; nullptr for the title.
  /// \param parent The view whose font measures the text; nullptr for the
  /// default text system's plain font.
  /// \return The width of the string plus twice text_margin, in pixels, and
  /// for an icon its width plus text_margin; for nullptr the width of the title
  /// plus the margins.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;

 private:
  text::TruncationMode truncate_;
};

/// A field with a point in time (Haiku's BDateField).
class LIBNGUI_EXPORT DateField : public Field {
 public:
  /// A field with \a time.
  /// \param time The point in time, in seconds since 1970 (UTC).
  explicit DateField(std::time_t time);

  /// Sets the time.
  /// \param time The new point in time, in seconds since 1970 (UTC).
  void set_unix_time(std::time_t time);
  /// The time, in seconds since 1970 (UTC).
  /// \return The point in time, in seconds since 1970 (UTC).
  [[nodiscard]] std::time_t unix_time() const;

 private:
  std::time_t time_;
};

/// A column of DateFields (Haiku's BDateColumn): each time in the local time
/// zone, written as the user's locale writes it (DateFormat, TimeFormat), as
/// long as it fits: the long date with the time, the short date with the time,
/// the short date, then the short date shortened. They sort by time.
class LIBNGUI_EXPORT DateColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  DateColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);

  /// The longest form that fits.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color to draw the text in.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Earlier first.
  /// \param field1 The first field, a DateField.
  /// \param field2 The second field, a DateField.
  /// \return Less than 0 if \a field1 is earlier, more than 0 if it is later, 0
  /// for the same time.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a DateField.
  /// \param field The field to check; may be nullptr.
  /// \return true if \a field is a DateField, false otherwise (also for
  /// nullptr).
  [[nodiscard]] bool accepts_field(const Field* field) const override;
  /// The longest form.
  /// \param field The field, a DateField that accepts_field() accepted.
  /// \param into Receives the long date with the time; nothing happens for
  /// nullptr.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the longest form and the margins.
  /// \param field The field to measure, a DateField; nullptr for the title.
  /// \param parent The view whose font measures the text; nullptr for the
  /// default text system's plain font.
  /// \return The width of the long date with the time plus twice text_margin,
  /// in pixels; for nullptr the width of the title plus the margins.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;

 private:
  [[nodiscard]] std::string format_time(std::time_t time, int form) const;

  locale::DateFormat date_format_;
  locale::TimeFormat time_format_;
};

/// A field with a size in bytes (Haiku's BSizeField).
class LIBNGUI_EXPORT SizeField : public Field {
 public:
  /// A field with \a size bytes.
  /// \param size The size, in bytes.
  explicit SizeField(std::uint64_t size);

  /// Sets the size.
  /// \param size The new size, in bytes.
  void set_size(std::uint64_t size);
  /// The size in bytes.
  /// \return The size, in bytes.
  [[nodiscard]] std::uint64_t size() const;

 private:
  std::uint64_t size_;
};

/// A column of SizeFields (Haiku's BSizeColumn): "512 bytes", "1.50 KiB", ...
/// up to TiB, with two decimals in the user's locale (NumberFormat). They sort
/// by size.
class LIBNGUI_EXPORT SizeColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  SizeColumn(std::string_view title, float width, float min_width,
             float max_width,
             layout::HorizontalAlignment alignment =
                 layout::HorizontalAlignment::left);

  /// The size, shortened to fit.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color to draw the text in.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Smaller first.
  /// \param field1 The first field, a SizeField.
  /// \param field2 The second field, a SizeField.
  /// \return Less than 0 if \a field1 is smaller, more than 0 if it is larger,
  /// 0 for the same size.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a SizeField.
  /// \param field The field to check; may be nullptr.
  /// \return true if \a field is a SizeField, false otherwise (also for
  /// nullptr).
  [[nodiscard]] bool accepts_field(const Field* field) const override;
  /// The size as drawn.
  /// \param field The field, a SizeField that accepts_field() accepted.
  /// \param into Receives the size as format_size() writes it; nothing happens
  /// for nullptr.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the size and the margins.
  /// \param field The field to measure, a SizeField; nullptr for the title.
  /// \param parent The view whose font measures the text; nullptr for the
  /// default text system's plain font.
  /// \return The width of the size as written plus twice text_margin, in
  /// pixels; for nullptr the width of the title plus the margins.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;

  /// \a size as the column writes it.
  /// \param size The size, in bytes.
  /// \return "N bytes" below 1024, else the size in KiB, MiB, GiB or TiB (the
  /// largest unit below which it is at least 1, TiB at most) with two decimals
  /// in the user's locale, e.g. "1.50 KiB".
  [[nodiscard]] static std::string format_size(std::uint64_t size);
};

/// A field with an integer (Haiku's BIntegerField).
class LIBNGUI_EXPORT IntegerField : public Field {
 public:
  /// A field with \a value.
  /// \param value The number.
  explicit IntegerField(std::int32_t value);

  /// Sets the value.
  /// \param value The new number.
  void set_value(std::int32_t value);
  /// The value.
  /// \return The number as given.
  [[nodiscard]] std::int32_t value() const;

 private:
  std::int32_t value_;
};

/// A column of IntegerFields (Haiku's BIntegerColumn): each number in the
/// user's locale (NumberFormat); they sort by value.
class LIBNGUI_EXPORT IntegerColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  IntegerColumn(std::string_view title, float width, float min_width,
                float max_width,
                layout::HorizontalAlignment alignment =
                    layout::HorizontalAlignment::left);

  /// The number, shortened to fit.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color to draw the text in.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// Smaller first.
  /// \param field1 The first field, an IntegerField.
  /// \param field2 The second field, an IntegerField.
  /// \return Less than 0 if \a field1 is smaller, more than 0 if it is larger,
  /// 0 for the same value.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is an IntegerField.
  /// \param field The field to check; may be nullptr.
  /// \return true if \a field is an IntegerField, false otherwise (also for
  /// nullptr).
  [[nodiscard]] bool accepts_field(const Field* field) const override;
  /// The number as drawn.
  /// \param field The field, an IntegerField that accepts_field() accepted.
  /// \param into Receives the number in the user's locale; nothing happens for
  /// nullptr.
  void get_field_text(Field* field, std::string* into) const override;
  /// The width of the number and the margins.
  /// \param field The field to measure, an IntegerField; nullptr for the title.
  /// \param parent The view whose font measures the text; nullptr for the
  /// default text system's plain font.
  /// \return The width of the number as written plus twice text_margin, in
  /// pixels; for nullptr the width of the title plus the margins.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;

 private:
  locale::NumberFormat number_format_;
};

/// A column that shows IntegerFields of 0 to 100 as a bar (Haiku's
/// GraphColumn): filled in the control highlight color as far as the value,
/// with the value and "%" centered on it.
class LIBNGUI_EXPORT GraphColumn : public IntegerColumn {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  GraphColumn(std::string_view title, float width, float min_width,
              float max_width,
              layout::HorizontalAlignment alignment =
                  layout::HorizontalAlignment::center);

  /// The bar with the value; values outside 0 to 100 are drawn as the nearest.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color The color of the bar's frame and the value.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// The value and "%".
  /// \param field The field, an IntegerField that accepts_field() accepted.
  /// \param into Receives the value, clamped to 0 to 100, and "%", e.g. "42%";
  /// nothing happens for nullptr.
  void get_field_text(Field* field, std::string* into) const override;
};

/// A field with a bitmap (Haiku's BBitmapField).
///
/// Differences to Haiku: the field shares the bitmap (Haiku: it points to one
/// the application keeps).
class LIBNGUI_EXPORT BitmapField : public Field {
 public:
  /// A field with \a bitmap (may be nullptr).
  /// \param bitmap The bitmap to show, shared with the caller; nullptr for
  /// none.
  explicit BitmapField(std::shared_ptr<const gfx::Bitmap> bitmap);
  /// NewGUI: a field with \a icon, drawn for the scale of the window.
  /// \param icon The icon to show; the field keeps a copy.
  explicit BitmapField(gfx::Icon icon);

  /// Sets the bitmap.
  /// \param bitmap The new bitmap, shared with the caller; nullptr for none.
  void set_bitmap(std::shared_ptr<const gfx::Bitmap> bitmap);
  /// The bitmap, or nullptr, as for a field with an icon.
  /// \return The bitmap, shared by the field and valid while the field holds
  /// it; nullptr for none.
  [[nodiscard]] const gfx::Bitmap* bitmap() const;
  /// NewGUI: the bitmap for the scale \a scale: the icon's, or else bitmap().
  /// \param scale The scale of the drawing (look::DrawContext::scale).
  /// \return The bitmap, valid while the field holds it or its icon; nullptr
  /// for none. Its size on the screen is Bitmap::logical_size().
  [[nodiscard]] const gfx::Bitmap* bitmap_for(float scale) const;

 private:
  std::shared_ptr<const gfx::Bitmap> bitmap_;
  std::optional<gfx::Icon> icon_;
};

/// A column of BBitmapFields (Haiku's BBitmapColumn): each bitmap aligned
/// horizontally, centered vertically and scaled down if it does not fit. They
/// do not sort (compare_fields() gives 0).
class LIBNGUI_EXPORT BitmapColumn : public TitledColumn {
 public:
  /// A column titled \a title.
  /// \param title The title, drawn in the header and the name in the menu of
  /// columns; may be empty.
  /// \param width Its width in pixels; kept between \a min_width and
  /// \a max_width.
  /// \param min_width The smallest width, in pixels.
  /// \param max_width The largest width, in pixels.
  /// \param alignment How the fields and the title are aligned in the column.
  BitmapColumn(std::string_view title, float width, float min_width,
               float max_width,
               layout::HorizontalAlignment alignment =
                   layout::HorizontalAlignment::left);

  /// The bitmap.
  /// \param field The field to draw, which accepts_field() accepted; owned by
  /// its row.
  /// \param owner The view drawn in, the list's row view; not used, the font is
  /// \a context's.
  /// \param context The canvas, look, font and environment to draw with, valid
  /// for this call only.
  /// \param rect The field's rectangle, in the coordinates of \a owner; the
  /// drawing is clipped to it.
  /// \param text_color Not used: a bitmap has its own colors.
  void draw_field(Field* field, View* owner, look::DrawContext& context,
                  gfx::Rect rect, const gfx::Color& text_color) override;
  /// 0.
  /// \param field1 The first field; not used.
  /// \param field2 The second field; not used.
  /// \return Always 0: bitmaps do not sort.
  int compare_fields(const Field* field1, const Field* field2) override;
  /// Whether \a field is a BitmapField.
  /// \param field The field to check; may be nullptr.
  /// \return true if \a field is a BitmapField, false otherwise (also for
  /// nullptr).
  [[nodiscard]] bool accepts_field(const Field* field) const override;
  /// The width of the bitmap and the margins.
  /// \param field The field to measure, a BitmapField; nullptr for the title.
  /// \param parent The view whose font measures the title; nullptr for the
  /// default text system's plain font.
  /// \return The bitmap's width (0 without one) plus twice text_margin, in
  /// pixels; for nullptr the width of the title plus the margins.
  [[nodiscard]] float get_preferred_width(Field* field,
                                          View* parent) const override;
};

}  // namespace ngui::widgets
