/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ColorControl.cpp (commit
 * b1d497bb69), without archiving and the offscreen bitmap; the system
 * palette from headers/private/interface/Palette.h and its nearest-color
 * search from src/servers/app/SystemPalette.cpp. NewGUI: half-open
 * rectangles and pixel counts (Haiku's inclusive right and bottom edges
 * are one less); the palette mode is a choice (SetPaletteMode()), not the
 * screen's color space; labels in English (the kit has no catalog).
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Alexandre Deckner, alex@zappotek.com
 *      Jérôme Duval
 *      Stephan Aßmus <superstippi@gmx.de>
 *      DarkWyrm <bpmagic@columbus.rr.com>
 *      Stefano Ceccherini (burton666@libero.it)
 */

#include <libngui/widgets/color_control.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

namespace {

constexpr std::uint32_t kMsgColorEntered = FourCharCode("ccol");
constexpr float kMinCellSize = 6.0f;
constexpr float kSelectorPenSize = 2.0f;
constexpr float kSelectorSize = 4.0f;
constexpr float kSelectorHSpacing = 2.0f;
constexpr float kTextFieldsHSpacing = 6.0f;
constexpr float kDefaultFontSize = 12.0f;
constexpr float kBevelSpacing = 2.0f;
constexpr std::uint32_t kRampCount = 4;

using Rgb = std::array<std::uint8_t, 3>;

// Haiku's kSystemPalette (headers/private/interface/Palette.h).
constexpr std::array<Rgb, 256> kSystemPalette = {{
    {0, 0, 0},       {8, 8, 8},       {16, 16, 16},    {24, 24, 24},
    {32, 32, 32},    {40, 40, 40},    {48, 48, 48},    {56, 56, 56},
    {64, 64, 64},    {72, 72, 72},    {80, 80, 80},    {88, 88, 88},
    {96, 96, 96},    {104, 104, 104}, {112, 112, 112}, {120, 120, 120},
    {128, 128, 128}, {136, 136, 136}, {144, 144, 144}, {152, 152, 152},
    {160, 160, 160}, {168, 168, 168}, {176, 176, 176}, {184, 184, 184},
    {192, 192, 192}, {200, 200, 200}, {208, 208, 208}, {216, 216, 216},
    {224, 224, 224}, {232, 232, 232}, {240, 240, 240}, {248, 248, 248},
    {0, 0, 255},     {0, 0, 229},     {0, 0, 204},     {0, 0, 179},
    {0, 0, 154},     {0, 0, 129},     {0, 0, 105},     {0, 0, 80},
    {0, 0, 55},      {0, 0, 30},      {255, 0, 0},     {228, 0, 0},
    {203, 0, 0},     {178, 0, 0},     {153, 0, 0},     {128, 0, 0},
    {105, 0, 0},     {80, 0, 0},      {55, 0, 0},      {30, 0, 0},
    {0, 255, 0},     {0, 228, 0},     {0, 203, 0},     {0, 178, 0},
    {0, 153, 0},     {0, 128, 0},     {0, 105, 0},     {0, 80, 0},
    {0, 55, 0},      {0, 30, 0},      {0, 152, 51},    {255, 255, 255},
    {203, 255, 255}, {203, 255, 203}, {203, 255, 152}, {203, 255, 102},
    {203, 255, 51},  {203, 255, 0},   {152, 255, 255}, {152, 255, 203},
    {152, 255, 152}, {152, 255, 102}, {152, 255, 51},  {152, 255, 0},
    {102, 255, 255}, {102, 255, 203}, {102, 255, 152}, {102, 255, 102},
    {102, 255, 51},  {102, 255, 0},   {51, 255, 255},  {51, 255, 203},
    {51, 255, 152},  {51, 255, 102},  {51, 255, 51},   {51, 255, 0},
    {255, 152, 255}, {255, 152, 203}, {255, 152, 152}, {255, 152, 102},
    {255, 152, 51},  {255, 152, 0},   {0, 102, 255},   {0, 102, 203},
    {203, 203, 255}, {203, 203, 203}, {203, 203, 152}, {203, 203, 102},
    {203, 203, 51},  {203, 203, 0},   {152, 203, 255}, {152, 203, 203},
    {152, 203, 152}, {152, 203, 102}, {152, 203, 51},  {152, 203, 0},
    {102, 203, 255}, {102, 203, 203}, {102, 203, 152}, {102, 203, 102},
    {102, 203, 51},  {102, 203, 0},   {51, 203, 255},  {51, 203, 203},
    {51, 203, 152},  {51, 203, 102},  {51, 203, 51},   {51, 203, 0},
    {255, 102, 255}, {255, 102, 203}, {255, 102, 152}, {255, 102, 102},
    {255, 102, 51},  {255, 102, 0},   {0, 102, 152},   {0, 102, 102},
    {203, 152, 255}, {203, 152, 203}, {203, 152, 152}, {203, 152, 102},
    {203, 152, 51},  {203, 152, 0},   {152, 152, 255}, {152, 152, 203},
    {152, 152, 152}, {152, 152, 102}, {152, 152, 51},  {152, 152, 0},
    {102, 152, 255}, {102, 152, 203}, {102, 152, 152}, {102, 152, 102},
    {102, 152, 51},  {102, 152, 0},   {51, 152, 255},  {51, 152, 203},
    {51, 152, 152},  {51, 152, 102},  {51, 152, 51},   {51, 152, 0},
    {230, 134, 0},   {255, 51, 203},  {255, 51, 152},  {255, 51, 102},
    {255, 51, 51},   {255, 51, 0},    {0, 102, 51},    {0, 102, 0},
    {203, 102, 255}, {203, 102, 203}, {203, 102, 152}, {203, 102, 102},
    {203, 102, 51},  {203, 102, 0},   {152, 102, 255}, {152, 102, 203},
    {152, 102, 152}, {152, 102, 102}, {152, 102, 51},  {152, 102, 0},
    {102, 102, 255}, {102, 102, 203}, {102, 102, 152}, {102, 102, 102},
    {102, 102, 51},  {102, 102, 0},   {51, 102, 255},  {51, 102, 203},
    {51, 102, 152},  {51, 102, 102},  {51, 102, 51},   {51, 102, 0},
    {255, 0, 255},   {255, 0, 203},   {255, 0, 152},   {255, 0, 102},
    {255, 0, 51},    {255, 175, 19},  {0, 51, 255},    {0, 51, 203},
    {203, 51, 255},  {203, 51, 203},  {203, 51, 152},  {203, 51, 102},
    {203, 51, 51},   {203, 51, 0},    {152, 51, 255},  {152, 51, 203},
    {152, 51, 152},  {152, 51, 102},  {152, 51, 51},   {152, 51, 0},
    {102, 51, 255},  {102, 51, 203},  {102, 51, 152},  {102, 51, 102},
    {102, 51, 51},   {102, 51, 0},    {51, 51, 255},   {51, 51, 203},
    {51, 51, 152},   {51, 51, 102},   {51, 51, 51},    {51, 51, 0},
    {255, 203, 102}, {255, 203, 152}, {255, 203, 203}, {255, 203, 255},
    {0, 51, 152},    {0, 51, 102},    {0, 51, 51},     {0, 51, 0},
    {203, 0, 255},   {203, 0, 203},   {203, 0, 152},   {203, 0, 102},
    {203, 0, 51},    {255, 227, 70},  {152, 0, 255},   {152, 0, 203},
    {152, 0, 152},   {152, 0, 102},   {152, 0, 51},    {152, 0, 0},
    {102, 0, 255},   {102, 0, 203},   {102, 0, 152},   {102, 0, 102},
    {102, 0, 51},    {102, 0, 0},     {51, 0, 255},    {51, 0, 203},
    {51, 0, 152},    {51, 0, 102},    {51, 0, 51},     {51, 0, 0},
    {255, 203, 51},  {255, 203, 0},   {255, 255, 0},   {255, 255, 51},
    {255, 255, 102}, {255, 255, 152}, {255, 255, 203}, {255, 255, 255},
}};

std::uint8_t Component(float value) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

Rgb ToRgb(const gfx::Color& color) {
  return {Component(color.r), Component(color.g), Component(color.b)};
}

gfx::Color ToColor(const Rgb& rgb) {
  return gfx::Color::from_rgba8(rgb[0], rgb[1], rgb[2]);
}

Rgb FromValue(int32 value) {
  const auto bits = static_cast<std::uint32_t>(value);
  return {static_cast<std::uint8_t>((bits & 0xFF000000u) >> 24),
          static_cast<std::uint8_t>((bits & 0x00FF0000u) >> 16),
          static_cast<std::uint8_t>((bits & 0x0000FF00u) >> 8)};
}

int32 ToValue(const Rgb& rgb) {
  return static_cast<int32>((static_cast<std::uint32_t>(rgb[0]) << 24) |
                            (static_cast<std::uint32_t>(rgb[1]) << 16) |
                            (static_cast<std::uint32_t>(rgb[2]) << 8));
}

// Haiku's color_distance(): a metric according to psycho-visual tests.
std::uint32_t ColorDistance(const Rgb& a, const Rgb& b) {
  const int rd = static_cast<int>(a[0]) - static_cast<int>(b[0]);
  const int gd = static_cast<int>(a[1]) - static_cast<int>(b[1]);
  const int bd = static_cast<int>(a[2]) - static_cast<int>(b[2]);
  const int rmean = (static_cast<int>(a[0]) + static_cast<int>(b[0])) / 2;
  return static_cast<std::uint32_t>((((512 + rmean) * rd * rd) >> 8) +
                                    4 * gd * gd +
                                    (((767 - rmean) * bd * bd) >> 8));
}

// "#rrggbb" of \a rgb.
std::string Hex(const Rgb& rgb) {
  char text[8];
  std::snprintf(text, sizeof(text), "#%02x%02x%02x", rgb[0], rgb[1], rgb[2]);
  return text;
}

}  // namespace

