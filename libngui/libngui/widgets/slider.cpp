// SPDX-FileCopyrightText: 2001-2016 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Slider.cpp (commit b1d497bb69),
// without archiving, icons and the off-screen view (Haiku has it switched
// off, USE_OFF_SCREEN_VIEW 0); scripting is Control's. NewGUI:
// - The geometry is Haiku's in half-open rectangles: bar_frame(),
//   thumb_frame() and the positions name the same pixels.
// - Sizes are pixel counts: the public sizes are Haiku's plus 1; the
//   minimum size is cached in Haiku's convention.
// - Asynchronous tracking only; the modification message is sent with
//   invoke() (Haiku: InvokeNotify(..., B_CONTROL_MODIFIED)).
// - draw() does not fill the background; the view does (its view color).
// - Text is measured with TextSystem::get_default() and drawn with the
//   DrawContext's text system, in the view's font (the plain role until
//   View::set_font()).

#include <libngui/widgets/slider.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/private/press.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/widgets/range.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

// NewGUI: \a to - \a from without int32 overflow (Haiku subtracted the
// limits in int32).
float distance(std::int32_t from, std::int32_t to) {
  return static_cast<float>(static_cast<double>(to) - from);
}

// The most hash marks drawn, however long the bar is.
constexpr float most_hash_marks = 65536.0F;

// How many hash marks are drawn along \a length pixels at most: one for
// each pixel; none for a length that is no number.
std::int32_t marks_along(float length) {
  if (!(length >= 1.0F)) {
    return 0;
  }
  return static_cast<std::int32_t>(std::min(length, most_hash_marks));
}

// The height of \a view's font (Haiku's BView::GetFontHeight()).
text::FontHeight font_height_of(const View& view) {
  text::FontHeight height{};
  height = view.font_height();
  return height;
}

}  // namespace

Slider::Slider(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, ThumbStyle thumb_type,
               ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags),
      // NewGUI: reversed limits are swapped (Haiku kept them)
      min_value_(std::min(min_value, max_value)),
      max_value_(std::max(min_value, max_value)),
      style_(thumb_type),
      orientation_(layout::Orientation::horizontal) {
  init_bar_color();
  init_object();
  Slider::set_value(0);
}

Slider::Slider(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, layout::Orientation posture,
               ThumbStyle thumb_type, ResizingMode resizing_mode,
               ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags),
      // NewGUI: reversed limits are swapped (Haiku kept them)
      min_value_(std::min(min_value, max_value)),
      max_value_(std::max(min_value, max_value)),
      style_(thumb_type),
      orientation_(posture) {
  init_bar_color();
  init_object();
  Slider::set_value(0);
}

Slider::Slider(std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, layout::Orientation posture,
               ThumbStyle thumb_type, ViewFlags flags)
    : Control(name, label, std::move(message), flags),
      // NewGUI: reversed limits are swapped (Haiku kept them)
      min_value_(std::min(min_value, max_value)),
      max_value_(std::max(min_value, max_value)),
      style_(thumb_type),
      orientation_(posture) {
  init_bar_color();
  init_object();
  Slider::set_value(0);
}

void Slider::init_bar_color() {
  const look::Palette palette = look::Palette::current();
  Slider::set_bar_color(look().slider_bar_color(
      palette, palette.get(look::ColorRole::panel_background)));
  // NewGUI: the bar follows the application's colors until set
  default_bar_color_ = true;
  Slider::use_fill_color(false, nullptr);
}

void Slider::init_object() {
  location_ = {0, 0};
  initial_location_ = {0, 0};

  update_text_.clear();
  min_size_ = {-1, -1};
  max_update_text_width_ = -1.0F;
}

void Slider::attached_to_window() {
  Control::attached_to_window();

  // Haiku's AdoptSystemColors()
  set_view_color(look::ColorRole::panel_background);

  // NewGUI: the default bar in the colors of the window's look, which may
  // be another than the one it was made with (18.13, L18)
  if (default_bar_color_) {
    const look::Palette palette = look::Palette::current();
    bar_color_ = look().slider_bar_color(
        palette, palette.get(look::ColorRole::panel_background));
  }

  resize_to_preferred();

  // Makes sure the value is within the bounds.
  const std::int32_t value = this->value();
  set_value(value);
  // Makes sure the thumb is where the value is.
  set_location_for_value(this->value());
  update_text_changed();
}

