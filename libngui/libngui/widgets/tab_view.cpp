/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TabView.cpp (commit b1d497bb69),
 * without archiving, scripting and BeOS compatibility. NewGUI (see
 * TabView.h):
 * - Ownership: the tab view owns its tabs; a tab owns its view while the
 *   view is not in the container view (Haiku: the tab owned it always).
 * - The geometry is Haiku's, computed with inclusive rectangles
 *   (compat::BRect) and given out half-open: TabFrame() covers the same
 *   pixels, neighboring tabs share one. Sizes are pixel counts.
 * - fTabOffset is not ported: Haiku computes it in Select() but never
 *   uses it.
 * - RemoveTab() of the last tab also clears the selection; Haiku kept it,
 *   so that the next tab added was never selected.
 * - BTab::SetView() of a tab in a tab view with a layout puts the new view
 *   into the card layout (Haiku left it out, so the page stayed empty).
 * - The views of the tabs lie on the surface the look fills a fancy border
 *   with (ControlLook::group_background(), specification 18.11).
 * - The look may set the height of the tabs (ControlLook::control_height(),
 *   specification 18.13) unless SetTabHeight() set one; the pages are placed
 *   anew when the window or its look changes. A fancy box is the look's
 *   draw_tab_content_frame().
 * - A look may center the tabs and run the box through their middle
 *   (ControlLook::tab_bar(), specification 18.12); the label of the selected
 *   tab is drawn activated.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Jérôme Duval (korli@users.berlios.de)
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Artur Wyszynski
 *      Rene Gollent (rene@gollent.com)
 */

#include <libngui/widgets/tab_view.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

#include <libngui/app_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui {

using compat::BPoint;
using compat::BRect;
using compat::FromBRect;

namespace {

BRect ToBRect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

// The tab side as the look's side.
look::Border SideBorder(BTabSide side) {
  switch (side) {
    case BTabSide::Left:
      return look::Border::left;
    case BTabSide::Right:
      return look::Border::right;
    case BTabSide::Top:
      return look::Border::top;
    case BTabSide::Bottom:
      return look::Border::bottom;
  }
  return look::Border::top;
}

// B_MOUSE_BUTTON(4) and B_MOUSE_BUTTON(5): back and forward.
constexpr std::int32_t kBackMouseButton = 1 << 3;
constexpr std::int32_t kForwardMouseButton = 1 << 4;

bool IsLayouted(BView* childView) {
  BView* container = childView->Parent();
  if (container != nullptr) {
    return dynamic_cast<layout::CardLayout*>(container->GetLayout()) != nullptr;
  }
  return false;
}

}  // namespace

BTab::BTab(std::unique_ptr<BView> contentsView)
    : fView(contentsView.get()), fOwnedView(std::move(contentsView)) {
  if (fView != nullptr) {
    fLabel = fView->Name();
  }
}

BTab::~BTab() {
  if (fView == nullptr) {
    return;
  }

  // NewGUI: a view it does not own is in the container view.
  if (fOwnedView == nullptr) {
    (void)fView->RemoveSelf();
  }
}

const std::string& BTab::Label() const { return fLabel; }

void BTab::SetLabel(std::string_view label) {
  if (fView == nullptr) {
    return;
  }

  fLabel = label;

  if (fTabView != nullptr) {
    fTabView->Invalidate();
  }
}

bool BTab::IsSelected() const { return fSelected; }

void BTab::Select(BView* owner) {
  fSelected = true;

  if (owner == nullptr || fView == nullptr) {
    return;
  }

  // NOTE: Views are not added/removed, if there is layout,
  // they are made visible/invisible in that case.
  if (owner->GetLayout() == nullptr && fView->Parent() == nullptr) {
    owner->AddChild(std::move(fOwnedView));
  }
}

void BTab::Deselect() {
  if (fView != nullptr) {
    // NOTE: Views are not added/removed, if there is layout,
    // they are made visible/invisible in that case.
    if (!IsLayouted(fView) && fView->Parent() != nullptr) {
      fOwnedView = fView->RemoveSelf();
    }
  }

  fSelected = false;
}

void BTab::SetEnabled(bool enable) {
  if (fEnabled == enable) {
    return;
  }

  fEnabled = enable;

  if (fView == nullptr || fTabView == nullptr) {
    return;
  }

  fTabView->Invalidate();
}

