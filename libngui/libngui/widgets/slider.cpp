/*
 * Copyright 2001-2016 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Slider.cpp (commit b1d497bb69),
 * without archiving, scripting, icons and the off-screen view (Haiku has it
 * switched off, USE_OFF_SCREEN_VIEW 0). NewGUI (see Slider.h):
 * - The geometry is Haiku's: BarFrame(), ThumbFrame() and the positions
 *   are computed with inclusive rectangles (compat::BRect) and converted
 *   at the public interface (FromBRect / ToBRect), so the pixels are the
 *   same; the focus mark is drawn through CompatView.
 * - Sizes are pixel counts: the public sizes are Haiku's plus 1; the
 *   minimum size is cached in Haiku's convention.
 * - Asynchronous tracking only; the modification message is sent with
 *   invoke() (Haiku: InvokeNotify(..., B_CONTROL_MODIFIED)).
 * - Draw() does not fill the background; the view does (its view color).
 * - Text is measured with TextSystem::get_default() and drawn with the
 *   DrawContext's text system, plain font role.
 *
 * Authors (Haiku):
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Axel Dörfler, axeld@pinc-software.de
 *      Marc Flerackers (mflerackers@androme.be)
 */

#include <libngui/widgets/slider.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

using compat::BPoint;
using compat::BRect;
using compat::FromBRect;

namespace {

// A half-open rectangle as Haiku's inclusive one on the same pixels.
BRect to_brect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

// NewGUI: \a to - \a from without int32 overflow (Haiku subtracted the
// limits in int32).
float distance(std::int32_t from, std::int32_t to) {
  return (float)((double)to - from);
}

// The height of \a view's font (BView::font_height_of(*this)).
text::FontHeight font_height_of(const BView& view) {
  text::FontHeight height;
  view.GetFontHeight(&height);
  return height;
}

}  // namespace

Slider::Slider(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, ThumbStyle thumb_type,
               BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags),
      min_value_(min_value),
      max_value_(max_value),
      style_(thumb_type),
      orientation_(BOrientation::Horizontal) {
  init_bar_color();
  init_object();
  set_value(0);
}

Slider::Slider(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, BOrientation posture,
               ThumbStyle thumb_type, BResizingMode resizing_mode,
               BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode, flags),
      min_value_(min_value),
      max_value_(max_value),
      style_(thumb_type),
      orientation_(posture) {
  init_bar_color();
  init_object();
  set_value(0);
}

Slider::Slider(std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, std::int32_t min_value,
               std::int32_t max_value, BOrientation posture,
               ThumbStyle thumb_type, BViewFlags flags)
    : Control(name, label, std::move(message), flags),
      min_value_(min_value),
      max_value_(max_value),
      style_(thumb_type),
      orientation_(posture) {
  init_bar_color();
  init_object();
  set_value(0);
}

Slider::~Slider() {}

void Slider::init_bar_color() {
  const look::Palette palette = look::Palette::current();
  set_bar_color(Look().slider_bar_color(
      palette, palette.get(look::ColorRole::panel_background)));
  // NewGUI: the bar follows the application's colors until set
  default_bar_color_ = true;
  use_fill_color(false, nullptr);
}

void Slider::init_object() {
  location_ = {0, 0};
  initial_location_ = {0, 0};

  update_text_.clear();
  min_size_ = {-1, -1};
  max_update_text_width_ = -1.0f;
}

void Slider::AttachedToWindow() {
  Control::AttachedToWindow();

  // Haiku's AdoptSystemColors()
  SetViewUIColor(look::ColorRole::panel_background);

  // NewGUI: the default bar in the colors of the window's look, which may
  // be another than the one it was made with (18.13, L18)
  if (default_bar_color_) {
    const look::Palette palette = look::Palette::current();
    bar_color_ = Look().slider_bar_color(
        palette, palette.get(look::ColorRole::panel_background));
  }

  ResizeToPreferred();

  std::int32_t value = this->value();
  set_value(value);
  // makes sure the value is within valid bounds
  set_location_for_value(this->value());
  // makes sure the location is correct
  update_text_changed();
}

void Slider::FrameResized(float w, float h) {
  Control::FrameResized(w, h);

  BRect bounds(to_brect(Bounds()));

  if (bounds.right <= 0.0f || bounds.bottom <= 0.0f) {
    return;
  }

  Invalidate();
}

