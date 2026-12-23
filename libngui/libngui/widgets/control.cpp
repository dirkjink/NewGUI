/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Control.cpp (commit b1d497bb69).
 * Without archiving and the notices to watchers. The label
 * is a std::string, empty for none (Haiku: NULL); the message is owned by
 * the Invoker as std::unique_ptr.
 *
 * Authors (Haiku):
 *      Marc Flerackers, mflerackers@androme.be
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */

#include <libngui/widgets/control.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/control_icon.hpp>
#include <libngui/window.hpp>

#include <cassert>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

Control::Control(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message, ResizingMode resizing_mode,
                 ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_data();
  Control::set_label(label);
  set_message(std::move(message));
}

Control::Control(std::string_view name, std::string_view label,
                 std::unique_ptr<Message> message, ViewFlags flags)
    : View(name, flags) {
  init_data();
  Control::set_label(label);
  set_message(std::move(message));
}

Control::~Control() = default;

void Control::window_activated(bool active) {
  View::window_activated(active);

  if (is_focus()) {
    invalidate();
  }
}

void Control::attached_to_window() {
  if (!messenger().is_valid()) {
    (void)set_target(window());  // the window is attached: never fails
  }

  View::attached_to_window();
}

void Control::detached_from_window() {
  if (tracking_) {
    tracking_ = false;
    cancel_press();
  }

  View::detached_from_window();
}

void Control::cancel_press() {}

void Control::make_focus(bool focus) {
  if (focus == is_focus()) {
    return;
  }

  // the hook of the view that had the focus may destroy this one or take it
  // out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  View::make_focus(focus);
  if (watch.left_window()) {
    return;
  }

  if (window() != nullptr) {
    focus_changing_ = true;
    invalidate();
    focus_changing_ = false;
  }
}

void Control::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    if (!enabled_) {
      return;
    }

    set_value((value() != 0) ? control_off : control_on);
    (void)invoke();
  } else {
    View::key_down(bytes);
  }
}

void Control::set_label(std::string_view label) {
  // Has the label been changed?
  if (label_ == label) {
    return;
  }

  label_ = label;
  invalidate();
  invalidate_layout();
}

const std::string& Control::label() const { return label_; }

void Control::set_value(std::int32_t value) {
  if (value == value_) {
    return;
  }

  value_ = value;
  invalidate();
}

void Control::set_value_no_update(std::int32_t value) { value_ = value; }

std::int32_t Control::value() const { return value_; }

void Control::set_enabled(bool enabled) {
  if (enabled_ == enabled) {
    return;
  }

  enabled_ = enabled;

  if (enabled_ && wants_nav_) {
    set_flags(flags() | ViewFlag::navigable);
  } else if (!enabled_ && flags().has(ViewFlag::navigable)) {
    wants_nav_ = true;
    set_flags(flags() & ~ViewFlags(ViewFlag::navigable));
  } else {
    wants_nav_ = false;
  }

  if (window() != nullptr) {
    invalidate();
  }
}

bool Control::is_enabled() const { return enabled_; }

std::expected<void, Error> Control::set_icon(const gfx::Bitmap* bitmap,
                                             IconFlags flags) {
  if (bitmap == nullptr) {
    icon_.reset();
  } else {
    auto icon = std::make_unique<details::ControlIcon>();
    if (auto set = icon->set_to(*bitmap, flags); !set.has_value()) {
      return set;
    }
    icon_ = std::move(icon);
  }
  // NewGUI: drawn and measured anew (Haiku left that to the caller)
  invalidate();
  invalidate_layout();
  return {};
}

std::expected<void, Error> Control::set_icon(const gfx::Icon& icon,
                                             IconFlags flags) {
  auto made = std::make_unique<details::ControlIcon>();
  if (auto set = made->set_to(icon, flags); !set.has_value()) {
    return set;
  }
  icon_ = std::move(made);
  invalidate();
  invalidate_layout();
  return {};
}

void Control::prepare_icon(float scale) {
  if (icon_ != nullptr) {
    icon_->prepare(scale);
  }
}

std::expected<void, Error> Control::set_icon_bitmap(const gfx::Bitmap* bitmap,
                                                    IconState which,
                                                    bool disabled) {
  if (icon_ == nullptr) {
    // nothing to remove; a state that is no enumerator goes on to be refused
    if (bitmap == nullptr && details::ControlIcon::has_state(which)) {
      return {};
    }
    icon_ = std::make_unique<details::ControlIcon>();
  }
  const auto set = icon_->set_bitmap(bitmap, which, disabled);
  // also after a refused bitmap: an icon without a bitmap is no icon
  if (icon_->is_empty()) {
    icon_.reset();
  }
  if (!set.has_value()) {
    return set;
  }
  invalidate();
  invalidate_layout();
  return {};
}

