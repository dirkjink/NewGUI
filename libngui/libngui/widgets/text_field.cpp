/*
 * Copyright 2001-2020 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextControl.cpp (commit
 * b1d497bb69), without archiving, scripting and icons. NewGUI (see
 * TextControl.h):
 * - Sizes are pixel counts; Haiku's inclusive rectangles become half-open
 *   ones with the same edges. The label item's width is one more than
 *   Haiku's.
 * - SetText() has no InvokeKind() guard (NewGUI has no InvokeNotify()).
 * - The text view's colors are set whether or not the control is in a
 *   window (Haiku: in AttachedToWindow() and SetEnabled() with a window).
 * - FrameResized() is BControl's: views are redrawn whole.
 * - The margin between border and text view (Haiku's kFrameMargin, 2) and
 *   the height may be the look's (ControlLook::text_control_insets(),
 *   control_height(), specification 18.13).
 *
 * Authors (Haiku):
 *      Frans van Nispen (xlr8@tref.nl)
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Ingo Weinhold <bonefish@cs.tu-berlin.de>
 *      John Scipione <jscipione@gmail.com>
 *      Joseph Groover <looncraz@looncraz.net>
 */

#include <libngui/widgets/text_field.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/widgets/private/text_input.hpp>

namespace ngui {

namespace {

constexpr float kLabelInputSpacing = 3;

// No frame yet (Haiku's invalid BRect()).
constexpr gfx::Rect kNoFrame = {0, 0, -1, -1};

bool IsValidFrame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

// Haiku's hsl_color, enough for MarkAsInvalid(): \a color with the
// lightness of \a lightnessOf, kept between 0.15 and 0.95.
gfx::Color WithLightness(const gfx::Color& color,
                         const gfx::Color& lightnessOf) {
  const auto lightness = [](const gfx::Color& c) {
    return (std::max({c.r, c.g, c.b}) + std::min({c.r, c.g, c.b})) / 2;
  };

  // hue and saturation of color
  const float maxC = std::max({color.r, color.g, color.b});
  const float minC = std::min({color.r, color.g, color.b});
  const float l = (maxC + minC) / 2;
  float h = 0;
  float s = 0;
  if (maxC != minC) {
    const float d = maxC - minC;
    s = l > 0.5f ? d / (2 - maxC - minC) : d / (maxC + minC);
    if (maxC == color.r) {
      h = (color.g - color.b) / d + (color.g < color.b ? 6.0f : 0.0f);
    } else if (maxC == color.g) {
      h = (color.b - color.r) / d + 2;
    } else {
      h = (color.r - color.g) / d + 4;
    }
    h /= 6;
  }

  const float newL = std::clamp(lightness(lightnessOf), 0.15f, 0.95f);

  // back to RGB
  if (s == 0) {
    return {newL, newL, newL, color.a};
  }
  const float q = newL < 0.5f ? newL * (1 + s) : newL + s - newL * s;
  const float p = 2 * newL - q;
  const auto hueToRgb = [p, q](float t) {
    if (t < 0) {
      t += 1;
    }
    if (t > 1) {
      t -= 1;
    }
    if (t < 1.0f / 6) {
      return p + (q - p) * 6 * t;
    }
    if (t < 0.5f) {
      return q;
    }
    if (t < 2.0f / 3) {
      return p + (q - p) * (2.0f / 3 - t) * 6;
    }
    return p;
  };
  return {hueToRgb(h + 1.0f / 3), hueToRgb(h), hueToRgb(h - 1.0f / 3), color.a};
}

}  // namespace

// #pragma mark - LabelLayoutItem

class BTextControl::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(BTextControl* parent)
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

  void ParentGone() { fParent = nullptr; }

