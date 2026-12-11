/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/CheckBox.cpp (commit b1d497bb69).
 * NewGUI (see check_box.hpp): asynchronous tracking only, no icons, archiving
 * or scripting. Sizes are pixel counts (Haiku's plus 1); the box frame is
 * Haiku's inclusive one as a half-open rectangle, on the same pixels.
 * Measured with TextSystem::get_default() in the view's font (BView::SetFont();
 * the plain role without one).
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/check_box.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

namespace {

// The least height of a check box made with a frame (its constructor).
float MinimumHeight() {
  const text::FontHeight fontHeight =
      text::TextSystem::get_default().height(text::FontRole::plain);
  // NewGUI: a pixel count
  return std::ceil(6.0f + fontHeight.ascent + fontHeight.descent) + 1;
}

}  // namespace

BCheckBox::BCheckBox(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::unique_ptr<BMessage> message,
                     BResizingMode resizingMode, BViewFlags flags)
    : BControl(frame, name, label, std::move(message), resizingMode, flags) {
  fFrameHeight = Bounds().height();
  // Resize to minimum height if needed
  const float minHeight = MinimumHeight();
  if (Bounds().height() < minHeight) {
    ResizeTo(Bounds().width(), minHeight);
  }
}

BCheckBox::BCheckBox(std::string_view name, std::string_view label,
                     std::unique_ptr<BMessage> message, BViewFlags flags)
    : BControl(name, label, std::move(message),
               flags | BViewFlag::WillDraw | BViewFlag::Navigable) {}

BCheckBox::BCheckBox(std::string_view label, std::unique_ptr<BMessage> message)
    : BControl("", label, std::move(message),
               BViewFlag::WillDraw | BViewFlag::Navigable) {}

BCheckBox::~BCheckBox() {}

void BCheckBox::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (fOutlined) {
    flags |= look::ControlState::clicked;
  }

  gfx::Rect checkBoxRect(_CheckBoxFrame());
  gfx::Rect rect(checkBoxRect);
  look.draw_check_box(context, rect, base, flags);

  // Haiku: checkBoxRect.right + 1 + spacing, with an inclusive right
  gfx::Rect labelRect = Bounds();
  labelRect.x0 = checkBoxRect.x1 + look.default_label_spacing(context.text);

  const gfx::Bitmap* icon = IconBitmap(BIconState::Inactive, !IsEnabled());
  const BAlignment alignment{BHorizontalAlignment::Left,
                             BVerticalAlignment::Middle};
  look.draw_label(context, Label(), icon != nullptr ? icon->image() : 0,
                  labelRect, base, flags, alignment);
}

void BCheckBox::MessageReceived(BMessage* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts); a check box
  // made with a frame takes the height its constructor would give it now
  // (18.7)
  if (message->what == kLookChanged && fFrameHeight.has_value()) {
    const float height = std::max(*fFrameHeight, MinimumHeight());
    if (Bounds().height() != height) {
      ResizeTo(Bounds().width(), height);
    }
  }
  BControl::MessageReceived(message);
}

void BCheckBox::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (!IsEnabled()) {
      return;
    }

    SetValue(_NextState());
    (void)Invoke();
  } else {
    // skip the BControl implementation
    BView::KeyDown(bytes);  // NOLINT(bugprone-parent-virtual-call): past
                            // BControl, as in Haiku
  }
}

void BCheckBox::MouseDown(gfx::Point /* where*/) {
  if (!IsEnabled()) {
    return;
  }

  fOutlined = true;

  // NewGUI: always as with B_ASYNCHRONOUS_CONTROLS
  Invalidate();
  SetTracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void BCheckBox::MouseUp(gfx::Point where) {
  if (!IsTracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (fOutlined != inside) {
    fOutlined = inside;
    Invalidate();
  }

  if (fOutlined) {
    fOutlined = false;
    SetValue(_NextState());
    (void)Invoke();
  } else {
    Invalidate();
  }

  SetTracking(false);
}

void BCheckBox::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                           const BMessage* /* dragMessage*/) {
  if (!IsTracking()) {
    return;
  }

  bool inside = Bounds().contains(where);

  if (fOutlined != inside) {
    fOutlined = inside;
    Invalidate();
  }
}

void BCheckBox::GetPreferredSize(float* width, float* height) {
  _ValidatePreferredSize();

  if (width) {
    *width = fPreferredSize.w;
  }

  if (height) {
    *height = fPreferredSize.h;
  }
}

gfx::Size BCheckBox::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BCheckBox::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BCheckBox::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           _ValidatePreferredSize());
}