// #pragma mark - BSystemPalette

gfx::Color BSystemPalette::ColorForIndex(std::uint8_t index) {
  return ToColor(kSystemPalette[index]);
}

std::uint8_t BSystemPalette::IndexForColor(const gfx::Color& color) {
  // Haiku's index map: the color with 5 bits a component, then
  // FindClosestColor()
  Rgb rgb = ToRgb(color);
  for (std::uint8_t& component : rgb) {
    component = static_cast<std::uint8_t>(component & 0xf8);
  }

  std::uint8_t closestIndex = 0;
  std::uint32_t closestDistance = UINT_MAX;
  for (std::size_t i = 0; i < kSystemPalette.size(); i++) {
    const std::uint32_t distance = ColorDistance(rgb, kSystemPalette[i]);
    if (distance < closestDistance) {
      closestIndex = static_cast<std::uint8_t>(i);
      closestDistance = distance;
    }
  }
  return closestIndex;
}

// #pragma mark - BColorControl

BColorControl::BColorControl(gfx::Point leftTop, BColorControlLayout layout,
                             float cellSize, std::string_view name,
                             std::unique_ptr<BMessage> message)
    : BControl(gfx::Rect{leftTop.x, leftTop.y, leftTop.x, leftTop.y}, name, {},
               std::move(message), kFollowLeftTop,
               BViewFlag::WillDraw | BViewFlag::Navigable) {
  _InitData(layout, cellSize);
}

