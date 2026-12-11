/*
 * Copyright 2001-2015 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuField.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI (see MenuField.h):
 * - Sizes are pixel counts; Haiku's inclusive rectangles become half-open
 *   ones with the same edges.
 * - The tracking runs on the window's thread (MenuTracker), which redraws
 *   the field when it starts and ends (Haiku: _MenuTask() polled it); no
 *   MouseDownFilter, since the tracking gets all mouse events anyway.
 * - The special rectangle given to StartMenuBar() is on the screen.
 * - AllAttached() fits the height only without layout.
 * - Colors from the palette: the label on the panel background (or the
 *   view color), the bar on the control background.
 * - The layout items are owned by their layout; an item and the field
 *   forget each other when either goes. The label item's width is a pixel
 *   count, one more than Haiku's.
 *
 * Authors (Haiku):
 *      Marc Flerackers, mflerackers@androme.be
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/menu_field.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include <libngui/app_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <libngui/private/view_text.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>

namespace ngui {

namespace {

constexpr float kMinMenuBarWidth = 20.0f;
// found by experimenting on BeOS R5
constexpr float kVMargin = kMenuFieldMargin;

// No frame yet (Haiku's invalid BRect()).
constexpr gfx::Rect kNoFrame = {0, 0, -1, -1};

bool IsValidFrame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

}  // namespace

// #pragma mark - LabelLayoutItem

class BMenuField::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(BMenuField* parent)
      : fParent(parent), fView(parent) {}

  ~LabelLayoutItem() override {
    if (fParent != nullptr) {
      fParent->fLayoutData.labelLayoutItem = nullptr;
    }
  }

  gfx::Rect FrameInParent() const {
    const gfx::Rect parent = fParent->Frame();
    return {fFrame.x0 - parent.x0, fFrame.y0 - parent.y0, fFrame.x1 - parent.x0,
            fFrame.y1 - parent.y0};
  }

  bool is_visible() override {
    return fParent != nullptr && !fParent->IsHidden();
  }

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

  gfx::Rect frame() override { return fFrame; }

  void set_frame(gfx::Rect frame) override {
    fFrame = frame;
    if (fParent != nullptr) {
      fParent->_UpdateFrame();
    }
  }

  BView* view() override { return fView; }

  gfx::Size base_min_size() override {
    if (fParent == nullptr) {
      return {0, 0};
    }

    fParent->_ValidateLayoutData();
    if (fParent->Label().empty()) {
      return {0, 0};
    }

    // NewGUI: a pixel count
    return {fParent->fLayoutData.labelWidth +
                fParent->Look().default_label_spacing(
                    text::TextSystem::get_default()) +
                1,
            fParent->fLayoutData.labelHeight};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  // The field is going: forget it (View() stays for the layout).
  void ParentGone() { fParent = nullptr; }

 private:
  BMenuField* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - MenuBarLayoutItem

class BMenuField::MenuBarLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit MenuBarLayoutItem(BMenuField* parent)
      : fParent(parent), fView(parent) {
    // by default the part right of the divider shall have an unlimited
    // maximum width
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~MenuBarLayoutItem() override {
    if (fParent != nullptr) {
      fParent->fLayoutData.menuBarLayoutItem = nullptr;
    }
  }

  bool is_visible() override {
    return fParent != nullptr && !fParent->IsHidden();
  }

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

  gfx::Rect frame() override { return fFrame; }

  void set_frame(gfx::Rect frame) override {
    fFrame = frame;
    if (fParent != nullptr) {
      fParent->_UpdateFrame();
    }
  }

  BView* view() override { return fView; }

  gfx::Size base_min_size() override {
    if (fParent == nullptr) {
      return {0, 0};
    }

    fParent->_ValidateLayoutData();
    gfx::Size size = fParent->fLayoutData.menuBarMin;
    size.w += 2 * kVMargin;
    size.h += 2 * kVMargin;
    return size;
  }

  gfx::Size base_max_size() override {
    gfx::Size size(base_min_size());
    size.w = layout::size_unlimited;
    return size;
  }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  // The field is going: forget it (View() stays for the layout).
  void ParentGone() { fParent = nullptr; }

 private:
  BMenuField* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - BMenuField

BMenuField::BMenuField(gfx::Rect frame, std::string_view name,
                       std::string_view label, std::unique_ptr<BMenu> menu,
                       BResizingMode resizingMode, BViewFlags flags)
    : BView(frame, name, resizingMode, flags) {
  _InitObject(label);
  _InitMenuBar(std::move(menu), {0, 0, frame.width(), frame.height()}, false);
  _InitObject2();
}

BMenuField::BMenuField(gfx::Rect frame, std::string_view name,
                       std::string_view label, std::unique_ptr<BMenu> menu,
                       bool fixedSize, BResizingMode resizingMode,
                       BViewFlags flags)
    : BView(frame, name, resizingMode, flags) {
  _InitObject(label);
  fFixedSizeMB = fixedSize;
  _InitMenuBar(std::move(menu), {0, 0, frame.width(), frame.height()},
               fixedSize);
  _InitObject2();
}

BMenuField::BMenuField(std::string_view name, std::string_view label,
                       std::unique_ptr<BMenu> menu, BViewFlags flags)
    : BView(name, flags | BViewFlag::FrameEvents) {
  _InitObject(label);
  _InitMenuBar(std::move(menu), {0, 0, 101, 16}, true);
  _InitObject2();
}

BMenuField::BMenuField(std::string_view name, std::string_view label,
                       std::unique_ptr<BMenu> menu, bool fixedSize,
                       BViewFlags flags)
    : BView(name, flags | BViewFlag::FrameEvents) {
  _InitObject(label);
  fFixedSizeMB = fixedSize;
  _InitMenuBar(std::move(menu), {0, 0, 101, 16}, fixedSize);
  _InitObject2();
}

BMenuField::BMenuField(std::string_view label, std::unique_ptr<BMenu> menu,
                       BViewFlags flags)
    : BView(std::string_view{}, flags | BViewFlag::FrameEvents) {
  _InitObject(label);
  _InitMenuBar(std::move(menu), {0, 0, 101, 16}, true);
  _InitObject2();
}

BMenuField::~BMenuField() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this part of the field any more.
  if (fLayoutData.labelLayoutItem != nullptr) {
    fLayoutData.labelLayoutItem->ParentGone();
  }
  if (fLayoutData.menuBarLayoutItem != nullptr) {
    fLayoutData.menuBarLayoutItem->ParentGone();
  }
}

void BMenuField::Draw(look::DrawContext& context) {
  _DrawLabel(context);
  _DrawMenuBar(context);
}

void BMenuField::AttachedToWindow() {
  BView::AttachedToWindow();

  // Our low color must match the parent's view color (Haiku's
  // AdoptParentColors(), else AdoptSystemColors()).
  if (Parent() != nullptr && Parent()->ViewColor().has_value()) {
    AdoptParentColors();
  } else {
    SetViewUIColor(look::ColorRole::panel_background);
  }
}

void BMenuField::AllAttached() {
  BView::AllAttached();

  // NewGUI: only without layout, which sizes the field otherwise.
  if (Flags().Has(BViewFlag::SupportsLayout)) {
    return;
  }
  _FitWithoutLayout();
}

void BMenuField::MessageReceived(BMessage* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts): without a
  // layout the menu bar and the field take the heights they would have
  // had from the start (18.7)
  if (message->what == kLookChanged &&
      !Flags().Has(BViewFlag::SupportsLayout)) {
    _InitObject2();
    _FitWithoutLayout();
  }
  BView::MessageReceived(message);
}

void BMenuField::_FitWithoutLayout() {
  float width = Bounds().width();
  if (!fFixedSizeMB && _MenuBarWidth() < kMinMenuBarWidth) {
    // The menu bar is too narrow, resize it to fit the menu items
    BMenuItem* item = fMenuBar->ItemAt(0);
    if (item != nullptr) {
      float right;
      fMenuBar->GetItemMargins(nullptr, nullptr, &right, nullptr);
      width = item->Frame().width() + kVMargin + _MenuBarOffset() + right;
    }
  }

  ResizeTo(width, fMenuBar->Bounds().height() + kVMargin * 2);
}

void BMenuField::MouseDown(gfx::Point /* where*/) {
  // NewGUI: not when disabled (Haiku: only the keyboard checked)
  if (!IsEnabled()) {
    return;
  }

  const gfx::Rect bounds = Bounds();
  const gfx::Point origin = ConvertToScreen({bounds.x0, bounds.y0});
  gfx::Rect screen = {origin.x, origin.y, origin.x + bounds.width(),
                      origin.y + bounds.height()};
  fMenuBar->StartMenuBar(-1, false, true, &screen);
}

