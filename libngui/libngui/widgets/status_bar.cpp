/*
 * Copyright 2001-2015, Haiku, Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StatusBar.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI (see status_bar.hpp):
 * - The geometry is Haiku's, computed with inclusive rectangles
 *   (compat::BRect); sizes are pixel counts, Haiku's plus 1.
 * - The bar color follows the palette until SetBarColor(); the background
 *   is the parent's view color (Haiku: AdoptParentColors(), low color), and
 *   the view fills nothing itself.
 * - Text is measured with TextSystem::get_default() and drawn with the
 *   DrawContext's text system, plain font role.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Axel Dörfler, axeld@pinc-software.de
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Joseph Groover <looncraz@looncraz.net>
 */

#include <libngui/widgets/status_bar.hpp>

#include <algorithm>
#include <cmath>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui {

using compat::BRect;
using compat::FromBRect;

namespace {

BRect ToBRect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

}  // namespace

BStatusBar::BStatusBar(gfx::Rect frame, std::string_view name,
                       std::string_view label, std::string_view trailingLabel)
    : BView(frame, name, kFollowLeftTop,
            BViewFlag::WillDraw | BViewFlag::FrameEvents),
      fLabel(label),
      fTrailingLabel(trailingLabel) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  SetViewColor(std::nullopt);
}

BStatusBar::BStatusBar(std::string_view name, std::string_view label,
                       std::string_view trailingLabel)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FrameEvents),
      fLabel(label),
      fTrailingLabel(trailingLabel) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  SetViewColor(std::nullopt);
}

BStatusBar::~BStatusBar() {}

void BStatusBar::AttachedToWindow() {
  BView::AttachedToWindow();

  // resize so that the height fits
  float width, height;
  GetPreferredSize(&width, &height);
  ResizeTo(Bounds().width(), height);
}

void BStatusBar::FrameResized(float newWidth, float newHeight) {
  BView::FrameResized(newWidth, newHeight);
  Invalidate();
}

void BStatusBar::GetPreferredSize(float* _width, float* _height) {
  if (_width) {
    // AttachedToWindow() might not have been called yet
    *_width =
        std::ceil(StringWidth(fLabel)) +
        std::ceil(StringWidth(fTrailingLabel)) + std::ceil(StringWidth(fText)) +
        std::ceil(StringWidth(fTrailingText)) + 5 + 1;  // NewGUI: pixel counts
  }

  if (_height) {
    float labelHeight = 0;
    if (_HasText()) {
      const text::FontHeight fontHeight =
          detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
      labelHeight = std::ceil(fontHeight.ascent + fontHeight.descent) + 6;
    }

    *_height = labelHeight + BarHeight() + 1;  // NewGUI: pixel counts
  }
}

gfx::Size BStatusBar::MinSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           gfx::Size{width, height});
}

gfx::Size BStatusBar::MaxSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(
      ExplicitMaxSize(), gfx::Size{layout::size_unlimited, height});
}

gfx::Size BStatusBar::PreferredSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           gfx::Size{width, height});
}