void Slider::KeyDown(std::string_view bytes) {
  if (!is_enabled() || IsHidden() || bytes.empty()) {
    return;
  }

  // NewGUI: in 64 bits, the step must not overflow at the limits
  std::int64_t new_value = value();

  switch (bytes[0]) {
    case keys::kLeftArrow:
    case keys::kDownArrow:
      new_value -= key_increment_value();
      break;

    case keys::kRightArrow:
    case keys::kUpArrow:
      new_value += key_increment_value();
      break;

    case keys::kHome:
      new_value = min_value_;
      break;

    case keys::kEnd:
      new_value = max_value_;
      break;

    default:
      Control::KeyDown(bytes);
      return;
  }

  if (new_value < min_value_) {
    new_value = min_value_;
  }

  if (new_value > max_value_) {
    new_value = max_value_;
  }

  if (new_value != value()) {
    initial_location_ = location();
    set_value((std::int32_t)new_value);
    if (modification_message() != nullptr) {
      (void)invoke(modification_message());
    }
  }
}

void Slider::KeyUp(std::string_view /* bytes*/) {
  if (initial_location_ != location()) {
    // The last KeyDown event triggered the modification message or no
    // notification at all, we may also have sent the modification message
    // continually while the user kept pressing the key. In either case,
    // finish with the final message to make the behavior consistent with
    // changing the value by mouse.
    (void)invoke();
    // NewGUI: once; Haiku compared again on every key up
    initial_location_ = location();
  }
}