void BMenuField::KeyDown(std::string_view bytes) {
  if (!bytes.empty()) {
    switch (bytes[0]) {
      case keys::kSpace:
      case keys::kRightArrow:
      case keys::kDownArrow: {
        if (!IsEnabled()) {
          break;
        }

        const gfx::Rect bounds = Bounds();
        const gfx::Point origin = ConvertToScreen({bounds.x0, bounds.y0});
        gfx::Rect screen = {origin.x, origin.y, origin.x + bounds.width(),
                            origin.y + bounds.height()};
        fMenuBar->StartMenuBar(0, true, true, &screen);
        Invalidate();
        break;
      }
      default:
        break;
    }
  }

  // As Haiku's (which fell through): Tab still navigates.
  BView::KeyDown(bytes);
}

void BMenuField::MakeFocus(bool focused) {
  if (IsFocus() == focused) {
    return;
  }

  BView::MakeFocus(focused);

  if (Window() != nullptr) {
    Invalidate();  // TODO: use fLayoutData.labelWidth
  }
}

void BMenuField::WindowActivated(bool active) {
  BView::WindowActivated(active);

  if (IsFocus()) {
    Invalidate();
  }
}

void BMenuField::FrameResized(float newWidth, float newHeight) {
  BView::FrameResized(newWidth, newHeight);

  if (fFixedSizeMB) {
    // we have let the menubar resize itself, but
    // in fixed size mode, the menubar is supposed to
    // be at the right end of the view always. Since
    // the menu bar is in follow left/right mode then,
    // resizing ourselves might have caused the menubar
    // to be outside now
    fMenuBar->ResizeTo(_MenuBarWidth(), fMenuBar->Frame().height());
  }

  if (newHeight != fLayoutData.previousHeight && !fLabel.empty()) {
    // The height changed, which means the label has to move and we
    // probably also invalidate a part of the borders around the menu bar.
    // So don't be shy and invalidate the whole thing.
    Invalidate();
  }

  fLayoutData.previousHeight = newHeight;
}