BColorControl::~BColorControl() = default;

void BColorControl::_InitData(BColorControlLayout layout, float size) {
  // NewGUI: the palette mode is chosen with SetPaletteMode() (Haiku: the
  // main screen's color space was B_CMAP8)
  fPaletteMode = false;

  fColumns = static_cast<int32>(layout);
  fRows = 256 / fColumns;

  _SetCellSize(size);

  fSelectedPaletteColorIndex = -1;
  fFocusedRamp = !fPaletteMode && IsFocus() ? 1 : -1;
  fClickedRamp = -1;

  const char* red = "Red:";
  const char* green = "Green:";
  const char* blue = "Blue:";

  const text::TextSystem& text = text::TextSystem::get_default();
  const auto width = [this, &text](std::string_view string) {
    return detail::ViewText::Width(_OwnFont(), text, string);
  };
  const float labelWidth =
      std::max(width(red), std::max(width(green), width(blue))) +
      kTextFieldsHSpacing;
  const text::FontHeight fontHeight =
      detail::ViewText::Height(_OwnFont(), text);
  const float labelHeight = fontHeight.ascent + fontHeight.descent;
  // enough room for 3 digits plus 3 digits of padding; NewGUI: pixel
  // counts
  gfx::Rect textRect{0, 0, labelWidth + width("999999") + 1, labelHeight + 1};

  const auto field = [&](std::string_view fieldName, std::string_view label) {
    auto made = std::make_unique<BTextControl>(
        textRect, fieldName, label, "0",
        std::make_unique<BMessage>(kMsgColorEntered), kFollowLeftTop,
        BViewFlag::WillDraw | BViewFlag::Navigable);
    made->SetDivider(labelWidth);
    for (uint32 i = 0; i < 256; i++) {
      made->TextView()->DisallowChar(i);
    }
    for (uint32 i = '0'; i <= '9'; i++) {
      made->TextView()->AllowChar(i);
    }
    made->TextView()->SetMaxBytes(3);
    // right align rgb values so that they line up
    made->SetAlignment(BHorizontalAlignment::Left, BHorizontalAlignment::Right);
    return static_cast<BTextControl*>(AddChild(std::move(made)));
  };

  fRedText = field("_red", red);
  textRect.offset_by(0, _TextRectOffset());
  fGreenText = field("_green", green);
  textRect.offset_by(0, _TextRectOffset());
  fBlueText = field("_blue", blue);

  // NewGUI: the labels draw in the panel text color already

  ResizeToPreferred();
}