void BStatusBar::Draw(look::DrawContext& context) {
  const gfx::Color backgroundColor = _Background(context);

  const text::TextSystem& textSystem = context.text;
  const text::FontHeight fontHeight =
      detail::ViewText::Height(_OwnFont(), textSystem);
  BRect barFrame = ToBRect(_BarFrame());
  BRect outerFrame = barFrame.InsetByCopy(-2, -2);

  // NewGUI: the background is the parent's (no view color)

  // Draw labels/texts

  BRect rect = outerFrame;
  rect.top = 0;
  rect.bottom = outerFrame.top - 1;

  {
    // update labels
    std::string leftText = fLabel + fText;
    std::string rightText = fTrailingText + fTrailingLabel;

    float baseLine = std::ceil(fontHeight.ascent) + 1;
    float textDivider = rect.right;

    if (!rightText.empty()) {
      const std::string original = rightText;
      rightText = detail::ViewText::Truncate(_OwnFont(), textSystem, rightText,
                                             rect.Width(),
                                             text::TruncationMode::beginning);
      text::TextSystem::report_truncation(original, rightText);
      textDivider -= detail::ViewText::Width(_OwnFont(), textSystem, rightText);
    }

    if (!leftText.empty()) {
      float width = std::max(0.0f, textDivider - rect.left);
      const std::string original = leftText;
      leftText = detail::ViewText::Truncate(_OwnFont(), textSystem, leftText,
                                            width, text::TruncationMode::end);
      text::TextSystem::report_truncation(original, leftText);
    }

    gfx::Color textColor = context.palette.get(look::ColorRole::panel_text);

    if (backgroundColor !=
        context.palette.get(look::ColorRole::panel_background)) {
      if (compat::ToRgbColor(backgroundColor).IsLight()) {
        textColor = gfx::Color::from_rgba8(0, 0, 0, 255);
      } else {
        textColor = gfx::Color::from_rgba8(255, 255, 255, 255);
      }
    }

    const gfx::Paint paint{.color = textColor};
    if (!leftText.empty()) {
      const text::ShapedText shaped =
          detail::ViewText::Shape(_OwnFont(), textSystem, leftText);
      shaped.draw(context.canvas, {rect.left, baseLine}, paint);
    }

    if (!rightText.empty()) {
      const text::ShapedText shaped =
          detail::ViewText::Shape(_OwnFont(), textSystem, rightText);
      shaped.draw(context.canvas, {textDivider, baseLine}, paint);
    }
  }

  // Draw bar

  gfx::Rect frame = FromBRect(outerFrame);
  const gfx::Color barColor =
      fBarColor.value_or(context.palette.get(look::ColorRole::status_bar));
  Look().draw_status_bar(context, frame, backgroundColor, barColor,
                         _BarPosition(_BarFrame()));
}

void BStatusBar::MessageReceived(BMessage* message) {
  switch (message->what) {
    case kUpdateStatusBar: {
      const float delta = message->GetFloat("delta", 0.0f);
      std::optional<std::string_view> text;
      std::optional<std::string_view> trailingText;
      if (auto found = message->FindString("text")) {
        text = *found;
      }
      if (auto found = message->FindString("trailing_text")) {
        trailingText = *found;
      }
      Update(delta, text, trailingText);
      break;
    }

    case kResetStatusBar: {
      const std::string label(message->GetString("label", ""));
      const std::string trailingLabel(message->GetString("trailing_label", ""));
      Reset(label, trailingLabel);
      break;
    }

    default:
      BView::MessageReceived(message);
      break;
  }
}

void BStatusBar::SetBarColor(gfx::Color color) {
  fBarColor = color;
  Invalidate();
}

void BStatusBar::SetBarHeight(float barHeight) {
  float oldHeight = BarHeight();

  fCustomBarHeight = true;
  fBarHeight = barHeight;

  if (barHeight == oldHeight) {
    return;
  }

  // resize so that the height fits
  if (Flags().Has(BViewFlag::SupportsLayout)) {
    InvalidateLayout();
  } else {
    float width, height;
    GetPreferredSize(&width, &height);
    ResizeTo(Bounds().width(), height);
  }
}

void BStatusBar::SetText(std::string_view string) {
  _SetTextData(fText, string);
}

void BStatusBar::SetTrailingText(std::string_view string) {
  _SetTextData(fTrailingText, string);
}

void BStatusBar::SetMaxValue(float max) {
  // R5 and/or Zeta's SetMaxValue does not trigger an invalidate here.
  // this is probably not ideal behavior, but it does break apps in some cases
  // as observed with SpaceMonitor.
  // TODO: revisit this when we break binary compatibility
  fMax = max;
}

void BStatusBar::Update(float delta, std::optional<std::string_view> text,
                        std::optional<std::string_view> trailingText) {
  // If any of these are NULL, the existing text remains (BeBook)
  // NewGUI: copies, the views may point into the texts
  const std::string newText(text.value_or(fText));
  const std::string newTrailingText(trailingText.value_or(fTrailingText));
  BStatusBar::SetTo(fCurrent + delta, newText, newTrailingText);
}