BMenu* BMenuField::Menu() const { return fMenu; }

BMenuBar* BMenuField::MenuBar() const { return fMenuBar; }

BMenuItem* BMenuField::MenuItem() const { return fMenuBar->ItemAt(0); }

void BMenuField::SetLabel(std::string_view label) {
  if (fLabel == label) {
    return;
  }

  fLabel = label;

  if (Window() != nullptr) {
    Invalidate();
  }

  InvalidateLayout();
}

const std::string& BMenuField::Label() const { return fLabel; }

void BMenuField::SetEnabled(bool on) {
  if (fEnabled == on) {
    return;
  }

  fEnabled = on;
  fMenuBar->SetEnabled(on);

  if (Window() != nullptr) {
    fMenuBar->Invalidate();
    Invalidate();
  }
}

bool BMenuField::IsEnabled() const { return fEnabled; }

void BMenuField::SetAlignment(BHorizontalAlignment label) { fAlign = label; }

BHorizontalAlignment BMenuField::Alignment() const { return fAlign; }

void BMenuField::SetDivider(float position) {
  position = std::round(position);

  float delta = fDivider - position;
  if (delta == 0.0f) {
    return;
  }

  fDivider = position;

  if (Flags().Has(BViewFlag::SupportsLayout)) {
    // We should never get here, since layout support means, we also
    // layout the divider, and don't use this method at all.
    Relayout();
  } else {
    fMenuBar->MoveTo({_MenuBarOffset(), kVMargin});
    if (fFixedSizeMB) {
      fMenuBar->ResizeTo(_MenuBarWidth(), fMenuBar->Frame().height());
    }
    Invalidate();
  }
}

