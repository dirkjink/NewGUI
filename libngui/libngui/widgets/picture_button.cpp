/*
 * Copyright 2001-2013, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Authors (Haiku):
 *      Graham MacDonald (macdonag@btopenworld.com)
 */
#include <libngui/widgets/picture_button.hpp>

#include <algorithm>
#include <utility>

#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/window.hpp>

namespace ngui {

BPictureButton::BPictureButton(gfx::Rect frame, std::string_view name,
                               const gfx::Picture& off, const gfx::Picture& on,
                               std::unique_ptr<BMessage> message,
                               BPictureButtonBehavior behavior,
                               BResizingMode resizingMode, BViewFlags flags)
    : BControl(frame, name, "", std::move(message), resizingMode, flags),
      fEnabledOff(off),
      fEnabledOn(on),
      fBehavior(behavior) {}

BPictureButton::BPictureButton(std::string_view name, const gfx::Picture& off,
                               const gfx::Picture& on,
                               std::unique_ptr<BMessage> message,
                               BPictureButtonBehavior behavior,
                               BViewFlags flags)
    : BControl(name, "", std::move(message), flags),
      fEnabledOff(off),
      fEnabledOn(on),
      fBehavior(behavior) {}

BPictureButton::~BPictureButton() = default;

void BPictureButton::Draw(look::DrawContext& context) {
  if (const gfx::Picture* picture = _PictureNow(); picture != nullptr) {
    picture->draw(context.canvas);
  }

  if (IsFocus() && Window() != nullptr && Window()->IsActive()) {
    context.canvas.stroke_rect(
        Bounds(), gfx::Paint{.color = context.palette.get(
                                 look::ColorRole::keyboard_navigation)});
  }
}

void BPictureButton::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    // NewGUI: a disabled button ignores them
    if (!IsEnabled()) {
      return;
    }
    if (fBehavior == BPictureButtonBehavior::OneState) {
      // NewGUI: Haiku waited 50 ms in between; the window thread does
      // not wait
      SetValue(kControlOn);
      SetValue(kControlOff);
    } else {
      SetValue(Value() == kControlOn ? kControlOff : kControlOn);
    }
    (void)Invoke();
    return;
  }

  BControl::KeyDown(bytes);
}

void BPictureButton::MouseDown(gfx::Point where) {
  if (!IsEnabled()) {
    BControl::MouseDown(where);
    return;
  }

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  SetMouseEventMask(BEventMask::Pointer);

  fValueBefore = Value();
  if (fBehavior == BPictureButtonBehavior::OneState) {
    fValuePressed = kControlOn;
  } else {
    fValuePressed = Value() == kControlOn ? kControlOff : kControlOn;
  }
  SetValue(fValuePressed);
  SetTracking(true);
}

void BPictureButton::MouseUp(gfx::Point where) {
  if (!IsEnabled() || !IsTracking()) {
    return;
  }

  SetTracking(false);
  if (Bounds().contains(where)) {
    // NewGUI: Haiku waited 75 ms before a one-state button went off
    if (fBehavior == BPictureButtonBehavior::OneState) {
      SetValue(kControlOff);
    }
    (void)Invoke();
  } else {
    // NewGUI: a press ended outside changes nothing
    SetValue(fValueBefore);
  }
}

void BPictureButton::MouseMoved(gfx::Point where, BMouseTransit transit,
                                const BMessage* dragMessage) {
  if (!IsEnabled() || !IsTracking()) {
    BControl::MouseMoved(where, transit, dragMessage);
    return;
  }
  // NewGUI: the value from before the press outside (Haiku: off), the
  // press's over it (Haiku: on); by the position, as BCheckBox does
  SetValue(Bounds().contains(where) ? fValuePressed : fValueBefore);
}

void BPictureButton::GetPreferredSize(float* width, float* height) {
  float preferredWidth = 0;
  float preferredHeight = 0;
  for (const auto* picture : {&fEnabledOff, &fEnabledOn}) {
    if (!picture->has_value()) {
      continue;
    }
    const gfx::Rect bounds = (*picture)->bounds();
    preferredWidth = std::max(preferredWidth, bounds.x1);
    preferredHeight = std::max(preferredHeight, bounds.y1);
  }
  if (width != nullptr) {
    *width = preferredWidth;
  }
  if (height != nullptr) {
    *height = preferredHeight;
  }
}

void BPictureButton::SetEnabledOn(const gfx::Picture& picture) {
  fEnabledOn = picture;
  Invalidate();
}

void BPictureButton::SetEnabledOff(const gfx::Picture& picture) {
  fEnabledOff = picture;
  Invalidate();
}

void BPictureButton::SetDisabledOn(const gfx::Picture& picture) {
  fDisabledOn = picture;
  Invalidate();
}

void BPictureButton::SetDisabledOff(const gfx::Picture& picture) {
  fDisabledOff = picture;
  Invalidate();
}

const gfx::Picture* BPictureButton::EnabledOn() const {
  return fEnabledOn.has_value() ? &*fEnabledOn : nullptr;
}

const gfx::Picture* BPictureButton::EnabledOff() const {
  return fEnabledOff.has_value() ? &*fEnabledOff : nullptr;
}

const gfx::Picture* BPictureButton::DisabledOn() const {
  return fDisabledOn.has_value() ? &*fDisabledOn : nullptr;
}

const gfx::Picture* BPictureButton::DisabledOff() const {
  return fDisabledOff.has_value() ? &*fDisabledOff : nullptr;
}

void BPictureButton::SetBehavior(BPictureButtonBehavior behavior) {
  fBehavior = behavior;
}

BPictureButtonBehavior BPictureButton::Behavior() const { return fBehavior; }

void BPictureButton::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  if (fBehavior == BPictureButtonBehavior::TwoState) {
    info->role = accessibility::AccessibleRole::toggle_button;
    if (Value() == kControlOn) {
      info->states |= accessibility::AccessibleState::checked;
    }
  } else {
    info->role = accessibility::AccessibleRole::button;
  }
}

const gfx::Picture* BPictureButton::_PictureNow() const {
  const bool on = Value() == kControlOn;
  if (IsEnabled()) {
    return on ? EnabledOn() : EnabledOff();
  }
  return on ? DisabledOn() : DisabledOff();
}

}  // namespace ngui