 private:
  BTextControl* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - TextViewLayoutItem

class BTextControl::TextViewLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit TextViewLayoutItem(BTextControl* parent)
      : fParent(parent), fView(parent) {
    // by default the part right of the divider shall have an unlimited
    // maximum width
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~TextViewLayoutItem() override {
    if (fParent != nullptr) {
      fParent->fLayoutData.textViewLayoutItem = nullptr;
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
    gfx::Size size = fParent->fLayoutData.textViewMin;
    const look::Insets margin = fParent->_Margin();
    size.w += margin.left + margin.right;
    size.h += margin.top + margin.bottom;
    return size;
  }

  gfx::Size base_max_size() override {
    gfx::Size size(base_min_size());
    size.w = layout::size_unlimited;
    return size;
  }

  gfx::Size base_preferred_size() override {
    gfx::Size size(base_min_size());
    // puh, no idea...
    size.w = 100;
    return size;
  }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void ParentGone() { fParent = nullptr; }

 private:
  BTextControl* fParent;
  BView* fView;
  gfx::Rect fFrame = kNoFrame;
};

// #pragma mark - BTextControl

BTextControl::BTextControl(gfx::Rect frame, std::string_view name,
                           std::string_view label, std::string_view text,
                           std::unique_ptr<BMessage> message,
                           BResizingMode resizingMode, BViewFlags flags)
    : BControl(frame, name, label, std::move(message), resizingMode,
               flags | BViewFlag::FrameEvents) {
  _InitData(label);
  _InitText(text);
  _ValidateLayout();
}

BTextControl::BTextControl(std::string_view name, std::string_view label,
                           std::string_view text,
                           std::unique_ptr<BMessage> message, BViewFlags flags)
    : BControl(name, label, std::move(message),
               flags | BViewFlag::FrameEvents) {
  _InitData(label);
  _InitText(text);
  _ValidateLayout();
}

BTextControl::BTextControl(std::string_view label, std::string_view text,
                           std::unique_ptr<BMessage> message)
    : BControl(
          std::string_view{}, label, std::move(message),
          BViewFlag::WillDraw | BViewFlag::Navigable | BViewFlag::FrameEvents) {
  _InitData(label);
  _InitText(text);
  _ValidateLayout();
}

BTextControl::~BTextControl() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this part of the control any more.
  if (fLayoutData.labelLayoutItem != nullptr) {
    fLayoutData.labelLayoutItem->ParentGone();
  }
  if (fLayoutData.textViewLayoutItem != nullptr) {
    fLayoutData.textViewLayoutItem->ParentGone();
  }
}

void BTextControl::SetText(std::string_view text) {
  fText->SetText(text);

  if (fText->IsFocus()) {
    fText->SetInitialText();
    fText->SelectAll();
  }

  fText->Invalidate();
}

std::string_view BTextControl::Text() const { return fText->Text(); }

int32 BTextControl::TextLength() const { return fText->TextLength(); }

void BTextControl::MarkAsInvalid(bool invalid) {
  const look::ControlStateFlags look = fLook;

  if (invalid) {
    fLook |= look::ControlState::invalid;
  } else {
    fLook = look::ControlStateFlags::FromRaw(
        fLook.Raw() &
        ~look::ControlStateFlags(look::ControlState::invalid).Raw());
  }

  if (look != fLook) {
    _UpdateTextViewColors(IsEnabled());
    Invalidate();
  }
}

BTextView* BTextControl::TextView() const { return fText; }

void BTextControl::SetModificationMessage(std::unique_ptr<BMessage> message) {
  fModificationMessage = std::move(message);
}

BMessage* BTextControl::ModificationMessage() const {
  return fModificationMessage.get();
}

void BTextControl::SetAlignment(BHorizontalAlignment labelAlignment,
                                BHorizontalAlignment textAlignment) {
  fText->SetAlignment(textAlignment);

  if (fLabelAlign != labelAlignment) {
    fLabelAlign = labelAlignment;
    Invalidate();
  }
}

void BTextControl::GetAlignment(BHorizontalAlignment* label,
                                BHorizontalAlignment* text) const {
  if (label != nullptr) {
    *label = fLabelAlign;
  }
  if (text != nullptr) {
    *text = fText->Alignment();
  }
}

void BTextControl::SetDivider(float position) {
  fDivider = std::floor(position + 0.5f);

  _LayoutTextView();

  if (Window() != nullptr) {
    fText->Invalidate();
    Invalidate();
  }
}

float BTextControl::Divider() const { return fDivider; }

void BTextControl::Draw(look::DrawContext& context) {
  const bool enabled = IsEnabled();
  const bool active =
      fText->IsFocus() && Window() != nullptr && Window()->IsActive();

  const gfx::Rect textFrame = fText->Frame();
  const look::Insets margin = _Margin();
  gfx::Rect rect = {textFrame.x0 - margin.left, textFrame.y0 - margin.top,
                    textFrame.x1 + margin.right, textFrame.y1 + margin.bottom};
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);