void Slider::frame_resized(float w, float h) {
  Control::frame_resized(w, h);

  if (bounds().x1 <= 1.0F || bounds().y1 <= 1.0F) {
    return;
  }

  invalidate();
}

void Slider::key_down(std::string_view bytes) {
  if (!is_enabled() || is_hidden() || bytes.empty()) {
    return;
  }

  // NewGUI: in 64 bits, the step must not overflow at the limits
  std::int64_t new_value = value();

  switch (bytes[0]) {
    case keys::left_arrow:
    case keys::down_arrow:
      new_value -= key_increment_value();
      break;

    case keys::right_arrow:
    case keys::up_arrow:
      new_value += key_increment_value();
      break;

    case keys::home:
      new_value = min_value_;
      break;

    case keys::end:
      new_value = max_value_;
      break;

    default:
      // NewGUI: past Control::key_down(), whose Space and Enter would set
      // the value to 0 or 1 (as ChannelSlider and ColorControl)
      // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, see above
      View::key_down(bytes);
      return;
  }

  new_value = std::max<std::int64_t>(new_value, min_value_);

  new_value = std::min<std::int64_t>(new_value, max_value_);

  if (new_value != value()) {
    moved_by_key_ = true;
    set_value(static_cast<std::int32_t>(new_value));
    if (modification_message() != nullptr) {
      (void)invoke(modification_message());
    }
  }
}

void Slider::key_up(std::string_view /* bytes*/) {
  // NewGUI: after a key that moved the value only, and once. Haiku compared
  // the thumb with its place at the last key or press, so that a set_value()
  // of the program, or a drag, sent the message with the next key released
  // (ADR-140).
  if (moved_by_key_) {
    moved_by_key_ = false;
    // The last key_down event triggered the modification message or no
    // notification at all, we may also have sent the modification message
    // continually while the user kept pressing the key. In either case,
    // finish with the final message to make the behavior consistent with
    // changing the value by mouse.
    (void)invoke();
  }
}

// Makes sure the \a point is within valid bounds. Returns \c true if the
// relevant coordinate (depending on the orientation of the slider) differs from
// \a compare_point.
bool Slider::constrain_point(gfx::Point& point,
                             gfx::Point compare_point) const {
  if (orientation_ == layout::Orientation::horizontal) {
    if (point.x != compare_point.x) {
      if (point.x < min_position()) {
        point.x = min_position();
      } else if (point.x > max_position()) {
        point.x = max_position();
      }

      return true;
    }
  } else {
    if (point.y != compare_point.y) {
      if (point.y > min_position()) {
        point.y = min_position();
      } else if (point.y < max_position()) {
        point.y = max_position();
      }

      return true;
    }
  }

  return false;
}

