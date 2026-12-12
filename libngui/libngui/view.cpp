/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/view.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/property_info.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>

namespace ngui {

namespace {

// Haiku moves a centered side by half the change in whole pixels
// (int32 x / 2, rounding towards zero).
float Half(float delta) { return std::trunc(delta / 2); }

}  // namespace

BView::BView(gfx::Rect frame, std::string_view name, BResizingMode resizingMode,
             BViewFlags flags)
    : Handler(name),
      fFrame(frame),
      fResizingMode(resizingMode),
      fFlags(flags),
      fViewColor(gfx::Color{1, 1, 1, 1}) {}

BView::BView(std::string_view name, BViewFlags flags)
    : BView({0, 0, 0, 0}, name, kFollowLeftTop,
            flags | BViewFlag::SupportsLayout) {}

BView::~BView() {
  assert(fParent == nullptr &&
         "BView destroyed while in a parent; RemoveChild() it first");
  // The scroll bars no longer scroll it.
  if (fVerScroller != nullptr) {
    fVerScroller->set_target(static_cast<BView*>(nullptr));
  }
  if (fHorScroller != nullptr) {
    fHorScroller->set_target(static_cast<BView*>(nullptr));
  }
  // The layout goes first: its items refer to the children.
  _DropLayout();
  for (std::unique_ptr<BView>& child : fChildren) {
    child->fParent = nullptr;
  }
}

BView* BView::AddChild(std::unique_ptr<BView> child, BView* before) {
  BView* added = _AddChild(std::move(child), before);
  if (added != nullptr && fLayout) {
    (void)fLayout->add_view(added);
  }
  return added;
}

layout::LayoutItem* BView::AddChild(std::unique_ptr<layout::LayoutItem> child) {
  if (!fLayout) {
    return nullptr;
  }
  return fLayout->add_item(std::move(child));
}

BView* BView::_AddChild(std::unique_ptr<BView> child, BView* before) {
  if (child == nullptr) {
    return nullptr;
  }
  auto position = fChildren.end();
  if (before != nullptr) {
    position = std::find_if(fChildren.begin(), fChildren.end(),
                            [before](const std::unique_ptr<BView>& candidate) {
                              return candidate.get() == before;
                            });
    if (position == fChildren.end()) {
      return nullptr;
    }
  }
  BView* added = child.get();
  added->fParent = this;
  fChildren.insert(position, std::move(child));
  if (fWindow != nullptr) {
    added->_Attach(fWindow);
    _Damage(ConvertToParent(added->Frame()));
  }
  InvalidateLayout();
  return added;
}

std::unique_ptr<BView> BView::RemoveChild(BView* child) {
  const auto isChild = [child](const std::unique_ptr<BView>& candidate) {
    return candidate.get() == child;
  };
  if (std::find_if(fChildren.begin(), fChildren.end(), isChild) ==
      fChildren.end()) {
    return nullptr;
  }
  // As Haiku: detached while still a child, so that the hooks see the
  // tree whole; they may change the children, so it is looked up anew.
  if (fWindow != nullptr && child->fWindow != nullptr) {
    _Damage(ConvertToParent(child->Frame()));
    child->_Detach();
  }
  const auto found = std::find_if(fChildren.begin(), fChildren.end(), isChild);
  if (found == fChildren.end()) {
    return nullptr;
  }
  std::unique_ptr<BView> removed = std::move(*found);
  fChildren.erase(found);
  removed->fParent = nullptr;
  // Without a parent, the removal of its last item does not take the view
  // out once more (Layout::remove_item()).
  removed->_RemoveLayoutItemsFromLayout();
  InvalidateLayout();
  return removed;
}

std::unique_ptr<BView> BView::RemoveSelf() {
  return fParent != nullptr ? fParent->RemoveChild(this) : nullptr;
}

BView* BView::Parent() const { return fParent; }

std::int32_t BView::CountChildren() const {
  return static_cast<std::int32_t>(fChildren.size());
}

BView* BView::ChildAt(std::int32_t index) const {
  if (index < 0 || static_cast<std::size_t>(index) >= fChildren.size()) {
    return nullptr;
  }
  return fChildren[static_cast<std::size_t>(index)].get();
}

BView* BView::NextSibling() const {
  if (fParent == nullptr) {
    return nullptr;
  }
  const std::vector<std::unique_ptr<BView>>& siblings = fParent->fChildren;
  for (std::size_t i = 0; i + 1 < siblings.size(); i++) {
    if (siblings[i].get() == this) {
      return siblings[i + 1].get();
    }
  }
  return nullptr;
}

BView* BView::PreviousSibling() const {
  if (fParent == nullptr) {
    return nullptr;
  }
  const std::vector<std::unique_ptr<BView>>& siblings = fParent->fChildren;
  for (std::size_t i = 1; i < siblings.size(); i++) {
    if (siblings[i].get() == this) {
      return siblings[i - 1].get();
    }
  }
  return nullptr;
}

BView* BView::FindView(std::string_view name) const {
  if (this->name() == name) {
    return const_cast<BView*>(this);
  }
  for (const std::unique_ptr<BView>& child : fChildren) {
    if (BView* found = child->FindView(name)) {
      return found;
    }
  }
  return nullptr;
}

BWindow* BView::Window() const { return fWindow; }

gfx::Rect BView::Frame() const { return fFrame; }

gfx::Rect BView::Bounds() const {
  return {fScroll.x, fScroll.y, fScroll.x + fFrame.width(),
          fScroll.y + fFrame.height()};
}

void BView::MoveBy(float dx, float dy) {
  if (dx == 0 && dy == 0) {
    return;
  }
  _Damage(fFrame);
  fFrame = {fFrame.x0 + dx, fFrame.y0 + dy, fFrame.x1 + dx, fFrame.y1 + dy};
  _Damage(fFrame);
  // A popup's root moves its popup.
  if (_IsSurfaceRoot()) {
    fWindow->_RootFrameChanged(this);
  }
  if (fFlags.has(BViewFlag::FrameEvents)) {
    FrameMoved({fFrame.x0, fFrame.y0});
  }
}

void BView::MoveTo(gfx::Point where) {
  MoveBy(where.x - fFrame.x0, where.y - fFrame.y0);
}

void BView::ResizeBy(float dw, float dh) {
  if (dw == 0 && dh == 0) {
    return;
  }
  _Damage(fFrame);
  fFrame = {fFrame.x0, fFrame.y0, fFrame.x1 + dw, fFrame.y1 + dh};
  // the view bitmap follows its rule (Haiku's resize_frame())
  if (fViewBitmap != nullptr) {
    fBitmapDestination = _Followed(fBitmapDestination, fBitmapFollow, dw, dh);
  }
  // A popup's root resizes its popup.
  if (_IsSurfaceRoot()) {
    fWindow->_RootFrameChanged(this);
  }
  // The list covers the whole view; a new size needs a new one.
  Invalidate();
  // layout the children (Haiku's _ResizeBy(): a view that supports layout
  // is laid out, in a window only; the others follow their modes)
  if (fFlags.has(BViewFlag::SupportsLayout)) {
    if (fWindow != nullptr) {
      Relayout();
    }
  } else {
    // NewGUI: a copy, since the frame hooks may change the children;
    // each one still there follows once, those added meanwhile were
    // placed for the new size (finding 13 of the defect analysis of
    // 2026-12-06)
    std::vector<BView*> children;
    children.reserve(fChildren.size());
    for (const std::unique_ptr<BView>& child : fChildren) {
      children.push_back(child.get());
    }
    for (std::size_t i = 0; i < children.size(); i++) {
      BView* const child = children[i];
      const bool here =
          (i < fChildren.size() && fChildren[i].get() == child) ||
          std::ranges::any_of(fChildren,
                              [child](const std::unique_ptr<BView>& other) {
                                return other.get() == child;
                              });
      if (here) {
        child->_ParentResized(dw, dh);
      }
    }
  }
  if (fFlags.has(BViewFlag::FrameEvents)) {
    FrameResized(fFrame.width(), fFrame.height());
  }
}

void BView::ResizeTo(float width, float height) {
  ResizeBy(width - fFrame.width(), height - fFrame.height());
}

void BView::ScrollBy(float dx, float dy) {
  ScrollTo({fScroll.x + dx, fScroll.y + dy});
}

void BView::ScrollTo(gfx::Point where) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).

  // scrolling by fractional values is not supported
  where.x = std::round(where.x);
  where.y = std::round(where.y);

  // no reason to process this further if no scroll is intended.
  if (where.x == fScroll.x && where.y == fScroll.y) {
    return;
  }

  // make sure scrolling is within valid bounds
  if (fHorScroller) {
    float min, max;
    fHorScroller->get_range(&min, &max);

    if (where.x < min) {
      where.x = min;
    } else if (where.x > max) {
      where.x = max;
    }
  }
  if (fVerScroller) {
    float min, max;
    fVerScroller->get_range(&min, &max);

    if (where.y < min) {
      where.y = min;
    } else if (where.y > max) {
      where.y = max;
    }
  }

  float xDiff = where.x - fScroll.x;
  float yDiff = where.y - fScroll.y;
  if (xDiff == 0 && yDiff == 0) {
    return;
  }

  // NewGUI: the view is recorded anew instead of the app_server
  // scrolling its pixels (CopyBits).
  fScroll = where;
  Invalidate();

  // then set the new values of the scrollbars
  if (fHorScroller && xDiff != 0.0f) {
    fHorScroller->set_value(fScroll.x);
  }
  if (fVerScroller && yDiff != 0.0f) {
    fVerScroller->set_value(fScroll.y);
  }
}