/*!
    Makes sure the \a point is within valid bounds.
    Returns \c true if the relevant coordinate (depending on the orientation
    of the slider) differs from \a compare_point.
*/
bool Slider::constrain_point(gfx::Point& point,
                             gfx::Point compare_point) const {
  if (orientation_ == BOrientation::Horizontal) {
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

void Slider::MouseDown(gfx::Point point) {
  if (!is_enabled()) {
    return;
  }

  if (bar_frame().contains(point) || thumb_frame().contains(point)) {
    initial_location_ = location();
  }

  constrain_point(point, initial_location_);
  set_value(value_for_point(point));

  if (location() != initial_location_ && modification_message() != nullptr) {
    (void)invoke(modification_message());
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void Slider::MouseUp(gfx::Point point) {
  if (is_tracking()) {
    if (location() != initial_location_) {
      (void)invoke();
    }

    set_tracking(false);
  } else {
    Control::MouseUp(point);
  }
}

void Slider::MouseMoved(gfx::Point point, BMouseTransit transit,
                        const Message* message) {
  if (is_tracking()) {
    if (constrain_point(point, location())) {
      std::int32_t value = value_for_point(point);
      if (value != this->value()) {
        set_value(value);
        if (modification_message() != nullptr) {
          (void)invoke(modification_message());
        }
      }
    }
  } else {
    Control::MouseMoved(point, transit, message);
  }
}

void Slider::set_label(std::string_view label) { Control::set_label(label); }

void Slider::set_limit_labels(std::string_view min_label,
                              std::string_view max_label) {
  min_limit_label_ = min_label;
  max_limit_label_ = max_label;

  InvalidateLayout();

  // TODO: This is for backwards compatibility and should
  // probably be removed when breaking binary compatibility.
  // Applications like our own Mouse rely on this behavior.
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    ResizeToPreferred();
  }

  Invalidate();
}

const std::string& Slider::min_limit_label() const { return min_limit_label_; }

const std::string& Slider::max_limit_label() const { return max_limit_label_; }

void Slider::set_value(std::int32_t value) {
  if (value < min_value_) {
    value = min_value_;
  }

  if (value > max_value_) {
    value = max_value_;
  }

  if (value == this->value()) {
    return;
  }

  set_location_for_value(value);

  Control::set_value_no_update(value);

  // NewGUI: the whole view is recorded anew (11.4), no invalid area.
  Invalidate();

  update_text_changed();
}

std::int32_t Slider::value_for_point(gfx::Point location) const {
  float min;
  float max;
  float position;
  if (orientation_ == BOrientation::Horizontal) {
    min = min_position();
    max = max_position();
    position = location.x;
  } else {
    max = min_position();
    min = max_position();
    position = min + (max - location.y);
  }

  if (position < min) {
    position = min;
  }

  if (position > max) {
    position = max;
  }

  // NewGUI: no room to move gives the minimum (Haiku divided by zero)
  if (max <= min) {
    return min_value_;
  }

  // NewGUI: the range without int32 overflow, the value within the limits
  // (Haiku overflowed for wide limits)
  const float value = std::round(
      ((position - min) * distance(min_value_, max_value_) / (max - min)) +
      (float)min_value_);
  return (std::int32_t)std::clamp((double)value, (double)min_value_,
                                  (double)max_value_);
}

void Slider::set_position(float position) {
  if (position <= 0.0f) {
    set_value(min_value_);
  } else if (position >= 1.0f) {
    set_value(max_value_);
  } else {
    set_value((std::int32_t)std::clamp(
        (double)(position * distance(min_value_, max_value_) +
                 (float)min_value_),
        (double)min_value_, (double)max_value_));
  }
}

float Slider::position() const {
  float range = distance(min_value_, max_value_);
  if (range == 0.0f) {
    range = 1.0f;
  }

  return distance(min_value_, value()) / range;
}

void Slider::get_limits(std::int32_t* minimum, std::int32_t* maximum) const {
  if (minimum != nullptr) {
    *minimum = min_value_;
  }

  if (maximum != nullptr) {
    *maximum = max_value_;
  }
}

// #pragma mark - drawing

void Slider::Draw(look::DrawContext& context) {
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
  gfx::Rect frame = bar_frame();
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);

  gfx::Color right_fill_color = bar_color_;
  gfx::Color left_fill_color = use_fill_color_ ? fill_color_ : bar_color_;
  look.draw_slider_bar(context, frame, base, left_fill_color, right_fill_color,
                       position(), flags, orientation_);
}

void Slider::draw_hash_marks(look::DrawContext& context) {
  if (hash_marks_ == BHashMarkLocation::None) {
    return;
  }

  gfx::Rect frame = hash_marks_frame();
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);

  look.draw_slider_hash_marks(context, frame, base, hash_mark_count_,
                              hash_marks_, flags, orientation_);
}

void Slider::draw_thumb(look::DrawContext& context) {
  if (style() == ThumbStyle::block) {
    draw_block_thumb(context);
  } else {
    draw_triangle_thumb(context);
  }
}

void Slider::draw_focus_mark(look::DrawContext& context) {
  if (!IsFocus()) {
    return;
  }

  compat::CompatView view(context);
  BRect frame = to_brect(thumb_frame());

  view.PushState();
  view.SetHighColor(view.UiColor(compat::B_KEYBOARD_NAVIGATION_COLOR));

  if (style_ == ThumbStyle::block) {
    frame.left += 2.0f;
    frame.top += 2.0f;
    frame.right -= 3.0f;
    frame.bottom -= 3.0f;
    view.StrokeRect(frame);
  } else {
    if (orientation_ == BOrientation::Horizontal) {
      view.StrokeLine(BPoint(frame.left, frame.bottom + 2.0f),
                      BPoint(frame.right, frame.bottom + 2.0f));
    } else {
      view.StrokeLine(BPoint(frame.left - 2.0f, frame.top),
                      BPoint(frame.left - 2.0f, frame.bottom));
    }
  }

  view.PopState();
}

void Slider::draw_text(look::DrawContext& context) {
  BRect bounds(to_brect(Bounds()));
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);

  const text::TextSystem& text_system = context.text;
  const text::FontHeight font_height =
      detail::ViewText::Height(_OwnFont(), text_system);
  const auto string_width = [&](std::string_view string) {
    return detail::ViewText::Width(_OwnFont(), text_system, string);
  };

  if (orientation() == BOrientation::Horizontal) {
    if (!label().empty()) {
      look.draw_label(context, label(), base, flags,
                      gfx::Point{0.0f, std::ceil(font_height.ascent)}, &text);
    }

    // the update text is updated in set_value() only
    if (!update_text_.empty()) {
      look.draw_label(context, update_text_, base, flags,
                      gfx::Point{bounds.right - string_width(update_text_),
                                 std::ceil(font_height.ascent)},
                      &text);
    }

    if (!min_limit_label_.empty()) {
      look.draw_label(context, min_limit_label_, base, flags,
                      gfx::Point{0.0f, bounds.bottom - font_height.descent},
                      &text);
    }

    if (!max_limit_label_.empty()) {
      look.draw_label(context, max_limit_label_, base, flags,
                      gfx::Point{bounds.right - string_width(max_limit_label_),
                                 bounds.bottom - font_height.descent},
                      &text);
    }
  } else {
    float line_height = std::ceil(font_height.ascent) +
                        std::ceil(font_height.descent) +
                        std::ceil(font_height.leading);
    float base_line = std::ceil(font_height.ascent);

    if (!label().empty()) {
      look.draw_label(
          context, label(), base, flags,
          gfx::Point{(bounds.Width() - string_width(label())) / 2.0f,
                     base_line},
          &text);
      base_line += line_height;
    }

    if (!max_limit_label_.empty()) {
      look.draw_label(
          context, max_limit_label_, base, flags,
          gfx::Point{(bounds.Width() - string_width(max_limit_label_)) / 2.0f,
                     base_line},
          &text);
    }

    base_line = bounds.bottom - std::ceil(font_height.descent);

    if (!min_limit_label_.empty()) {
      look.draw_label(
          context, min_limit_label_, base, flags,
          gfx::Point{(bounds.Width() - string_width(min_limit_label_)) / 2.0f,
                     base_line},
          &text);
      base_line -= line_height;
    }

    if (!update_text_.empty()) {
      look.draw_label(
          context, update_text_, base, flags,
          gfx::Point{(bounds.Width() - string_width(update_text_)) / 2.0f,
                     base_line},
          &text);
    }
  }
}