  look::ControlStateFlags flags = fLook;
  if (!enabled) {
    flags |= look::ControlState::disabled;
  }

  if (active) {
    flags |= look::ControlState::focused;
  }

  const look::ControlLook& look = Look();
  look.draw_text_control_border(context, rect, base, flags);

  if (!Label().empty()) {
    gfx::Rect labelRect;
    if (fLayoutData.labelLayoutItem != nullptr) {
      labelRect = fLayoutData.labelLayoutItem->FrameInParent();
    } else {
      // Haiku's inclusive right edge, one less
      labelRect = Bounds();
      labelRect.x1 = fDivider - kLabelInputSpacing + 1;
    }

    look.draw_label(context, Label(), labelRect, base, flags,
                    BAlignment{fLabelAlign, BVerticalAlignment::Middle}, &text);
  }
}

void BTextControl::MouseDown(gfx::Point /* where*/) {
  if (!fText->IsFocus()) {
    fText->MakeFocus(true);
  }
}

void BTextControl::AttachedToWindow() {
  BControl::AttachedToWindow();

  _UpdateTextViewColors(IsEnabled());
  fText->MakeEditable(IsEnabled());

  // NewGUI: the window's look may size it otherwise than the look it was
  // made with (18.13)
  InvalidateLayout();
}

void BTextControl::MakeFocus(bool state) {
  if (state != fText->IsFocus()) {
    fText->MakeFocus(state);

    if (state) {
      fText->SelectAll();
    }
  }
}

void BTextControl::SetEnabled(bool enable) {
  if (IsEnabled() == enable) {
    return;
  }

  fText->MakeEditable(enable);
  if (enable) {
    fText->SetFlags(fText->Flags() | BViewFlag::Navigable);
  } else {
    fText->SetFlags(BViewFlags::FromRaw(
        fText->Flags().Raw() & ~BViewFlags(BViewFlag::Navigable).Raw()));
  }

  _UpdateTextViewColors(enable);

  fText->Invalidate();

  BControl::SetEnabled(enable);
}

void BTextControl::WindowActivated(bool active) {
  BControl::WindowActivated(active);

  if (fText->IsFocus()) {
    // invalidate to remove/show focus indication
    Invalidate();
    fText->Invalidate();
  }
}

void BTextControl::GetPreferredSize(float* width, float* height) {
  _ValidateLayoutData();

  if (width != nullptr) {
    float minWidth = fLayoutData.min.w;
    if (Label().empty() && !Flags().Has(BViewFlag::SupportsLayout)) {
      minWidth = std::max(minWidth, Bounds().width());
    }
    *width = minWidth;
  }

  if (height != nullptr) {
    *height = fLayoutData.min.h;
  }
}

void BTextControl::ResizeToPreferred() {
  BView::ResizeToPreferred();

  fDivider = 0.0f;
  if (!Label().empty()) {
    fDivider = std::ceil(detail::ViewText::Width(
                   _OwnFont(), text::TextSystem::get_default(), Label())) +
               2.0f;
  }

  _LayoutTextView();
}

gfx::Size BTextControl::MinSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), fLayoutData.min);
}

gfx::Size BTextControl::MaxSize() {
  _ValidateLayoutData();

  gfx::Size max = fLayoutData.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max);
}

gfx::Size BTextControl::PreferredSize() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           fLayoutData.min);
}

