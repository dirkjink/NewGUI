/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/control_look.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/window.hpp>

namespace ngui {

void ControlLook::DrawLabel(DrawContext& context, std::string_view label,
                            gfx::ImageHandle icon, gfx::Rect rect,
                            const gfx::Color& base, ControlStateFlags flags,
                            const gfx::Color* textColor) const {
  DrawLabel(context, label, icon, rect, base, flags, DefaultLabelAlignment(),
            textColor);
}

Insets ControlLook::FrameAndBackgroundInsets(const text::TextSystem& text,
                                             FrameType frameType,
                                             BackgroundType backgroundType,
                                             ControlStateFlags flags) const {
  return FrameInsets(text, frameType, flags) +
         BackgroundInsets(text, backgroundType, flags);
}

ControlStateFlags ControlLook::Flags(const BControl& control) const {
  // Ported from Haiku: BeControlLook::Flags() (src/add-ons/control_look/
  // BeControlLook, commit b1d497bb69; HaikuControlLook's is the same).
  ControlStateFlags flags = ControlState::IsControl;

  if (!control.IsEnabled()) {
    flags |= ControlState::Disabled;
  }

  if (control.IsFocus() && control.Window() != nullptr &&
      control.Window()->IsActive()) {
    flags |= ControlState::Focused;
  }

  switch (control.Value()) {
    case kControlOn:
      flags |= ControlState::Activated;
      break;
    case kControlPartiallyOn:
      flags |= ControlState::PartiallyActivated;
      break;
    default:
      break;
  }

  if (control.Parent() != nullptr &&
      control.Parent()->Flags().Has(BViewFlag::DrawOnChildren)) {
    // In this constellation, assume we want to render the control
    // against the already existing view contents of the parent view.
    flags |= ControlState::BlendFrame;
  }

  return flags;
}

std::unique_ptr<WindowDecorator> ControlLook::CreateWindowDecorator(
    const text::TextSystem& /* text*/) const {
  return nullptr;
}

std::optional<Palette> ControlLook::Colors(
    bool /* dark*/, const std::optional<gfx::Color>& /* accent*/) const {
  return std::nullopt;
}

std::optional<gfx::Color> ControlLook::GroupBackground(
    const Palette& /* palette*/) const {
  return std::nullopt;
}

TabBarLayout ControlLook::TabBar() const { return {}; }

std::optional<float> ControlLook::ControlHeight(
    ControlKind /* kind*/, const text::TextSystem& /* text*/) const {
  return std::nullopt;
}

Insets ControlLook::TextControlInsets(const text::TextSystem& /* text*/) const {
  // Haiku's BTextControl: kFrameMargin
  return {2, 2, 2, 2};
}

bool ControlLook::HasScrollBarArrows() const { return true; }

void ControlLook::DrawTabContentFrame(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      BorderFlags borders) const {
  DrawGroupFrame(context, rect, base, borders);
}

std::optional<gfx::Size> ControlLook::SliderThumbSize(
    const text::TextSystem& /* text*/, BOrientation /* orientation*/) const {
  return std::nullopt;
}

gfx::Size ControlLook::SwitchSize(const text::TextSystem& text) const {
  const text::FontHeight height = text.height(text::FontRole::plain);
  const float side = std::ceil(height.ascent + height.descent) + 2;
  return {2 * side, side};
}

void ControlLook::DrawSwitch(DrawContext& context, gfx::Rect& rect,
                             const gfx::Color& base,
                             ControlStateFlags flags) const {
  // A slider's bar across the switch's middle, filled in the palette's
  // mark color when on, with the thumb at the end it is switched to.
  if (!(rect.x1 > rect.x0) || !(rect.y1 > rect.y0)) {
    return;
  }
  const bool on = flags.Has(ControlState::Activated);
  const float height = rect.y1 - rect.y0;
  const float thickness = std::max(1.0f, std::round(height / 3));
  const float middle = (rect.y0 + rect.y1) / 2;
  const gfx::Rect bar{rect.x0 + height / 2, middle - thickness / 2,
                      rect.x1 - height / 2, middle + thickness / 2};
  const gfx::Color track = SliderBarColor(context.palette, base);
  const gfx::Color fill =
      on ? context.palette.Get(BColorWhich::ControlMark) : track;
  DrawSliderBar(context, bar, base, fill, track, on ? 1.0f : 0.0f, flags,
                BOrientation::Horizontal);
  gfx::Rect thumb = on ? gfx::Rect{rect.x1 - height, rect.y0, rect.x1, rect.y1}
                       : gfx::Rect{rect.x0, rect.y0, rect.x0 + height, rect.y1};
  DrawSliderThumb(context, thumb, base, flags, BOrientation::Horizontal);
}

bool ControlLook::ScrollBarsOverlay() const { return false; }

void ControlLook::DrawOverlayScrollBar(DrawContext& context, gfx::Rect /* bar*/,
                                       gfx::Rect thumb, const gfx::Color& base,
                                       ControlStateFlags flags,
                                       BOrientation orientation,
                                       float opacity) const {
  // without a style of its own the thumb as it is, while shown at all
  if (opacity > 0) {
    DrawScrollBarThumb(context, thumb, base, flags, orientation,
                       KnobStyle::None);
  }
}

float ControlLook::MenuCornerRadius() const { return 0; }

Insets ControlLook::MenuShadowInsets() const { return {0, 0, 0, 0}; }

void ControlLook::DrawMenuShadow(DrawContext& /* context*/,
                                 gfx::Rect /* menu*/) const {}

bool ControlLook::ListRowsByLook() const { return false; }

void ControlLook::DrawListRowBackground(DrawContext& context, gfx::Rect row,
                                        const gfx::Color& /* base*/,
                                        ControlStateFlags flags) const {
  if (flags.Has(ControlState::Activated)) {
    context.canvas.FillRect(
        row,
        {.color = context.palette.Get(BColorWhich::ListSelectedBackground)});
  }
}

void ControlLook::DrawListRow(DrawContext& context, gfx::Rect row,
                              const gfx::Color& base, ControlStateFlags flags,
                              ListKind /* kind*/) const {
  DrawListRowBackground(context, row, base, flags);
}

gfx::Color ControlLook::ListRowTextColor(const Palette& palette,
                                         ControlStateFlags flags) const {
  return palette.Get(flags.Has(ControlState::Activated)
                         ? BColorWhich::ListSelectedItemText
                         : BColorWhich::ListItemText);
}

void ControlLook::DrawDisclosure(DrawContext& context, gfx::Rect rect,
                                 const gfx::Color& base, bool expanded,
                                 ControlStateFlags flags) const {
  // Haiku's latch (BOutlineListView::DrawLatch(), BColumnListView's): on a
  // dark background (the sum of red, green and blue as bytes at most
  // 128 * 3) lighter
  const auto byte = [](float value) {
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): the value is not negative
    return static_cast<int>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
  };
  const bool dark = byte(base.r) + byte(base.g) + byte(base.b) <= 128 * 3;
  float tint = dark ? kLighten2Tint : kDarken4Tint;
  if (flags.Has(ControlState::Clicked)) {
    tint = dark ? kLightenMaxTint : kDarkenMaxTint;
  }
  DrawArrowShape(context, rect, base,
                 expanded ? ArrowDirection::Down : ArrowDirection::Right, {},
                 tint);
}