// #pragma mark -

std::string Slider::update_text() const { return {}; }

void Slider::update_text_changed() {
  // update text label (NewGUI: the whole view is recorded anew, so there
  // is no area to invalidate)
  const std::string old_update_text = update_text_;
  update_text_ = update_text();
  if (update_text_ != old_update_text) {
    Invalidate();
  }

  float old_max_update_text_width = max_update_text_width_;
  max_update_text_width_ = max_update_text_width();
  if (old_max_update_text_width != max_update_text_width_) {
    InvalidateLayout();
  }
}

gfx::Rect Slider::bar_frame() const {
  BRect frame(to_brect(Bounds()));

  const text::FontHeight font_height = font_height_of(*this);

  float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  float leading = std::ceil(font_height.leading);

  float thumb_inset;
  if (style_ == ThumbStyle::block) {
    thumb_inset = 8.0f;
  } else {
    thumb_inset = 7.0f;
  }
  // NewGUI: room for the look's thumb at the ends (18.14)
  if (const std::optional<gfx::Size> thumb = look_thumb_size()) {
    const float along =
        orientation() == BOrientation::Horizontal ? thumb->w : thumb->h;
    thumb_inset = std::max(thumb_inset, std::floor((along - 1) / 2));
  }

  const bool has_label = !label().empty();
  if (orientation() == BOrientation::Horizontal) {
    frame.left = thumb_inset;
    frame.top =
        6.0f + (has_label || !update_text_.empty() ? text_height + 4.0f : 0.0f);
    frame.right -= thumb_inset;
    frame.bottom = frame.top + bar_thickness_;
  } else {
    frame.left = std::floor((frame.Width() - bar_thickness_) / 2.0f);
    frame.top = thumb_inset;
    if (has_label) {
      frame.top += text_height;
    }

    if (!max_limit_label_.empty()) {
      frame.top += text_height;
      if (has_label) {
        frame.top += leading;
      }
    }

    frame.right = frame.left + bar_thickness_;
    frame.bottom = frame.bottom - thumb_inset;
    if (!min_limit_label_.empty()) {
      frame.bottom -= text_height;
    }

    if (!update_text_.empty()) {
      frame.bottom -= text_height;
      if (!min_limit_label_.empty()) {
        frame.bottom -= leading;
      }
    }
  }

  return FromBRect(frame);
}

gfx::Rect Slider::hash_marks_frame() const {
  BRect frame(to_brect(bar_frame()));

  if (orientation_ == BOrientation::Horizontal) {
    frame.top -= 6.0f;
    frame.bottom += 6.0f;
  } else {
    frame.left -= 6.0f;
    frame.right += 6.0f;
  }

  return FromBRect(frame);
}