float BMenuField::Divider() const { return fDivider; }

void BMenuField::ShowPopUpMarker() {
  if (auto* menuBar = dynamic_cast<MenuFieldBar*>(fMenuBar)) {
    menuBar->TogglePopUpMarker(true);
    menuBar->Invalidate();
  }
}

void BMenuField::HidePopUpMarker() {
  if (auto* menuBar = dynamic_cast<MenuFieldBar*>(fMenuBar)) {
    menuBar->TogglePopUpMarker(false);
    menuBar->Invalidate();
  }
}

void BMenuField::ResizeToPreferred() {
  fMenuBar->ResizeToPreferred();

  BView::ResizeToPreferred();

  Invalidate();
}

void BMenuField::GetPreferredSize(float* width, float* height) {
  _ValidateLayoutData();

  if (width != nullptr) {
    *width = fLayoutData.min.w;
  }

  if (height != nullptr) {
    *height = fLayoutData.min.h;
  }
}

gfx::Size BMenuField::MinSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), fLayoutData.min);
}

gfx::Size BMenuField::MaxSize() {
  _ValidateLayoutData();

  gfx::Size max = fLayoutData.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max);
}

gfx::Size BMenuField::PreferredSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           fLayoutData.min);
}

std::unique_ptr<layout::LayoutItem> BMenuField::CreateLabelLayoutItem() {
  if (fLayoutData.labelLayoutItem != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  fLayoutData.labelLayoutItem = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem> BMenuField::CreateMenuBarLayoutItem() {
  if (fLayoutData.menuBarLayoutItem != nullptr) {
    return nullptr;
  }

  // align the menu bar in the full available space
  fMenuBar->SetExplicitAlignment(
      {BHorizontalAlignment::UseFullWidth, BVerticalAlignment::Unset});
  auto item = std::make_unique<MenuBarLayoutItem>(this);
  fLayoutData.menuBarLayoutItem = item.get();
  return item;
}

void BMenuField::LayoutInvalidated(bool /* descendants*/) {
  fLayoutData.valid = false;
}

void BMenuField::DoLayout() {
  // Bail out, if we shan't do layout.
  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (GetLayout() != nullptr) {
    BView::DoLayout();
    return;
  }

  _ValidateLayoutData();

  // validate current size
  gfx::Size size = {Bounds().width(), Bounds().height()};
  if (size.w < fLayoutData.min.w) {
    size.w = fLayoutData.min.w;
  }

  if (size.h < fLayoutData.min.h) {
    size.h = fLayoutData.min.h;
  }

  // divider
  float divider = 0;
  if (fLayoutData.labelLayoutItem != nullptr &&
      fLayoutData.menuBarLayoutItem != nullptr &&
      IsValidFrame(fLayoutData.labelLayoutItem->frame()) &&
      IsValidFrame(fLayoutData.menuBarLayoutItem->frame())) {
    // We have valid layout items, they define the divider location.
    divider = std::abs(fLayoutData.menuBarLayoutItem->frame().x0 -
                       fLayoutData.labelLayoutItem->frame().x0);
  } else if (fLayoutData.labelWidth > 0) {
    divider = fLayoutData.labelWidth +
              Look().default_label_spacing(text::TextSystem::get_default());
  }

  // menu bar
  gfx::Rect menuBarFrame = {divider + kVMargin, kVMargin, size.w - kVMargin,
                            size.h - kVMargin};

  // place the menu bar and set the divider
  layout::LayoutUtils::align_in_frame(fMenuBar, menuBarFrame);

  fDivider = divider;

  Invalidate();
}

// #pragma mark - private

void BMenuField::_InitObject(std::string_view label) {
  SetLabel(label);

  // NewGUI: Haiku's Frame().Width() is one less than the pixel count
  if (!label.empty()) {
    fDivider = std::floor((Frame().width() - 1) / 2.0f);
  } else {
    fDivider = 0;
  }
}

void BMenuField::_InitObject2() {
  if (!fFixedSizeMB) {
    float height;
    fMenuBar->GetPreferredSize(nullptr, &height);
    fMenuBar->ResizeTo(_MenuBarWidth(), height);
  }
}

void BMenuField::_DrawLabel(look::DrawContext& context) {
  _ValidateLayoutData();

  if (fLabel.empty()) {
    return;
  }

  gfx::Rect rect;
  if (fLayoutData.labelLayoutItem != nullptr) {
    rect = fLayoutData.labelLayoutItem->FrameInParent();
  } else {
    // Haiku's inclusive rectangle up to the divider
    rect = Bounds();
    rect.x1 = fDivider + 1;
  }
  if (rect.x1 <= rect.x0 || rect.y1 <= rect.y0) {
    return;
  }

  const look::ControlLook& look = Look();
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }

  gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  gfx::Color textColor;
  if (fMenuBar->IsTracking() && look.highlights_menu_field_label()) {
    // highlight the background of the label gray (like BeOS R5);
    // NewGUI: unless the look leaves it (18.18)
    base = context.palette.get(look::ColorRole::menu_selected_background);
    const gfx::Rect fillRect = {rect.x0, rect.y0 + kVMargin, rect.x1,
                                rect.y1 - kVMargin};
    context.canvas.fill_rect(fillRect, gfx::Paint{.color = base});
    textColor = context.palette.get(look::ColorRole::menu_selected_item_text);
  } else {
    textColor = context.palette.get(look::ColorRole::panel_text);
  }

  look.draw_label(context, fLabel, rect, base, flags,
                  BAlignment{fAlign, BVerticalAlignment::Middle}, &textColor);
}

void BMenuField::_DrawMenuBar(look::DrawContext& context) {
  const gfx::Rect frame = fMenuBar->Frame();
  gfx::Rect rect = {frame.x0 - kVMargin, frame.y0 - kVMargin,
                    frame.x1 + kVMargin, frame.y1 + kVMargin};
  if (rect.x1 <= rect.x0 || rect.y1 <= rect.y0) {
    return;
  }

  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }

  if (IsFocus() && Window() != nullptr && Window()->IsActive()) {
    flags |= look::ControlState::focused;
  }

  Look().draw_menu_field_frame(
      context, rect, context.palette.get(look::ColorRole::control_background),
      ViewColor().value_or(
          context.palette.get(look::ColorRole::panel_background)),
      flags);
}