bool ControlLook::HasStepper() const { return false; }

void ControlLook::DrawStepperButton(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    ControlStateFlags flags,
                                    ArrowDirection direction) const {
  const BorderFlags borders =
      direction == ArrowDirection::Up
          ? BorderFlags(Border::Left) | Border::Top | Border::Right
          : BorderFlags(Border::Left) | Border::Bottom | Border::Right;
  DrawButtonBackground(context, rect, base, flags, borders);
  DrawArrowShape(context, rect, base, direction, flags);
}

float ControlLook::ListRowHeight(float height) const { return height; }

float ControlLook::ListRowTextInset(const text::TextSystem& text,
                                    ListKind /* kind*/) const {
  return DefaultLabelSpacing(text);
}

float ControlLook::ColumnTitleHeight(float height) const { return height; }

void ControlLook::DrawColumnTitleBackground(DrawContext& context,
                                            gfx::Rect rect,
                                            const gfx::Color& base,
                                            ControlStateFlags flags) const {
  DrawButtonBackground(context, rect, base, flags);
}

void ControlLook::DrawColumnTitleSeparator(DrawContext& context, gfx::Rect rect,
                                           const gfx::Color& line,
                                           const gfx::Color& light,
                                           BOrientation orientation) const {
  gfx::Canvas& canvas = context.canvas;
  if (orientation == BOrientation::Horizontal) {
    canvas.FillRect({rect.x0, rect.y1 - 1, rect.x1, rect.y1}, {.color = line});
    return;
  }

  // Haiku's: a dark line on the title's last column of pixels, a light one
  // right of it, both above the line below the titles
  canvas.FillRect({rect.x1 - 1, rect.y0, rect.x1, rect.y1 - 1},
                  {.color = line});
  canvas.FillRect({rect.x1, rect.y0, rect.x1 + 1, rect.y1 - 1},
                  {.color = light});
}

