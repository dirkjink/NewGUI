/*
 * Copyright 2003-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/OptionPopUp.cpp (commit
 * b1d497bb69), without archiving. NewGUI: the menu field is owned as a
 * child; strings measured with the plain font of the text system; sizes
 * are pixel counts (Haiku's plus 1).
 *
 * Authors (Haiku):
 *      Stefano Ceccherini (burton666@libero.it)
 */

#include <libngui/widgets/option_pop_up.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include <libngui/layout/group_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

namespace {

constexpr float kLabelSpace = 8.0;
constexpr float kWidthModifier = 25.0;
constexpr float kHeightModifier = 10.0;

}  // namespace

BOptionPopUp::BOptionPopUp(gfx::Rect frame, std::string_view name,
                           std::string_view label,
                           std::unique_ptr<BMessage> message,
                           BResizingMode resizingMode, BViewFlags flags)
    : BOptionControl(frame, name, label, std::move(message), resizingMode,
                     flags) {
  auto popUp = std::make_unique<BPopUpMenu>(label, true, true);
  fMenuField = static_cast<BMenuField*>(AddChild(std::make_unique<BMenuField>(
      Bounds(), "_menu", label, std::move(popUp))));
}

BOptionPopUp::BOptionPopUp(gfx::Rect frame, std::string_view name,
                           std::string_view label,
                           std::unique_ptr<BMessage> message, bool fixed,
                           BResizingMode resizingMode, BViewFlags flags)
    : BOptionControl(frame, name, label, std::move(message), resizingMode,
                     flags) {
  auto popUp = std::make_unique<BPopUpMenu>(label, true, true);
  fMenuField = static_cast<BMenuField*>(AddChild(std::make_unique<BMenuField>(
      Bounds(), "_menu", label, std::move(popUp), fixed)));
}

BOptionPopUp::BOptionPopUp(std::string_view name, std::string_view label,
                           std::unique_ptr<BMessage> message, BViewFlags flags)
    : BOptionControl(name, label, std::move(message), flags) {
  // TODO: Is this really needed ? Without this, the view
  // doesn't get layoutted properly
  (void)SetLayout(
      std::make_unique<layout::GroupLayout>(BOrientation::Horizontal));

  auto popUp = std::make_unique<BPopUpMenu>(label, true, true);
  fMenuField = static_cast<BMenuField*>(
      AddChild(std::make_unique<BMenuField>("_menu", label, std::move(popUp))));
}

BOptionPopUp::~BOptionPopUp() = default;

BMenuField* BOptionPopUp::MenuField() { return fMenuField; }

bool BOptionPopUp::GetOptionAt(int32 index, std::string_view* outName,
                               int32* outValue) {
  bool result = false;
  BMenu* menu = fMenuField->Menu();
  if (menu != nullptr) {
    BMenuItem* item = menu->ItemAt(index);
    if (item != nullptr) {
      if (outName != nullptr) {
        *outName = item->Label();
      }
      // NewGUI: left as it is without a value (Haiku's FindInt32());
      // it was read as the default, maybe uninitialized
      if (outValue != nullptr && item->Message() != nullptr) {
        if (const auto value = item->Message()->FindInt32("be:value")) {
          *outValue = *value;
        }
      }
      result = true;
    }
  }

  return result;
}

void BOptionPopUp::RemoveOptionAt(int32 index) {
  BMenu* menu = fMenuField->Menu();
  if (menu != nullptr) {
    (void)menu->RemoveItem(index);
  }
}

int32 BOptionPopUp::CountOptions() const {
  BMenu* menu = fMenuField->Menu();
  return (menu != nullptr) ? menu->CountItems() : 0;
}