void BMenuField::_InitMenuBar(std::unique_ptr<BMenu> menu, gfx::Rect frame,
                              bool fixedSize) {
  std::unique_ptr<MenuFieldBar> menuBar;
  if (Flags().Has(BViewFlag::SupportsLayout)) {
    menuBar = std::make_unique<MenuFieldBar>(this);
  } else {
    frame.x0 = _MenuBarOffset();
    frame.y0 = kVMargin;
    frame.x1 -= kVMargin;
    frame.y1 -= kVMargin;

    menuBar = std::make_unique<MenuFieldBar>(frame, fixedSize, this);
  }

  if (fixedSize) {
    // align the menu bar in the full available space
    menuBar->SetExplicitAlignment(
        {BHorizontalAlignment::UseFullWidth, BVerticalAlignment::Unset});
  } else {
    // align the menu bar left in the available space
    menuBar->SetExplicitAlignment(
        {BHorizontalAlignment::Left, BVerticalAlignment::Unset});
  }

  fMenuBar = static_cast<BMenuBar*>(AddChild(std::move(menuBar)));

  _AddMenu(std::move(menu));
}

void BMenuField::_AddMenu(std::unique_ptr<BMenu> menu) {
  if (menu == nullptr || fMenuBar == nullptr) {
    return;
  }

  fMenu = menu.get();

  BMenuItem* item = nullptr;
  // NOLINTNEXTLINE(bugprone-assignment-in-if-condition): as in Haiku
  if (!menu->IsRadioMode() || (item = menu->FindMarked()) == nullptr) {
    // find the first enabled non-seperator item
    int32 itemCount = menu->CountItems();
    for (int32 i = 0; i < itemCount; i++) {
      item = menu->ItemAt(i);
      if (item == nullptr || !item->IsEnabled() ||
          dynamic_cast<BSeparatorItem*>(item) != nullptr) {
        item = nullptr;
        continue;
      }
      break;
    }
  }

  if (item == nullptr) {
    (void)fMenuBar->AddItem(std::move(menu));
    return;
  }

  // NewGUI: an item for the menu with the item's label (Haiku: an empty
  // archived copy of the item, uninstalled, with the menu as submenu)
  const std::string label = item->Label();
  auto newItem = std::make_unique<BMenuItem>(std::move(menu));
  newItem->SetLabel(label);
  (void)fMenuBar->AddItem(std::move(newItem));
}