widgets::ScrollBar* BView::ScrollBar(BOrientation direction) const {
  switch (direction) {
    case BOrientation::Vertical:
      return fVerScroller;

    case BOrientation::Horizontal:
      return fHorScroller;
  }

  return nullptr;
}

void BView::TargetedByScrollView(widgets::ScrollView* /* scrollView*/) {
  // hook method
}

namespace {

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69),
// sViewPropInfo without "Shelf" and with "Name" (specification 20.7); the
// indices are those of BView::message_received().
const std::vector<PropertyInfoEntry> kViewProperties = {
    {"Frame",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Its frame in its parent.",
     0,
     {TypeCode::rect}},
    {"Hidden",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Whether it is hidden.",
     0,
     {TypeCode::boolean}},
    {"Name",
     {msg_get_property},
     {direct_specifier},
     "Its name.",
     0,
     {TypeCode::string}},
    {"View",
     {msg_count_properties},
     {direct_specifier},
     "How many children it has.",
     0,
     {TypeCode::int32}},
    {"View",
     {},
     {index_specifier, reverse_index_specifier, name_specifier},
     "A child by index or a descendant by name; leads on to its properties.",
     0,
     {}},
};

}  // namespace

void BView::message_received(Message* message) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  if (message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    const std::int32_t match =
        specifier.has_value()
            ? PropertyInfo(kViewProperties)
                  .find_match(*message, specifier->index, specifier->form,
                              specifier->property)
            : -1;
    if (match >= 0 && match <= 3) {
      const bool get = message->what == msg_get_property;
      Message reply(msg_reply);
      std::expected<void, Error> result;
      if (match == 0 && get) {
        result = reply.add_rect("result", Frame());
      } else if (match == 0) {
        const auto frame = message->find_rect("data");
        if (frame.has_value()) {
          MoveTo({frame->x0, frame->y0});
          ResizeTo(frame->width(), frame->height());
        }
        result = frame.has_value() ? std::expected<void, Error>()
                                   : std::unexpected(frame.error());
      } else if (match == 1 && get) {
        result = reply.add_bool("result", IsHidden());
      } else if (match == 1) {
        const auto hide = message->find_bool("data");
        if (hide.has_value()) {
          if (*hide) {
            Hide();
          } else {
            Show();
          }
        }
        result = hide.has_value() ? std::expected<void, Error>()
                                  : std::unexpected(hide.error());
      } else if (match == 2) {
        result = reply.add_string("result", name());
      } else {
        result = reply.add_int32("result", CountChildren());
      }
      details::send_scripting_reply(*message, std::move(reply), result);
      return;
    }
  }

  // the application's colors changed: drawn anew in them (Haiku's view
  // takes its UI colors anew here)
  if (message->what == msg_colors_updated) {
    Invalidate();
    return;
  }
  // the look changed: the window lays out and draws anew already
  if (message->what == msg_look_changed) {
    return;
  }

  if (message->what == msg_mouse_idle) {
    std::shared_ptr<widgets::ToolTip> tip;
    if (GetToolTipAt(message->get_point("where", {0, 0}), &tip)) {
      ShowToolTip(tip);
    } else {
      Handler::message_received(message);
    }
    return;
  }

  if (message->what != msg_mouse_wheel_changed) {
    Handler::message_received(message);
    return;
  }

  widgets::ScrollBar* horizontal = ScrollBar(BOrientation::Horizontal);
  widgets::ScrollBar* vertical = ScrollBar(BOrientation::Vertical);
  if (horizontal == nullptr && vertical == nullptr) {
    // Pass the message to the next handler
    Handler::message_received(message);
    return;
  }

  float deltaX = 0.0f;
  float deltaY = 0.0f;

  if (horizontal != nullptr) {
    deltaX = message->get_float("be:wheel_delta_x", 0.0f);
  }

  if (vertical != nullptr) {
    deltaY = message->get_float("be:wheel_delta_y", 0.0f);
  }

  if (deltaX == 0.0f && deltaY == 0.0f) {
    return;
  }

  const auto modifiers = BModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  if (modifiers.has(BModifier::Control)) {
    std::swap(horizontal, vertical);
  }

  if (horizontal != nullptr && deltaX != 0.0f) {
    (void)ScrollWithMouseWheelDelta(horizontal, deltaX);
  }

  if (vertical != nullptr && deltaY != 0.0f) {
    (void)ScrollWithMouseWheelDelta(vertical, deltaY);
  }
}

