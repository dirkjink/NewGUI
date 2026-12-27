// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/widgets/column_types.hpp>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/locale/date_format.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/private/column_list_view_private.hpp>
#include <libngui/widgets/private/icon_place.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

// The forms of a date DateColumn tries, longest first.
constexpr int date_forms = 3;

// The width of text in the font of parent, the view the column measures for
// (Haiku: parent->StringWidth()).
float text_width(const View* parent, std::string_view text) {
  return parent != nullptr ? parent->string_width(text)
                           : text::TextSystem::get_default().string_width(
                                 text, text::FontRole::plain);
}

// The width of a column's title, in the font the look wants for titles; it is
// drawn in no other, whatever font \a parent has.
float title_width(const View* parent, std::string_view title) {
  const text::FontRole role = parent != nullptr
                                  ? parent->look().column_title_font_role()
                                  : text::FontRole::plain;
  return role == text::FontRole::plain
             ? text_width(parent, title)
             : text::TextSystem::get_default().string_width(title, role);
}

// The width of what \a column shows of \a field as text, with the margins.
float field_text_width(const Column& column, Field* field, const View* parent) {
  std::string text;
  column.get_field_text(field, &text);
  return text_width(parent, text) + (2 * TitledColumn::text_margin);
}

template <typename T>
int compare_values(T a, T b) {
  if (a < b) {
    return -1;
  }
  return a > b ? 1 : 0;
}

unsigned char fold_case(char c) {
  const auto byte = static_cast<unsigned char>(c);
  return byte >= 'A' && byte <= 'Z'
             ? static_cast<unsigned char>(byte - 'A' + 'a')
             : byte;
}

}  // namespace

TitledColumn::TitledColumn(std::string_view title, float width, float min_width,
                           float max_width,
                           layout::HorizontalAlignment alignment)
    : Column(width, min_width, max_width, alignment), title_(title) {}

void TitledColumn::draw_title(View* owner, look::DrawContext& context,
                              gfx::Rect rect, const gfx::Color& text_color) {
  draw_string(title_, owner, context, rect, text_color);
}

void TitledColumn::get_column_name(std::string* into) const {
  if (into != nullptr) {
    *into = title_;
  }
}

float TitledColumn::get_preferred_width(Field* field, View* parent) const {
  if (field != nullptr) {
    return Column::get_preferred_width(field, parent);
  }
  return title_width(parent, title_) + (2 * text_margin);
}

void TitledColumn::draw_string(std::string_view string, View* /* owner*/,
                               look::DrawContext& context, gfx::Rect rect,
                               const gfx::Color& color) {
  const text::TextSystem& text = context.text;
  const float available = rect.width() - (2 * text_margin);
  if (string.empty() || available <= 0) {
    return;
  }

  // in the font of the view drawn (Haiku: owner's)
  const text::Font* font = context.font;
  const std::string shown = details::ViewText::truncate(
      font, text, string, available, text::TruncationMode::end);
  const float width = details::ViewText::width(font, text, shown);

  float x = rect.x0 + text_margin;
  switch (alignment()) {
    case layout::HorizontalAlignment::right:
      x = rect.x1 - text_margin - width;
      break;
    case layout::HorizontalAlignment::center:
      x = rect.x0 + ((rect.width() - width) / 2);
      break;
    case layout::HorizontalAlignment::left:
    case layout::HorizontalAlignment::unset:
    case layout::HorizontalAlignment::use_full_width:
      break;
  }

  details::ViewText::shape(font, text, shown)
      .draw(context.canvas,
            {std::round(x), details::column_text_baseline(
                                rect, details::ViewText::height(font, text))},
            gfx::Paint{.color = color});
}

void TitledColumn::set_title(std::string_view title) { title_ = title; }

const std::string& TitledColumn::title() const { return title_; }

StringField::StringField(std::string_view string, std::optional<gfx::Icon> icon)
    : string_(string), icon_(std::move(icon)) {}

void StringField::set_string(std::string_view string) { string_ = string; }

const std::string& StringField::string() const { return string_; }

void StringField::set_icon(std::optional<gfx::Icon> icon) {
  icon_ = std::move(icon);
}

const std::optional<gfx::Icon>& StringField::icon() const { return icon_; }

StringColumn::StringColumn(std::string_view title, float width, float min_width,
                           float max_width, text::TruncationMode truncate,
                           layout::HorizontalAlignment alignment)
    : TitledColumn(title, width, min_width, max_width, alignment),
      truncate_(truncate) {}