std::expected<void, Error> BOptionPopUp::AddOptionAt(std::string_view name,
                                                     int32 value, int32 index) {
  BMenu* menu = fMenuField->Menu();
  if (menu == nullptr) {
    return Failure(ErrorCode::NotFound, "no menu");
  }

  const int32 numItems = menu->CountItems();
  if (index < 0 || index > numItems) {
    return Failure(ErrorCode::OutOfRange, "no such index");
  }

  std::unique_ptr<BMessage> message = MakeValueMessage(value);
  if (message == nullptr) {
    return Failure(ErrorCode::OutOfMemory, "no message");
  }

  auto newItem = std::make_unique<BMenuItem>(name, std::move(message));
  BMenuItem* item = newItem.get();
  if (!menu->AddItem(std::move(newItem), index)) {
    return Failure(ErrorCode::OutOfMemory, "the item was not added");
  }
  item->SetTarget(this);

  // We didn't have any items before, so select the newly added one
  if (numItems == 0) {
    SetValue(value);
  }

  return {};
}

// BeOS R5 compatibility, do not remove
void BOptionPopUp::AllAttached() { BOptionControl::AllAttached(); }

void BOptionPopUp::AttachedToWindow() {
  BOptionControl::AttachedToWindow();

  BMenu* menu = fMenuField->Menu();
  if (menu != nullptr) {
    float labelWidth = StringWidth(fMenuField->Label());
    if (labelWidth > 0.f) {
      labelWidth += kLabelSpace;
    }
    fMenuField->SetDivider(labelWidth);
    menu->SetTargetForItems(this);
  }
}

void BOptionPopUp::MessageReceived(BMessage* message) {
  BOptionControl::MessageReceived(message);
}

void BOptionPopUp::SetLabel(std::string_view text) {
  BControl::SetLabel(text);
  fMenuField->SetLabel(text);
  // We are not sure the menu can keep the whole
  // string as label, so we check against the current label
  float newWidth = StringWidth(fMenuField->Label());
  if (newWidth > 0.f) {
    newWidth += kLabelSpace;
  }
  fMenuField->SetDivider(newWidth);
}

void BOptionPopUp::SetValue(int32 value) {
  BControl::SetValue(value);
  BMenu* menu = fMenuField->Menu();
  if (menu == nullptr) {
    return;
  }

  const int32 numItems = menu->CountItems();
  for (int32 i = 0; i < numItems; i++) {
    BMenuItem* item = menu->ItemAt(i);
    if (item != nullptr && item->Message() != nullptr) {
      const int32 itemValue = item->Message()->GetInt32("be:value", 0);
      if (itemValue == value) {
        item->SetMarked(true);
        break;
      }
    }
  }
}

void BOptionPopUp::SetEnabled(bool state) {
  BOptionControl::SetEnabled(state);
  if (fMenuField != nullptr) {
    fMenuField->SetEnabled(state);
  }
}

void BOptionPopUp::GetPreferredSize(float* _width, float* _height) {
  float width = 0;
  float height = 0;
  fMenuField->GetPreferredSize(&width, &height);

  if (_height != nullptr) {
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());

    // NewGUI: a pixel count
    *_height = std::max(height, fontHeight.ascent + fontHeight.descent +
                                    fontHeight.leading + kHeightModifier + 1);
  }

  if (_width != nullptr) {
    width += StringWidth(BControl::Label()) + kLabelSpace + kWidthModifier;
    *_width = width;
  }
}

void BOptionPopUp::ResizeToPreferred() {
  float width = 0;
  float height = 0;
  GetPreferredSize(&width, &height);
  ResizeTo(width, height);

  const float newWidth = StringWidth(BControl::Label());
  fMenuField->SetDivider(newWidth + kLabelSpace);
}

int32 BOptionPopUp::SelectedOption(std::string_view* outName,
                                   int32* outValue) const {
  BMenu* menu = fMenuField->Menu();
  if (menu == nullptr) {
    return -1;
  }

  BMenuItem* marked = menu->FindMarked();
  if (marked == nullptr) {
    return -1;
  }

  if (outName != nullptr) {
    *outName = marked->Label();
  }
  // NewGUI: left as it is without a value, as in GetOptionAt()
  if (outValue != nullptr && marked->Message() != nullptr) {
    if (const auto value = marked->Message()->FindInt32("be:value")) {
      *outValue = *value;
    }
  }

  return menu->IndexOf(marked);
}

// #pragma mark - accessibility

void BOptionPopUp::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BOptionControl::GetAccessibleInfo(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui
