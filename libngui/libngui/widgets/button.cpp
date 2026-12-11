/*
 * Copyright 2001-2015 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Button.cpp (commit b1d497bb69).
 * NewGUI (see Button.h): the mouse is followed asynchronously; no pause
 * before invoking; no icons, archiving or scripting. Sizes are pixel
 * counts: the preferred size and the minimum height of the frame
 * constructor are Haiku's plus 1. Measured with TextSystem::get_default() in
 * the view's font (BView::SetFont(); the plain role without one); the
 * frame constructor's minimum height in the plain font, as Haiku's.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Mike Wilber
 *      Stefano Ceccherini (burton666@libero.it)
 *      Ivan Tonizza
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */

#include <libngui/widgets/button.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

namespace {

enum {
  flag_default = 0x01,
  flag_flat = 0x02,
  flag_inside = 0x04,
  flag_was_pressed = 0x08,
};

}  // namespace

namespace {

// The least height of a button made with a frame (its constructor): the
// plain font's size and height.
float minimum_height() {
  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontHeight fh = text.height(text::FontRole::plain);
  // NewGUI: a pixel count
  return text.font_size(text::FontRole::plain) +
         std::ceil(fh.ascent + fh.descent) + 1;
}

}  // namespace

Button::Button(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<BMessage> message, BResizingMode resizing_mode,
               BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  frame_height_ = Bounds().height();
  // Resize to minimum height if needed
  const float min_height = minimum_height();
  if (Bounds().height() < min_height) {
    ResizeTo(Bounds().width(), min_height);
  }
}