void Slider::mouse_down(gfx::Point point) {
  if (!is_enabled()) {
    return;
  }

  // NewGUI: for a press beside the bar and the thumb too, which moves the
  // value as well (Haiku compared it with the press before)
  initial_location_ = location();

  constrain_point(point, initial_location_);
  set_value(value_for_point(point));

  if (location() != initial_location_ && modification_message() != nullptr) {
    // an override may destroy the slider (ADR-150)
    const ngui::details::ViewWatch watch(this);
    (void)invoke(modification_message());
    if (watch.destroyed()) {
      return;
    }
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void Slider::mouse_up(gfx::Point point) {
  if (is_tracking()) {
    set_tracking(false);
    // last: an override may destroy the slider (ADR-150)
    if (location() != initial_location_) {
      (void)invoke();
    }
  } else {
    Control::mouse_up(point);
  }
}

void Slider::mouse_moved(gfx::Point point, MouseTransit transit,
                         const Message* message) {
  details::follow_hover(*this, thumb_frame(), point, transit, thumb_hover_);

  // NewGUI: a slider disabled during the drag keeps its value, as
  // ChannelSlider does
  if (is_enabled() && is_tracking()) {
    if (constrain_point(point, location())) {
      const std::int32_t value = value_for_point(point);
      if (value != this->value()) {
        set_value(value);
        if (modification_message() != nullptr) {
          (void)invoke(modification_message());
        }
      }
    }
  } else {
    Control::mouse_moved(point, transit, message);
  }
}

void Slider::set_label(std::string_view label) { Control::set_label(label); }

void Slider::set_limit_labels(std::string_view min_label,
                              std::string_view max_label) {
  // copies before either label changes: the views may point into the
  // slider's own labels, crosswise
  std::string new_min_label(min_label);
  std::string new_max_label(max_label);
  min_limit_label_ = std::move(new_min_label);
  max_limit_label_ = std::move(new_max_label);

  invalidate();

  // Haiku: a slider that is in no layout takes its preferred size when its
  // limit labels change.
  if (ngui::details::invalidate_layout_of(*this) &&
      !flags().has(ViewFlag::supports_layout)) {
    resize_to_preferred();
  }
}

const std::string& Slider::min_limit_label() const { return min_limit_label_; }

const std::string& Slider::max_limit_label() const { return max_limit_label_; }

void Slider::set_value(std::int32_t value) {
  value = std::max(value, min_value_);

  value = std::min(value, max_value_);

  if (value == this->value()) {
    return;
  }

  set_location_for_value(value);

  Control::set_value_no_update(value);

  // NewGUI: the whole view is recorded anew (11.4), no invalid area.
  invalidate();

  update_text_changed();
}

std::int32_t Slider::value_for_point(gfx::Point location) const {
  float min = 0.0F;
  float max = 0.0F;
  float position = 0.0F;
  if (orientation_ == layout::Orientation::horizontal) {
    min = min_position();
    max = max_position();
    position = location.x;
  } else {
    max = min_position();
    min = max_position();
    position = min + (max - location.y);
  }

  position = std::max(position, min);

  position = std::min(position, max);

  // NewGUI: no room to move gives the minimum (Haiku divided by zero)
  if (max <= min) {
    return min_value_;
  }

  // NewGUI: the range without int32 overflow, the value within the limits
  // (Haiku overflowed for wide limits)
  const float value = std::round(
      ((position - min) * distance(min_value_, max_value_) / (max - min)) +
      static_cast<float>(min_value_));
  return static_cast<std::int32_t>(std::clamp(static_cast<double>(value),
                                              static_cast<double>(min_value_),
                                              static_cast<double>(max_value_)));
}

void Slider::set_position(float position) {
  // NewGUI: NaN keeps the value (ADR-138); it would pass both comparisons
  // and the clamp and be converted to int32
  if (std::isnan(position)) {
    return;
  }
  if (position <= 0.0F) {
    set_value(min_value_);
  } else if (position >= 1.0F) {
    set_value(max_value_);
  } else {
    set_value(static_cast<std::int32_t>(std::clamp(
        static_cast<double>((position * distance(min_value_, max_value_)) +
                            static_cast<float>(min_value_)),
        static_cast<double>(min_value_), static_cast<double>(max_value_))));
  }
}

float Slider::position() const {
  float range = distance(min_value_, max_value_);
  if (range == 0.0F) {
    range = 1.0F;
  }

  return distance(min_value_, value()) / range;
}

Range<std::int32_t> Slider::range() const {
  return {.min = min_value_, .max = max_value_};
}

void Slider::draw(look::DrawContext& context) {
  // NewGUI: the view color is filled by the view (Haiku filled the area
  // outside the bar here).
  draw_slider(context);
}

void Slider::draw_slider(look::DrawContext& context) {
  draw_bar(context);
  draw_hash_marks(context);
  draw_thumb(context);
  draw_focus_mark(context);
  draw_text(context);
}

void Slider::draw_bar(look::DrawContext& context) {
  const gfx::Rect frame = bar_frame();
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = this->look();
  const look::ControlStateFlags flags = look_state();

  const gfx::Color right_fill_color = bar_color_;
  const gfx::Color left_fill_color = use_fill_color_ ? fill_color_ : bar_color_;
  look.draw_slider_bar(context, frame, base, left_fill_color, right_fill_color,
                       position(), flags, orientation_);
}

void Slider::draw_hash_marks(look::DrawContext& context) {
  if (hash_marks_ == HashMarkLocation::none) {
    return;
  }

  gfx::Rect frame = hash_marks_frame();
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = this->look();
  const look::ControlStateFlags flags = look_state();

  // NewGUI: at most one mark for each pixel along the bar. The looks draw
  // two lines for every mark, so a number from a computation (one mark per
  // unit of a wide range) must not decide how long the window's thread
  // draws.
  const std::int32_t count =
      std::min(hash_mark_count_,
               marks_along(orientation_ == layout::Orientation::horizontal
                               ? frame.width()
                               : frame.height()));
  look.draw_slider_hash_marks(context, frame, base, count, hash_marks_, flags,
                              orientation_);
}

void Slider::draw_thumb(look::DrawContext& context) {
  if (style() == ThumbStyle::block) {
    draw_block_thumb(context);
  } else {
    draw_triangle_thumb(context);
  }
}

void Slider::draw_focus_mark(look::DrawContext& context) {
  if (!is_focus()) {
    return;
  }

  const gfx::Rect frame = thumb_frame();
  const gfx::Color color =
      context.palette.get(look::ColorRole::keyboard_navigation);

  if (style_ == ThumbStyle::block) {
    context.canvas.stroke_rect(
        {frame.x0 + 2, frame.y0 + 2, frame.x1 - 3, frame.y1 - 3},
        gfx::Paint{.color = color});
  } else if (orientation_ == layout::Orientation::horizontal) {
    gfx::details::draw_pixel_line(context.canvas, {frame.x0, frame.y1 + 1},
                                  {frame.x1 - 1, frame.y1 + 1}, color);
  } else {
    gfx::details::draw_pixel_line(context.canvas, {frame.x0 - 2, frame.y0},
                                  {frame.x0 - 2, frame.y1 - 1}, color);
  }
}

void Slider::draw_text(look::DrawContext& context) {
  // the last column and row of pixels, from which Haiku measures
  const float right = bounds().x1 - 1;
  const float bottom = bounds().y1 - 1;
  const float width = bounds().width() - 1;
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);
  const look::ControlLook& look = this->look();
  const look::ControlStateFlags flags = look_state();

  const text::TextSystem& text_system = context.text;
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), text_system);
  const auto string_width = [&](std::string_view string) {
    return details::ViewText::width(own_font(), text_system, string);
  };

  if (orientation() == layout::Orientation::horizontal) {
    if (!label().empty()) {
      look.draw_label(context, label(), base, flags,
                      gfx::Point{0.0F, std::ceil(font_height.ascent)}, &text);
    }

    // the update text is updated in set_value() only
    if (!update_text_.empty()) {
      look.draw_label(context, update_text_, base, flags,
                      gfx::Point{right - string_width(update_text_),
                                 std::ceil(font_height.ascent)},
                      &text);
    }

    if (!min_limit_label_.empty()) {
      look.draw_label(context, min_limit_label_, base, flags,
                      gfx::Point{0.0F, bottom - font_height.descent}, &text);
    }

    if (!max_limit_label_.empty()) {
      look.draw_label(context, max_limit_label_, base, flags,
                      gfx::Point{right - string_width(max_limit_label_),
                                 bottom - font_height.descent},
                      &text);
    }
  } else {
    const float line_height = std::ceil(font_height.ascent) +
                              std::ceil(font_height.descent) +
                              std::ceil(font_height.leading);
    float base_line = std::ceil(font_height.ascent);

    if (!label().empty()) {
      look.draw_label(
          context, label(), base, flags,
          gfx::Point{(width - string_width(label())) / 2.0F, base_line}, &text);
      base_line += line_height;
    }

    if (!max_limit_label_.empty()) {
      look.draw_label(
          context, max_limit_label_, base, flags,
          gfx::Point{(width - string_width(max_limit_label_)) / 2.0F,
                     base_line},
          &text);
    }

    base_line = bottom - std::ceil(font_height.descent);

    if (!min_limit_label_.empty()) {
      look.draw_label(
          context, min_limit_label_, base, flags,
          gfx::Point{(width - string_width(min_limit_label_)) / 2.0F,
                     base_line},
          &text);
      base_line -= line_height;
    }

    if (!update_text_.empty()) {
      look.draw_label(
          context, update_text_, base, flags,
          gfx::Point{(width - string_width(update_text_)) / 2.0F, base_line},
          &text);
    }
  }
}