void BMenuField::_ValidateLayoutData() {
  if (fLayoutData.valid) {
    return;
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  if (!fLabel.empty()) {
    const text::FontHeight fh = detail::ViewText::Height(_OwnFont(), text);
    fLayoutData.labelWidth =
        std::ceil(detail::ViewText::Width(_OwnFont(), text, fLabel));
    // NewGUI: a pixel count, one more than Haiku's height
    fLayoutData.labelHeight = std::ceil(fh.ascent) + std::ceil(fh.descent) + 1;
  } else {
    fLayoutData.labelWidth = 0;
    fLayoutData.labelHeight = 0;
  }

  // compute the minimal divider
  float divider = 0;
  if (fLayoutData.labelWidth > 0) {
    divider = fLayoutData.labelWidth + Look().default_label_spacing(text);
  }

  // If we shan't do real layout, we let the current divider take influence.
  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    divider = std::max(divider, fDivider);
  }

  // get the minimal (== preferred) menu bar size
  fLayoutData.menuBarMin = fMenuBar->MinSize();

  // compute our minimal (== preferred) size
  gfx::Size min(fLayoutData.menuBarMin);
  min.w += 2 * kVMargin;
  min.h += 2 * kVMargin;

  if (divider > 0) {
    min.w += divider;
  }

  if (fLayoutData.labelHeight > min.h) {
    min.h = fLayoutData.labelHeight;
  }

  fLayoutData.min = min;
  fLayoutData.valid = true;

  ResetLayoutInvalidation();
}

void BMenuField::_UpdateFrame() {
  if (fLayoutData.labelLayoutItem == nullptr ||
      fLayoutData.menuBarLayoutItem == nullptr) {
    return;
  }

  const gfx::Rect labelFrame = fLayoutData.labelLayoutItem->frame();
  const gfx::Rect menuFrame = fLayoutData.menuBarLayoutItem->frame();

  if (!IsValidFrame(labelFrame) || !IsValidFrame(menuFrame)) {
    return;
  }

  // update divider
  fDivider = menuFrame.x0 - labelFrame.x0;

  // update our frame
  MoveTo({labelFrame.x0, labelFrame.y0});
  const gfx::Rect oldBounds = Bounds();
  ResizeTo(menuFrame.x1 - labelFrame.x0, menuFrame.y1 - labelFrame.y0);
  const gfx::Rect newBounds = Bounds();

  // If the size changes, ResizeTo() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (newBounds.width() == oldBounds.width() &&
      newBounds.height() == oldBounds.height()) {
    Relayout();
  }
}

float BMenuField::_MenuBarOffset() const {
  return std::max(fDivider + kVMargin, kVMargin);
}

float BMenuField::_MenuBarWidth() const {
  return Bounds().width() - (_MenuBarOffset() + kVMargin);
}

// #pragma mark - accessibility

void BMenuField::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::combo_box;
  if (info->name.empty()) {
    info->name = Label();
  }
  if (const BMenu* menu = Menu()) {
    if (const BMenuItem* marked = menu->FindMarked()) {
      info->value = marked->Label();
    }
  }
  if (!IsEnabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  } else {
    info->actions |= accessibility::AccessibleAction::click;
  }
}

std::expected<void, Error> BMenuField::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (action != accessibility::AccessibleAction::click) {
    return BView::PerformAccessibleAction(action, data);
  }
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the menu field is disabled");
  }
  // as Space does
  KeyDown(std::string(1, keys::kSpace));
  return {};
}

}  // namespace ngui