void StringColumn::draw_field(Field* field, View* owner,
                              look::DrawContext& context, gfx::Rect rect,
                              const gfx::Color& text_color) {
  const auto* shown = dynamic_cast<StringField*>(field);
  const std::string& string = shown->string();
  if (const std::optional<gfx::Icon>& icon = shown->icon(); icon.has_value()) {
    const gfx::Size size = icon->size();
    const float x = rect.x0 + text_margin;
    if (x + size.w <= rect.x1) {
      icon->draw(
          context.canvas,
          details::icon_place(x, rect.y0 + ((rect.height() - size.h) / 2),
                              context.scale),
          context.scale);
    }
    rect.x0 += size.w + text_margin;
  }
  const float available = rect.width() - (2 * text_margin);
  if (available <= 0) {
    return;
  }

  draw_string(details::ViewText::truncate(context.font, context.text, string,
                                          available, truncate_),
              owner, context, rect, text_color);
}

int StringColumn::compare_fields(const Field* field1, const Field* field2) {
  const std::string& first = dynamic_cast<const StringField*>(field1)->string();
  const std::string& second =
      dynamic_cast<const StringField*>(field2)->string();

  const auto folded = std::lexicographical_compare_three_way(
      first.begin(), first.end(), second.begin(), second.end(),
      [](char a, char b) { return fold_case(a) <=> fold_case(b); });
  if (folded != 0) {
    return folded < 0 ? -1 : 1;
  }

  const int bytes = first.compare(second);
  return compare_values(bytes, 0);
}

bool StringColumn::accepts_field(const Field* field) const {
  return dynamic_cast<const StringField*>(field) != nullptr;
}

void StringColumn::get_field_text(Field* field, std::string* into) const {
  if (into != nullptr) {
    *into = dynamic_cast<StringField*>(field)->string();
  }
}

float StringColumn::get_preferred_width(Field* field, View* parent) const {
  if (field == nullptr) {
    return TitledColumn::get_preferred_width(field, parent);
  }
  const std::optional<gfx::Icon>& icon =
      dynamic_cast<StringField*>(field)->icon();
  return field_text_width(*this, field, parent) +
         (icon.has_value() ? icon->size().w + text_margin : 0.0F);
}

DateField::DateField(std::time_t time) : time_(time) {}

void DateField::set_unix_time(std::time_t time) { time_ = time; }

std::time_t DateField::unix_time() const { return time_; }

DateColumn::DateColumn(std::string_view title, float width, float min_width,
                       float max_width, layout::HorizontalAlignment alignment)
    : TitledColumn(title, width, min_width, max_width, alignment) {}

void DateColumn::draw_field(Field* field, View* owner,
                            look::DrawContext& context, gfx::Rect rect,
                            const gfx::Color& text_color) {
  const std::time_t time = dynamic_cast<DateField*>(field)->unix_time();
  const float available = rect.width() - (2 * text_margin);
  for (int form = 0; form < date_forms - 1; form++) {
    const std::string text = format_time(time, form);
    if (details::ViewText::width(context.font, context.text, text) <=
        available) {
      draw_string(text, owner, context, rect, text_color);
      return;
    }
  }
  // the shortest form, shortened by draw_string() if need be
  draw_string(format_time(time, date_forms - 1), owner, context, rect,
              text_color);
}

int DateColumn::compare_fields(const Field* field1, const Field* field2) {
  return compare_values(dynamic_cast<const DateField*>(field1)->unix_time(),
                        dynamic_cast<const DateField*>(field2)->unix_time());
}

bool DateColumn::accepts_field(const Field* field) const {
  return dynamic_cast<const DateField*>(field) != nullptr;
}

void DateColumn::get_field_text(Field* field, std::string* into) const {
  if (into != nullptr) {
    *into = format_time(dynamic_cast<DateField*>(field)->unix_time(), 0);
  }
}

float DateColumn::get_preferred_width(Field* field, View* parent) const {
  if (field == nullptr) {
    return TitledColumn::get_preferred_width(field, parent);
  }
  return field_text_width(*this, field, parent);
}

std::string DateColumn::format_time(std::time_t time, int form) const {
  switch (form) {
    case 0:
      return date_format_.format(time, locale::DateFormatStyle::long_form) +
             " " +
             time_format_.format(time, locale::TimeFormatStyle::short_form);
    case 1:
      return date_format_.format(time, locale::DateFormatStyle::short_form) +
             " " +
             time_format_.format(time, locale::TimeFormatStyle::short_form);
    default:
      return date_format_.format(time, locale::DateFormatStyle::short_form);
  }
}