void BStatusBar::Reset(std::string_view label, std::string_view trailingLabel) {
  // Reset replaces the label and trailing label with copies of the
  // strings passed as arguments. If either argument is NULL, the
  // label or trailing label will be deleted and erased.
  fLabel = label;
  fTrailingLabel = trailingLabel;

  // Reset deletes and erases any text or trailing text
  fText.clear();
  fTrailingText.clear();

  fCurrent = 0;
  fMax = 100;

  Invalidate();
}

void BStatusBar::SetTo(float value, std::string_view text,
                       std::string_view trailingText) {
  SetText(text);
  SetTrailingText(trailingText);

  if (value > fMax) {
    value = fMax;
  } else if (value < 0) {
    value = 0;
  }
  if (value == fCurrent) {
    return;
  }

  const gfx::Rect barFrame = _BarFrame();
  float oldPosition = _BarPosition(barFrame);

  fCurrent = value;

  float newPosition = _BarPosition(barFrame);
  if (oldPosition == newPosition) {
    return;
  }

  // NewGUI: the whole view is recorded anew (11.4), no update area.
  Invalidate();
}

float BStatusBar::CurrentValue() const { return fCurrent; }

float BStatusBar::MaxValue() const { return fMax; }

gfx::Color BStatusBar::BarColor() const {
  return fBarColor.value_or(
      look::Palette::current().get(look::ColorRole::status_bar));
}

float BStatusBar::BarHeight() const {
  if (!fCustomBarHeight && fBarHeight == -1) {
    // the default bar height is as height as the label
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
    fBarHeight = fontHeight.ascent + fontHeight.descent + 5;
  }

  return std::ceil(fBarHeight);
}

const std::string& BStatusBar::Text() const { return fText; }

const std::string& BStatusBar::TrailingText() const { return fTrailingText; }

const std::string& BStatusBar::Label() const { return fLabel; }

const std::string& BStatusBar::TrailingLabel() const { return fTrailingLabel; }

// #pragma mark - private

void BStatusBar::_SetTextData(std::string& text, std::string_view source) {
  // If there were no changes, we don't have to do anything
  if (text == source) {
    return;
  }

  bool oldHasText = _HasText();
  text = source;

  if (oldHasText != _HasText()) {
    InvalidateLayout();
  }

  Invalidate();
}

/*!
    Returns the inner bar frame without the surrounding bevel.
*/
gfx::Rect BStatusBar::_BarFrame() const {
  float top = 2;
  if (_HasText()) {
    const text::FontHeight height =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
    top = std::ceil(height.ascent + height.descent) + 6;
  }

  const BRect bounds = ToBRect(Bounds());
  return FromBRect(BRect(2, top, bounds.right - 2, top + BarHeight() - 4));
}

float BStatusBar::_BarPosition(const gfx::Rect& frame) const {
  const BRect barFrame = ToBRect(frame);
  if (fCurrent == 0) {
    return barFrame.left - 1;
  }

  return std::round(barFrame.left - 1 +
                    (fCurrent * (barFrame.Width() + 3) / fMax));
}

bool BStatusBar::_HasText() const {
  // Force BeOS behavior where the size of the BStatusBar always included
  // room for labels, even when there weren't any.
  if (!Flags().Has(BViewFlag::SupportsLayout)) {
    return true;
  }

  return !fLabel.empty() || !fTrailingLabel.empty() || !fTrailingText.empty() ||
         !fText.empty();
}

gfx::Color BStatusBar::_Background(const look::DrawContext& context) const {
  // NewGUI: AdoptParentColors() and the low color
  if (Parent() != nullptr && Parent()->ViewColor().has_value()) {
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): checked above
    return *Parent()->ViewColor();
  }

  return context.palette.get(look::ColorRole::panel_background);
}

// #pragma mark - accessibility

void BStatusBar::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::progress_indicator;
  if (info->name.empty()) {
    info->name = Label();
  }
  info->value = Text();
  info->numeric_value = CurrentValue();
  info->minimum = 0.0;
  info->maximum = MaxValue();
}

}  // namespace ngui
