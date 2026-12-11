/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Control.cpp (commit b1d497bb69).
 * Without archiving, scripting, icons and notices (see Control.h). The label
 * is a std::string, empty for none (Haiku: NULL); the message is owned by
 * the BInvoker as std::unique_ptr.
 *
 * Authors (Haiku):
 *      Marc Flerackers, mflerackers@androme.be
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 */

#include <libngui/widgets/control.hpp>

#include <optional>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/window.hpp>

#include <libngui/private/scripting_support.hpp>
#include <libngui/widgets/private/control_icon.hpp>

namespace ngui::widgets {

Control::Control(gfx::Rect frame, std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BResizingMode resizing_mode,
                 BViewFlags flags)
    : BView(frame, name, resizing_mode, flags) {
  init_data();
  set_label(label);
  SetMessage(std::move(message));
}

Control::Control(std::string_view name, std::string_view label,
                 std::unique_ptr<BMessage> message, BViewFlags flags)
    : BView(name, flags) {
  init_data();
  set_label(label);
  SetMessage(std::move(message));
}

Control::~Control() = default;

void Control::WindowActivated(bool active) {
  BView::WindowActivated(active);

  if (IsFocus()) {
    Invalidate();
  }
}

void Control::AttachedToWindow() {
  if (!Messenger().IsValid()) {
    SetTarget(Window());
  }

  BView::AttachedToWindow();
}

void Control::MakeFocus(bool focus) {
  if (focus == IsFocus()) {
    return;
  }

  BView::MakeFocus(focus);

  if (Window() != nullptr) {
    focus_changing_ = true;
    Invalidate();
    focus_changing_ = false;
  }
}

void Control::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (!enabled_) {
      return;
    }

    set_value(value() ? control_off : control_on);
    (void)Invoke();
  } else {
    BView::KeyDown(bytes);
  }
}

void Control::set_label(std::string_view label) {
  // Has the label been changed?
  if (label_ == label) {
    return;
  }

  label_ = label;
  InvalidateLayout();
  Invalidate();
}

const std::string& Control::label() const { return label_; }

void Control::set_value(std::int32_t value) {
  if (value == value_) {
    return;
  }

  value_ = value;
  Invalidate();
}

void Control::set_value_no_update(std::int32_t value) { value_ = value; }

std::int32_t Control::value() const { return value_; }

void Control::set_enabled(bool enabled) {
  if (enabled_ == enabled) {
    return;
  }

  enabled_ = enabled;

  if (enabled_ && wants_nav_) {
    SetFlags(Flags() | BViewFlag::Navigable);
  } else if (!enabled_ && Flags().Has(BViewFlag::Navigable)) {
    wants_nav_ = true;
    SetFlags(Flags() & ~BViewFlags(BViewFlag::Navigable));
  } else {
    wants_nav_ = false;
  }

  if (Window()) {
    Invalidate();
  }
}

bool Control::is_enabled() const { return enabled_; }

std::expected<void, Error> Control::set_icon(const gfx::Bitmap* bitmap,
                                             BIconFlags flags) {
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
  InvalidateLayout();
  Invalidate();
  return {};
}

std::expected<void, Error> Control::set_icon_bitmap(const gfx::Bitmap* bitmap,
                                                    BIconState which,
                                                    bool disabled) {
  if (icon_ == nullptr) {
    if (bitmap == nullptr) {
      return {};
    }
    icon_ = std::make_unique<details::ControlIcon>();
  }
  if (auto set = icon_->set_bitmap(bitmap, which, disabled); !set.has_value()) {
    return set;
  }
  if (icon_->is_empty()) {
    icon_.reset();
  }
  InvalidateLayout();
  Invalidate();
  return {};
}

const gfx::Bitmap* Control::icon_bitmap(BIconState which, bool disabled) const {
  return icon_ != nullptr ? icon_->bitmap(which, disabled) : nullptr;
}

std::expected<void, Error> Control::Invoke(const BMessage* message) {
  if (message == nullptr) {
    message = Message();
  }
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message to send");
  }

  BMessage clone = *message;
  (void)clone.AddInt64("when", Clock::Default().Now().count());
  (void)clone.AddPointer("source", this);
  (void)clone.AddInt32("be:value", value_);

  return BInvoker::Invoke(&clone);
}

bool Control::is_focus_changing() const { return focus_changing_; }

bool Control::is_tracking() const { return tracking_; }

void Control::set_tracking(bool state) { tracking_ = state; }

void Control::init_data() {
  SetViewUIColor(look::ColorRole::panel_background);

  label_.clear();
  value_ = control_off;
  enabled_ = true;
  focus_changing_ = false;
  tracking_ = false;
  wants_nav_ = Flags().Has(BViewFlag::Navigable);
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/Control.cpp (commit b1d497bb69).
const std::vector<BPropertyInfoEntry> control_properties = {
    {"Enabled",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Whether it takes input.",
     0,
     {BTypeCode::Bool}},
    {"Label",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Its label.",
     0,
     {BTypeCode::String}},
    {"Value",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Its value.",
     0,
     {BTypeCode::Int32}},
};

}  // namespace

void Control::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value()) {
      const bool get = message->what == kGetProperty;
      BMessage reply(kReply);
      std::optional<std::expected<void, Error>> result;
      if (specifier->property == "Label") {
        if (get) {
          result = reply.AddString("result", label());
        } else if (const auto label = message->FindString("data")) {
          set_label(*label);
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "Value") {
        if (get) {
          result = reply.AddInt32("result", value());
        } else if (const auto value = message->FindInt32("data")) {
          set_value(*value);
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "Enabled") {
        if (get) {
          result = reply.AddBool("result", is_enabled());
        } else if (const auto enabled = message->FindBool("data")) {
          set_enabled(*enabled);
          result = std::expected<void, Error>();
        }
      }
      if (result.has_value()) {
        detail::SendScriptingReply(*message, std::move(reply), *result);
        return;
      }
    }
  }
  BView::MessageReceived(message);
}

BHandler* Control::ResolveSpecifier(BMessage* message, std::int32_t index,
                                    const BMessage& specifier,
                                    std::uint32_t form,
                                    std::string_view property) {
  if (BPropertyInfo(control_properties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BView::ResolveSpecifier(message, index, specifier, form, property);
}

std::expected<void, Error> Control::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-control"); !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(control_properties).ToMessage());
      !added) {
    return added;
  }
  return BView::GetSupportedSuites(data);
}

// #pragma mark - accessibility

void Control::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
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

std::expected<void, Error> Control::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (action != accessibility::AccessibleAction::click) {
    return BView::PerformAccessibleAction(action, data);
  }
  if (!is_enabled()) {
    return Failure(ErrorCode::NotSupported, "the control is disabled");
  }
  // as Space does
  KeyDown(std::string(1, keys::kSpace));
  return {};
}

}  // namespace ngui::widgets