bool BView::ScrollWithMouseWheelDelta(widgets::ScrollBar* scrollBar,
                                      float delta) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  if (scrollBar == nullptr || delta == 0.0f) {
    return false;
  }

  float smallStep;
  float largeStep;
  scrollBar->get_steps(&smallStep, &largeStep);

  // pressing the shift key scrolls faster (following the pseudo-standard set
  // by other desktop environments).
  // NewGUI: the modifiers of the current message instead of modifiers()
  const Message* current =
      Window() != nullptr ? Window()->current_message() : nullptr;
  const auto modifiers = BModifierFlags::from_raw(static_cast<std::uint32_t>(
      current != nullptr ? current->get_int32("modifiers", 0) : 0));
  if (modifiers.has(BModifier::Shift)) {
    delta *= largeStep;
  } else {
    delta *= smallStep * 3;
  }

  scrollBar->set_value(scrollBar->value() + delta);

  return true;
}

gfx::Point BView::ConvertToParent(gfx::Point point) const {
  return {point.x - fScroll.x + fFrame.x0, point.y - fScroll.y + fFrame.y0};
}

gfx::Point BView::ConvertFromParent(gfx::Point point) const {
  return {point.x - fFrame.x0 + fScroll.x, point.y - fFrame.y0 + fScroll.y};
}