gfx::Rect Slider::thumb_frame() const {
  // TODO: The slider looks really ugly and broken when it is too little.
  // I would suggest using bar_frame() here to get the top and bottom coords
  // and spread them further apart for the thumb

  BRect frame(to_brect(Bounds()));

  const text::FontHeight font_height = font_height_of(*this);

  float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);

  const bool has_label = !label().empty();
  // NewGUI: a block thumb of the look's size, centered on the position and
  // on the bar (18.14)
  if (const std::optional<gfx::Size> thumb =
          style_ == ThumbStyle::block ? look_thumb_size() : std::nullopt) {
    const BRect bar(to_brect(bar_frame()));
    const float position = std::floor(
        this->position() * (max_position() - min_position()) + min_position());
    if (orientation() == BOrientation::Horizontal) {
      frame.left = position - std::floor((thumb->w - 1) / 2);
      frame.right = frame.left + thumb->w - 1;
      frame.top = std::round((bar.top + bar.bottom + 1) / 2 - thumb->h / 2);
      frame.bottom = frame.top + thumb->h - 1;
    } else {
      frame.top = position - std::floor((thumb->h - 1) / 2);
      frame.bottom = frame.top + thumb->h - 1;
      frame.left = std::round((bar.left + bar.right + 1) / 2 - thumb->w / 2);
      frame.right = frame.left + thumb->w - 1;
    }
    return FromBRect(frame);
  }

  if (style_ == ThumbStyle::block) {
    if (orientation() == BOrientation::Horizontal) {
      frame.left = std::floor(position() * (max_position() - min_position()) +
                              min_position()) -
                   8;
      frame.top =
          2 + (has_label || !update_text_.empty() ? text_height + 4 : 0);
      frame.right = frame.left + 17;
      frame.bottom = frame.top + bar_thickness_ + 7;
    } else {
      frame.left = std::floor((frame.Width() - bar_thickness_) / 2) - 4;
      frame.top = std::floor(position() * (max_position() - min_position()) +
                             min_position()) -
                  8;
      frame.right = frame.left + bar_thickness_ + 7;
      frame.bottom = frame.top + 17;
    }
  } else {
    if (orientation() == BOrientation::Horizontal) {
      frame.left = std::floor(position() * (max_position() - min_position()) +
                              min_position()) -
                   6;
      frame.right = frame.left + 12;
      frame.top = 3 + bar_thickness_ + (has_label ? text_height + 4 : 0);
      frame.bottom = frame.top + 8;
    } else {
      frame.left = std::floor((frame.Width() + bar_thickness_) / 2) - 3;
      frame.top = std::floor(position() * (max_position() - min_position())) +
                  min_position() - 6;
      frame.right = frame.left + 8;
      frame.bottom = frame.top + 12;
    }
  }

  return FromBRect(frame);
}

void Slider::GetPreferredSize(float* width, float* height) {
  gfx::Size preferred_size = PreferredSize();

  if (orientation() == BOrientation::Horizontal) {
    if (width != nullptr) {
      // NOTE: For compatibility reasons, a horizontal Slider
      // never shrinks horizontally. This only affects applications
      // which do not use the new layout system.
      *width = std::max(Bounds().width(), preferred_size.w);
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
      *height = std::max(Bounds().height(), preferred_size.h);
    }
  }
}

void Slider::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* Slider::modification_message() const {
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
  hash_mark_count_ = hash_mark_count;
  Invalidate();
}

std::int32_t Slider::hash_mark_count() const { return hash_mark_count_; }

void Slider::set_hash_marks(BHashMarkLocation where) {
  hash_marks_ = where;
  // TODO: enable if the hashmark look is influencing the control size!
  //	InvalidateLayout();
  Invalidate();
}

BHashMarkLocation Slider::hash_marks() const { return hash_marks_; }

void Slider::set_style(ThumbStyle style) {
  style_ = style;
  InvalidateLayout();
  Invalidate();
}

ThumbStyle Slider::style() const { return style_; }

void Slider::set_bar_color(gfx::Color bar_color) {
  bar_color_ = bar_color;
  default_bar_color_ = false;
  Invalidate();
}