BAlignment BTextControl::LayoutAlignment() {
  _ValidateLayoutData();
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      {BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

std::unique_ptr<layout::LayoutItem> BTextControl::CreateLabelLayoutItem() {
  if (fLayoutData.labelLayoutItem != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  fLayoutData.labelLayoutItem = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem> BTextControl::CreateTextViewLayoutItem() {
  if (fLayoutData.textViewLayoutItem != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<TextViewLayoutItem>(this);
  fLayoutData.textViewLayoutItem = item.get();
  return item;
}

void BTextControl::LayoutInvalidated(bool /* descendants*/) {
  fLayoutData.valid = false;
}

void BTextControl::DoLayout() {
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

  gfx::Rect textFrame;

  // divider
  float divider = 0;
  if (fLayoutData.textViewLayoutItem != nullptr) {
    if (fLayoutData.labelLayoutItem != nullptr) {
      // We have layout items. They define the divider location.
      divider = std::abs(fLayoutData.textViewLayoutItem->frame().x0 -
                         fLayoutData.labelLayoutItem->frame().x0);
    }
    textFrame = fLayoutData.textViewLayoutItem->FrameInParent();
  } else {
    if (fLayoutData.labelWidth > 0) {
      divider = fLayoutData.labelWidth +
                Look().default_label_spacing(text::TextSystem::get_default());
    }
    textFrame = {divider, 0, size.w, size.h};
  }

  // place the text view and set the divider
  const look::Insets margin = _Margin();
  textFrame = {textFrame.x0 + margin.left, textFrame.y0 + margin.top,
               textFrame.x1 - margin.right, textFrame.y1 - margin.bottom};
  layout::LayoutUtils::align_in_frame(fText, textFrame);
  fText->SetTextRect({0, 0, textFrame.width(), textFrame.height()});

  fDivider = divider;

  Invalidate();
}

// #pragma mark - private

void BTextControl::_UpdateTextViewColors(bool enable) {
  const look::Palette palette = look::Palette::current();
  gfx::Color textColor = palette.get(look::ColorRole::document_text);
  gfx::Color viewColor = palette.get(look::ColorRole::document_background);
  const gfx::Color panel =
      ViewColor().value_or(palette.get(look::ColorRole::panel_background));

  if (!enable) {
    textColor = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(textColor), compat::ToRgbColor(panel)));
    viewColor = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(panel), compat::ToRgbColor(viewColor)));
  } else if (fLook.Has(look::ControlState::invalid)) {
    viewColor = WithLightness(palette.get(look::ColorRole::failure), viewColor);
  }

  fText->SetTextColor(textColor);
  fText->SetViewColor(viewColor);
}

void BTextControl::_InitData(std::string_view label) {
  fText = nullptr;
  fModificationMessage.reset();
  fLabelAlign = BHorizontalAlignment::Left;
  fDivider = 0.0f;
  fLayoutData = LayoutData();

  // NewGUI: Haiku's Width() is one less than the pixel count
  if (!label.empty()) {
    fDivider = std::floor((Bounds().width() - 1) / 2.0f);
  }

  fLook = {};
}

void BTextControl::_InitText(std::string_view initialText) {
  const gfx::Rect bounds = Bounds();
  const look::Insets margin = _Margin();
  const gfx::Rect frame = {fDivider + margin.left, bounds.y0 + margin.top,
                           bounds.x1 - margin.right, bounds.y1 - margin.bottom};
  const gfx::Rect textRect = {0, 0, std::max(frame.width(), 0.0f),
                              std::max(frame.height(), 0.0f)};

  BViewFlags flags = BViewFlag::WillDraw | BViewFlag::FrameEvents;
  if (Flags().Has(BViewFlag::Navigable)) {
    flags |= BViewFlag::Navigable;
  }
  auto text = std::make_unique<TextInput>(
      frame, textRect,
      BResizingMode{BHorizontalFollow::LeftRight, BVerticalFollow::TopBottom},
      flags);
  fText = static_cast<TextInput*>(AddChild(std::move(text)));

  SetText(initialText);
  fText->SetAlignment(BHorizontalAlignment::Left);

  // Although this is not strictly initializing the text view,
  // it cannot be done while fText is NULL, so it resides here.
  if (Flags().Has(BViewFlag::Navigable)) {
    BView::SetFlags(BViewFlags::FromRaw(
        Flags().Raw() & ~BViewFlags(BViewFlag::Navigable).Raw()));
  }

  _UpdateTextViewColors(IsEnabled());
}

void BTextControl::_ValidateLayout() {
  _ValidateLayoutData();

  ResizeTo(Bounds().width(), fLayoutData.min.h);

  _LayoutTextView();
}

void BTextControl::_LayoutTextView() {
  gfx::Rect frame;
  if (fLayoutData.textViewLayoutItem != nullptr) {
    frame = fLayoutData.textViewLayoutItem->FrameInParent();
  } else {
    frame = Bounds();
    frame.x0 = fDivider;
  }

  // apply the frame margin
  const look::Insets margin = _Margin();
  frame = {frame.x0 + margin.left, frame.y0 + margin.top,
           frame.x1 - margin.right, frame.y1 - margin.bottom};

  fText->MoveTo({frame.x0, frame.y0});
  fText->ResizeTo(std::max(frame.width(), 0.0f),
                  std::max(frame.height(), 0.0f));
}

void BTextControl::_UpdateFrame() {
  if (fLayoutData.textViewLayoutItem == nullptr) {
    return;
  }

  const gfx::Rect textFrame = fLayoutData.textViewLayoutItem->frame();
  gfx::Rect labelFrame = kNoFrame;
  if (fLayoutData.labelLayoutItem != nullptr) {
    labelFrame = fLayoutData.labelLayoutItem->frame();
  }

  gfx::Rect frame;
  if (IsValidFrame(labelFrame)) {
    frame = {std::min(textFrame.x0, labelFrame.x0),
             std::min(textFrame.y0, labelFrame.y0),
             std::max(textFrame.x1, labelFrame.x1),
             std::max(textFrame.y1, labelFrame.y1)};

    // update divider
    fDivider = std::abs(textFrame.x0 - labelFrame.x0);
  } else {
    frame = textFrame;
    fDivider = 0;
  }

  // update our frame
  MoveTo({frame.x0, frame.y0});
  const gfx::Rect oldBounds = Bounds();
  ResizeTo(frame.width(), frame.height());
  const gfx::Rect newBounds = Bounds();

  // If the size changes, ResizeTo() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (newBounds.width() == oldBounds.width() &&
      newBounds.height() == oldBounds.height()) {
    Relayout();
  }
}