gfx::Rect ControlLook::SortIndicatorFrame(gfx::Rect title) const {
  // Haiku's BColumnListView: 7 pixels, 4 from the right
  constexpr float kSize = 7.0f;
  constexpr float kMargin = 4.0f;
  if (title.Width() <= kSize + 2 * kMargin) {
    return {};
  }

  const float x = title.x1 - kMargin - kSize;
  const float y = std::floor(title.y0 + (title.Height() - kSize) / 2);
  return {x, y, x + kSize, y + kSize};
}

void ControlLook::DrawSortIndicator(DrawContext& context, gfx::Rect rect,
                                    const gfx::Color& base, bool ascending,
                                    bool primary) const {
  DrawArrowShape(context, rect, base,
                 ascending ? ArrowDirection::Up : ArrowDirection::Down, {},
                 primary ? kDarken4Tint : kDarken2Tint);
}

bool ControlLook::BoldSortedColumnTitle() const { return false; }

Insets ControlLook::MenuItemMargins(const text::TextSystem& text) const {
  // Haiku's BMenu::_InitData()
  const float labelSpacing = DefaultLabelSpacing(text);
  return {std::ceil(labelSpacing * 2.3f), std::ceil(labelSpacing / 3.0f),
          std::ceil((labelSpacing / 3.0f) * 10.0f), 0.0f};
}

bool ControlLook::ColumnRowDividers() const { return true; }

std::optional<gfx::Color> ControlLook::TextSelectionBackground(
    const Palette& /* palette*/, ControlStateFlags /* flags*/) const {
  return std::nullopt;
}

bool ControlLook::HighlightsMenuFieldLabel() const { return true; }

std::optional<gfx::Color> ControlLook::ListBackground(
    const Palette& /* palette*/, ListKind /* kind*/) const {
  return std::nullopt;
}

gfx::Color ControlLook::ListItemTextColor(const Palette& palette,
                                          ControlStateFlags flags,
                                          ListKind /* kind*/) const {
  return ListRowTextColor(palette, flags);
}

void ControlLook::DrawListLatch(DrawContext& context, gfx::Rect rect,
                                const gfx::Color& base, bool expanded,
                                ControlStateFlags flags,
                                ListKind /* kind*/) const {
  DrawDisclosure(context, rect, base, expanded, flags);
}

gfx::Size ControlLook::ColorWellSize(const text::TextSystem& text,
                                     ColorWellStyle style) const {
  // a button's height (Haiku's: the line and 6), twice as wide
  const text::FontHeight height = text.height(text::FontRole::plain);
  const float side = std::ceil(height.ascent + height.descent) + 6;
  const float width = style == ColorWellStyle::Expanded ? 3 * side : 2 * side;
  return {width, side};
}