const gfx::Bitmap* Control::icon_bitmap(IconState which, bool disabled) const {
  // asserted also while there is no icon
  assert(details::ControlIcon::has_state(which) &&
         "an icon state outside the enumeration");
  return icon_ != nullptr ? icon_->bitmap(which, disabled) : nullptr;
}

std::expected<void, Error> Control::invoke(const Message* message) {
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }

  Message clone = *message;
  (void)clone.add_int64("when", Clock::get_default().now().count());
  (void)clone.add_pointer("source", this);
  (void)clone.add_int32("be:value", value_);

  return Invoker::invoke(&clone);
}

bool Control::is_focus_changing() const { return focus_changing_; }

look::ControlStateFlags Control::look_state() const {
  // Ported from Haiku: BeControlLook::Flags() (src/add-ons/control_look/
  // BeControlLook, commit b1d497bb69; HaikuControlLook's is the same).
  look::ControlStateFlags state = look::ControlState::is_control;

  if (!is_enabled()) {
    state |= look::ControlState::disabled;
  }

  if (is_focus() && window() != nullptr && window()->is_active()) {
    state |= look::ControlState::focused;
  }

  switch (value()) {
    case control_on:
      state |= look::ControlState::activated;
      break;
    case control_partially_on:
      state |= look::ControlState::partially_activated;
      break;
    default:
      break;
  }

  if (parent() != nullptr &&
      parent()->flags().has(ViewFlag::draw_on_children)) {
    // In this constellation, assume we want to render the control
    // against the already existing view contents of the parent view.
    state |= look::ControlState::blend_frame;
  }

  return state;
}

bool Control::is_tracking() const { return tracking_; }

void Control::set_tracking(bool state) { tracking_ = state; }

void Control::init_data() {
  set_view_color(look::ColorRole::panel_background);

  label_.clear();
  value_ = control_off;
  enabled_ = true;
  focus_changing_ = false;
  tracking_ = false;
  wants_nav_ = flags().has(ViewFlag::navigable);
}

namespace {

// Ported from Haiku: src/kits/interface/Control.cpp (commit b1d497bb69).
const std::vector<PropertyInfoEntry> control_properties = {
    {.name = "Enabled",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it takes input.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Label",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its label.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "Value",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its value.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
};

}  // namespace

void Control::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value()) {
      const bool get = message->what == msg_get_property;
      Message reply(msg_reply);
      const std::optional<std::expected<void, Error>> result =
          script_property(*message, specifier->property, get, reply);
      if (result.has_value()) {
        ngui::details::send_scripting_reply(*message, std::move(reply),
                                            *result);
        return;
      }
    }
  }
  View::message_received(message);
}

// Scripting: gets or sets "Label", "Value" or "Enabled" (\a property); none
// for another property or without data to set.
std::optional<std::expected<void, Error>> Control::script_property(
    const Message& message, std::string_view property, bool get,
    Message& reply) {
  if (property == "Label") {
    if (get) {
      return reply.add_string("result", label());
    }
    if (const auto label = message.find_string("data")) {
      set_label(*label);
      return std::expected<void, Error>();
    }
  } else if (property == "Value") {
    if (get) {
      return reply.add_int32("result", value());
    }
    if (const auto value = message.find_int32("data")) {
      set_value(*value);
      return std::expected<void, Error>();
    }
  } else if (property == "Enabled") {
    if (get) {
      return reply.add_bool("result", is_enabled());
    }
    if (const auto enabled = message.find_bool("data")) {
      set_enabled(*enabled);
      return std::expected<void, Error>();
    }
  }
  return std::nullopt;
}

Handler* Control::resolve_specifier(Message* message, std::int32_t index,
                                    const Message& specifier,
                                    std::uint32_t form,
                                    std::string_view property) {
  if (PropertyInfo(control_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return View::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> Control::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-control"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(control_properties).to_message());
      !added) {
    return added;
  }
  return View::get_supported_suites(data);
}

void Control::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  if (info->role == accessibility::AccessibleRole::none) {
    info->role = accessibility::AccessibleRole::generic;
  }
  if (info->name.empty()) {
    info->name = label();
  }
  if (!is_enabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  } else {
    info->actions |= accessibility::AccessibleAction::click;
  }
}

std::expected<void, Error> Control::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_action(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the control is disabled");
  }
  // as Space does
  key_down(std::string(1, keys::space));
  return {};
}

}  // namespace ngui::widgets