// The margin between the border and the text view: the look's (18.13),
// Haiku's kFrameMargin of 2 by default.
look::Insets BTextControl::_Margin() const {
  return Look().text_control_insets(text::TextSystem::get_default());
}

void BTextControl::_ValidateLayoutData() {
  if (fLayoutData.valid) {
    return;
  }

  const text::TextSystem& system = text::TextSystem::get_default();
  if (!Label().empty()) {
    const text::FontHeight fh = detail::ViewText::Height(_OwnFont(), system);
    fLayoutData.labelWidth =
        std::ceil(detail::ViewText::Width(_OwnFont(), system, Label()));
    // NewGUI: a pixel count, one more than Haiku's height
    fLayoutData.labelHeight = std::ceil(fh.ascent) + std::ceil(fh.descent) + 1;
  } else {
    fLayoutData.labelWidth = 0;
    fLayoutData.labelHeight = 0;
  }

  // compute the minimal divider
  float divider = 0;
  if (fLayoutData.labelWidth > 0) {
    divider = fLayoutData.labelWidth + Look().default_label_spacing(system);
  }

  // If we shan't do real layout, we let the current divider take influence.
  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    divider = std::max(divider, fDivider);
  }

  // get the minimal (== preferred) text view size
  fLayoutData.textViewMin = fText->MinSize();
  // NewGUI: the look may set the height with the frame (18.13)
  const look::Insets margin = _Margin();
  if (const std::optional<float> height =
          Look().control_height(look::ControlKind::text_control, system)) {
    fLayoutData.textViewMin.h =
        std::max(0.0f, *height - margin.top - margin.bottom);
  }

  // compute our minimal (== preferred) size
  gfx::Size min(fLayoutData.textViewMin);
  min.w += margin.left + margin.right;
  min.h += margin.top + margin.bottom;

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

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/TextControl.cpp (commit
// b1d497bb69): the text as "Value"; "Text" as the specification names it
// (20.7).
const std::vector<BPropertyInfoEntry> kTextControlProperties = {
    {"Value",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Its text.",
     0,
     {BTypeCode::String}},
    {"Text",
     {kGetProperty, kSetProperty},
     {kDirectSpecifier},
     "Its text.",
     0,
     {BTypeCode::String}},
};

}  // namespace

void BTextControl::MessageReceived(BMessage* message) {
  if ((message->what == kGetProperty || message->what == kSetProperty) &&
      message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value() &&
        (specifier->property == "Value" || specifier->property == "Text")) {
      BMessage reply(kReply);
      if (message->what == kGetProperty) {
        // Do not allow stealing passwords via scripting (Haiku's
        // BTextView)
        if (TextView()->IsTypingHidden()) {
          ReplyScriptingError(
              *message, Error{ErrorCode::NotSupported, "the text is hidden"});
          return;
        }
        const auto added = reply.AddString("result", Text());
        detail::SendScriptingReply(*message, std::move(reply), added);
        return;
      }
      if (const auto text = message->FindString("data")) {
        SetText(*text);
        detail::SendScriptingReply(*message, std::move(reply), {});
        return;
      }
    }
  }
  // the text view's colors of the application's new colors
  if (message->what == kColorsUpdated) {
    _UpdateTextViewColors(IsEnabled());
  }
  // NewGUI: the look's font may be another (LookInfo::fonts): without a
  // layout the control takes the height its constructor gives it now
  // (18.7), measured after its text view took the new fonts (the views
  // hear it parents first)
  if (message->what == kLookChanged) {
    fText->MessageReceived(message);
    if (!Flags().Has(BViewFlag::SupportsLayout)) {
      _ValidateLayout();
    }
  }
  BControl::MessageReceived(message);
}