BAlignment BCheckBox::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void BCheckBox::SetValue(int32 value) {
  // We only accept three possible values.
  switch (value) {
    case kControlOff:
    case kControlOn:
    case kControlPartiallyOn:
      break;
    default:
      value = kControlOn;
      break;
  }

  if (value != Value()) {
    BControl::SetValueNoUpdate(value);
    Invalidate();
  }
}

bool BCheckBox::IsPartialStateToOff() const { return fPartialToOff; }

void BCheckBox::SetPartialStateToOff(bool partialToOff) {
  fPartialToOff = partialToOff;
}

void BCheckBox::LayoutInvalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  fPreferredSize = layout::unset_size;
}

gfx::Rect BCheckBox::_CheckBoxFrame(const text::FontHeight& fontHeight) const {
  // NewGUI: the look may set the side of the box and keep room around it
  // for the focus ring (18.14); Haiku's size mirrors the room (left and
  // top) to the right and bottom
  const look::Insets room =
      Look().mark_focus_insets(text::TextSystem::get_default());
  const float left =
      std::isfinite(room.left) ? std::max(0.0f, room.left) : 0.0f;
  const float top = std::isfinite(room.top) ? std::max(2.0f, room.top) : 2.0f;
  if (const std::optional<float> side = Look().control_height(
          look::ControlKind::check_box, text::TextSystem::get_default())) {
    return {left, top, left + *side, top + *side};
  }
  // Haiku's BRect(0, 2, ceilf(3 + ascent), ceilf(5 + ascent)), inclusive
  return {left, top, left + std::ceil(3.0f + fontHeight.ascent) + 1,
          top - 2.0f + std::ceil(5.0f + fontHeight.ascent) + 1};
}

gfx::Rect BCheckBox::_CheckBoxFrame() const {
  return _CheckBoxFrame(
      detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default()));
}

gfx::Size BCheckBox::_ValidatePreferredSize() {
  if (!layout::LayoutUtils::is_set(fPreferredSize.w)) {
    const text::TextSystem& text = text::TextSystem::get_default();
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text);

    // Haiku: rect.right + rect.left and rect.bottom + rect.top of its
    // inclusive box frame
    gfx::Rect rect(_CheckBoxFrame(fontHeight));
    float width = (rect.x1 - 1) + rect.x0;
    float height = (rect.y1 - 1) + rect.y0;

    const gfx::Bitmap* icon = IconBitmap(BIconState::Inactive);
    if (icon != nullptr) {
      width += Look().default_label_spacing(text) + icon->bounds().width();
      // Haiku: the icon's inclusive height
      height = std::max(height, icon->bounds().height() - 1);
    }

    if (!Label().empty()) {
      width += Look().default_label_spacing(text) +
               std::ceil(detail::ViewText::Width(_OwnFont(), text, Label()));
      height = std::max(
          height, std::ceil(6.0f + fontHeight.ascent + fontHeight.descent));
    }

    // NewGUI: pixel counts
    fPreferredSize = {width + 1, height + 1};

    ResetLayoutInvalidation();
  }

  return fPreferredSize;
}

int32 BCheckBox::_NextState() const {
  switch (Value()) {
    case kControlOff:
      return kControlOn;
    case kControlPartiallyOn:
      return fPartialToOff ? kControlOff : kControlOn;
    case kControlOn:
    default:
      return kControlOff;
  }
}

// #pragma mark - accessibility

void BCheckBox::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::check_box;
  if (Value() == kControlOn) {
    info->states |= accessibility::AccessibleState::checked;
  } else if (Value() == kControlPartiallyOn) {
    info->states |= accessibility::AccessibleState::mixed;
  }
}

std::expected<void, Error> BCheckBox::SetIcon(const gfx::Bitmap* bitmap,
                                              BIconFlags flags) {
  return BControl::SetIcon(bitmap, flags | BIconFlag::CreateDisabled);
}

}  // namespace ngui
