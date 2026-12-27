// SPDX-FileCopyrightText: 2001-2015 Haiku Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Mike Wilber
// SPDX-FileContributor: Stefano Ceccherini <burton666@libero.it>
// SPDX-FileContributor: Ivan Tonizza
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Button.cpp (commit b1d497bb69).
// NewGUI: the mouse is followed asynchronously; no pause before invoking;
// no archiving. The icon is Control's (set_icon()), drawn beside the label
// and counted in the preferred size; scripting is Control's. Sizes are pixel
// counts: the preferred size and the minimum height of the frame
// constructor are Haiku's plus 1. Measured with TextSystem::get_default() in
// the view's font (View::set_font(); the plain role without one); the
// frame constructor's minimum height in the plain font, as Haiku's.

#include <libngui/widgets/button.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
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
#include <libngui/widgets/private/role_font_in_context.hpp>
#include <libngui/widgets/private/view_text.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

// Haiku's fFlags bits, kept in flags_.
enum class Button::Flag : std::uint32_t {
  is_default = 1U << 0,
  flat = 1U << 1,
  // the mouse is over the button
  inside = 1U << 2,
  // a toggle button was on when it was pressed
  was_pressed = 1U << 3,
};

namespace {

// How much larger the frame of the default button is, in both directions.
constexpr float default_button_growth = 6.0F;

// The least height of a button made with a frame (its constructor): the
// label's font's size and height, and the look's room for the focus ring; the
// default button's grows by default_button_growth.
float minimum_height(const look::ControlLook& look) {
  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontRole role = look.button_font_role();
  const text::FontHeight fh = text.height(role);
  const look::Insets room = look.button_focus_insets(text, {});
  // NewGUI: a pixel count
  return text.font_size(role) + std::ceil(fh.ascent + fh.descent) + 1 +
         room.top + room.bottom;
}

// The room \a look keeps around \a button for the focus ring.
look::Insets focus_room(const Button& button, const look::ControlLook& look,
                        const text::TextSystem& text) {
  return look.button_focus_insets(
      text, button.is_default()
                ? look::ControlStateFlags(look::ControlState::default_button)
                : look::ControlStateFlags());
}

// \a rect without the look's room for the focus ring around it.
gfx::Rect inside(const gfx::Rect& rect, const look::Insets& room) {
  return {rect.x0 + room.left, rect.y0 + room.top, rect.x1 - room.right,
          rect.y1 - room.bottom};
}

}  // namespace

Button::Button(gfx::Rect frame, std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, ResizingMode resizing_mode,
               ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  frame_height_ = bounds().height();
  // Resize to minimum height if needed
  const float min_height = minimum_height(look());
  if (bounds().height() < min_height) {
    resize_to(bounds().width(), min_height);
  }
}

Button::Button(std::string_view name, std::string_view label,
               std::unique_ptr<Message> message, ViewFlags flags)
    : Control(name, label, std::move(message),
              flags | ViewFlag::will_draw | ViewFlag::full_update_on_resize) {}

Button::Button(std::string_view label, std::unique_ptr<Message> message)
    : Control("", label, std::move(message),
              ViewFlag::will_draw | ViewFlag::navigable |
                  ViewFlag::full_update_on_resize) {}

void Button::draw(look::DrawContext& context) {
  gfx::Rect rect = bounds();
  const gfx::Color background = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));

  // Behave like BeOS: the colors of the button do not depend on the current
  // view colors. This is relied upon by some code that overrides Draw, changes
  // the colors before calling the superclass draw, and don't expect that to
  // have any effect. For example, this is seen in LibLayout used in
  // Wonderbrush.
  const gfx::Color text = context.palette.get(look::ColorRole::control_text);
  const gfx::Color base =
      context.palette.get(look::ColorRole::control_background);

  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (has_flag(Flag::is_default)) {
    flags |= look::ControlState::default_button;
  }
  if (has_flag(Flag::flat) && !is_tracking()) {
    flags |= look::ControlState::flat;
  }
  if (has_flag(Flag::inside)) {
    flags |= look::ControlState::hover;
  }

  // NewGUI (18.14): a look that draws the focus ring around the button
  const look::Insets room = focus_room(*this, look, context.text);
  const bool has_ring =
      room != look::Insets{} && flags.has(look::ControlState::focused);
  if (has_ring) {
    flags.clear(look::ControlState::focused);
  }
  rect = inside(rect, room);

  look.draw_button_frame(context, rect, base, background, flags);

  if (behavior_ == Behavior::pop_up) {
    look.draw_button_with_pop_up_background(context, rect, base, flags);
  } else {
    look.draw_button_background(context, rect, base, flags);
  }
  if (has_ring) {
    look.draw_button_focus_ring(context, bounds(), base,
                                flags | look::ControlState::focused);
  }

  prepare_icon(context.scale);
  const gfx::Bitmap* icon = icon_bitmap(
      value() == control_off ? IconState::inactive : IconState::active,
      !is_enabled());
  const details::RoleFontInContext font(context, look.button_font_role());
  look.draw_label(
      context, label(), icon != nullptr ? icon->image() : 0, rect, base, flags,
      layout::Alignment{.horizontal = layout::HorizontalAlignment::center,
                        .vertical = layout::VerticalAlignment::middle},
      &text);
}