std::string Slider::update_text() const { return {}; }

void Slider::update_text_changed() {
  // update text label (NewGUI: the whole view is recorded anew, so there
  // is no area to invalidate)
  const std::string old_update_text = update_text_;
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  update_text_ = update_text();
  if (update_text_ != old_update_text) {
    invalidate();
  }

  const float old_max_update_text_width = max_update_text_width_;
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  max_update_text_width_ = max_update_text_width();
  if (old_max_update_text_width != max_update_text_width_) {
    invalidate_layout();
  }
}

gfx::Rect Slider::bar_frame() const {
  gfx::Rect frame = bounds();

  const text::FontHeight font_height = font_height_of(*this);

  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  const float leading = std::ceil(font_height.leading);

  float thumb_inset = 0.0F;
  if (style_ == ThumbStyle::block) {
    thumb_inset = 8.0F;
  } else {
    thumb_inset = 7.0F;
  }
  // NewGUI: room for the look's thumb at the ends (18.14)
  if (const std::optional<gfx::Size> thumb = look_thumb_size()) {
    const float along =
        orientation() == layout::Orientation::horizontal ? thumb->w : thumb->h;
    thumb_inset = std::max(thumb_inset, std::floor((along - 1) / 2));
  }

  const bool has_label = !label().empty();
  if (orientation() == layout::Orientation::horizontal) {
    frame.x0 = thumb_inset;
    frame.y0 =
        6.0F + (has_label || !update_text_.empty() ? text_height + 4.0F : 0.0F);
    frame.x1 -= thumb_inset;
    frame.y1 = frame.y0 + bar_thickness_ + 1;
  } else {
    frame.x0 = std::floor((frame.width() - 1 - bar_thickness_) / 2.0F);
    frame.y0 = thumb_inset;
    if (has_label) {
      frame.y0 += text_height;
    }

    if (!max_limit_label_.empty()) {
      frame.y0 += text_height;
      if (has_label) {
        frame.y0 += leading;
      }
    }

    frame.x1 = frame.x0 + bar_thickness_ + 1;
    frame.y1 -= thumb_inset;
    if (!min_limit_label_.empty()) {
      frame.y1 -= text_height;
    }

    if (!update_text_.empty()) {
      frame.y1 -= text_height;
      if (!min_limit_label_.empty()) {
        frame.y1 -= leading;
      }
    }
  }

  return frame;
}