void Slider::message_received(Message* message) {
  // NewGUI: the default bar in the application's new colors
  if (message->what == msg_colors_updated && default_bar_color_) {
    const look::Palette palette = look::Palette::current();
    bar_color_ = Look().slider_bar_color(
        palette, palette.get(look::ColorRole::panel_background));
  }
  Control::message_received(message);
}

gfx::Color Slider::bar_color() const { return bar_color_; }

void Slider::use_fill_color(bool use_fill, const gfx::Color* bar_color) {
  use_fill_color_ = use_fill;

  if (use_fill && bar_color) {
    fill_color_ = *bar_color;
  }

  Invalidate();
}

bool Slider::fill_color(gfx::Color* bar_color) const {
  if (bar_color && use_fill_color_) {
    *bar_color = fill_color_;
  }

  return use_fill_color_;
}

BOrientation Slider::orientation() const { return orientation_; }

void Slider::set_orientation(BOrientation posture) {
  if (orientation_ == posture) {
    return;
  }

  orientation_ = posture;
  InvalidateLayout();
  Invalidate();
}

float Slider::bar_thickness() const { return bar_thickness_; }

void Slider::set_bar_thickness(float thickness) {
  if (thickness < 1.0f) {
    thickness = 1.0f;
  } else {
    thickness = std::round(thickness);
  }

  if (thickness != bar_thickness_) {
    bar_thickness_ = thickness;
    Invalidate();
    InvalidateLayout();
  }
}

void Slider::set_limits(std::int32_t minimum, std::int32_t maximum) {
  if (minimum <= maximum) {
    min_value_ = minimum;
    max_value_ = maximum;

    std::int32_t value = this->value();
    value = std::max(minimum, value);
    value = std::min(maximum, value);

    if (value != this->value()) {
      set_value(value);
    }
  }
}

float Slider::max_update_text_width() {
  // very simplistic implementation that assumes the string will be widest
  // at the maximum value
  std::int32_t value = this->value();
  set_value_no_update(max_value_);
  float width = StringWidth(update_text());
  set_value_no_update(value);
  // in case the derived class uses a fixed buffer, the contents
  // should be reset for the old value
  (void)update_text();

  return width;
}

// #pragma mark - layout related

gfx::Size Slider::MinSize() {
  gfx::Size min_size = validate_min_size();
  // NewGUI: pixel counts
  return layout::LayoutUtils::compose_size(
      ExplicitMinSize(), gfx::Size{min_size.w + 1, min_size.h + 1});
}

gfx::Size Slider::MaxSize() {
  gfx::Size max_size = validate_min_size();
  // NewGUI: pixel counts
  max_size = {max_size.w + 1, max_size.h + 1};
  if (orientation_ == BOrientation::Horizontal) {
    max_size.w = layout::size_unlimited;
  } else {
    max_size.h = layout::size_unlimited;
  }

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max_size);
}

gfx::Size Slider::PreferredSize() {
  gfx::Size preferred_size = validate_min_size();
  if (orientation_ == BOrientation::Horizontal) {
    preferred_size.w = std::max(100.0f, preferred_size.w);
  } else {
    preferred_size.h = std::max(100.0f, preferred_size.h);
  }

  // NewGUI: pixel counts
  return layout::LayoutUtils::compose_size(
      ExplicitPreferredSize(),
      gfx::Size{preferred_size.w + 1, preferred_size.h + 1});
}

void Slider::LayoutInvalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  min_size_ = {-1, -1};
}

// #pragma mark - private

void Slider::draw_block_thumb(look::DrawContext& context) {
  gfx::Rect frame = thumb_frame();
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);

  look.draw_slider_thumb(context, frame, base, flags, orientation_);
}

void Slider::draw_triangle_thumb(look::DrawContext& context) {
  gfx::Rect frame = thumb_frame();
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);

  look.draw_slider_triangle(context, frame, base, flags, orientation_);
}

gfx::Point Slider::location() const { return location_; }