bool BTab::IsEnabled() const { return fEnabled; }

void BTab::MakeFocus(bool focus) { fFocus = focus; }

bool BTab::IsFocus() const { return fFocus; }

void BTab::SetView(std::unique_ptr<BView> view) {
  if (view == nullptr || fView == view.get()) {
    return;
  }

  // NewGUI: the card layout the old view is in, if any
  layout::CardLayout* cards = nullptr;
  if (fView != nullptr && IsLayouted(fView)) {
    cards = dynamic_cast<layout::CardLayout*>(fView->Parent()->GetLayout());
  }

  if (fOwnedView != nullptr) {
    fOwnedView.reset();
  } else if (fView != nullptr) {
    (void)fView->RemoveSelf();
  }

  fView = view.get();
  fLabel = fView->Name();

  if (cards != nullptr && fTabView != nullptr) {
    // NewGUI: into the card layout, at the tab's place
    const int32 index = fTabView->IndexOf(this);
    cards->add_view(index, std::move(view));
    if (fSelected) {
      cards->set_visible_item(index);
    }
    fTabView->Invalidate();
    return;
  }

  fOwnedView = std::move(view);

  if (fTabView != nullptr && fSelected) {
    Select(fTabView->ContainerView());
    fTabView->Invalidate();
  }
}

BView* BTab::View() const { return fView; }

void BTab::DrawFocusMark(look::DrawContext& context, gfx::Rect halfOpen) {
  if (fTabView == nullptr) {
    return;
  }

  const BRect frame = ToBRect(halfOpen);
  float width = detail::ViewText::Width(context.font, context.text, Label());

  compat::CompatView owner(context);
  owner.SetHighColor(owner.UiColor(compat::B_KEYBOARD_NAVIGATION_COLOR));

  float offset = IsSelected() ? 3.0f : 2.0f;
  switch (fTabView->TabSide()) {
    case BTabSide::Top:
      owner.StrokeLine(BPoint((frame.left + frame.right - width) / 2.0f,
                              frame.bottom - offset),
                       BPoint((frame.left + frame.right + width) / 2.0f,
                              frame.bottom - offset));
      break;
    case BTabSide::Bottom:
      owner.StrokeLine(
          BPoint((frame.left + frame.right - width) / 2.0f, frame.top + offset),
          BPoint((frame.left + frame.right + width) / 2.0f,
                 frame.top + offset));
      break;
    case BTabSide::Left:
      owner.StrokeLine(BPoint(frame.right - offset,
                              (frame.top + frame.bottom - width) / 2.0f),
                       BPoint(frame.right - offset,
                              (frame.top + frame.bottom + width) / 2.0f));
      break;
    case BTabSide::Right:
      owner.StrokeLine(BPoint(frame.left + offset,
                              (frame.top + frame.bottom - width) / 2.0f),
                       BPoint(frame.left + offset,
                              (frame.top + frame.bottom + width) / 2.0f));
      break;
  }
}

void BTab::DrawLabel(look::DrawContext& context, gfx::Rect frame) {
  if (fTabView == nullptr) {
    return;
  }

  // On the left the label reads from bottom to top, on the right from top
  // to bottom: Haiku turned it by 270 or 90 degrees around the middle of
  // the tab, drawing it in the frame turned the other way. NewGUI turns
  // the text alone (Canvas::set_text_turn()).
  gfx::QuarterTurn turn = gfx::QuarterTurn::none;
  if (fTabView->TabSide() == BTabSide::Left) {
    turn = gfx::QuarterTurn::counterclockwise;
  } else if (fTabView->TabSide() == BTabSide::Right) {
    turn = gfx::QuarterTurn::clockwise;
  }
  gfx::Canvas& canvas = context.canvas;
  canvas.save();
  if (turn != gfx::QuarterTurn::none) {
    const gfx::Point center = {(frame.x0 + frame.x1) / 2,
                               (frame.y0 + frame.y1) / 2};
    const float halfWidth = frame.width() / 2;
    const float halfHeight = frame.height() / 2;
    frame = {center.x - halfHeight, center.y - halfWidth, center.x + halfHeight,
             center.y + halfWidth};
    canvas.set_text_turn(turn, center);
  }
  const gfx::Color highColor = context.palette.get(look::ColorRole::panel_text);
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }
  // NewGUI: the label of the selected tab is activated (18.12), without
  // ControlState::is_control, which only controls have
  if (IsSelected()) {
    flags |= look::ControlState::activated;
  }
  fTabView->Look().draw_label(
      context, Label(), frame,
      context.palette.get(look::ColorRole::panel_background), flags,
      BAlignment{BHorizontalAlignment::Center, BVerticalAlignment::Middle},
      &highColor);
  canvas.restore();
}