gfx::Rect Slider::hash_marks_frame() const {
  gfx::Rect frame = bar_frame();

  if (orientation_ == layout::Orientation::horizontal) {
    frame.y0 -= 6.0F;
    frame.y1 += 6.0F;
  } else {
    frame.x0 -= 6.0F;
    frame.x1 += 6.0F;
  }

  return frame;
}

gfx::Rect Slider::thumb_frame() const {
  gfx::Rect frame = bounds();

  const text::FontHeight font_height = font_height_of(*this);

  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);

  const bool has_label = !label().empty();
  // NewGUI: a block thumb of the look's size, centered on the position and
  // on the bar (18.14)
  if (const std::optional<gfx::Size> thumb =
          style_ == ThumbStyle::block ? look_thumb_size() : std::nullopt) {
    const gfx::Rect bar = bar_frame();
    const float position =
        std::floor((this->position() * (max_position() - min_position())) +
                   min_position());
    if (orientation() == layout::Orientation::horizontal) {
      frame.x0 = position - std::floor((thumb->w - 1) / 2);
      frame.x1 = frame.x0 + thumb->w;
      frame.y0 = std::round(((bar.y0 + bar.y1) / 2) - (thumb->h / 2));
      frame.y1 = frame.y0 + thumb->h;
    } else {
      frame.y0 = position - std::floor((thumb->h - 1) / 2);
      frame.y1 = frame.y0 + thumb->h;
      frame.x0 = std::round(((bar.x0 + bar.x1) / 2) - (thumb->w / 2));
      frame.x1 = frame.x0 + thumb->w;
    }
    return frame;
  }

  if (style_ == ThumbStyle::block) {
    if (orientation() == layout::Orientation::horizontal) {
      frame.x0 = std::floor((position() * (max_position() - min_position())) +
                            min_position()) -
                 8;
      frame.y0 = 2 + (has_label || !update_text_.empty() ? text_height + 4 : 0);
      frame.x1 = frame.x0 + 18;
      frame.y1 = frame.y0 + bar_thickness_ + 8;
    } else {
      frame.x0 = std::floor((frame.width() - 1 - bar_thickness_) / 2) - 4;
      frame.y0 = std::floor((position() * (max_position() - min_position())) +
                            min_position()) -
                 8;
      frame.x1 = frame.x0 + bar_thickness_ + 8;
      frame.y1 = frame.y0 + 18;
    }
  } else {
    if (orientation() == layout::Orientation::horizontal) {
      frame.x0 = std::floor((position() * (max_position() - min_position())) +
                            min_position()) -
                 6;
      frame.x1 = frame.x0 + 13;
      frame.y0 = 3 + bar_thickness_ + (has_label ? text_height + 4 : 0);
      frame.y1 = frame.y0 + 9;
    } else {
      frame.x0 = std::floor((frame.width() - 1 + bar_thickness_) / 2) - 3;
      frame.y0 = std::floor(position() * (max_position() - min_position())) +
                 min_position() - 6;
      frame.x1 = frame.x0 + 9;
      frame.y1 = frame.y0 + 13;
    }
  }

  return frame;
}