void BColorControl::_LayoutView() {
  // NewGUI: Haiku's inclusive right and bottom edge, plus one
  fPaletteFrame = {0, 0, static_cast<float>(fColumns) * fCellSize + 1,
                   static_cast<float>(fRows) * fCellSize + 1};
  fPaletteFrame.offset_by(kBevelSpacing, kBevelSpacing);
  if (!fPaletteMode) {
    // Reduce the inner space by 1 pixel so that the frame
    // is exactly rows * cellsize pixels in height
    fPaletteFrame.y1 -= 1;
  }

  const float rampHeight = static_cast<float>(fRows) * fCellSize / kRampCount;
  float offset = _TextRectOffset();
  float y = 0;
  // Haiku's inclusive heights: one less
  const float textHeight = fRedText->Frame().height() - 1;
  if (rampHeight > textHeight) {
    // there is enough room to fit kRampCount labels,
    // shift text controls down by one ramp
    offset = rampHeight;
    y = std::floor(offset + (offset - textHeight) / 2);
  }

  const gfx::Rect rect = _PaletteFrame();
  const float x = rect.x1 - 1 + kTextFieldsHSpacing;
  fRedText->MoveTo({x, y});

  y += offset;
  fGreenText->MoveTo({x, y});

  y += offset;
  fBlueText->MoveTo({x, y});
}

void BColorControl::SetValue(int32 value) {
  const Rgb c1 = FromValue(Value());
  Rgb c2 = FromValue(value);

  if (fPaletteMode) {
    // workaround when two indexes have the same color
    if (fSelectedPaletteColorIndex == -1 ||
        kSystemPalette[static_cast<std::size_t>(fSelectedPaletteColorIndex)] !=
            c2) {
      // here SetValue hasn't been called by mouse tracking
      fSelectedPaletteColorIndex = BSystemPalette::IndexForColor(ToColor(c2));
    }

    c2 = kSystemPalette[static_cast<std::size_t>(fSelectedPaletteColorIndex)];
    Invalidate();
  } else if (c1 != c2) {
    Invalidate();
  }

  // Set the value here, since BTextControl will trigger
  // Window()->UpdateIfNeeded() which will cause us to draw the indicators
  // at the old offset.
  if (Value() != value) {
    BControl::SetValueNoUpdate(value);
  }

  // the textcontrols have to be updated even when the color
  // hasn't changed since the value is clamped upstream
  // and the textcontrols would still show the unclamped value
  fRedText->SetText(std::to_string(c2[0]));
  fGreenText->SetText(std::to_string(c2[1]));
  fBlueText->SetText(std::to_string(c2[2]));
}

void BColorControl::SetValue(const gfx::Color& color) {
  SetValue(ToValue(ToRgb(color)));
}

gfx::Color BColorControl::ValueAsColor() const {
  return ToColor(FromValue(Value()));
}

void BColorControl::SetEnabled(bool enabled) {
  BControl::SetEnabled(enabled);

  fRedText->SetEnabled(enabled);
  fGreenText->SetEnabled(enabled);
  fBlueText->SetEnabled(enabled);
}