SizeField::SizeField(std::uint64_t size) : size_(size) {}

void SizeField::set_size(std::uint64_t size) { size_ = size; }

std::uint64_t SizeField::size() const { return size_; }

SizeColumn::SizeColumn(std::string_view title, float width, float min_width,
                       float max_width, layout::HorizontalAlignment alignment)
    : TitledColumn(title, width, min_width, max_width, alignment) {}

void SizeColumn::draw_field(Field* field, View* owner,
                            look::DrawContext& context, gfx::Rect rect,
                            const gfx::Color& text_color) {
  draw_string(format_size(dynamic_cast<SizeField*>(field)->size()), owner,
              context, rect, text_color);
}

int SizeColumn::compare_fields(const Field* field1, const Field* field2) {
  return compare_values(dynamic_cast<const SizeField*>(field1)->size(),
                        dynamic_cast<const SizeField*>(field2)->size());
}

bool SizeColumn::accepts_field(const Field* field) const {
  return dynamic_cast<const SizeField*>(field) != nullptr;
}

void SizeColumn::get_field_text(Field* field, std::string* into) const {
  if (into != nullptr) {
    *into = format_size(dynamic_cast<SizeField*>(field)->size());
  }
}

float SizeColumn::get_preferred_width(Field* field, View* parent) const {
  if (field == nullptr) {
    return TitledColumn::get_preferred_width(field, parent);
  }
  return field_text_width(*this, field, parent);
}

std::string SizeColumn::format_size(std::uint64_t size) {
  if (size < 1024) {
    return std::to_string(size) + " bytes";
  }

  static constexpr auto units =
      std::to_array<const char*>({"KiB", "MiB", "GiB", "TiB"});
  auto value = static_cast<double>(size) / 1024;
  std::size_t unit = 0;
  while (value >= 1024 && unit + 1 < std::size(units)) {
    value /= 1024;
    unit++;
  }
  return locale::NumberFormat().format(value, 2) + " " + units.at(unit);
}

IntegerField::IntegerField(std::int32_t value) : value_(value) {}

void IntegerField::set_value(std::int32_t value) { value_ = value; }

std::int32_t IntegerField::value() const { return value_; }

IntegerColumn::IntegerColumn(std::string_view title, float width,
                             float min_width, float max_width,
                             layout::HorizontalAlignment alignment)
    : TitledColumn(title, width, min_width, max_width, alignment) {}

void IntegerColumn::draw_field(Field* field, View* owner,
                               look::DrawContext& context, gfx::Rect rect,
                               const gfx::Color& text_color) {
  draw_string(number_format_.format(
                  std::int64_t{dynamic_cast<IntegerField*>(field)->value()}),
              owner, context, rect, text_color);
}

int IntegerColumn::compare_fields(const Field* field1, const Field* field2) {
  return compare_values(dynamic_cast<const IntegerField*>(field1)->value(),
                        dynamic_cast<const IntegerField*>(field2)->value());
}

bool IntegerColumn::accepts_field(const Field* field) const {
  return dynamic_cast<const IntegerField*>(field) != nullptr;
}

void IntegerColumn::get_field_text(Field* field, std::string* into) const {
  if (into != nullptr) {
    *into = number_format_.format(
        std::int64_t{dynamic_cast<IntegerField*>(field)->value()});
  }
}

float IntegerColumn::get_preferred_width(Field* field, View* parent) const {
  if (field == nullptr) {
    return TitledColumn::get_preferred_width(field, parent);
  }
  return field_text_width(*this, field, parent);
}

GraphColumn::GraphColumn(std::string_view title, float width, float min_width,
                         float max_width, layout::HorizontalAlignment alignment)
    : IntegerColumn(title, width, min_width, max_width, alignment) {}