BHandler* BTextControl::ResolveSpecifier(BMessage* message, std::int32_t index,
                                         const BMessage& specifier,
                                         std::uint32_t form,
                                         std::string_view property) {
  if (BPropertyInfo(kTextControlProperties)
          .FindMatch(*message, 0, form, property) >= 0) {
    return this;
  }
  return BControl::ResolveSpecifier(message, index, specifier, form, property);
}

std::expected<void, Error> BTextControl::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-text-control");
      !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(kTextControlProperties).ToMessage());
      !added) {
    return added;
  }
  return BControl::GetSupportedSuites(data);
}

// #pragma mark - accessibility

void BTextControl::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  const BTextView* text = TextView();
  const bool hidden = text != nullptr && text->IsTypingHidden();
  info->role = hidden ? accessibility::AccessibleRole::password_input
                      : accessibility::AccessibleRole::text_input;
  if (!hidden) {
    info->value = Text();
  }
  if (text != nullptr) {
    text->GetAccessibleText(nullptr, &info->text_selection);
    if (text->IsSelectable()) {
      info->actions |= accessibility::AccessibleAction::set_text_selection;
    }
    if (text->IsEditable()) {
      info->actions |= accessibility::AccessibleAction::replace_selected_text;
    }
  }
  if (text != nullptr && !text->IsEditable()) {
    info->states |= accessibility::AccessibleState::read_only;
  }
  if (IsEnabled()) {
    info->states |= accessibility::AccessibleState::focusable;
    info->actions |= accessibility::AccessibleAction::focus;
    if (text != nullptr && text->IsEditable()) {
      info->actions |= accessibility::AccessibleAction::set_value;
    }
  }
}

std::expected<void, Error> BTextControl::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the text control is disabled");
  }
  BTextView* text = TextView();
  switch (action) {
    case accessibility::AccessibleAction::click:
    case accessibility::AccessibleAction::focus:
      text->MakeFocus(true);
      return {};
    case accessibility::AccessibleAction::set_value: {
      const auto value = data.FindString("value");
      if (!value.has_value()) {
        return Failure(ErrorCode::InvalidArgument,
                       "SetValue needs a \"value\"");
      }
      if (!text->IsEditable()) {
        return Failure(ErrorCode::NotSupported, "the text cannot be edited");
      }
      // NewGUI: typed by the text view, under its MaxBytes() and
      // DisallowChar() (open question Q16 of the defect analysis); the
      // rest as SetText()
      if (auto typed = text->PerformAccessibleAction(action, data);
          !typed.has_value()) {
        return typed;
      }
      if (fText->IsFocus()) {
        fText->SetInitialText();
        fText->SelectAll();
      }
      fText->Invalidate();
      (void)Invoke();
      return {};
    }
    case accessibility::AccessibleAction::set_text_selection:
    case accessibility::AccessibleAction::replace_selected_text:
      return text->PerformAccessibleAction(action, data);
    default:
      // NOLINTNEXTLINE(bugprone-parent-virtual-call): BControl adds only Click
      return BView::PerformAccessibleAction(action, data);
  }
}

void BTextControl::GetAccessibleItems(
    std::vector<accessibility::AccessibleItem>* items) const {
  const BTextView* text = TextView();
  if (items == nullptr || text == nullptr) {
    return;
  }
  // the text view's runs, moved into the control's coordinates
  const std::size_t first = items->size();
  text->GetAccessibleText(items, nullptr);
  const gfx::Point origin = text->Frame().left_top();
  for (std::size_t i = first; i < items->size(); i++) {
    (*items)[i].frame.offset_by(origin.x, origin.y);
  }
}

}  // namespace ngui