void BColorControl::AttachedToWindow() {
  BControl::AttachedToWindow();

  AdoptParentColors();

  fRedText->SetTarget(this);
  fGreenText->SetTarget(this);
  fBlueText->SetTarget(this);
}

void BColorControl::MessageReceived(BMessage* message) {
  if (message->WasDropped() && IsEnabled()) {
    // NewGUI: a field of BTypeCode::Color (Haiku: B_RGB_COLOR_TYPE)
    const std::vector<BFieldInfo> colors = message->Fields(BTypeCode::Color);
    if (!colors.empty()) {
      if (const auto color = message->FindColor(colors.front().name)) {
        SetValue(*color);
        (void)Invoke(message);
      }
    }
  }

  switch (message->what) {
    case kMsgColorEntered: {
      const auto component = [](BTextControl* field) {
        const std::string text(field->Text());
        return static_cast<std::uint8_t>(
            std::clamp<long>(std::strtol(text.c_str(), nullptr, 10), 0, 255));
      };
      SetValue(ToValue(
          {component(fRedText), component(fGreenText), component(fBlueText)}));
      (void)Invoke();
      break;
    }

      // NewGUI: no B_SCREEN_CHANGED, the palette mode is a choice

    default:
      BControl::MessageReceived(message);
      break;
  }
}

void BColorControl::Draw(look::DrawContext& context) {
  // NewGUI: no offscreen bitmap
  _DrawColorArea(context);
  _DrawSelectors(context);
}

void BColorControl::_DrawColorArea(look::DrawContext& context) {
  gfx::Rect rect = _PaletteFrame();

  const bool enabled = IsEnabled();
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color darken1 = look::tint_color(base, look::darken1_tint);

  look::ControlStateFlags flags;
  if (!enabled) {
    flags |= look::ControlState::disabled;
  }
  if (IsFocus() && Window() != nullptr && Window()->IsActive()) {
    flags |= look::ControlState::focused;
  }

  Look().draw_text_control_border(context, rect, base, flags);

  gfx::Canvas& canvas = context.canvas;
  if (fPaletteMode) {
    // grid
    const gfx::Paint grid{.color = enabled ? darken1 : base};
    for (int xi = 0; xi < fColumns + 1; xi++) {
      const float x = fPaletteFrame.x0 + static_cast<float>(xi) * fCellSize;
      canvas.fill_rect({x, fPaletteFrame.y0, x + 1, fPaletteFrame.y1}, grid);
    }
    for (int yi = 0; yi < fRows + 1; yi++) {
      const float y = fPaletteFrame.y0 + static_cast<float>(yi) * fCellSize;
      canvas.fill_rect({fPaletteFrame.x0, y, fPaletteFrame.x1, y + 1}, grid);
    }

    // colors
    for (int col = 0; col < fColumns; col++) {
      for (int row = 0; row < fRows; row++) {
        // A valid index in int.
        // NOLINTBEGIN(bugprone-misplaced-widening-cast)
        const std::size_t colorIndex =
            static_cast<std::size_t>(row * fColumns + col);
        // NOLINTEND(bugprone-misplaced-widening-cast)
        const float x = fPaletteFrame.x0 + static_cast<float>(col) * fCellSize;
        const float y = fPaletteFrame.y0 + static_cast<float>(row) * fCellSize;
        canvas.fill_rect(
            {x + 1, y + 1, x + fCellSize, y + fCellSize},
            gfx::Paint{.color = ToColor(kSystemPalette[colorIndex])});
      }
    }
  } else {
    Rgb white = {255, 255, 255};
    Rgb red = {255, 0, 0};
    Rgb green = {0, 255, 0};
    Rgb blue = {0, 0, 255};
    Rgb compColor = {0, 0, 0};
    if (!enabled) {
      compColor = {156, 156, 156};
      red[0] = green[1] = blue[2] = 70;
      white = {70, 70, 70};
    }

    _DrawColorRamp(context, _RampFrame(0), white, compColor);
    _DrawColorRamp(context, _RampFrame(1), red, compColor);
    _DrawColorRamp(context, _RampFrame(2), green, compColor);
    _DrawColorRamp(context, _RampFrame(3), blue, compColor);
  }
}