void Slider::set_location_for_value(std::int32_t value) {
  gfx::Point loc;
  float range = distance(min_value_, max_value_);
  if (range == 0) {
    range = 1;
  }

  float pos =
      distance(min_value_, value) / range * (max_position() - min_position());

  if (orientation_ == BOrientation::Horizontal) {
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
  return Look().slider_thumb_size(text::TextSystem::get_default(),
                                  orientation_);
}

float Slider::min_position() const {
  BRect bar(to_brect(bar_frame()));
  if (orientation_ == BOrientation::Horizontal) {
    return bar.left + 1.0f;
  }

  return bar.bottom - 1.0f;
}

float Slider::max_position() const {
  BRect bar(to_brect(bar_frame()));
  if (orientation_ == BOrientation::Horizontal) {
    return bar.right - 1.0f;
  }

  return bar.top + 1.0f;
}

gfx::Size Slider::validate_min_size() {
  if (min_size_.w >= 0) {
    // the preferred size is up to date
    return min_size_;
  }

  const text::FontHeight font_height = font_height_of(*this);

  float width = 0.0f;
  float height = 0.0f;

  if (max_update_text_width_ < 0.0f) {
    max_update_text_width_ = max_update_text_width();
  }

  const bool has_label = !label().empty();
  if (orientation() == BOrientation::Horizontal) {
    height = 12.0f + bar_thickness_;
    std::int32_t rows = 0;

    float label_width = 0;
    std::int32_t label_rows = 0;
    float label_spacing = StringWidth("M") * 2;
    if (has_label) {
      label_width = StringWidth(label());
      label_rows = 1;
    }
    if (max_update_text_width_ > 0.0f) {
      if (label_width > 0) {
        label_width += label_spacing;
      }
      label_width += max_update_text_width_;
      label_rows = 1;
    }
    rows += label_rows;

    if (!min_limit_label().empty()) {
      width = StringWidth(min_limit_label());
    }
    if (!max_limit_label().empty()) {
      // some space between the labels
      if (!min_limit_label().empty()) {
        width += label_spacing;
      }

      width += StringWidth(max_limit_label());
    }

    if (label_width > width) {
      width = label_width;
    }
    if (width < 32.0f) {
      width = 32.0f;
    }

    if (!min_limit_label().empty() || !max_limit_label().empty()) {
      rows++;
    }

    height += (float)rows * (std::ceil(font_height.ascent) +
                             std::ceil(font_height.descent) + 4.0f);
  } else {
    // B_VERTICAL
    width = 12.0f + bar_thickness_;
    height = 32.0f;

    float line_height_no_leading =
        std::ceil(font_height.ascent) + std::ceil(font_height.descent);
    float line_height = line_height_no_leading + std::ceil(font_height.leading);

    // find largest label
    float label_width = 0;
    if (has_label) {
      label_width = StringWidth(label());
      height += line_height_no_leading;
    }
    if (!max_limit_label().empty()) {
      label_width = std::max(label_width, StringWidth(max_limit_label()));
      height += has_label ? line_height : line_height_no_leading;
    }
    if (!min_limit_label().empty()) {
      label_width = std::max(label_width, StringWidth(min_limit_label()));
      height += line_height_no_leading;
    }
    if (max_update_text_width_ > 0.0f) {
      label_width = std::max(label_width, max_update_text_width_);
      height +=
          !min_limit_label().empty() ? line_height : line_height_no_leading;
    }

    width = std::max(label_width, width);
  }

  min_size_ = {width, height};

  ResetLayoutInvalidation();

  return min_size_;
}

// #pragma mark - accessibility

void Slider::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::slider;
  std::int32_t minimum = 0;
  std::int32_t maximum = 0;
  get_limits(&minimum, &maximum);
  info->numeric_value = value();
  info->minimum = minimum;
  info->maximum = maximum;
  info->step = key_increment_value();
  info->value = update_text();
  info->actions.clear(accessibility::AccessibleAction::click);
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::increment |
                     accessibility::AccessibleAction::decrement |
                     accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> Slider::PerformAccessibleAction(
    accessibility::AccessibleAction action, const Message& data) {
  if (action != accessibility::AccessibleAction::increment &&
      action != accessibility::AccessibleAction::decrement &&
      action != accessibility::AccessibleAction::set_value) {
    // Past Control's Click, cleared above.
    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    return BView::PerformAccessibleAction(action, data);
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
  KeyDown(std::string(1, action == accessibility::AccessibleAction::increment
                             ? keys::kRightArrow
                             : keys::kLeftArrow));
  return {};
}

}  // namespace ngui::widgets