void Button::mouse_down(gfx::Point where) {
  if (!is_enabled()) {
    return;
  }

  if (behavior_ == Behavior::pop_up && pop_up_rect().contains(where)) {
    if (pop_up_message_ != nullptr) {
      (void)Control::invoke(pop_up_message_.get());
    }
    return;
  }

  const bool toggle_behavior = behavior_ == Behavior::toggle;

  if (toggle_behavior) {
    const bool was_pressed = value() == control_on;
    set_flag(Flag::was_pressed, was_pressed);
    set_value(was_pressed ? control_off : control_on);
    invalidate();
  } else {
    set_value(control_on);
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
}

void Button::attached_to_window() {
  Control::attached_to_window();

  if (is_default()) {
    window()->set_default_button(this);
  }
}

void Button::message_received(Message* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a button
  // made with a frame takes the height its constructor would give it now,
  // so that switching the look is like starting in it (18.7)
  if (message->what == msg_look_changed && frame_height_.has_value()) {
    const float height = std::max(*frame_height_, minimum_height(look())) +
                         (is_default() ? default_button_growth : 0.0F);
    if (bounds().height() != height) {
      resize_to(bounds().width(), height);
    }
  }
  Control::message_received(message);
}

void Button::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    if (!is_enabled()) {
      return;
    }

    // NewGUI: a toggle button toggles, as with the mouse; Haiku switched it
    // on only (API consistency analysis 2026-12-16T15-02-14, finding 21)
    if (behavior_ == Behavior::toggle) {
      set_value(value() == control_on ? control_off : control_on);
    } else {
      set_value(control_on);
    }

    // NewGUI: Haiku draws and waits 25 ms here; the window thread does
    // not wait, the pressed state is not drawn.
    (void)invoke();
  } else {
    Control::key_down(bytes);
  }
}

// The frame of the default button is \a grown larger than before, on all
// sides alike. False if a frame or layout hook destroyed the button
// (ADR-150).
bool Button::grow_frame(float grown) {
  const ngui::details::ViewWatch watch(this);
  if (flags().has(ViewFlag::supports_layout)) {
    invalidate_layout();
    return !watch.destroyed();
  }
  resize_by(grown, grown);
  if (!watch.destroyed()) {
    move_by(-grown / 2, -grown / 2);
  }
  return !watch.destroyed();
}

void Button::make_default(bool flag) {
  const Button* old_default = nullptr;
  Window* window = this->window();
  if (window != nullptr) {
    old_default = window->default_button();
  }

  if (flag) {
    if (has_flag(Flag::is_default) && old_default == this) {
      return;
    }

    if (set_flag(Flag::is_default, true) &&
        !grow_frame(default_button_growth)) {
      return;
    }

    if ((window != nullptr) && old_default != this) {
      window->set_default_button(this);
    }
  } else {
    if (!set_flag(Flag::is_default, false) ||
        !grow_frame(-default_button_growth)) {
      return;
    }

    if ((window != nullptr) && old_default == this) {
      window->set_default_button(nullptr);
    }
  }
}

void Button::set_label(std::string_view label) { Control::set_label(label); }

bool Button::is_default() const { return has_flag(Flag::is_default); }

bool Button::is_flat() const { return has_flag(Flag::flat); }

void Button::set_flat(bool flat) {
  if (set_flag(Flag::flat, flat)) {
    invalidate();
  }
}

Button::Behavior Button::behavior() const { return behavior_; }

void Button::set_behavior(Behavior behavior) {
  if (behavior != behavior_) {
    behavior_ = behavior;
    invalidate();
    invalidate_layout();
  }
}

Message* Button::pop_up_message() { return pop_up_message_.get(); }

const Message* Button::pop_up_message() const { return pop_up_message_.get(); }

void Button::set_pop_up_message(std::unique_ptr<Message> message) {
  pop_up_message_ = std::move(message);
}

void Button::mouse_moved(gfx::Point where, MouseTransit transit,
                         const Message* /* dragged*/) {
  const bool inside =
      (transit != MouseTransit::exited) && bounds().contains(where);
  if (set_flag(Flag::inside, inside)) {
    invalidate();
  }

  if (is_tracking()) {
    show_press(inside && is_enabled());
  }
}

// Shows whether the press holds: a toggle button in the other state, another
// one pressed.
void Button::show_press(bool holds) {
  const bool on = behavior_ == Behavior::toggle
                      ? holds != has_flag(Flag::was_pressed)
                      : holds;
  set_value(on ? control_on : control_off);
}