void GraphColumn::draw_field(Field* field, View* owner,
                             look::DrawContext& context, gfx::Rect rect,
                             const gfx::Color& text_color) {
  const std::int32_t value =
      std::clamp(dynamic_cast<IntegerField*>(field)->value(), 0, 100);

  // a frame inside the margins, two pixels off the row's edges
  const gfx::Rect frame = {rect.x0 + (text_margin / 2), rect.y0 + 2,
                           rect.x1 - (text_margin / 2), rect.y1 - 3};
  if (frame.width() < 2 || frame.height() < 2) {
    return;
  }

  const float filled =
      std::floor((frame.width() - 2) * static_cast<float>(value) / 100);
  context.canvas.fill_rect(
      {frame.x0 + 1, frame.y0 + 1, frame.x0 + 1 + filled, frame.y1 - 1},
      gfx::Paint{.color =
                     context.palette.get(look::ColorRole::control_highlight)});
  const gfx::Paint line{.color = text_color};
  context.canvas.fill_rect({frame.x0, frame.y0, frame.x1, frame.y0 + 1}, line);
  context.canvas.fill_rect({frame.x0, frame.y1 - 1, frame.x1, frame.y1}, line);
  context.canvas.fill_rect({frame.x0, frame.y0, frame.x0 + 1, frame.y1}, line);
  context.canvas.fill_rect({frame.x1 - 1, frame.y0, frame.x1, frame.y1}, line);

  draw_string(std::to_string(value) + "%", owner, context, rect, text_color);
}

void GraphColumn::get_field_text(Field* field, std::string* into) const {
  if (into != nullptr) {
    *into = std::to_string(std::clamp(
                dynamic_cast<IntegerField*>(field)->value(), 0, 100)) +
            "%";
  }
}

BitmapField::BitmapField(std::shared_ptr<const gfx::Bitmap> bitmap)
    : bitmap_(std::move(bitmap)) {}

BitmapField::BitmapField(gfx::Icon icon) : icon_(std::move(icon)) {}

void BitmapField::set_bitmap(std::shared_ptr<const gfx::Bitmap> bitmap) {
  bitmap_ = std::move(bitmap);
  icon_.reset();
}

const gfx::Bitmap* BitmapField::bitmap_for(float scale) const {
  return icon_.has_value() ? icon_->bitmap(scale).value_or(nullptr)
                           : bitmap_.get();
}

const gfx::Bitmap* BitmapField::bitmap() const { return bitmap_.get(); }

BitmapColumn::BitmapColumn(std::string_view title, float width, float min_width,
                           float max_width,
                           layout::HorizontalAlignment alignment)
    : TitledColumn(title, width, min_width, max_width, alignment) {}

void BitmapColumn::draw_field(Field* field, View* /* owner*/,
                              look::DrawContext& context, gfx::Rect rect,
                              const gfx::Color& /* text_color*/) {
  const gfx::Bitmap* bitmap =
      dynamic_cast<BitmapField*>(field)->bitmap_for(context.scale);
  if (bitmap == nullptr) {
    return;
  }

  const gfx::Size size = bitmap->logical_size();
  const float available = rect.width() - (2 * text_margin);
  if (size.w <= 0 || size.h <= 0 || available <= 0 || rect.height() <= 0) {
    return;
  }

  const float scale =
      std::min({1.0F, available / size.w, rect.height() / size.h});
  const float width = std::round(size.w * scale);
  const float height = std::round(size.h * scale);

  float x = rect.x0 + text_margin;
  switch (alignment()) {
    case layout::HorizontalAlignment::right:
      x = rect.x1 - text_margin - width;
      break;
    case layout::HorizontalAlignment::center:
      x = std::round(rect.x0 + ((rect.width() - width) / 2));
      break;
    case layout::HorizontalAlignment::left:
    case layout::HorizontalAlignment::unset:
    case layout::HorizontalAlignment::use_full_width:
      break;
  }
  const float y = std::round(rect.y0 + ((rect.height() - height) / 2));
  context.canvas.draw_image(bitmap->image(),
                            {0, 0, static_cast<float>(bitmap->pixel_width()),
                             static_cast<float>(bitmap->pixel_height())},
                            {x, y, x + width, y + height});
}

int BitmapColumn::compare_fields(const Field* /* field1*/,
                                 const Field* /* field2*/) {
  return 0;
}

bool BitmapColumn::accepts_field(const Field* field) const {
  return dynamic_cast<const BitmapField*>(field) != nullptr;
}

float BitmapColumn::get_preferred_width(Field* field, View* parent) const {
  if (field == nullptr) {
    return TitledColumn::get_preferred_width(field, parent);
  }
  const gfx::Bitmap* bitmap = dynamic_cast<BitmapField*>(field)->bitmap_for(1);
  return (bitmap != nullptr ? bitmap->logical_size().w : 0.0F) +
         (2 * text_margin);
}

}  // namespace ngui::widgets