void ControlLook::DrawColorWell(DrawContext& context, gfx::Rect rect,
                                const gfx::Color& base, const gfx::Color& color,
                                ColorWellStyle style,
                                ControlStateFlags flags) const {
  if (!rect.IsFinite() || !(rect.x1 > rect.x0) || !(rect.y1 > rect.y0)) {
    return;
  }
  ControlStateFlags buttonFlags = flags;
  if (flags.Has(ControlState::Activated)) {
    buttonFlags |= ControlState::Clicked;
  }
  // the color dimmed as a disabled control's
  const gfx::Color shown =
      flags.Has(ControlState::Disabled)
          ? gfx::Color{color.r, color.g, color.b, color.a * 0.5f}
          : color;
  // a line around the color, darker (lighter in dark mode) than it
  const auto line = [&context](gfx::Rect frame) {
    const gfx::Color edge = context.palette.IsDark()
                                ? gfx::Color{1, 1, 1, 0.3f}
                                : gfx::Color{0, 0, 0, 0.3f};
    // StrokeRect() strokes inside the frame
    context.canvas.StrokeRect(frame, {.color = edge, .strokeWidth = 1});
  };

  if (style == ColorWellStyle::Minimal) {
    context.canvas.FillRect(rect, {.color = shown});
    line(rect);
    return;
  }

  gfx::Rect well = rect;
  if (style == ColorWellStyle::Expanded) {
    const float side = rect.y1 - rect.y0;
    well.x1 = std::max(rect.x0, rect.x1 - side);
    gfx::Rect button{well.x1, rect.y0, rect.x1, rect.y1};
    DrawButtonFrame(context, button, base, base, buttonFlags, kAllBorders);
    DrawButtonBackground(context, button, base, buttonFlags, kAllBorders);
    DrawArrowShape(context, button, base, ArrowDirection::Down, flags);
  }
  gfx::Rect frame = well;
  DrawButtonFrame(context, frame, base, base, buttonFlags, kAllBorders);
  DrawButtonBackground(context, frame, base, buttonFlags, kAllBorders);
  // the color inside the button, 2 in from its background
  const gfx::Rect inner{frame.x0 + 2, frame.y0 + 2, frame.x1 - 2, frame.y1 - 2};
  if (inner.x1 > inner.x0 && inner.y1 > inner.y0) {
    context.canvas.FillRect(inner, {.color = shown});
    line(inner);
  }
}

std::optional<gfx::Color> ControlLook::MaterialTint(
    Material /* material*/, const Palette& /* palette*/) const {
  return std::nullopt;
}

Insets ControlLook::MarkFocusInsets(const text::TextSystem& /* text*/) const {
  return {0, 0, 0, 0};
}

OutlineRowLayout ControlLook::OutlineRow(const text::TextSystem& text,
                                         gfx::Rect row, std::int32_t level,
                                         ListKind /* kind*/) const {
  // Haiku's BOutlineListView::LatchRect() and DrawItem()
  const float latchWidth = text.font_size(text::FontRole::plain);
  const float latchHeight = text.font_size(text::FontRole::plain);
  const float indentOffset =
      static_cast<float>(level) * DefaultItemSpacing(text);
  // Haiku's inclusive height
  const float heightOffset = (row.Height() - 1) / 2 - latchHeight / 2;

  const float left = row.x0 + indentOffset;
  const float top = row.y0 + heightOffset;
  // Haiku's BRect(0, 0, latchWidth, latchHeight) covers one pixel more;
  // the item begins at its inclusive right edge
  const gfx::Rect latch = {left, top, left + latchWidth + 1,
                           top + latchHeight + 1};
  return {latch, latch.x1 - 1};
}

void ControlLook::DrawMenuItemMark(DrawContext& context,
                                   const gfx::Rect& margin,
                                   const gfx::Color& color,
                                   ControlStateFlags /* flags*/) const {
  // Haiku's BMenuItem::_DrawMarkSymbol(), in its inclusive coordinates:
  // a square in the margin's middle, without a quarter on the right and a
  // twelfth on the left
  const float leftMargin = margin.Width();
  const float gap = leftMargin / 4;
  const float left = margin.x0 + gap / 3;
  const float right = margin.x0 + leftMargin - gap;
  const float top = margin.y0;
  const float bottom = margin.y1 - 1;
  gfx::Point center{std::floor((left + right) / 2.0f),
                    std::floor((top + bottom) / 2.0f)};
  float size = std::min(bottom - top - 2, right - left);
  center.x += 0.5f;
  center.y += 0.5f;
  size *= 0.3f;

  // Haiku's BShape, stroked with a pen of 2
  const std::array<gfx::Point, 3> arrow = {
      gfx::Point{center.x - size, center.y - size * 0.25f},
      gfx::Point{center.x - size * 0.25f, center.y + size},
      gfx::Point{center.x + size, center.y - size}};
  context.canvas.StrokePolyline(
      arrow, false, gfx::Paint{.color = color, .strokeWidth = 2.0f});
}

}  // namespace ngui