void Button::mouse_up(gfx::Point where) {
  if (!is_tracking()) {
    return;
  }

  set_tracking(false);
  if (details::press_holds(*this, where)) {
    if (behavior_ == Behavior::toggle) {
      show_press(true);
    }
    (void)invoke();
  } else {
    show_press(false);
    if (has_flag(Flag::flat)) {
      invalidate();
    }
  }
}

void Button::cancel_press() { show_press(false); }

void Button::set_value(std::int32_t value) {
  // NewGUI: on or off, as every two-state control (API consistency
  // analysis 2026-12-16T15-02-14, finding 72)
  value = value == control_off ? control_off : control_on;
  if (value != this->value()) {
    Control::set_value(value);
  }
}

void Button::get_preferred_size(float* width, float* height) {
  validate_preferred_size();

  if (width != nullptr) {
    *width = preferred_size_.w;
  }

  if (height != nullptr) {
    *height = preferred_size_.h;
  }
}

std::expected<void, Error> Button::invoke(const Message* message) {
  std::expected<void, Error> result = Control::invoke(message);

  if (behavior_ != Behavior::toggle) {
    set_value(control_off);
  }

  return result;
}

gfx::Size Button::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           validate_preferred_size());
}

gfx::Size Button::max_size() {
  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           validate_preferred_size());
}

gfx::Size Button::preferred_size() {
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           validate_preferred_size());
}

void Button::layout_invalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_ = {-1, -1};
}

gfx::Size Button::validate_preferred_size() {
  if (preferred_size_.w < 0) {
    const look::ControlLook& look = this->look();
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
    // NewGUI: the look may want the labels in another role (18.14)
    const text::FontRole role = look.button_font_role();
    if (has_label) {
      width = std::max(width, std::ceil(label_spacing * 3.3F));
      width +=
          std::ceil(details::ViewText::width(own_font(), text, label(), role));
    }

    const gfx::Bitmap* icon = icon_bitmap(IconState::inactive);
    if (icon != nullptr) {
      width += icon->logical_size().w;
    }

    if (has_label && icon != nullptr) {
      width += label_spacing;
    }

    // height
    const float min_horizontal_margins =
        insets.top + insets.bottom + label_spacing;
    float height = -1;

    if (has_label) {
      const text::FontHeight font_height =
          details::ViewText::height(own_font(), text, role);
      const float text_height = font_height.ascent + font_height.descent;
      height = std::ceil(text_height * 1.8F);
      const float margins = height - std::ceil(text_height);
      if (margins < min_horizontal_margins) {
        height += min_horizontal_margins - margins;
      }
    }

    if (icon != nullptr) {
      // Haiku: the icon's inclusive height
      height =
          std::max(height, icon->logical_size().h - 1 + min_horizontal_margins);
    }

    // force some minimum width/height values
    width =
        std::max(width, has_label ? (label_spacing * 12.5F) : label_spacing);
    height = std::max(height, label_spacing);

    // NewGUI: the look may set the height (18.13), a pixel count
    if (const std::optional<float> look_height =
            look.control_height(look::ControlKind::button, text)) {
      height = *look_height - 1;
    }

    // NewGUI: pixel counts, with the look's room for the focus ring
    const look::Insets room = focus_room(*this, look, text);
    preferred_size_ = {width + 1 + room.left + room.right,
                       height + 1 + room.top + room.bottom};

    reset_layout_invalidation();
  }

  return preferred_size_;
}

gfx::Rect Button::pop_up_rect() const {
  if (behavior_ != Behavior::pop_up) {
    return {0, 0, 0, 0};
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  const look::Insets insets = look().frame_and_background_insets(
      text, look::FrameType::button, look::BackgroundType::button_with_pop_up,
      is_default() ? look::ControlStateFlags(look::ControlState::default_button)
                   : look::ControlStateFlags());

  // Haiku: rect.left = rect.right - right + 1 with inclusive rectangles,
  // the same pixels as x1 - right on half-open ones.
  gfx::Rect rect = inside(bounds(), focus_room(*this, look(), text));
  rect.x0 = rect.x1 - insets.right;
  return rect;
}

inline bool Button::has_flag(Flag flag) const { return flags_.has(flag); }

inline bool Button::set_flag(Flag flag, bool set) {
  if (has_flag(flag) == set) {
    return false;
  }

  flags_.set(flag, set);
  return true;
}

void Button::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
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
                                            IconFlags flags) {
  return Control::set_icon(
      bitmap, flags | IconFlag::create_active | IconFlag::create_disabled);
}

std::expected<void, Error> Button::set_icon(const gfx::Icon& icon,
                                            IconFlags flags) {
  return Control::set_icon(
      icon, flags | IconFlag::create_active | IconFlag::create_disabled);
}

}  // namespace ngui::widgets