void BColorControl::_DrawSelectors(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color lightenmax = look::tint_color(base, look::lighten_max_tint);
  gfx::Canvas& canvas = context.canvas;

  if (fPaletteMode) {
    if (fSelectedPaletteColorIndex != -1) {
      canvas.stroke_rect(_PaletteSelectorFrame(static_cast<std::uint8_t>(
                             fSelectedPaletteColorIndex)),
                         gfx::Paint{.color = lightenmax});
    }
  } else {
    const Rgb color = FromValue(Value());
    const gfx::Color white{1, 1, 1, 1};
    const gfx::Color black{0, 0, 0, 1};
    // NewGUI: an ellipse of radius r around Haiku's center pixel
    const auto ring = [&canvas](gfx::Point center, float radius, float pen,
                                const gfx::Color& c) {
      const gfx::Point middle{center.x + 0.5f, center.y + 0.5f};
      canvas.stroke_arc({middle.x - radius, middle.y - radius,
                         middle.x + radius, middle.y + radius},
                        0, 360, gfx::Paint{.color = c, .stroke_width = pen});
    };

    for (int i = 1; i < 4; i++) {
      const gfx::Point center =
          _SelectorPosition(_RampFrame(static_cast<std::uint8_t>(i)),
                            color[static_cast<std::size_t>(i - 1)]);
      ring(center, kSelectorSize / 2, kSelectorPenSize, white);
      ring(center, kSelectorSize, kSelectorPenSize / 2, black);
      if (i == fFocusedRamp) {
        ring(center, kSelectorSize / 2, kSelectorPenSize / 2, black);
      }
    }
  }
}

void BColorControl::_DrawColorRamp(look::DrawContext& context, gfx::Rect rect,
                                   const Rgb& baseColor, const Rgb& compColor) {
  // NewGUI: one column per pixel of the half-open rectangle
  const float width = rect.width();
  Rgb color = FromValue(Value());

  for (float i = 0; i < width; i++) {
    const auto shade = [i, width](std::uint8_t comp) {
      return static_cast<std::uint8_t>(
          static_cast<std::uint8_t>(i * 255 / width) + comp);
    };
    if (baseColor[0] == 255) {
      color[0] = shade(compColor[0]);
    }
    if (baseColor[1] == 255) {
      color[1] = shade(compColor[1]);
    }
    if (baseColor[2] == 255) {
      color[2] = shade(compColor[2]);
    }

    context.canvas.fill_rect({rect.x0 + i, rect.y0, rect.x0 + i + 1, rect.y1},
                             gfx::Paint{.color = ToColor(color)});
  }
}

gfx::Point BColorControl::_SelectorPosition(const gfx::Rect& rampRect,
                                            std::uint8_t shade) const {
  const float radius = kSelectorSize / 2 + kSelectorPenSize / 2;

  // Haiku's inclusive width: one less
  return {rampRect.x0 + kSelectorHSpacing + radius +
              static_cast<float>(shade) *
                  (rampRect.width() - 1 - 2 * (kSelectorHSpacing + radius)) /
                  255,
          rampRect.y0 + rampRect.height() / 2};
}

gfx::Rect BColorControl::_PaletteFrame() const {
  return fPaletteFrame.inset_by_copy(-kBevelSpacing, -kBevelSpacing);
}

gfx::Rect BColorControl::_RampFrame(std::uint8_t rampIndex) const {
  const float rampHeight = static_cast<float>(fRows) * fCellSize / kRampCount;

  return {fPaletteFrame.x0,
          fPaletteFrame.y0 + static_cast<float>(rampIndex) * rampHeight,
          fPaletteFrame.x1,
          fPaletteFrame.y0 + static_cast<float>(rampIndex + 1) * rampHeight};
}

void BColorControl::_SetCellSize(float size) {
  fCellSize =
      std::max(kMinCellSize,
               std::ceil(size * text::Font::plain().size() / kDefaultFontSize));
}

float BColorControl::_TextRectOffset() {
  // Haiku's inclusive heights: one less
  return std::max(fRedText->Bounds().height() - 1,
                  std::ceil((_PaletteFrame().height() - 1) / 3));
}