void Slider::get_preferred_size(float* width, float* height) {
  const gfx::Size preferred_size = this->preferred_size();

  if (orientation() == layout::Orientation::horizontal) {
    if (width != nullptr) {
      // NOTE: For compatibility reasons, a horizontal Slider
      // never shrinks horizontally. This only affects applications
      // which do not use the new layout system.
      *width = std::max(bounds().width(), preferred_size.w);
    }

    if (height != nullptr) {
      *height = preferred_size.h;
    }
  } else {
    if (width != nullptr) {
      *width = preferred_size.w;
    }
    if (height != nullptr) {
      // NOTE: Similarly, a vertical Slider never shrinks
      // vertically. This only affects applications which do not
      // use the new layout system.
      *height = std::max(bounds().height(), preferred_size.h);
    }
  }
}

void Slider::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* Slider::modification_message() { return modification_message_.get(); }

const Message* Slider::modification_message() const {
  return modification_message_.get();
}

void Slider::set_snooze_amount(std::int32_t snooze_time) {
  if (snooze_time < 10000) {
    snooze_time = 10000;
  } else if (snooze_time > 1000000) {
    snooze_time = 1000000;
  }

  snooze_amount_ = snooze_time;
}

std::int32_t Slider::snooze_amount() const { return snooze_amount_; }

void Slider::set_key_increment_value(std::int32_t increment_value) {
  key_increment_value_ = increment_value;
}

std::int32_t Slider::key_increment_value() const {
  return key_increment_value_;
}

void Slider::set_hash_mark_count(std::int32_t hash_mark_count) {
  // NewGUI: a negative number is none (ADR-138)
  hash_mark_count_ = std::max(hash_mark_count, 0);
  invalidate();
}

std::int32_t Slider::hash_mark_count() const { return hash_mark_count_; }

void Slider::set_hash_marks(HashMarkLocation where) {
  hash_marks_ = where;
  // no invalidate_layout(): the hash marks do not change the control's size
  invalidate();
}

HashMarkLocation Slider::hash_marks() const { return hash_marks_; }

void Slider::set_style(ThumbStyle style) {
  style_ = style;
  invalidate();
  invalidate_layout();
}

ThumbStyle Slider::style() const { return style_; }

void Slider::set_bar_color(gfx::Color bar_color) {
  bar_color_ = bar_color;
  default_bar_color_ = false;
  invalidate();
}

void Slider::message_received(Message* message) {
  // NewGUI: the default bar in the application's new colors
  if (message->what == msg_colors_updated && default_bar_color_) {
    const look::Palette palette = look::Palette::current();
    bar_color_ = look().slider_bar_color(
        palette, palette.get(look::ColorRole::panel_background));
  }
  Control::message_received(message);
}

gfx::Color Slider::bar_color() const { return bar_color_; }

void Slider::use_fill_color(bool use_fill, const gfx::Color* bar_color) {
  use_fill_color_ = use_fill;

  if (use_fill && (bar_color != nullptr)) {
    fill_color_ = *bar_color;
  }

  invalidate();
}

bool Slider::fill_color(gfx::Color* bar_color) const {
  if ((bar_color != nullptr) && use_fill_color_) {
    *bar_color = fill_color_;
  }

  return use_fill_color_;
}

layout::Orientation Slider::orientation() const { return orientation_; }

void Slider::set_orientation(layout::Orientation posture) {
  if (orientation_ == posture) {
    return;
  }

  orientation_ = posture;
  invalidate();
  invalidate_layout();
}

float Slider::bar_thickness() const { return bar_thickness_; }

void Slider::set_bar_thickness(float thickness) {
  // NewGUI: a thickness that is no finite number keeps the thickness
  // (ADR-138); NaN would pass the comparison and be stored
  if (!std::isfinite(thickness)) {
    return;
  }
  if (thickness < 1.0F) {
    thickness = 1.0F;
  } else {
    thickness = std::round(thickness);
  }

  if (thickness != bar_thickness_) {
    bar_thickness_ = thickness;
    invalidate();
    invalidate_layout();
  }
}