void BTab::DrawTab(look::DrawContext& context, gfx::Rect frame, BTabPosition,
                   bool) {
  if (fTabView == nullptr) {
    return;
  }

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  look::ControlStateFlags flags;
  look::BorderFlags borders = _Borders(fTabView, frame);

  int32 index = fTabView->IndexOf(this);
  int32 selected = fTabView->Selection();
  int32 first = 0;
  int32 last = fTabView->CountTabs() - 1;

  const look::ControlLook& look = fTabView->Look();
  gfx::Rect rect = frame;
  if (index == selected) {
    look.draw_active_tab(context, rect, base, flags, borders,
                         SideBorder(fTabView->TabSide()), index, selected,
                         first, last);
  } else {
    look.draw_inactive_tab(context, rect, base, flags, borders,
                           SideBorder(fTabView->TabSide()), index, selected,
                           first, last);
  }

  DrawLabel(context, frame);
}

//	#pragma mark - BTab private methods

look::BorderFlags BTab::_Borders(BView* owner, gfx::Rect frame) const {
  look::BorderFlags borders;
  if (owner == nullptr || fTabView == nullptr) {
    return borders;
  }

  // NewGUI: half-open frames; equal edges are the same pixels as Haiku's.
  const gfx::Rect bounds = owner->Bounds();
  if (fTabView->TabSide() == BTabSide::Top ||
      fTabView->TabSide() == BTabSide::Bottom) {
    borders = look::Border::top | look::Border::bottom;
    if (frame.x0 == bounds.x0) {
      borders |= look::Border::left;
    }
    if (frame.x1 == bounds.x1) {
      borders |= look::Border::right;
    }
  } else {
    borders = look::Border::left | look::Border::right;
    if (frame.y0 == bounds.y0) {
      borders |= look::Border::top;
    }
    if (frame.y1 == bounds.y1) {
      borders |= look::Border::bottom;
    }
  }

  return borders;
}

std::unique_ptr<BView> BTab::_TakeView() { return std::move(fOwnedView); }

//	#pragma mark - BTabView

BTabView::BTabView(std::string_view name, BButtonWidth width, BViewFlags flags)
    : BView(name, flags) {
  _InitObject(true, width);
}

BTabView::BTabView(gfx::Rect frame, std::string_view name, BButtonWidth width,
                   BResizingMode resizingMode, BViewFlags flags)
    : BView(frame, name, resizingMode, flags) {
  _InitObject(false, width);
}

BTabView::~BTabView() {
  // The tabs take their views out of the container view.
  fTabList.clear();
}

void BTabView::AttachedToWindow() {
  BView::AttachedToWindow();

  if (fSelection < 0 && CountTabs() > 0) {
    Select(0);
  }

  // NewGUI: the window's look may set the height of the tabs (18.13)
  if (!fTabHeightSet) {
    _LayoutContainerView(GetLayout() != nullptr);
  }
}

void BTabView::MessageReceived(BMessage* message) {
  // NewGUI: the new look may set another height of the tabs (18.13)
  if (message->what == kLookChanged && !fTabHeightSet) {
    _LayoutContainerView(GetLayout() != nullptr);
    Invalidate();
  }
  BView::MessageReceived(message);
}

void BTabView::KeyDown(std::string_view bytes) {
  if (IsHidden()) {
    return;
  }

  if (bytes.empty()) {
    BView::KeyDown(bytes);
    return;
  }

  switch (bytes[0]) {
    case keys::kDownArrow:
    case keys::kLeftArrow: {
      int32 focus = fFocus - 1;
      if (focus < 0) {
        focus = CountTabs() - 1;
      }
      SetFocusTab(focus, true);
      break;
    }

    case keys::kUpArrow:
    case keys::kRightArrow: {
      int32 focus = fFocus + 1;
      if (focus >= CountTabs()) {
        focus = 0;
      }
      SetFocusTab(focus, true);
      break;
    }

    case keys::kEnter:
    case keys::kSpace:
      Select(FocusTab());
      break;

    default:
      BView::KeyDown(bytes);
  }
}