Button::Button(std::string_view name, std::string_view label,
               std::unique_ptr<BMessage> message, BViewFlags flags)
    : Control(name, label, std::move(message),
              flags | BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {}

Button::Button(std::string_view label, std::unique_ptr<BMessage> message)
    : Control("", label, std::move(message),
              BViewFlag::WillDraw | BViewFlag::Navigable |
                  BViewFlag::FullUpdateOnResize) {}

Button::~Button() {}

void Button::Draw(look::DrawContext& context) {
  gfx::Rect rect = Bounds();
  const gfx::Color background = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  // Behave like BeOS: the colors of the button do not depend on the current
  // view colors. This is relied upon by some code that overrides Draw, changes
  // the colors before calling the superclass draw, and don't expect that to
  // have any effect. For example, this is seen in LibLayout used in
  // Wonderbrush.
  const gfx::Color text = context.palette.get(look::ColorRole::control_text);
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (has_flag(flag_default)) {
    flags |= look::ControlState::default_button;
  }
  if (has_flag(flag_flat) && !is_tracking()) {
    flags |= look::ControlState::flat;
  }
  if (has_flag(flag_inside)) {
    flags |= look::ControlState::hover;
  }

  look.draw_button_frame(context, rect, base, background, flags);

  if (behavior_ == Behavior::pop_up) {
    look.draw_button_with_pop_up_background(context, rect, base, flags);
  } else {
    look.draw_button_background(context, rect, base, flags);
  }

  const gfx::Bitmap* icon = icon_bitmap(
      value() == control_off ? BIconState::Inactive : BIconState::Active,
      !is_enabled());
  look.draw_label(
      context, label(), icon != nullptr ? icon->image() : 0, rect, base, flags,
      BAlignment{BHorizontalAlignment::Center, BVerticalAlignment::Middle},
      &text);
}

void Button::MouseDown(gfx::Point where) {
  if (!is_enabled()) {
    return;
  }

  if (behavior_ == Behavior::pop_up && pop_up_rect().contains(where)) {
    if (pop_up_message_ != nullptr) {
      (void)Control::Invoke(pop_up_message_.get());
    }
    return;
  }

  bool toggle_behavior = behavior_ == Behavior::toggle;

  if (toggle_behavior) {
    bool was_pressed = value() == control_on;
    set_flag(flag_was_pressed, was_pressed);
    set_value(was_pressed ? control_off : control_on);
    Invalidate();
  } else {
    set_value(control_on);
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void Button::AttachedToWindow() {
  Control::AttachedToWindow();

  if (is_default()) {
    Window()->SetDefaultButton(this);
  }
}

void Button::MessageReceived(BMessage* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a button
  // made with a frame takes the height its constructor would give it now,
  // so that switching the look is like starting in it (18.7)
  if (message->what == kLookChanged && frame_height_.has_value()) {
    const float height = std::max(*frame_height_, minimum_height());
    if (Bounds().height() != height) {
      ResizeTo(Bounds().width(), height);
    }
  }
  Control::MessageReceived(message);
}

void Button::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (!is_enabled()) {
      return;
    }

    set_value(control_on);

    // NewGUI: Haiku draws and waits 25 ms here; the window thread does
    // not wait, the pressed state is not drawn.
    (void)Invoke();
  } else {
    Control::KeyDown(bytes);
  }
}

void Button::make_default(bool flag) {
  Button* old_default = nullptr;
  BWindow* window = Window();
  if (window != nullptr) {
    old_default = window->DefaultButton();
  }

  if (flag) {
    if (has_flag(flag_default) && old_default == this) {
      return;
    }

    if (set_flag(flag_default, true)) {
      if (Flags().Has(BViewFlag::SupportsLayout)) {
        InvalidateLayout();
      } else {
        ResizeBy(6.0f, 6.0f);
        MoveBy(-3.0f, -3.0f);
      }
    }

    if (window && old_default != this) {
      window->SetDefaultButton(this);
    }
  } else {
    if (!set_flag(flag_default, false)) {
      return;
    }

    if (Flags().Has(BViewFlag::SupportsLayout)) {
      InvalidateLayout();
    } else {
      ResizeBy(-6.0f, -6.0f);
      MoveBy(3.0f, 3.0f);
    }

    if (window && old_default == this) {
      window->SetDefaultButton(nullptr);
    }
  }
}

void Button::set_label(std::string_view label) { Control::set_label(label); }

bool Button::is_default() const { return has_flag(flag_default); }

bool Button::is_flat() const { return has_flag(flag_flat); }

void Button::set_flat(bool flat) {
  if (set_flag(flag_flat, flat)) {
    Invalidate();
  }
}

Button::Behavior Button::behavior() const { return behavior_; }

void Button::set_behavior(Behavior behavior) {
  if (behavior != behavior_) {
    behavior_ = behavior;
    InvalidateLayout();
    Invalidate();
  }
}

BMessage* Button::pop_up_message() const { return pop_up_message_.get(); }

void Button::set_pop_up_message(std::unique_ptr<BMessage> message) {
  pop_up_message_ = std::move(message);
}

void Button::MouseMoved(gfx::Point where, BMouseTransit transit,
                        const BMessage* /* dragMessage*/) {
  bool inside = (transit != BMouseTransit::Exited) && Bounds().contains(where);
  if (set_flag(flag_inside, inside)) {
    Invalidate();
  }

  if (!is_tracking()) {
    return;
  }

  if (behavior_ == Behavior::toggle) {
    bool pressed = inside ^ has_flag(flag_was_pressed);
    set_value(pressed ? control_on : control_off);
  } else {
    if ((value() == control_on) != inside) {
      set_value(inside ? control_on : control_off);
    }
  }
}

void Button::MouseUp(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  if (Bounds().contains(where)) {
    if (behavior_ == Behavior::toggle) {
      set_value(has_flag(flag_was_pressed) ? control_off : control_on);
    }

    (void)Invoke();
  } else if (has_flag(flag_flat)) {
    Invalidate();
  }

  set_tracking(false);
}

void Button::set_value(std::int32_t value) {
  if (value != this->value()) {
    Control::set_value(value);
  }
}

void Button::GetPreferredSize(float* width, float* height) {
  validate_preferred_size();

  if (width) {
    *width = preferred_size_.w;
  }

  if (height) {
    *height = preferred_size_.h;
  }
}

std::expected<void, Error> Button::Invoke(const BMessage* message) {
  std::expected<void, Error> result = Control::Invoke(message);

  if (behavior_ != Behavior::toggle) {
    set_value(control_off);
  }

  return result;
}

gfx::Size Button::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           validate_preferred_size());
}

gfx::Size Button::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           validate_preferred_size());
}

gfx::Size Button::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           validate_preferred_size());
}

