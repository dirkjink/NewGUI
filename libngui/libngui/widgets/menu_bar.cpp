/*
 * Copyright 2001-2015, Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuBar.cpp (commit b1d497bb69),
 * without archiving and scripting; the tracking is MenuTracker (see
 * MenuBar.h); MenuTracker steals and restores the focus.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stefano Ceccherini (burton666@libero.it)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/menu_bar.hpp>

#include <algorithm>
#include <cmath>
#include <expected>
#include <optional>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <libngui/widgets/private/menu_tracker.hpp>

namespace ngui {

namespace {

// What the overflow menu holds for an item of the bar without a submenu:
// chosen, it invokes that item.
class OverflowProxy : public BMenuItem {
 public:
  explicit OverflowProxy(BMenuItem* original)
      : BMenuItem(original->Label(), nullptr), fOriginal(original) {}

  std::expected<void, Error> Invoke(const BMessage* message) override {
    return fOriginal->Invoke(message);
  }

 private:
  BMenuItem* fOriginal;
};

}  // namespace

BMenuBar::BMenuBar(gfx::Rect frame, std::string_view name,
                   BResizingMode resizingMode, BMenuLayout layout,
                   bool resizeToFit)
    : BMenu(frame, name, resizingMode,
            BViewFlag::WillDraw | BViewFlag::FrameEvents |
                BViewFlag::FullUpdateOnResize,
            layout, resizeToFit) {
  _InitData();
}

BMenuBar::BMenuBar(std::string_view name, BMenuLayout layout, BViewFlags flags)
    : BMenu(gfx::Rect{}, name, kFollowLeftTop,
            flags | BViewFlag::WillDraw | BViewFlag::FrameEvents |
                BViewFlag::SupportsLayout,
            layout, false) {
  _InitData();
}

BMenuBar::~BMenuBar() {
  fTracker->Stop(nullptr);
  // the submenus back to their items, which destroy them
  _RestoreOverflow();
}

void BMenuBar::AttachedToWindow() {
  Window()->SetKeyMenuBar(this);
  BMenu::AttachedToWindow();
}

void BMenuBar::SetUsesSystemMenuBar(bool uses) {
  if (fUsesSystemMenuBar == uses) {
    return;
  }
  fUsesSystemMenuBar = uses;
  // back into the window, or out of it at the window's next update
  if (!uses && fHiddenForSystemMenuBar) {
    fHiddenForSystemMenuBar = false;
    Show();
  }
  if (Window() != nullptr) {
    Window()->_ScheduleUpdate();
  }
}

bool BMenuBar::UsesSystemMenuBar() const { return fUsesSystemMenuBar; }

void BMenuBar::DetachedFromWindow() {
  // NewGUI: MenusEnded() comes after this message (as after Haiku's
  // _MENUS_DONE_ message): it may remove the bar, which is being detached
  fTracker->Stop(nullptr, true);
  // NewGUI: Haiku's window kept the pointer.
  if (Window()->KeyMenuBar() == this) {
    Window()->SetKeyMenuBar(nullptr);
  }
  BMenu::DetachedFromWindow();
}

void BMenuBar::Draw(look::DrawContext& context) {
  (void)_RelayoutIfNeeded();

  gfx::Rect rect = Bounds();
  const gfx::Color base = context.palette.get(look::ColorRole::menu_background);
  const look::ControlLook& look = Look();

  look.draw_border(context, rect, base, BBorderStyle::Plain, {},
                   look::Border::bottom);
  look.draw_menu_bar_background(context, rect, base, {}, fBorders);

  DrawItems(context);
}

void BMenuBar::MouseDown(gfx::Point where) {
  if (fTracker->IsTracking()) {
    return;
  }

  // NewGUI: the position and the buttons of the event (Haiku: GetMouse())
  const BMessage* current =
      Window() != nullptr ? Window()->CurrentMessage() : nullptr;
  const auto buttons = static_cast<std::uint32_t>(
      current != nullptr ? current->GetInt32("buttons", 1) : 1);
  fTracker->Start(-1, false, false, nullptr, ConvertToScreen(where), buttons);
}

void BMenuBar::FrameResized(float width, float height) {
  BMenu::FrameResized(width, height);
  // which items fit is decided when the items are laid out
  fUseCachedMenuLayout = false;
  Invalidate();
}

gfx::Size BMenuBar::MinSize() {
  gfx::Size size = BMenu::MinSize();
  if (Layout() == BMenuLayout::InRow && CountItems() > 1) {
    // NewGUI: the first item and "»"; the others go into its menu
    _ValidatePreferredSize();
    float width = 0;
    ItemAt(0)->GetContentSize(&width, nullptr);
    const float overflow = StringWidth("»");
    size.w = std::min(
        size.w, std::ceil(width + overflow + 2 * (fPad.x0 + fPad.x1)) + 2);
  }
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size BMenuBar::MaxSize() {
  gfx::Size size = BMenu::MaxSize();
  return layout::LayoutUtils::compose_size(
      ExplicitMaxSize(), gfx::Size{layout::size_unlimited, size.h});
}

void BMenuBar::SetBorder(BMenuBarBorder border) { fBorder = border; }

BMenuBarBorder BMenuBar::Border() const { return fBorder; }

void BMenuBar::SetBorders(look::BorderFlags borders) {
  fBorders = borders;
  Invalidate();
}

look::BorderFlags BMenuBar::Borders() const { return fBorders; }

bool BMenuBar::IsTracking() const { return fTracker->IsTracking(); }

BMenuItem* BMenuBar::OverflowItem() const {
  return _HasOverflow() ? fOverflowItem.get() : nullptr;
}

// #pragma mark - overflow (NewGUI)

bool BMenuBar::_HasOverflow() const {
  return fFirstHidden >= 0 && fOverflowItem != nullptr;
}

int32 BMenuBar::_VisibleCount() const {
  return _HasOverflow() ? fFirstHidden : CountItems();
}

// After the items were laid out in a row: those that do not fit before
// "»" go into its menu. Left as it is while the menus are open (the
// tracking holds their items).
void BMenuBar::_UpdateOverflow() {
  if (fTracker->IsTracking()) {
    return;
  }
  _RestoreOverflow();

  const int32 count = CountItems();
  // the last pixel of the bar (the items' frames are inclusive, Haiku's)
  const float last = Bounds().Width() - 1;
  if (count == 0 || ItemAt(count - 1)->fBounds.x1 <= last) {
    return;
  }

  const float width = std::ceil(StringWidth("»") + fPad.x0 + fPad.x1);
  int32 first = 0;
  while (first < count && ItemAt(first)->fBounds.x1 + width + 1 <= last) {
    first++;
  }

  if (fOverflowItem == nullptr) {
    auto menu = std::make_unique<BMenu>("»");
    fOverflowItem = std::make_unique<BMenuItem>(std::move(menu));
    fOverflowItem->SetSuper(this);
  }
  const float left = first > 0 ? ItemAt(first - 1)->fBounds.x1 + 1 : 0;
  fOverflowItem->fBounds = {left, 0, left + width, ItemAt(0)->fBounds.y1};

  // the hidden items' stand-ins, with their submenus lent
  BMenu* overflow = fOverflowItem->Submenu();
  for (int32 i = first; i < count; i++) {
    BMenuItem* original = ItemAt(i);
    std::unique_ptr<BMenuItem> proxy;
    if (original->fOwnedSubmenu != nullptr) {
      proxy = std::make_unique<BMenuItem>(std::move(original->fOwnedSubmenu));
      proxy->SetLabel(original->Label());
      // items added to the submenu meanwhile install their shortcuts
      proxy->fWindow = original->fWindow;
    } else {
      proxy = std::make_unique<OverflowProxy>(original);
    }
    if (!original->IsEnabled()) {
      proxy->SetEnabled(false);
    }
    (void)overflow->AddItem(std::move(proxy));
    fProxied.push_back(original);
  }
  fFirstHidden = first;
}

// The lent submenus back to their items, the overflow menu emptied.
void BMenuBar::_RestoreOverflow() {
  if (fOverflowItem == nullptr || fFirstHidden < 0) {
    return;
  }
  BMenu* overflow = fOverflowItem->Submenu();
  for (std::size_t i = 0; i < fProxied.size(); i++) {
    BMenuItem* proxy = overflow->ItemAt(static_cast<int32>(i));
    BMenuItem* original = fProxied[i];
    if (proxy == nullptr || proxy->fOwnedSubmenu == nullptr) {
      continue;
    }
    BMenu* submenu = proxy->fOwnedSubmenu.get();
    original->fOwnedSubmenu = std::move(proxy->fOwnedSubmenu);
    proxy->fSubmenu = nullptr;
    submenu->fSuperitem = original;
    submenu->fSuper = this;
  }
  (void)overflow->RemoveItems(0, overflow->CountItems());
  fProxied.clear();
  fFirstHidden = -1;
}

// Before items leave the bar: the lent submenus go back to their items;
// open menus close first, their tracking holds the overflow menu's items.
// Closing them calls MenusEnded(), which may destroy the bar or change its
// items: false if the bar is gone.
bool BMenuBar::_RestoreOverflowForChange() {
  if (!_HasOverflow()) {
    return true;
  }
  if (fTracker->IsTracking()) {
    const std::weak_ptr<bool> alive = fTracker->Alive();
    fTracker->Stop(nullptr);
    if (alive.expired()) {
      return false;
    }
  }
  _RestoreOverflow();
  return true;
}

// The stand-ins as their items are now, before the overflow menu opens.
void BMenuBar::_SyncOverflow() {
  if (!_HasOverflow()) {
    return;
  }
  BMenu* overflow = fOverflowItem->Submenu();
  for (std::size_t i = 0; i < fProxied.size(); i++) {
    BMenuItem* proxy = overflow->ItemAt(static_cast<int32>(i));
    const BMenuItem* original = fProxied[i];
    if (proxy == nullptr) {
      continue;
    }
    if (proxy->Label() != original->Label()) {
      proxy->SetLabel(original->Label());
    }
    if (proxy->IsEnabled() != original->IsEnabled()) {
      proxy->SetEnabled(original->IsEnabled());
    }
    if (proxy->IsMarked() != original->IsMarked()) {
      proxy->SetMarked(original->IsMarked());
    }
  }
}

void BMenuBar::StartMenuBar(int32 menuIndex, bool sticky, bool showMenu,
                            gfx::Rect* specialRect) {
  if (fTracker->IsTracking() || Window() == nullptr) {
    return;
  }

  // NewGUI: the mouse position of the current event, if it has one (Haiku:
  // GetMouse()); the keyboard starts without.
  const BMessage* current = Window()->CurrentMessage();
  std::optional<gfx::Point> screen;
  if (current != nullptr && current->HasPoint("where")) {
    screen =
        ConvertToScreen(ConvertFromWindow(current->GetPoint("where", {0, 0})));
  }
  fTracker->Start(
      menuIndex, sticky, showMenu, specialRect, screen,
      static_cast<std::uint32_t>(
          current != nullptr ? current->GetInt32("buttons", 0) : 0));
}

void BMenuBar::_InitData() {
  const float fontSize =
      text::TextSystem::get_default().font_size(text::FontRole::plain);
  float lr = fontSize * 2.0f / 3.0f, tb = fontSize / 6.0f;
  SetItemMargins(lr, tb, lr, tb);

  fBorders = look::all_borders;
  fTracker = std::make_unique<MenuTracker>(this);
}

// #pragma mark - accessibility

void BMenuBar::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BMenu::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::menu_bar;
}

std::expected<void, Error> BMenuBar::PerformAccessibleItemAction(
    int32 index, accessibility::AccessibleAction action, const BMessage& data) {
  if (action != accessibility::AccessibleAction::click ||
      fTracker->IsTracking()) {
    return BMenu::PerformAccessibleItemAction(index, action, data);
  }
  const BMenuItem* item = ItemAt(index);
  if (item == nullptr) {
    return Failure(ErrorCode::NotFound, "no such item");
  }
  if (!item->IsEnabled() || !IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the item is disabled");
  }
  // as the keyboard opens it
  StartMenuBar(index, true, true);
  return {};
}

}  // namespace ngui