void BTabView::MouseDown(gfx::Point where) {
  // Which button is pressed?
  int32 buttons = 0;
  const BMessage* currentMessage =
      Window() != nullptr ? Window()->CurrentMessage() : nullptr;
  if (currentMessage != nullptr) {
    buttons = currentMessage->GetInt32("buttons", 0);
  }

  int32 selection = Selection();
  int32 numTabs = CountTabs();
  if ((buttons & kBackMouseButton) != 0) {
    // The "back" mouse button moves to previous tab
    if (selection > 0 && numTabs > 1) {
      Select(Selection() - 1);
    }
  } else if ((buttons & kForwardMouseButton) != 0) {
    // The "forward" mouse button moves to next tab
    if (selection < numTabs - 1) {
      Select(Selection() + 1);
    }
  } else {
    // Other buttons are used to select a tab by clicking directly on it
    for (int32 i = 0; i < CountTabs(); i++) {
      if (TabFrame(i).contains(where) && i != Selection()) {
        Select(i);
        return;
      }
    }
  }

  BView::MouseDown(where);
}

void BTabView::Select(int32 index) {
  if (index == Selection()) {
    return;
  }

  if (index < 0 || index >= CountTabs()) {
    index = Selection();
  }

  BTab* tab = TabAt(Selection());

  if (tab) {
    tab->Deselect();
  }

  tab = TabAt(index);
  if (tab != nullptr && fContainerView != nullptr) {
    tab->Select(fContainerView);
    fSelection = index;

    // make the view visible through the layout if there is one
    layout::CardLayout* layout =
        dynamic_cast<layout::CardLayout*>(fContainerView->GetLayout());
    if (layout != nullptr) {
      layout->set_visible_item(index);
    }
  }

  Invalidate();

  SetFocusTab(index, true);
}

int32 BTabView::Selection() const { return fSelection; }

void BTabView::WindowActivated(bool active) {
  BView::WindowActivated(active);

  if (IsFocus()) {
    Invalidate();
  }
}

void BTabView::MakeFocus(bool focus) {
  BView::MakeFocus(focus);

  SetFocusTab(Selection(), focus);
}

void BTabView::SetFocusTab(int32 tab, bool focus) {
  if (tab >= CountTabs()) {
    tab = 0;
  }

  if (tab < 0) {
    tab = CountTabs() - 1;
  }

  if (focus) {
    if (tab == fFocus) {
      return;
    }

    if (fFocus != -1) {
      if (TabAt(fFocus) != nullptr) {
        TabAt(fFocus)->MakeFocus(false);
      }
      Invalidate();
    }
    if (TabAt(tab) != nullptr) {
      TabAt(tab)->MakeFocus(true);
      Invalidate();
      fFocus = tab;
    }
  } else if (fFocus != -1) {
    if (TabAt(fFocus) != nullptr) {
      TabAt(fFocus)->MakeFocus(false);
    }
    Invalidate();
    fFocus = -1;
  }
}

int32 BTabView::FocusTab() const { return fFocus; }

void BTabView::Draw(look::DrawContext& context) {
  // NewGUI: a box the look runs through the tabs lies under them (18.12)
  if (Look().tab_bar().over_content) {
    DrawBox(context, TabFrame(fSelection));
    DrawTabs(context);
  } else {
    DrawTabs(context);
    DrawBox(context, TabFrame(fSelection));
  }

  if (IsFocus() && fFocus != -1) {
    TabAt(fFocus)->DrawFocusMark(context, TabFrame(fFocus));
  }
}