void Slider::set_range(std::int32_t minimum, std::int32_t maximum) {
  // NewGUI: reversed limits are a programming error and change nothing
  // (ADR-141); Haiku ignored them silently
  assert(minimum <= maximum &&
         "set_range() with the minimum above the maximum");
  if (minimum > maximum) {
    return;
  }
  if (minimum == min_value_ && maximum == max_value_) {
    return;
  }
  min_value_ = minimum;
  max_value_ = maximum;

  const std::int32_t value = std::clamp(this->value(), minimum, maximum);
  if (value != this->value()) {
    set_value(value);
  } else {
    // NewGUI: the thumb's place depends on the limits too (Haiku drew
    // anew only for a new value)
    invalidate();
  }
}

float Slider::max_update_text_width() {
  // very simplistic implementation that assumes the string will be widest
  // at the maximum value
  const std::int32_t value = this->value();
  set_value_no_update(max_value_);
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  const float width = string_width(update_text());
  set_value_no_update(value);
  // in case the derived class uses a fixed buffer, the contents
  // should be reset for the old value
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  (void)update_text();

  return width;
}

gfx::Size Slider::min_size() {
  const gfx::Size min_size = validate_min_size();
  // NewGUI: pixel counts
  return layout::LayoutUtils::compose_size(
      explicit_min_size(), gfx::Size{min_size.w + 1, min_size.h + 1});
}

gfx::Size Slider::max_size() {
  gfx::Size max_size = validate_min_size();
  // NewGUI: pixel counts
  max_size = {max_size.w + 1, max_size.h + 1};
  if (orientation_ == layout::Orientation::horizontal) {
    max_size.w = layout::size_unlimited;
  } else {
    max_size.h = layout::size_unlimited;
  }

  return layout::LayoutUtils::compose_size(explicit_max_size(), max_size);
}

gfx::Size Slider::preferred_size() {
  gfx::Size preferred_size = validate_min_size();
  if (orientation_ == layout::Orientation::horizontal) {
    preferred_size.w = std::max(100.0F, preferred_size.w);
  } else {
    preferred_size.h = std::max(100.0F, preferred_size.h);
  }

  // NewGUI: pixel counts
  return layout::LayoutUtils::compose_size(
      explicit_preferred_size(),
      gfx::Size{preferred_size.w + 1, preferred_size.h + 1});
}

void Slider::layout_invalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  min_size_ = {-1, -1};
}

void Slider::draw_block_thumb(look::DrawContext& context) {
  gfx::Rect frame = thumb_frame();
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (thumb_hover_) {
    flags |= look::ControlState::hover;
  }

  look.draw_slider_thumb(context, frame, base, flags, orientation_);
}

void Slider::draw_triangle_thumb(look::DrawContext& context) {
  gfx::Rect frame = thumb_frame();
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  const look::ControlLook& look = this->look();
  const look::ControlStateFlags flags = look_state();

  look.draw_slider_triangle(context, frame, base, flags, orientation_);
}

gfx::Point Slider::location() const { return location_; }

void Slider::set_location_for_value(std::int32_t value) {
  gfx::Point loc{};
  float range = distance(min_value_, max_value_);
  if (range == 0) {
    range = 1;
  }

  const float pos =
      distance(min_value_, value) / range * (max_position() - min_position());

  if (orientation_ == layout::Orientation::horizontal) {
    loc.x = std::ceil(min_position() + pos);
    loc.y = 0;
  } else {
    loc.x = 0;
    loc.y = std::floor(max_position() - pos);
  }
  location_ = loc;
}

// NewGUI: the look's size of a block thumb (18.14), pixel counts.
std::optional<gfx::Size> Slider::look_thumb_size() const {
  return look().slider_thumb_size(text::TextSystem::get_default(),
                                  orientation_);
}

float Slider::min_position() const {
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  const gfx::Rect bar = bar_frame();
  if (orientation_ == layout::Orientation::horizontal) {
    return bar.x0 + 1.0F;
  }

  return bar.y1 - 2.0F;
}

float Slider::max_position() const {
  // from the constructors' set_value(0) the slider's own function is meant
  // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
  const gfx::Rect bar = bar_frame();
  if (orientation_ == layout::Orientation::horizontal) {
    return bar.x1 - 2.0F;
  }

  return bar.y0 + 1.0F;
}

