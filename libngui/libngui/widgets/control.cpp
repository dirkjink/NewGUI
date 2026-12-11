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

namespace ngui {

BControl::BControl(gfx::Rect frame, std::string_view name,
                   std::string_view label, std::unique_ptr<BMessage> message,
                   BResizingMode resizingMode, BViewFlags flags)
    : BView(frame, name, resizingMode, flags) {
  _InitData();
  SetLabel(label);
  SetMessage(std::move(message));
}

BControl::BControl(std::string_view name, std::string_view label,
                   std::unique_ptr<BMessage> message, BViewFlags flags)
    : BView(name, flags) {
  _InitData();
  SetLabel(label);
  SetMessage(std::move(message));
}

BControl::~BControl() = default;

void BControl::WindowActivated(bool active) {
  BView::WindowActivated(active);

  if (IsFocus()) {
    Invalidate();
  }
}

void BControl::AttachedToWindow() {
  if (!Messenger().IsValid()) {
    SetTarget(Window());
  }

  BView::AttachedToWindow();
}

void BControl::MakeFocus(bool focus) {
  if (focus == IsFocus()) {
    return;
  }

  BView::MakeFocus(focus);

  if (Window() != nullptr) {
    fFocusChanging = true;
    Invalidate();
    fFocusChanging = false;
  }
}

void BControl::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (!fEnabled) {
      return;
    }

    SetValue(Value() ? kControlOff : kControlOn);
    (void)Invoke();
  } else {
    BView::KeyDown(bytes);
  }
}

void BControl::SetLabel(std::string_view label) {
  // Has the label been changed?
  if (fLabel == label) {
    return;
  }

  fLabel = label;
  InvalidateLayout();
  Invalidate();
}

const std::string& BControl::Label() const { return fLabel; }

void BControl::SetValue(int32 value) {
  if (value == fValue) {
    return;
  }

  fValue = value;
  Invalidate();
}

void BControl::SetValueNoUpdate(int32 value) { fValue = value; }

int32 BControl::Value() const { return fValue; }

void BControl::SetEnabled(bool enabled) {
  if (fEnabled == enabled) {
    return;
  }

  fEnabled = enabled;

  if (fEnabled && fWantsNav) {
    SetFlags(Flags() | BViewFlag::Navigable);
  } else if (!fEnabled && Flags().Has(BViewFlag::Navigable)) {
    fWantsNav = true;
    SetFlags(Flags() & ~BViewFlags(BViewFlag::Navigable));
  } else {
    fWantsNav = false;
  }

  if (Window()) {
    Invalidate();
  }
}

bool BControl::IsEnabled() const { return fEnabled; }

std::expected<void, Error> BControl::SetIcon(const gfx::Bitmap* bitmap,
                                             BIconFlags flags) {
  if (bitmap == nullptr) {
    fIcon.reset();
  } else {
    auto icon = std::make_unique<detail::ControlIcon>();
    if (auto set = icon->SetTo(*bitmap, flags); !set.has_value()) {
      return set;
    }
    fIcon = std::move(icon);
  }
  // NewGUI: drawn and measured anew (Haiku left that to the caller)
  InvalidateLayout();
  Invalidate();
  return {};
}

std::expected<void, Error> BControl::SetIconBitmap(const gfx::Bitmap* bitmap,
                                                   BIconState which,
                                                   bool disabled) {
  if (fIcon == nullptr) {
    if (bitmap == nullptr) {
      return {};
    }
    fIcon = std::make_unique<detail::ControlIcon>();
  }
  if (auto set = fIcon->SetBitmap(bitmap, which, disabled); !set.has_value()) {
    return set;
  }
  if (fIcon->IsEmpty()) {
    fIcon.reset();
  }
  InvalidateLayout();
  Invalidate();
  return {};
}

const gfx::Bitmap* BControl::IconBitmap(BIconState which, bool disabled) const {
  return fIcon != nullptr ? fIcon->Bitmap(which, disabled) : nullptr;
}

std::expected<void, Error> BControl::Invoke(const BMessage* message) {
  if (message == nullptr) {
    message = Message();
  }
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message to send");
  }

  BMessage clone = *message;
  (void)clone.AddInt64("when", Clock::Default().Now().count());
  (void)clone.AddPointer("source", this);
  (void)clone.AddInt32("be:value", fValue);

  return BInvoker::Invoke(&clone);
}

bool BControl::IsFocusChanging() const { return fFocusChanging; }

bool BControl::IsTracking() const { return fTracking; }

void BControl::SetTracking(bool state) { fTracking = state; }

void BControl::_InitData() {
  SetViewUIColor(look::ColorRole::panel_background);

  fLabel.clear();
  fValue = kControlOff;
  fEnabled = true;
  fFocusChanging = false;
  fTracking = false;
  fWantsNav = Flags().Has(BViewFlag::Navigable);
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/Control.cpp (commit b1d497bb69).
const std::vector<BPropertyInfoEntry> kControlProperties = {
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

void BControl::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value()) {
      const bool get = message->what == kGetProperty;
      BMessage reply(kReply);
      std::optional<std::expected<void, Error>> result;
      if (specifier->property == "Label") {
        if (get) {
          result = reply.AddString("result", Label());
        } else if (const auto label = message->FindString("data")) {
          SetLabel(*label);
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "Value") {
        if (get) {
          result = reply.AddInt32("result", Value());
        } else if (const auto value = message->FindInt32("data")) {
          SetValue(*value);
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "Enabled") {
        if (get) {
          result = reply.AddBool("result", IsEnabled());
        } else if (const auto enabled = message->FindBool("data")) {
          SetEnabled(*enabled);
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

BHandler* BControl::ResolveSpecifier(BMessage* message, std::int32_t index,
                                     const BMessage& specifier,
                                     std::uint32_t form,
                                     std::string_view property) {
  if (BPropertyInfo(kControlProperties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BView::ResolveSpecifier(message, index, specifier, form, property);
}

std::expected<void, Error> BControl::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-control"); !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(kControlProperties).ToMessage());
      !added) {
    return added;
  }
  return BView::GetSupportedSuites(data);
}

// #pragma mark - accessibility

void BControl::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  if (info->role == accessibility::AccessibleRole::none) {
    info->role = accessibility::AccessibleRole::generic;
  }
  if (info->name.empty()) {
    info->name = Label();
  }
  if (!IsEnabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  } else {
    info->actions |= accessibility::AccessibleAction::click;
  }
}

std::expected<void, Error> BControl::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (action != accessibility::AccessibleAction::click) {
    return BView::PerformAccessibleAction(action, data);
  }
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the control is disabled");
  }
  // as Space does
  KeyDown(std::string(1, keys::kSpace));
  return {};
}

}  // namespace ngui