gfx::Rect BTabView::DrawTabs(look::DrawContext& context) {
  BRect bounds(ToBRect(Bounds()));
  BRect tabFrame(bounds);
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);

  // set tabFrame to area around tabs
  if (fTabSide == BTabSide::Top || fTabSide == BTabSide::Bottom) {
    if (fTabSide == BTabSide::Top) {
      tabFrame.bottom = TabHeight();
    } else {
      tabFrame.top = tabFrame.bottom - TabHeight();
    }
  } else if (fTabSide == BTabSide::Left || fTabSide == BTabSide::Right) {
    if (fTabSide == BTabSide::Left) {
      tabFrame.right = TabHeight();
    } else {
      tabFrame.left = tabFrame.right - TabHeight();
    }
  }

  // draw frame behind tabs
  gfx::Rect frame = FromBRect(tabFrame);
  Look().draw_tab_frame(context, frame, base, {}, look::BorderFlags{},
                        fBorderStyle, SideBorder(fTabSide));

  // draw the tabs on top of the tab frame
  int32 tabCount = CountTabs();
  for (int32 i = 0; i < tabCount; i++) {
    TabAt(i)->DrawTab(context, TabFrame(i),
                      i == fSelection ? BTabPosition::Front
                      : (i == 0)      ? BTabPosition::First
                                      : BTabPosition::Any,
                      i != fSelection - 1);
  }

  return fSelection < CountTabs() ? TabFrame(fSelection) : gfx::Rect{};
}

void BTabView::DrawBox(look::DrawContext& context,
                       gfx::Rect /* selectedTabRect*/) {
  BRect rect(ToBRect(Bounds()));
  look::BorderFlags bordersToDraw = look::all_borders;
  // NewGUI: a look may run the box through the middle of the tabs, then it
  // is closed on every side (18.12)
  const bool overContent = Look().tab_bar().over_content;
  const float tabs = overContent ? std::floor(TabHeight() / 2) : TabHeight();
  switch (fTabSide) {
    case BTabSide::Top:
      if (!overContent) {
        bordersToDraw = bordersToDraw & ~look::BorderFlags(look::Border::top);
      }
      rect.top = tabs;
      break;
    case BTabSide::Bottom:
      if (!overContent) {
        bordersToDraw =
            bordersToDraw & ~look::BorderFlags(look::Border::bottom);
      }
      rect.bottom -= tabs;
      break;
    case BTabSide::Left:
      if (!overContent) {
        bordersToDraw = bordersToDraw & ~look::BorderFlags(look::Border::left);
      }
      rect.left = tabs;
      break;
    case BTabSide::Right:
      if (!overContent) {
        bordersToDraw = bordersToDraw & ~look::BorderFlags(look::Border::right);
      }
      rect.right -= tabs;
      break;
  }

  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);
  gfx::Rect frame = FromBRect(rect);
  // NewGUI: the look may draw it unlike a box (18.13)
  if (fBorderStyle == BBorderStyle::Fancy) {
    Look().draw_tab_content_frame(context, frame, base, bordersToDraw);
  } else if (fBorderStyle == BBorderStyle::Plain) {
    Look().draw_border(context, frame, base, BBorderStyle::Plain, {},
                       bordersToDraw);
  }
  // B_NO_BORDER draws no box
}