gfx::Size Slider::validate_min_size() {
  if (min_size_.w >= 0) {
    // the preferred size is up to date
    return min_size_;
  }

  const text::FontHeight font_height = font_height_of(*this);

  if (max_update_text_width_ < 0.0F) {
    max_update_text_width_ = max_update_text_width();
  }

  const bool has_label = !label().empty();
  if (orientation() == layout::Orientation::horizontal) {
    min_size_ = horizontal_min_size(font_height, has_label);
  } else {
    // B_VERTICAL
    min_size_ = vertical_min_size(font_height, has_label);
  }

  reset_layout_invalidation();

  return min_size_;
}

// validate_min_size() of a horizontal slider.
gfx::Size Slider::horizontal_min_size(const text::FontHeight& font_height,
                                      bool has_label) const {
  float width = 0.0F;
  float height = 12.0F + bar_thickness_;
  std::int32_t rows = 0;

  float label_width = 0;
  std::int32_t label_rows = 0;
  const float label_spacing = string_width("M") * 2;
  if (has_label) {
    label_width = string_width(label());
    label_rows = 1;
  }
  if (max_update_text_width_ > 0.0F) {
    if (label_width > 0) {
      label_width += label_spacing;
    }
    label_width += max_update_text_width_;
    label_rows = 1;
  }
  rows += label_rows;

  if (!min_limit_label().empty()) {
    width = string_width(min_limit_label());
  }
  if (!max_limit_label().empty()) {
    // some space between the labels
    if (!min_limit_label().empty()) {
      width += label_spacing;
    }

    width += string_width(max_limit_label());
  }

  width = std::max(label_width, width);
  width = std::max(width, 32.0F);

  if (!min_limit_label().empty() || !max_limit_label().empty()) {
    rows++;
  }

  height += static_cast<float>(rows) * (std::ceil(font_height.ascent) +
                                        std::ceil(font_height.descent) + 4.0F);

  return {width, height};
}

// validate_min_size() of a vertical slider.
gfx::Size Slider::vertical_min_size(const text::FontHeight& font_height,
                                    bool has_label) const {
  float width = 12.0F + bar_thickness_;
  float height = 32.0F;

  const float line_height_no_leading =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  const float line_height =
      line_height_no_leading + std::ceil(font_height.leading);

  // find largest label
  float label_width = 0;
  if (has_label) {
    label_width = string_width(label());
    height += line_height_no_leading;
  }
  if (!max_limit_label().empty()) {
    label_width = std::max(label_width, string_width(max_limit_label()));
    height += has_label ? line_height : line_height_no_leading;
  }
  if (!min_limit_label().empty()) {
    label_width = std::max(label_width, string_width(min_limit_label()));
    height += line_height_no_leading;
  }
  if (max_update_text_width_ > 0.0F) {
    label_width = std::max(label_width, max_update_text_width_);
    height += !min_limit_label().empty() ? line_height : line_height_no_leading;
  }

  width = std::max(label_width, width);

  return {width, height};
}

void Slider::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::slider;
  const Range<std::int32_t> limits = range();
  info->numeric_value = value();
  info->minimum = limits.min;
  info->maximum = limits.max;
  info->step = key_increment_value();
  info->value = update_text();
  info->actions.clear(accessibility::AccessibleAction::click);
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::increment |
                     accessibility::AccessibleAction::decrement |
                     accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> Slider::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action != accessibility::AccessibleAction::increment &&
      action != accessibility::AccessibleAction::decrement &&
      action != accessibility::AccessibleAction::set_value) {
    // Past Control's Click, cleared above.
    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    return View::perform_accessible_action(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the slider is disabled");
  }
  if (action == accessibility::AccessibleAction::set_value) {
    const auto number = data.find_double("number");
    if (!number.has_value()) {
      return failure(ErrorCode::invalid_argument,
                     "SetValue needs a \"number\"");
    }
    const double clamped = std::clamp(*number, -2147483648.0, 2147483647.0);
    set_value(static_cast<std::int32_t>(std::lround(clamped)));
    (void)invoke();
    return {};
  }
  // as the arrow keys do
  key_down(std::string(1, action == accessibility::AccessibleAction::increment
                              ? keys::right_arrow
                              : keys::left_arrow));
  return {};
}

}  // namespace ngui::widgets