gfx::Rect BView::ConvertToParent(const gfx::Rect& rect) const {
  const gfx::Point a = ConvertToParent(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = ConvertToParent(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Rect BView::ConvertFromParent(const gfx::Rect& rect) const {
  const gfx::Point a = ConvertFromParent(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = ConvertFromParent(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Point BView::ConvertToWindow(gfx::Point point) const {
  // Up to the root view of its surface: the window's content area, whose
  // root is at (0, 0), or a popup, whose root's frame is on the screen.
  for (const BView* view = this; view != nullptr; view = view->fParent) {
    point = view->ConvertToParent(point);
    if (view->_IsSurfaceRoot()) {
      point = {point.x - view->fFrame.x0, point.y - view->fFrame.y0};
    }
  }
  return point;
}

gfx::Point BView::ConvertFromWindow(gfx::Point point) const {
  if (fParent != nullptr) {
    point = fParent->ConvertFromWindow(point);
  } else if (_IsSurfaceRoot()) {
    point = {point.x + fFrame.x0, point.y + fFrame.y0};
  }
  return ConvertFromParent(point);
}

gfx::Rect BView::ConvertToWindow(const gfx::Rect& rect) const {
  const gfx::Point a = ConvertToWindow(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = ConvertToWindow(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Point BView::ConvertToScreen(gfx::Point point) const {
  const gfx::Point inWindow = ConvertToWindow(point);
  if (fWindow == nullptr) {
    return inWindow;
  }
  const gfx::Point origin = fWindow->_SurfaceOrigin(_Root());
  return {inWindow.x + origin.x, inWindow.y + origin.y};
}

gfx::Point BView::ConvertFromScreen(gfx::Point point) const {
  if (fWindow != nullptr) {
    const gfx::Point origin = fWindow->_SurfaceOrigin(_Root());
    point = {point.x - origin.x, point.y - origin.y};
  }
  return ConvertFromWindow(point);
}

BResizingMode BView::ResizingMode() const { return fResizingMode; }

void BView::SetResizingMode(BResizingMode mode) { fResizingMode = mode; }

BViewFlags BView::Flags() const { return fFlags; }

void BView::SetFlags(BViewFlags flags) {
  if (flags.has(BViewFlag::WillDraw) != fFlags.has(BViewFlag::WillDraw) ||
      flags.has(BViewFlag::DrawOnChildren) !=
          fFlags.has(BViewFlag::DrawOnChildren)) {
    Invalidate();
  }
  const bool pulse =
      flags.has(BViewFlag::PulseNeeded) && !fFlags.has(BViewFlag::PulseNeeded);
  fFlags = flags;
  // as Haiku's: the window's pulse starts for it
  if (pulse && fWindow != nullptr) {
    fWindow->_NeedPulse();
  }
}

void BView::_ParentResized(float dw, float dh) {
  // As Haiku's BView::_ParentResizedBy(): each side follows its rule.
  const gfx::Rect frame = _Followed(fFrame, fResizingMode, dw, dh);
  MoveTo({frame.x0, frame.y0});
  ResizeTo(frame.width(), frame.height());
}

gfx::Rect BView::_Followed(gfx::Rect frame, BResizingMode mode, float dw,
                           float dh) {
  switch (mode.horizontal) {
    case BHorizontalFollow::Left:
      break;
    case BHorizontalFollow::Right:
      frame.x0 += dw;
      frame.x1 += dw;
      break;
    case BHorizontalFollow::LeftRight:
      frame.x1 += dw;
      break;
    case BHorizontalFollow::Center:
      frame.x0 += Half(dw);
      frame.x1 += Half(dw);
      break;
  }
  switch (mode.vertical) {
    case BVerticalFollow::Top:
      break;
    case BVerticalFollow::Bottom:
      frame.y0 += dh;
      frame.y1 += dh;
      break;
    case BVerticalFollow::TopBottom:
      frame.y1 += dh;
      break;
    case BVerticalFollow::Center:
      frame.y0 += Half(dh);
      frame.y1 += Half(dh);
      break;
  }
  return frame;
}

void BView::Show() {
  if (fHideLevel > 0) {
    fHideLevel--;
    _Damage(fFrame);
    if (fHideLevel == 0) {
      _InvalidateParentLayout();
    }
  }
}

void BView::Hide() {
  fHideLevel++;
  _Damage(fFrame);
  if (fHideLevel == 1) {
    _InvalidateParentLayout();
  }
}

bool BView::IsHidden() const {
  for (const BView* view = this; view != nullptr; view = view->fParent) {
    if (view->fHideLevel > 0) {
      return true;
    }
  }
  return false;
}

bool BView::IsPrinting() const {
  return fWindow != nullptr && fWindow->fPrinting;
}

void BView::Draw(look::DrawContext&) {}

void BView::DrawAfterChildren(look::DrawContext&) {}

void BView::Invalidate() {
  fList.reset();
  fListAfterChildren.reset();
  _Damage(fFrame);
}

void BView::_Damage(const gfx::Rect& rect) {
  // \a rect is in the parent's coordinates; the window collects the
  // areas of the next frame in those of the view's surface.
  if (fWindow == nullptr) {
    return;
  }
  if (fParent != nullptr) {
    fWindow->_AddDirty(_Root(), fParent->ConvertToWindow(rect));
  } else {
    // the root: its frame is the surface, from its origin
    fWindow->_AddDirty(this, {rect.x0 - fFrame.x0, rect.y0 - fFrame.y0,
                              rect.x1 - fFrame.x0, rect.y1 - fFrame.y0});
  }
}

const BView* BView::_Root() const {
  const BView* view = this;
  while (view->fParent != nullptr) {
    view = view->fParent;
  }
  return view;
}

bool BView::_IsSurfaceRoot() const {
  // The root of the window's content area or of one of its popups.
  return fParent == nullptr && fWindow != nullptr;
}

bool BView::IsValid() const { return fList != nullptr; }

// The font of \a role (be_plain_font, be_bold_font, be_fixed_font).
static text::Font RoleFont(text::FontRole role) {
  switch (role) {
    case text::FontRole::bold:
      return text::Font::bold();
    case text::FontRole::fixed:
      return text::Font::fixed();
    default:
      return text::Font::plain();
  }
}

void BView::SetFont(const text::Font& font, text::FontModeFlags mode) {
  // Haiku's SetFont(): the parts \a mode names; NewGUI's fonts have the
  // family and style, the face, the size, the spacing and false bold
  text::Font changed = fFont.value_or(RoleFont(fFontRole));
  if (mode.has(text::FontMode::family_and_style)) {
    std::string family;
    std::string style;
    font.get_family_and_style(&family, &style);
    (void)changed.set_family_and_style(family, style);
  }
  if (mode.has(text::FontMode::face)) {
    changed.set_face(font.face());
  }
  if (mode.has(text::FontMode::size)) {
    changed.set_size(font.size());
  }
  if (mode.has(text::FontMode::spacing)) {
    changed.set_spacing(font.spacing());
  }
  if (mode.has(text::FontMode::false_bold_width)) {
    changed.set_false_bold_width(font.false_bold_width());
  }
  if (fFont.has_value() && *fFont == changed) {
    return;
  }
  fFont = std::move(changed);
  // the text's size changes the view's (Haiku relayouts on the next
  // frame too); a view whose sizes were never asked for through the
  // layout drops what it measured all the same
  if (fMinMaxValid) {
    InvalidateLayout();
  } else {
    LayoutInvalidated(false);
  }
  Invalidate();
}

const text::Font* BView::_OwnFont() const {
  return fFont.has_value() ? &*fFont : nullptr;
}

void BView::_SetFontRole(text::FontRole role) { fFontRole = role; }

text::FontRole BView::_FontRole() const { return fFontRole; }

void BView::GetFont(text::Font* font) const {
  if (font != nullptr) {
    *font = fFont.value_or(RoleFont(fFontRole));
  }
}

void BView::SetFontSize(float size) {
  text::Font font;
  font.set_size(size);
  SetFont(font, text::FontMode::size);
}

void BView::GetFontHeight(text::FontHeight* height) const {
  if (height == nullptr) {
    return;
  }
  // without a font of its own the plain role, as the look measures
  const text::TextSystem& text = text::TextSystem::get_default();
  *height =
      fFont.has_value() ? text.height(fFont->spec()) : text.height(fFontRole);
}

float BView::StringWidth(std::string_view string) const {
  const text::TextSystem& text = text::TextSystem::get_default();
  return fFont.has_value() ? text.string_width(string, fFont->spec())
                           : text.string_width(string, fFontRole);
}

void BView::SetViewColor(std::optional<gfx::Color> color) {
  if (color != fViewColor || fViewUIColor.has_value()) {
    Invalidate();
  }
  fViewColor = color;
  fViewUIColor.reset();
  fColorsSet = true;
}

std::optional<gfx::Color> BView::ViewColor() const {
  if (fViewUIColor.has_value()) {
    // in the colors of the frame being drawn, on the surface of its group
    return look::tint_color(_Palette().get(*fViewUIColor), fViewUITint);
  }
  return fViewColor;
}

void BView::SetViewUIColor(look::ColorRole which, float tint) {
  if (fViewUIColor != which || fViewUITint != tint) {
    Invalidate();
  }
  fViewUIColor = which;
  fViewUITint = tint;
  fViewColor.reset();
  fColorsSet = true;
}

std::optional<look::ColorRole> BView::ViewUIColor(float* tint) const {
  if (tint != nullptr) {
    *tint = fViewUITint;
  }
  return fViewUIColor;
}

void BView::AdoptParentColors() { AdoptViewColors(Parent()); }

void BView::AdoptViewColors(const BView* view) {
  if (view == nullptr) {
    return;
  }
  float tint = look::no_tint;
  if (const std::optional<look::ColorRole> which = view->ViewUIColor(&tint)) {
    SetViewUIColor(*which, tint);
  } else {
    SetViewColor(view->ViewColor());
  }
}

bool BView::HasDefaultColors() const { return !fColorsSet; }

bool BView::HasSystemColors() const {
  return fViewUIColor == look::ColorRole::panel_background &&
         fViewUITint == look::no_tint;
}

gfx::Point BView::LeftTop() const {
  const gfx::Rect bounds = Bounds();
  return {bounds.x0, bounds.y0};
}

void BView::SetViewBitmap(const gfx::Bitmap& bitmap, gfx::Rect source,
                          gfx::Rect destination, BResizingMode follow,
                          BViewBitmapTiling tiling) {
  fViewBitmap = std::make_shared<const gfx::Bitmap>(bitmap);
  fBitmapSource = source;
  fBitmapDestination = destination;
  fBitmapFollow = follow;
  fBitmapTiling = tiling;
  Invalidate();
}

void BView::SetViewBitmap(const gfx::Bitmap& bitmap, BResizingMode follow,
                          BViewBitmapTiling tiling) {
  const gfx::Rect bounds = bitmap.bounds();
  const gfx::Rect at = Bounds();
  SetViewBitmap(bitmap, bounds,
                {at.x0, at.y0, at.x0 + bounds.width(), at.y0 + bounds.height()},
                follow, tiling);
}

void BView::ClearViewBitmap() {
  if (fViewBitmap == nullptr) {
    return;
  }
  fViewBitmap.reset();
  Invalidate();
}

void BView::_DrawViewBitmap(gfx::Canvas& canvas) const {
  // Haiku's app_server (View::Draw()): the destination moved to the
  // view's left or top edge, then repeated across it
  gfx::Rect tile = fBitmapDestination;
  const float width = tile.width();
  const float height = tile.height();
  if (fViewBitmap == nullptr || width <= 0 || height <= 0 ||
      fBitmapSource.width() <= 0 || fBitmapSource.height() <= 0) {
    return;
  }
  const gfx::Rect bounds = Bounds();
  const bool acrossX = fBitmapTiling == BViewBitmapTiling::Horizontal ||
                       fBitmapTiling == BViewBitmapTiling::Both;
  const bool acrossY = fBitmapTiling == BViewBitmapTiling::Vertical ||
                       fBitmapTiling == BViewBitmapTiling::Both;
  // the first tile at the left or top edge: tile.x0 <= bounds.x0 < tile.x1
  if (acrossX) {
    const float steps = std::floor((bounds.x0 - tile.x0) / width);
    tile = {tile.x0 + steps * width, tile.y0, tile.x1 + steps * width, tile.y1};
  }
  if (acrossY) {
    const float steps = std::floor((bounds.y0 - tile.y0) / height);
    tile = {tile.x0, tile.y0 + steps * height, tile.x1,
            tile.y1 + steps * height};
  }
  constexpr int kMaxTiles = 65536;
  int tiles = 0;
  canvas.save();
  canvas.clip_rect(bounds);
  for (float y = tile.y0; tiles < kMaxTiles; y += height) {
    for (float x = tile.x0; tiles < kMaxTiles; x += width) {
      canvas.draw_image(fViewBitmap->image(), fBitmapSource,
                        {x, y, x + width, y + height});
      tiles++;
      if (!acrossX || x + width >= bounds.x1) {
        break;
      }
    }
    if (!acrossY || y + height >= bounds.y1) {
      break;
    }
  }
  canvas.restore();
}

gfx::DisplayListRef BView::_RecordOwn(const DrawEnvironment& environment) {
  gfx::Canvas canvas(Bounds());
  if (fViewUIColor.has_value()) {
    canvas.fill_rect(
        Bounds(),
        gfx::Paint{.color = look::tint_color(
                       environment.palette.get(*fViewUIColor), fViewUITint)});
  } else if (fViewColor.has_value()) {
    canvas.fill_rect(Bounds(), gfx::Paint{.color = *fViewColor});
  }
  // Haiku's view bitmap: over the background, under Draw()
  _DrawViewBitmap(canvas);
  if (fFlags.has(BViewFlag::WillDraw)) {
    look::DrawContext context{canvas,
                              environment.caps,
                              environment.palette,
                              environment.text,
                              environment.scale,
                              fFont.has_value() ? &*fFont : nullptr,
                              environment.materials};
    Draw(context);
  }
  return canvas.finish();
}

std::optional<gfx::Color> BView::_ChildSurface(
    const BView& /* child*/, const look::Palette& /* palette*/) const {
  return std::nullopt;
}

look::Palette BView::_Palette() const {
  if (fParent == nullptr) {
    return Window() != nullptr ? Window()->_FramePalette()
                               : look::Palette::current();
  }
  look::Palette palette = fParent->_Palette();
  if (const std::optional<gfx::Color> surface =
          fParent->_ChildSurface(*this, palette)) {
    palette.set(look::ColorRole::panel_background, *surface);
  }
  return palette;
}

gfx::DisplayListRef BView::_RecordChildrenOver(
    const DrawEnvironment& environment) {
  gfx::Canvas canvas(Bounds());
  look::DrawContext context{canvas,
                            environment.caps,
                            environment.palette,
                            environment.text,
                            environment.scale,
                            fFont.has_value() ? &*fFont : nullptr,
                            environment.materials};
  DrawAfterChildren(context);
  return canvas.finish();
}

std::expected<gfx::Bitmap, Error> BView::Snapshot(
    const BSnapshotOptions& options) {
  if (Window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return Window()->_Snapshot(options, this);
}

std::expected<gfx::DisplayListRef, Error> BView::Record(
    const BSnapshotOptions& options) {
  if (Window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return Window()->_RecordForExport(options, this);
}

void BView::DragMessage(const Message& message, gfx::Rect dragRect,
                        Handler* replyTo) {
  BWindow* window = Window();
  if (window == nullptr) {
    return;
  }
  // NewGUI: the part of the view itself under the mouse, at scale 1
  std::unique_ptr<gfx::Bitmap> image;
  BSnapshotOptions options;
  options.area = dragRect;
  options.scale = 1;
  if (auto shot = Snapshot(options); shot.has_value()) {
    image = std::make_unique<gfx::Bitmap>(std::move(*shot));
  }
  const gfx::Point corner = ConvertToScreen({dragRect.x0, dragRect.y0});
  const gfx::Point mouse = window->fLastMouse.value_or(corner);
  DragMessage(message, std::move(image),
              {mouse.x - corner.x, mouse.y - corner.y}, replyTo);
}

void BView::DragMessage(const Message& message,
                        std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                        Handler* replyTo) {
  BWindow* window = Window();
  if (window == nullptr) {
    return;
  }
  Handler* replies = replyTo != nullptr ? replyTo : this;
  window->_StartDrag(message, std::move(image), offset,
                     Messenger(replies, window));
}

gfx::DisplayListRef BView::RecordTree(const DrawEnvironment& environment) {
  if (fList == nullptr) {
    fList = _RecordOwn(environment);
  }
  if (fChildren.empty() && !fFlags.has(BViewFlag::DrawOnChildren)) {
    return fList;
  }

  // Put together for every frame; only references are copied (11.4).
  const gfx::Rect bounds = Bounds();
  gfx::Canvas canvas(bounds);
  canvas.draw_list(fList, {0, 0});
  for (const std::unique_ptr<BView>& child : fChildren) {
    if (child->fHideLevel > 0) {
      continue;
    }
    const gfx::Rect frame = child->Frame();
    const gfx::Rect childBounds = child->Bounds();
    // a group's child on its surface (18.11)
    gfx::DisplayListRef list;
    if (const std::optional<gfx::Color> surface =
            _ChildSurface(*child, environment.palette)) {
      look::Palette inside = environment.palette;
      inside.set(look::ColorRole::panel_background, *surface);
      list = child->RecordTree({environment.caps, inside, environment.text,
                                environment.scale, environment.materials});
    } else {
      list = child->RecordTree(environment);
    }
    canvas.save();
    canvas.clip_rect(frame);
    canvas.draw_list(list,
                     {frame.x0 - childBounds.x0, frame.y0 - childBounds.y0});
    canvas.restore();
  }
  if (fFlags.has(BViewFlag::DrawOnChildren)) {
    if (fListAfterChildren == nullptr) {
      fListAfterChildren = _RecordChildrenOver(environment);
    }
    canvas.draw_list(fListAfterChildren, {0, 0});
  }
  return canvas.finish();
}

void BView::MakeFocus(bool focus) {
  // As Haiku's BView::MakeFocus().
  if (fWindow == nullptr) {
    return;
  }

  BView* focusView = fWindow->CurrentFocus();
  if (focus) {
    // Unfocus a previous focus view
    if (focusView != nullptr && focusView != this) {
      focusView->MakeFocus(false);
    }

    // if we want to make this view the current focus view
    fWindow->_SetFocus(this);
  } else {
    // we want to unfocus this view, but only if it actually has focus
    if (focusView == this) {
      fWindow->_SetFocus(nullptr);
    }
  }
}

const look::ControlLook& BView::Look() const {
  if (fWindow != nullptr) {
    return fWindow->Look();
  }

  // Outside a window the reference stays valid until the next call on this
  // thread, even if the current look is replaced meanwhile.
  thread_local std::shared_ptr<const look::ControlLook> current;
  current = look::LookRegistry::default_look();
  return *current;
}

bool BView::IsFocus() const {
  return fWindow != nullptr && fWindow->CurrentFocus() == this;
}

void BView::SetMouseEventMask(BEventMaskFlags mask) {
  if (fWindow == nullptr) {
    return;
  }
  if (mask.has(BEventMask::Pointer)) {
    fWindow->_SetMouseCapture(this);
  }
  if (mask.has(BEventMask::Keyboard)) {
    fWindow->_SetKeyCapture(this);
  }
}

void BView::SetEventMask(BEventMaskFlags mask) {
  fEventMask = mask;
  if (fWindow != nullptr) {
    fWindow->_SetEventMask(this, mask);
  }
}

BEventMaskFlags BView::EventMask() const { return fEventMask; }

void BView::GetMouse(gfx::Point* location, std::uint32_t* buttons) const {
  gfx::Point where = {0, 0};
  std::uint32_t pressed = 0;
  if (fWindow != nullptr) {
    if (fWindow->fLastMouse.has_value()) {
      where = ConvertFromScreen(*fWindow->fLastMouse);
    }
    pressed = fWindow->fButtons;
  }
  if (location != nullptr) {
    *location = where;
  }
  if (buttons != nullptr) {
    *buttons = pressed;
  }
}

void BView::DelayedInvalidate(Clock::Time delay) {
  if (fWindow == nullptr) {
    return;
  }
  // the window takes it before the view's message_received(), as Haiku's
  // app_server does it
  (void)MessageRunner::start_sending(
      Messenger(this), Message(detail::kDelayedInvalidate), delay, 1);
}

void BView::BeginRectTracking(gfx::Rect startRect, BRectTracking style) {
  if (fWindow != nullptr) {
    fWindow->_BeginRectTracking(ConvertToWindow(startRect), style);
  }
}

void BView::EndRectTracking() {
  if (fWindow != nullptr) {
    fWindow->_EndRectTracking();
  }
}

void BView::AttachedToWindow() {}

void BView::AllAttached() {}

void BView::DetachedFromWindow() {}

void BView::AllDetached() {}

void BView::MouseDown(gfx::Point) {}

void BView::MouseUp(gfx::Point) {}

void BView::MouseMoved(gfx::Point, BMouseTransit, const Message*) {}

void BView::KeyDown(std::string_view) {
  // As Haiku's: a view that does not use the key lets Tab move the focus.
  if (fWindow != nullptr) {
    fWindow->_KeyboardNavigation();
  }
}

void BView::KeyUp(std::string_view) {}

bool BView::ContextMenuRequested(gfx::Point) { return false; }

void BView::WindowActivated(bool) {}

void BView::Pulse() {}

void BView::FrameMoved(gfx::Point) {}

void BView::FrameResized(float, float) {}

void BView::_Attach(BWindow* window) {
  // As Haiku: AttachedToWindow() before the children, AllAttached()
  // after them.
  fWindow = window;
  window->add_handler(this);
  // As in Haiku, the next handler of a view is its parent.
  if (fParent != nullptr) {
    set_next_handler(fParent);
  }
  AttachedToWindow();
  if (fFlags.has(BViewFlag::PulseNeeded)) {
    window->_NeedPulse();
  }
  if (!fEventMask.is_empty()) {
    window->_SetEventMask(this, fEventMask);
  }
  // Children added in AttachedToWindow() are attached already (Haiku's
  // fAttached); by index, since a hook may add more.
  for (std::size_t i = 0; i < fChildren.size(); i++) {
    BView* child = fChildren[i].get();
    if (child->fWindow == nullptr) {
      child->_Attach(window);
    }
  }
  AllAttached();
}

void BView::_Detach() {
  DetachedFromWindow();
  // by index, since a hook may change the children; one removed in a hook
  // is detached already. NewGUI: a hook that removes an earlier sibling
  // moves the rest forward; the walk then starts over, past the children
  // detached already (finding 12 of the defect analysis of 2026-12-06).
  std::size_t i = 0;
  while (i < fChildren.size()) {
    BView* child = fChildren[i].get();
    if (child->fWindow == nullptr) {
      i++;
      continue;
    }
    child->_Detach();
    if (i < fChildren.size() && fChildren[i].get() == child) {
      i++;
    } else {
      i = 0;
    }
  }
  AllDetached();
  fWindow->_ViewDetached(this);
  fWindow->remove_handler(this);
  fWindow = nullptr;
}

// #pragma mark - Cursor

void BView::SetViewCursor(const Cursor& cursor) {
  if (!cursor.init_check().has_value()) {
    return;
  }
  if (fCursor != nullptr && *fCursor == cursor) {
    return;
  }
  fCursor = std::make_unique<Cursor>(cursor);
  // shown at once if the mouse is over this view (Haiku's
  // AS_SET_VIEW_CURSOR)
  if (fWindow != nullptr) {
    fWindow->_ViewCursorChanged(this);
  }
}

void BView::ClearViewCursor() {
  if (fCursor == nullptr) {
    return;
  }
  fCursor.reset();
  if (fWindow != nullptr) {
    fWindow->_ViewCursorChanged(this);
  }
}

const Cursor* BView::ViewCursor() const { return fCursor.get(); }

// #pragma mark - Tooltips
//
// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).

void BView::SetToolTip(std::string_view text) {
  if (text.empty()) {
    SetToolTip(std::shared_ptr<widgets::ToolTip>());
    return;
  }

  if (auto* textTip = dynamic_cast<widgets::TextToolTip*>(fToolTip.get())) {
    textTip->set_text(text);
  } else {
    SetToolTip(std::make_shared<widgets::TextToolTip>(text));
  }
}

void BView::SetToolTip(std::shared_ptr<widgets::ToolTip> tip) {
  if (fToolTip == tip) {
    return;
  } else if (tip == nullptr) {
    HideToolTip();
  }

  fToolTip = std::move(tip);
}

std::shared_ptr<widgets::ToolTip> BView::ToolTip() const { return fToolTip; }

void BView::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  if (info == nullptr) {
    return;
  }
  info->name = fAccessibleName;
  info->description = fAccessibleDescription;
  info->live = fLiveRegion;
  if (info->description.empty()) {
    if (const auto* tip =
            dynamic_cast<const widgets::TextToolTip*>(fToolTip.get())) {
      info->description = tip->text();
    }
  }
  if (Flags().has(BViewFlag::Navigable)) {
    info->states |= accessibility::AccessibleState::focusable;
    info->actions |= accessibility::AccessibleAction::focus;
  }
}

std::expected<void, Error> BView::PerformAccessibleAction(
    accessibility::AccessibleAction action, const Message& /* data*/) {
  if (action == accessibility::AccessibleAction::focus &&
      Flags().has(BViewFlag::Navigable)) {
    MakeFocus(true);
    return {};
  }
  return failure(ErrorCode::not_supported,
                 "the view does not take this action");
}

void BView::GetAccessibleItems(
    std::vector<accessibility::AccessibleItem>* /* items*/) const {}

std::expected<void, Error> BView::PerformAccessibleItemAction(
    std::int32_t /* index*/, accessibility::AccessibleAction /* action*/,
    const Message& /* data*/) {
  return failure(ErrorCode::not_supported, "the view has no items");
}

void BView::SetLiveRegion(accessibility::AccessibleLive live) {
  fLiveRegion = live;
}

accessibility::AccessibleLive BView::LiveRegion() const { return fLiveRegion; }

void BView::SetAccessibleName(std::string_view name) { fAccessibleName = name; }

const std::string& BView::AccessibleName() const { return fAccessibleName; }

void BView::SetAccessibleDescription(std::string_view description) {
  fAccessibleDescription = description;
}

const std::string& BView::AccessibleDescription() const {
  return fAccessibleDescription;
}

void BView::SetInputPrivate(bool isPrivate) { fInputPrivate = isPrivate; }

bool BView::IsInputPrivate() const { return fInputPrivate; }

void BView::ShowToolTip(std::shared_ptr<widgets::ToolTip> tip) {
  if (tip == nullptr || fWindow == nullptr) {
    return;
  }

  // NewGUI: where the window saw the mouse last (Haiku's GetMouse())
  const gfx::Point where =
      fWindow->fLastMouse.value_or(ConvertToScreen(gfx::Point{0, 0}));
  widgets::ToolTipManager::manager()->show_tip(std::move(tip), where, this);
}

void BView::HideToolTip() {
  // NewGUI: only the tip shown for this view, also one of GetToolTipAt()
  // (Haiku: "TODO: Only hide if ours is the tooltip that's showing!")
  if (fWindow != nullptr && fWindow->fToolTip != nullptr &&
      fWindow->fToolTip->owner() == this) {
    fWindow->fToolTip->hide();
  }
}

bool BView::GetToolTipAt(gfx::Point /* point*/,
                         std::shared_ptr<widgets::ToolTip>* tip) {
  *tip = fToolTip;
  return fToolTip != nullptr;
}

// #pragma mark - Layout Functions
//
// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69), the
// layout part. NewGUI: the view owns its layout (unique_ptr); the layout
// data are members instead of a BView::LayoutData; a top-level view tells
// its window to lay out before the next frame instead of posting
// B_LAYOUT_WINDOW.

layout::Layout* BView::SetLayout(std::unique_ptr<layout::Layout> layout) {
  fFlags |= BViewFlag::SupportsLayout;

  // unset and delete the old layout
  _DropLayout();

  fLayout = std::move(layout);

  if (fLayout) {
    fLayout->set_owner(this);

    // add all children
    for (const std::unique_ptr<BView>& child : fChildren) {
      (void)fLayout->add_view(child.get());
    }
  }

  InvalidateLayout();
  return fLayout.get();
}

layout::Layout* BView::GetLayout() const { return fLayout.get(); }

gfx::Size BView::MinSize() {
  // TODO: make sure this works correctly when some methods are overridden
  float width;
  float height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(
      fMinSize, (fLayout ? fLayout->min_size() : gfx::Size{width, height}));
}

gfx::Size BView::MaxSize() {
  return layout::LayoutUtils::compose_size(
      fMaxSize,
      (fLayout ? fLayout->max_size()
               : gfx::Size{layout::size_unlimited, layout::size_unlimited}));
}

gfx::Size BView::PreferredSize() {
  // TODO: make sure this works correctly when some methods are overridden
  float width;
  float height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(
      fPreferredSize,
      (fLayout ? fLayout->preferred_size() : gfx::Size{width, height}));
}

BAlignment BView::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      fAlignment, (fLayout ? fLayout->alignment()
                           : BAlignment{BHorizontalAlignment::Center,
                                        BVerticalAlignment::Middle}));
}

void BView::GetPreferredSize(float* width, float* height) {
  if (width != nullptr) {
    *width = Bounds().width();
  }
  if (height != nullptr) {
    *height = Bounds().height();
  }
}

void BView::ResizeToPreferred() {
  float width;
  float height;
  GetPreferredSize(&width, &height);

  ResizeTo(width, height);
}

void BView::SetExplicitMinSize(gfx::Size size) {
  fMinSize = size;
  InvalidateLayout();
}

void BView::SetExplicitMaxSize(gfx::Size size) {
  fMaxSize = size;
  InvalidateLayout();
}

void BView::SetExplicitPreferredSize(gfx::Size size) {
  fPreferredSize = size;
  InvalidateLayout();
}

void BView::SetExplicitSize(gfx::Size size) {
  fMinSize = size;
  fMaxSize = size;
  fPreferredSize = size;
  InvalidateLayout();
}

void BView::SetExplicitAlignment(BAlignment alignment) {
  fAlignment = alignment;
  InvalidateLayout();
}

gfx::Size BView::ExplicitMinSize() const { return fMinSize; }

gfx::Size BView::ExplicitMaxSize() const { return fMaxSize; }

gfx::Size BView::ExplicitPreferredSize() const { return fPreferredSize; }

BAlignment BView::ExplicitAlignment() const { return fAlignment; }

bool BView::HasHeightForWidth() {
  return fLayout ? fLayout->has_height_for_width() : false;
}

void BView::GetHeightForWidth(float width, float* min, float* max,
                              float* preferred) {
  if (fLayout) {
    fLayout->get_height_for_width(width, min, max, preferred);
  }
}

void BView::InvalidateLayout(bool descendants) {
  if (!fMinMaxValid || fLayoutInProgress || fLayoutInvalidationDisabled > 0) {
    return;
  }

  fLayoutValid = false;
  fMinMaxValid = false;
  LayoutInvalidated(descendants);

  if (descendants) {
    for (const std::unique_ptr<BView>& child : fChildren) {
      child->InvalidateLayout(descendants);
    }
  }

  if (fLayout) {
    fLayout->invalidate_layout(descendants);
  } else {
    _InvalidateParentLayout();
  }

  if (fParent == nullptr && fWindow != nullptr) {
    fWindow->_LayoutInvalidated();
  }
}

void BView::EnableLayoutInvalidation() {
  if (fLayoutInvalidationDisabled > 0) {
    fLayoutInvalidationDisabled--;
  }
}

void BView::DisableLayoutInvalidation() { fLayoutInvalidationDisabled++; }

bool BView::IsLayoutInvalidationDisabled() const {
  return fLayoutInvalidationDisabled > 0;
}

bool BView::IsLayoutValid() const { return fLayoutValid; }

void BView::ResetLayoutInvalidation() { fMinMaxValid = true; }

layout::LayoutContext* BView::LayoutContext() const { return fLayoutContext; }

void BView::Layout(bool force) {
  layout::LayoutContext context;
  _Layout(force, &context);
}

void BView::Relayout() {
  if (fLayoutValid && !fLayoutInProgress) {
    fNeedsRelayout = true;
    if (fLayout) {
      fLayout->require_layout();
    }

    // Layout() is recursive, that is if the parent view is currently laid
    // out, we don't call layout() on this view, but wait for the parent's
    // Layout() to do that for us.
    if (!fParent || !fParent->fLayoutInProgress) {
      Layout(false);
    }
  }
}

void BView::LayoutInvalidated(bool /* descendants*/) {
  // hook method
}

void BView::DoLayout() {
  if (fLayout) {
    fLayout->layout_within_context(false, LayoutContext());
  }
}

void BView::LayoutChanged() {
  // hook method
}

void BView::_Layout(bool force, layout::LayoutContext* context) {
  if (fNeedsRelayout || !fLayoutValid || force) {
    fLayoutValid = false;

    if (fLayoutInProgress) {
      return;
    }

    layout::LayoutContext* oldContext = fLayoutContext;
    fLayoutContext = context;

    fLayoutInProgress = true;
    DoLayout();
    fLayoutInProgress = false;

    fLayoutValid = true;
    fMinMaxValid = true;
    fNeedsRelayout = false;

    // layout children
    for (const std::unique_ptr<BView>& child : fChildren) {
      if (child->fHideLevel <= 0) {
        child->_Layout(force, context);
      }
    }

    LayoutChanged();

    fLayoutContext = oldContext;

    // invalidate the drawn content, if requested
    if (fFlags.has(BViewFlag::InvalidateAfterLayout)) {
      Invalidate();
    }
  }
}

void BView::_InvalidateParentLayout() {
  if (!fParent) {
    return;
  }

  layout::Layout* layout = fLayout.get();
  layout::Layout* layoutParent = layout ? layout->layout() : nullptr;
  if (layoutParent) {
    layoutParent->invalidate_layout();
  } else if (!fLayoutItems.empty()) {
    // NewGUI: a copy, since invalidation may not change the list, but
    // should not depend on that.
    const std::vector<layout::LayoutItem*> items = fLayoutItems;
    for (layout::LayoutItem* item : items) {
      item->layout()->invalidate_layout();
    }
  } else {
    fParent->InvalidateLayout();
  }
}

bool BView::_WillLayout() const {
  if (fLayoutInProgress) {
    return false;
  }
  if (fNeedsRelayout || !fLayoutValid || !fMinMaxValid) {
    return true;
  }
  return false;
}

void BView::_RemoveLayoutItemsFromLayout() {
  // Removes the items from their layouts and destroys them.
  while (!fLayoutItems.empty()) {
    layout::LayoutItem* item = fLayoutItems.back();
    std::unique_ptr<layout::LayoutItem> removed = item->remove_self();
    if (!removed) {
      // not in a layout: cannot be registered, but do not loop
      std::erase(fLayoutItems, item);
    }
  }
}

void BView::_RegisterLayoutItem(layout::LayoutItem* item) {
  fLayoutItems.push_back(item);
}

void BView::_DeregisterLayoutItem(layout::LayoutItem* item) {
  std::erase(fLayoutItems, item);
}

int BView::_HideLevel() const { return fHideLevel; }

void BView::_DropLayout() {
  if (fLayout) {
    // The layout's last invalidation must not reach the view, which may
    // be in its destructor; SetLayout() invalidates afterwards anyway.
    DisableLayoutInvalidation();
    fLayout->set_owner(nullptr);
    fLayout.reset();
    EnableLayoutInvalidation();
  }
}

Handler* BView::resolve_specifier(Message* message, std::int32_t index,
                                  const Message& specifier, std::uint32_t form,
                                  std::string_view property) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  const std::int32_t match =
      PropertyInfo(kViewProperties).find_match(*message, index, form, property);
  if (match >= 0 && match <= 3) {
    return this;
  }
  if (match != 4) {
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }
  BView* child = nullptr;
  if (form == name_specifier) {
    child = FindView(specifier.get_string("name", ""));
  } else {
    child = ChildAt(details::specified_index(specifier, form, CountChildren()));
  }
  if (child == nullptr) {
    reply_scripting_error(
        *message,
        form == name_specifier
            ? Error{ErrorCode::not_found,
                    "no view \"" +
                        std::string(specifier.get_string("name", "")) + "\""}
            : Error{ErrorCode::out_of_range, "view index out of range"});
    return nullptr;
  }
  (void)message->pop_specifier();
  return child;
}

std::expected<void, Error> BView::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-view"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(kViewProperties).to_message());
      !added) {
    return added;
  }
  return Handler::get_supported_suites(data);
}

}  // namespace ngui