gfx::Rect BTabView::TabFrame(int32 index) const {
  if (index >= CountTabs() || index < 0) {
    return {};
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  const float padding = std::ceil(Look().default_label_spacing(text) * 3.3f);
  const float height = TabHeight();
  const BRect bounds(ToBRect(Bounds()));

  float width = padding * 5.0f;
  switch (fTabWidthSetting) {
    case BButtonWidth::FromLabel: {
      float x = 0.0f;
      float length = 0.0f;
      for (int32 i = 0; i < CountTabs(); i++) {
        const float tabWidth = StringWidth(TabAt(i)->Label()) + padding;
        if (i < index) {
          x += tabWidth;
        }
        length += tabWidth;
      }
      const float offset = _TabsOffset(length);

      const float labelWidth = StringWidth(TabAt(index)->Label());
      switch (fTabSide) {
        case BTabSide::Top:
          return FromBRect(BRect(offset + x, 0.0f,
                                 offset + x + labelWidth + padding, height));
        case BTabSide::Bottom:
          return FromBRect(BRect(offset + x, bounds.bottom - height,
                                 offset + x + labelWidth + padding,
                                 bounds.bottom));
        case BTabSide::Left:
          return FromBRect(BRect(0.0f, offset + x, height,
                                 offset + x + labelWidth + padding));
        case BTabSide::Right:
          return FromBRect(BRect(bounds.right - height, offset + x,
                                 bounds.right,
                                 offset + x + labelWidth + padding));
      }
      return {};
    }

    case BButtonWidth::FromWidest:
      width = 0.0;
      for (int32 i = 0; i < CountTabs(); i++) {
        float tabWidth = StringWidth(TabAt(i)->Label()) + padding;
        if (tabWidth > width) {
          width = tabWidth;
        }
      }
      [[fallthrough]];

    case BButtonWidth::AsUsual:
    default:
      const float x =
          _TabsOffset((float)CountTabs() * width) + (float)index * width;
      switch (fTabSide) {
        case BTabSide::Top:
          return FromBRect(BRect(x, 0.0f, x + width, height));
        case BTabSide::Bottom:
          return FromBRect(
              BRect(x, bounds.bottom - height, x + width, bounds.bottom));
        case BTabSide::Left:
          return FromBRect(BRect(0.0f, x, height, x + width));
        case BTabSide::Right:
          return FromBRect(
              BRect(bounds.right - height, x, bounds.right, x + width));
      }
      return {};
  }
}

// #pragma mark -

gfx::Size BTabView::_Size(gfx::Size containerSize) const {
  // Haiku's sizes (pixels - 1), then the pixel count.
  gfx::Size size = _TabsMinSize();
  gfx::Size container{containerSize.w - 1 + 2 * _BorderWidth(),
                      containerSize.h - 1 + 2 * _BorderWidth()};
  if (container.w > size.w) {
    size.w = container.w;
  }
  size.h += container.h;

  return {std::min(size.w + 1, layout::size_unlimited),
          std::min(size.h + 1, layout::size_unlimited)};
}

gfx::Size BTabView::MinSize() {
  gfx::Size size;
  if (GetLayout()) {
    size = GetLayout()->min_size();
  } else {
    size = _Size(fContainerView->MinSize());
  }

  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size BTabView::MaxSize() {
  gfx::Size size;
  if (GetLayout()) {
    size = GetLayout()->max_size();
  } else {
    size = _Size(fContainerView->MaxSize());
  }

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

gfx::Size BTabView::PreferredSize() {
  gfx::Size size;
  if (GetLayout() != nullptr) {
    size = GetLayout()->preferred_size();
  } else {
    size = _Size(fContainerView->PreferredSize());
  }

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(), size);
}

// #pragma mark -

void BTabView::AddTab(std::unique_ptr<BView> target,
                      std::unique_ptr<BTab> tab) {
  if (tab == nullptr) {
    tab = std::make_unique<BTab>(std::move(target));
  } else {
    tab->SetView(std::move(target));
  }

  if (fContainerView->GetLayout()) {
    fContainerView->GetLayout()->add_view(CountTabs(), tab->_TakeView());
  }

  BTab* added = tab.get();
  fTabList.push_back(std::move(tab));
  added->fTabView = this;

  // When we haven't had a any tabs before, but are already attached to the
  // window, select this one.
  if (CountTabs() == 1 && Window() != nullptr) {
    Select(0);
  }
}

std::unique_ptr<BTab> BTabView::RemoveTab(int32 index) {
  if (index < 0 || index >= CountTabs()) {
    return nullptr;
  }

  std::unique_ptr<BTab> tab =
      std::move(fTabList[static_cast<std::size_t>(index)]);
  fTabList.erase(fTabList.begin() + index);

  tab->Deselect();
  tab->fTabView = nullptr;

  if (fContainerView->GetLayout() && tab->fView != nullptr &&
      tab->fOwnedView == nullptr) {
    tab->fOwnedView = fContainerView->GetLayout()->remove_view(tab->fView);
  }

  if (CountTabs() == 0) {
    fFocus = -1;
    // NewGUI: no selection either (Haiku kept it)
    fSelection = -1;
  } else if (index <= fSelection) {
    Select(fSelection - 1);
  }

  if (fFocus >= 0) {
    if (fFocus == CountTabs() - 1 || CountTabs() == 0) {
      SetFocusTab(fFocus, false);
    } else {
      SetFocusTab(fFocus, true);
    }
  }

  return tab;
}

BTab* BTabView::TabAt(int32 index) const {
  if (index < 0 || index >= CountTabs()) {
    return nullptr;
  }
  return fTabList[static_cast<std::size_t>(index)].get();
}

void BTabView::SetTabWidth(BButtonWidth width) {
  fTabWidthSetting = width;
  Invalidate();
}

BButtonWidth BTabView::TabWidth() const { return fTabWidthSetting; }

void BTabView::SetTabHeight(float height) {
  if (fTabHeightSet && fTabHeight == height) {
    return;
  }

  fTabHeight = height;
  fTabHeightSet = true;
  _LayoutContainerView(GetLayout() != nullptr);

  Invalidate();
}

float BTabView::TabHeight() const {
  // NewGUI: the look's height, a pixel count (18.13)
  if (!fTabHeightSet) {
    if (const std::optional<float> height = Look().control_height(
            look::ControlKind::tab_bar, text::TextSystem::get_default())) {
      return *height - 1;
    }
  }
  return fTabHeight;
}

void BTabView::SetBorder(BBorderStyle borderStyle) {
  if (fBorderStyle == borderStyle) {
    return;
  }

  fBorderStyle = borderStyle;

  _LayoutContainerView(Flags().Has(BViewFlag::SupportsLayout));
  Invalidate();
  // NewGUI: the tabs' views lie on the surface of a fancy border or not
  // (18.11)
  detail::InvalidateDescendants(*this);
}

BBorderStyle BTabView::Border() const { return fBorderStyle; }

void BTabView::SetTabSide(BTabSide tabSide) {
  if (fTabSide == tabSide) {
    return;
  }

  fTabSide = tabSide;
  _LayoutContainerView(Flags().Has(BViewFlag::SupportsLayout));
  Invalidate();
}

BTabSide BTabView::TabSide() const { return fTabSide; }

BView* BTabView::ContainerView() const { return fContainerView; }

int32 BTabView::CountTabs() const {
  return static_cast<int32>(fTabList.size());
}

BView* BTabView::ViewForTab(int32 tabIndex) const {
  BTab* tab = TabAt(tabIndex);
  if (tab != nullptr) {
    return tab->View();
  }

  return nullptr;
}

int32 BTabView::IndexOf(const BTab* tab) const {
  if (tab != nullptr) {
    int32 tabCount = CountTabs();
    for (int32 index = 0; index < tabCount; index++) {
      if (TabAt(index) == tab) {
        return index;
      }
    }
  }

  return -1;
}

// #pragma mark - private

void BTabView::_InitObject(bool layouted, BButtonWidth width) {
  fTabWidthSetting = width;
  fSelection = -1;
  fFocus = -1;
  fBorderStyle = BBorderStyle::Fancy;
  fTabSide = BTabSide::Top;

  SetViewUIColor(look::ColorRole::panel_background);

  const text::TextSystem& text = text::TextSystem::get_default();
  const text::FontHeight fh = detail::ViewText::Height(_OwnFont(), text);
  fTabHeight = std::ceil(fh.ascent + fh.descent + fh.leading +
                         (Look().default_label_spacing(text) * 1.3f));

  fContainerView = nullptr;
  _InitContainerView(layouted);
}

void BTabView::_InitContainerView(bool layouted) {
  bool needsLayout = false;
  bool createdContainer = false;
  std::unique_ptr<BView> container;
  if (layouted) {
    if (GetLayout() == nullptr) {
      SetLayout(
          std::make_unique<layout::GroupLayout>(BOrientation::Horizontal));
      needsLayout = true;
    }

    if (fContainerView == nullptr) {
      container =
          std::make_unique<BView>("view container", BViewFlag::WillDraw);
      container->SetLayout(std::make_unique<layout::CardLayout>());
      createdContainer = true;
    }
  } else if (fContainerView == nullptr) {
    container = std::make_unique<BView>(Bounds(), "view container", kFollowAll,
                                        BViewFlag::WillDraw);
    createdContainer = true;
  }

  if (createdContainer) {
    fContainerView = container.get();
  }

  if (needsLayout || createdContainer) {
    _LayoutContainerView(layouted);
  }

  if (createdContainer) {
    fContainerView->SetViewUIColor(look::ColorRole::panel_background);
    AddChild(std::move(container));
  }
}

gfx::Size BTabView::_TabsMinSize() const {
  // Haiku's size
  gfx::Size size{0.0f, TabHeight()};
  int32 count = std::min(2, CountTabs());
  for (int32 i = 0; i < count; i++) {
    BRect frame = ToBRect(TabFrame(i));
    size.w += frame.Width();
  }

  if (count < CountTabs()) {
    // TODO: Add size for yet to be implemented buttons that allow
    // "scrolling" the displayed tabs left/right.
  }

  return size;
}

std::optional<gfx::Color> BTabView::_ChildSurface(
    const BView& child, const look::Palette& palette) const {
  // NewGUI: the views of the tabs lie on the surface of the box the look
  // fills (18.11)
  if (fBorderStyle != BBorderStyle::Fancy || &child != fContainerView) {
    return std::nullopt;
  }
  return Look().group_background(palette);
}

// Where the first tab begins along the tab side: after the window spacing,
// as in Haiku, or, if the look centers the tabs (18.12), so that tabs
// \a length long lie in the middle of the side.
float BTabView::_TabsOffset(float length) const {
  if (!Look().tab_bar().centered) {
    return layout::LayoutUtils::compose_spacing(layout::use_window_spacing);
  }
  const gfx::Rect bounds = Bounds();
  const bool across = fTabSide == BTabSide::Top || fTabSide == BTabSide::Bottom;
  const float side = across ? bounds.width() : bounds.height();
  return std::max(0.0f, std::floor((side - length) / 2));
}

float BTabView::_BorderWidth() const {
  switch (fBorderStyle) {
    default:
    case BBorderStyle::Fancy:
      return 3.0f;
    case BBorderStyle::Plain:
      return 1.0f;
    case BBorderStyle::None:
      return 0.0f;
  }
}

void BTabView::_LayoutContainerView(bool layouted) {
  float borderWidth = _BorderWidth();
  if (layouted) {
    float topBorderOffset;
    switch (fBorderStyle) {
      default:
      case BBorderStyle::Fancy:
        topBorderOffset = 1.0f;
        break;
      case BBorderStyle::Plain:
        topBorderOffset = 0.0f;
        break;
      case BBorderStyle::None:
        topBorderOffset = -1.0f;
        break;
    }
    layout::GroupLayout* layout =
        dynamic_cast<layout::GroupLayout*>(GetLayout());
    if (layout != nullptr) {
      float inset = borderWidth + TabHeight() - topBorderOffset;
      switch (fTabSide) {
        case BTabSide::Top:
          layout->set_insets(borderWidth, inset, borderWidth, borderWidth);
          break;
        case BTabSide::Bottom:
          layout->set_insets(borderWidth, borderWidth, borderWidth, inset);
          break;
        case BTabSide::Left:
          layout->set_insets(inset, borderWidth, borderWidth, borderWidth);
          break;
        case BTabSide::Right:
          layout->set_insets(borderWidth, borderWidth, inset, borderWidth);
          break;
      }
    }
  } else {
    BRect bounds = ToBRect(Bounds());
    switch (fTabSide) {
      case BTabSide::Top:
        bounds.top += TabHeight();
        break;
      case BTabSide::Bottom:
        bounds.bottom -= TabHeight();
        break;
      case BTabSide::Left:
        bounds.left += TabHeight();
        break;
      case BTabSide::Right:
        bounds.right -= TabHeight();
        break;
    }
    bounds.InsetBy(borderWidth, borderWidth);

    fContainerView->MoveTo({bounds.left, bounds.top});
    // NewGUI: pixel counts
    fContainerView->ResizeTo(bounds.Width() + 1, bounds.Height() + 1);
  }
}

// #pragma mark - accessibility

void BTabView::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::tab_list;
  }
}

void BTabView::GetAccessibleItems(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  for (int32 i = 0; i < CountTabs(); i++) {
    const BTab* tab = TabAt(i);
    accessibility::AccessibleItem entry;
    entry.info.role = accessibility::AccessibleRole::tab;
    entry.info.name = tab->Label();
    if (i == Selection()) {
      entry.info.states |= accessibility::AccessibleState::selected;
    }
    if (!tab->IsEnabled()) {
      entry.info.states |= accessibility::AccessibleState::disabled;
    } else {
      entry.info.actions |= accessibility::AccessibleAction::click;
    }
    entry.frame = TabFrame(i);
    items->push_back(std::move(entry));
  }
}

std::expected<void, Error> BTabView::PerformAccessibleItemAction(
    int32 index, accessibility::AccessibleAction action, const BMessage& data) {
  const BTab* tab = TabAt(index);
  if (tab == nullptr) {
    return Failure(ErrorCode::NotFound, "no such tab");
  }
  if (action != accessibility::AccessibleAction::click) {
    return BView::PerformAccessibleItemAction(index, action, data);
  }
  if (!tab->IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the tab is disabled");
  }
  Select(index);
  return {};
}

}  // namespace ngui