void Button::LayoutInvalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_ = {-1, -1};
}

gfx::Size Button::validate_preferred_size() {
  if (preferred_size_.w < 0) {
    const look::ControlLook& look = Look();
    const text::TextSystem& text = text::TextSystem::get_default();
    const look::BackgroundType background_type =
        behavior_ == Behavior::pop_up ? look::BackgroundType::button_with_pop_up
                                      : look::BackgroundType::button;
    const look::Insets insets = look.frame_and_background_insets(
        text, look::FrameType::button, background_type,
        is_default()
            ? look::ControlStateFlags(look::ControlState::default_button)
            : look::ControlStateFlags());

    // width
    const float label_spacing = look.default_label_spacing(text);
    float width = insets.left + insets.right + label_spacing - 1;

    const bool has_label = !label().empty();
    if (has_label) {
      width = std::max(width, std::ceil(label_spacing * 3.3f));
      width += std::ceil(detail::ViewText::Width(_OwnFont(), text, label()));
    }

    const gfx::Bitmap* icon = icon_bitmap(BIconState::Inactive);
    if (icon != nullptr) {
      width += icon->bounds().width();
    }

    if (has_label && icon != nullptr) {
      width += label_spacing;
    }

    // height
    float min_horizontal_margins = insets.top + insets.bottom + label_spacing;
    float height = -1;

    if (has_label) {
      const text::FontHeight font_height =
          detail::ViewText::Height(_OwnFont(), text);
      float text_height = font_height.ascent + font_height.descent;
      height = std::ceil(text_height * 1.8f);
      float margins = height - std::ceil(text_height);
      if (margins < min_horizontal_margins) {
        height += min_horizontal_margins - margins;
      }
    }

    if (icon != nullptr) {
      // Haiku: the icon's inclusive height
      height = std::max(height,
                        icon->bounds().height() - 1 + min_horizontal_margins);
    }

    // force some minimum width/height values
    width =
        std::max(width, has_label ? (label_spacing * 12.5f) : label_spacing);
    height = std::max(height, label_spacing);

    // NewGUI: the look may set the height (18.13), a pixel count
    if (const std::optional<float> look_height =
            look.control_height(look::ControlKind::button, text)) {
      height = *look_height - 1;
    }

    // NewGUI: pixel counts
    preferred_size_ = {width + 1, height + 1};

    ResetLayoutInvalidation();
  }

  return preferred_size_;
}

gfx::Rect Button::pop_up_rect() const {
  if (behavior_ != Behavior::pop_up) {
    return {0, 0, 0, 0};
  }

  const look::Insets insets = Look().frame_and_background_insets(
      text::TextSystem::get_default(), look::FrameType::button,
      look::BackgroundType::button_with_pop_up,
      is_default() ? look::ControlStateFlags(look::ControlState::default_button)
                   : look::ControlStateFlags());

  // Haiku: rect.left = rect.right - right + 1 with inclusive rectangles,
  // the same pixels as x1 - right on half-open ones.
  gfx::Rect rect = Bounds();
  rect.x0 = rect.x1 - insets.right;
  return rect;
}

inline bool Button::has_flag(std::uint32_t flag) const {
  return (flags_ & flag) != 0;
}

inline bool Button::set_flag(std::uint32_t flag, bool set) {
  if (((flags_ & flag) != 0) == set) {
    return false;
  }

  if (set) {
    flags_ |= flag;
  } else {
    flags_ &= ~flag;
  }

  return true;
}

// #pragma mark - accessibility

void Button::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  if (behavior() == Behavior::toggle) {
    // NewGUI: a toggle button says whether it is on
    info->role = accessibility::AccessibleRole::toggle_button;
    if (value() == control_on) {
      info->states |= accessibility::AccessibleState::checked;
    }
  } else {
    info->role = accessibility::AccessibleRole::button;
  }
  if (is_default()) {
    info->states |= accessibility::AccessibleState::is_default;
  }
}

std::expected<void, Error> Button::set_icon(const gfx::Bitmap* bitmap,
                                            BIconFlags flags) {
  return Control::set_icon(
      bitmap, flags | BIconFlag::CreateActive | BIconFlag::CreateDisabled);
}

}  // namespace ngui::widgets