gfx::Rect BColorControl::_PaletteSelectorFrame(std::uint8_t colorIndex) const {
  // NOLINTNEXTLINE(bugprone-integer-division): the whole row
  const auto row = static_cast<float>(colorIndex / fColumns);
  const auto column = static_cast<float>(colorIndex % fColumns);
  const float x = fPaletteFrame.x0 + column * fCellSize;
  const float y = fPaletteFrame.y0 + row * fCellSize;
  // NewGUI: Haiku's inclusive x + fCellSize, plus one
  return {x, y, x + fCellSize + 1, y + fCellSize + 1};
}

std::uint8_t BColorControl::_Shade(gfx::Point where) const {
  const gfx::Rect ramp = _RampFrame(0);
  // Haiku's inclusive width: one less
  return static_cast<std::uint8_t>(
      std::clamp((where.x - ramp.x0) * 255 / (ramp.width() - 1), 0.0f, 255.0f));
}

void BColorControl::_ChoosePaletteCell(gfx::Point where) {
  // NewGUI: within the cells; the frame's right and bottom border pixel
  // belong to the last column and row (Haiku took the next row's first
  // cell for the right border)
  const int col =
      std::clamp(static_cast<int>((where.x - fPaletteFrame.x0) / fCellSize), 0,
                 static_cast<int>(fColumns) - 1);
  const int row =
      std::clamp(static_cast<int>((where.y - fPaletteFrame.y0) / fCellSize), 0,
                 static_cast<int>(fRows) - 1);
  const int colorIndex = row * static_cast<int>(fColumns) + col;
  if (colorIndex >= 0 && colorIndex < 256) {
    fSelectedPaletteColorIndex = static_cast<int16>(colorIndex);
    SetValue(ToValue(kSystemPalette[static_cast<std::size_t>(colorIndex)]));
  }
}

void BColorControl::SetCellSize(float size) {
  _SetCellSize(size);
  ResizeToPreferred();
}

float BColorControl::CellSize() const { return fCellSize; }

void BColorControl::SetLayout(BColorControlLayout layout) {
  fColumns = static_cast<int32>(layout);
  fRows = 256 / fColumns;

  ResizeToPreferred();
  Invalidate();
}

BColorControlLayout BColorControl::Layout() const {
  return static_cast<BColorControlLayout>(fColumns);
}

void BColorControl::SetPaletteMode(bool palette) {
  if (palette == fPaletteMode) {
    return;
  }

  fPaletteMode = palette;
  fSelectedPaletteColorIndex = -1;
  fFocusedRamp = !fPaletteMode && IsFocus() ? 1 : -1;
  fClickedRamp = -1;

  // the cell of the value
  SetValue(Value());
  ResizeToPreferred();
  Invalidate();
}

bool BColorControl::IsPaletteMode() const { return fPaletteMode; }

void BColorControl::KeyDown(std::string_view bytes) {
  if (IsFocus() && !fPaletteMode && bytes.size() == 1) {
    Rgb color = FromValue(Value());

    bool goFaster = false;
    if (Window() != nullptr) {
      const BMessage* message = Window()->CurrentMessage();
      if (message != nullptr && message->what == kKeyDown &&
          message->GetInt32("be:key_repeat", 0) > 4) {
        goFaster = true;
      }
    }
    const auto component = [&color, this]() -> std::uint8_t* {
      if (fFocusedRamp >= 1 && fFocusedRamp <= 3) {
        return &color[static_cast<std::size_t>(fFocusedRamp - 1)];
      }
      return nullptr;
    };

    switch (bytes[0]) {
      case keys::kUpArrow:
        fFocusedRamp--;
        if (fFocusedRamp < 1) {
          fFocusedRamp = 3;
        }
        Invalidate();
        return;

      case keys::kDownArrow:
        fFocusedRamp++;
        if (fFocusedRamp > 3) {
          fFocusedRamp = 1;
        }
        Invalidate();
        return;

      case keys::kLeftArrow:
        if (std::uint8_t* c = component()) {
          if (goFaster && *c >= 5) {
            *c = static_cast<std::uint8_t>(*c - 5);
          } else if (*c > 0) {
            (*c)--;
          }
        }
        SetValue(ToValue(color));
        (void)Invoke();
        return;

      case keys::kRightArrow:
        if (std::uint8_t* c = component()) {
          if (goFaster && *c <= 250) {
            *c = static_cast<std::uint8_t>(*c + 5);
          } else if (*c < 255) {
            (*c)++;
          }
        }
        SetValue(ToValue(color));
        (void)Invoke();
        return;

      default:
        break;
    }
  }

  // NewGUI: past BControl::KeyDown(), whose Space and Enter would make the
  // value 0 or 1
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past BControl, see above
  BView::KeyDown(bytes);
}

void BColorControl::MouseUp(gfx::Point /* where*/) {
  fClickedRamp = -1;
  SetTracking(false);
}

void BColorControl::MouseDown(gfx::Point where) {
  if (!IsEnabled()) {
    return;
  }
  if (!fPaletteFrame.contains(where)) {
    return;
  }

  if (fPaletteMode) {
    _ChoosePaletteCell(where);
  } else {
    Rgb color = FromValue(Value());

    const std::uint8_t shade = _Shade(where);

    if (_RampFrame(0).contains(where)) {
      color = {shade, shade, shade};
      fClickedRamp = 0;
    } else if (_RampFrame(1).contains(where)) {
      color[0] = shade;
      fClickedRamp = 1;
    } else if (_RampFrame(2).contains(where)) {
      color[1] = shade;
      fClickedRamp = 2;
    } else if (_RampFrame(3).contains(where)) {
      color[2] = shade;
      fClickedRamp = 3;
    }

    SetValue(ToValue(color));
  }

  (void)Invoke();

  SetTracking(true);
  SetMouseEventMask(BEventMask::Pointer);
}

void BColorControl::MouseMoved(gfx::Point where, BMouseTransit /* transit*/,
                               const BMessage* /* dragMessage*/) {
  if (!IsTracking()) {
    return;
  }

  if (fPaletteMode && fPaletteFrame.contains(where)) {
    _ChoosePaletteCell(where);
  } else {
    if (fClickedRamp < 0 || fClickedRamp > 3) {
      return;
    }

    Rgb color = FromValue(Value());

    const std::uint8_t shade = _Shade(where);

    if (fClickedRamp == 0) {
      color = {shade, shade, shade};
    } else {
      color[static_cast<std::size_t>(fClickedRamp - 1)] = shade;
    }

    SetValue(ToValue(color));
  }

  (void)Invoke();
}

void BColorControl::GetPreferredSize(float* _width, float* _height) {
  // NewGUI: pixel counts from 0 (the palette frame begins there)
  const gfx::Rect rect = _PaletteFrame();
  const float height = std::max(rect.y1, fBlueText->Frame().y1);

  if (_width != nullptr) {
    *_width = rect.x1 - 1 + kTextFieldsHSpacing + fRedText->Bounds().width();
  }

  if (_height != nullptr) {
    *_height = height;
  }
}

void BColorControl::ResizeToPreferred() {
  _LayoutView();
  BControl::ResizeToPreferred();
}

void BColorControl::MakeFocus(bool focused) {
  fFocusedRamp = !fPaletteMode && focused ? 1 : -1;
  BControl::MakeFocus(focused);
}

// #pragma mark - accessibility

void BColorControl::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::color_well;
  info->value = Hex(FromValue(Value()));
  info->actions.Clear(accessibility::AccessibleAction::click);
  info->actions |= accessibility::AccessibleAction::focus;
  if (IsEnabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> BColorControl::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (action == accessibility::AccessibleAction::focus) {
    MakeFocus(true);
    return {};
  }
  if (action != accessibility::AccessibleAction::set_value) {
    return BControl::PerformAccessibleAction(action, data);
  }
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the color control is disabled");
  }

  const auto value = data.FindString("value");
  if (!value.has_value() || value->size() != 7 || (*value)[0] != '#') {
    return Failure(ErrorCode::InvalidArgument,
                   "SetValue needs a \"value\" as #rrggbb");
  }
  Rgb rgb{};
  for (std::size_t i = 0; i < 3; i++) {
    const std::string digits(value->substr(1 + 2 * i, 2));
    char* end = nullptr;
    const long component = std::strtol(digits.c_str(), &end, 16);
    if (end != digits.c_str() + 2) {
      return Failure(ErrorCode::InvalidArgument,
                     "SetValue needs a \"value\" as #rrggbb");
    }
    rgb[i] = static_cast<std::uint8_t>(component);
  }
  SetValue(ToValue(rgb));
  (void)Invoke();
  return {};
}

}  // namespace ngui
