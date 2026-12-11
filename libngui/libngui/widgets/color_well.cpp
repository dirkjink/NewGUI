/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * BColorWell has no Haiku original; it follows BSwitch in its handling of
 * the mouse and the keyboard and opens Haiku's BColorControl in a popup
 * (BWindow::OpenPopup()).
 */

#include <libngui/widgets/color_well.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/window.hpp>

namespace ngui {

namespace {

// What the picker's color control sends the well.
constexpr std::uint32_t kPickerColor = FourCharCode("_cwc");

// The picker's border and the space between it and the color control, and
// how far below the well it opens.
constexpr float kPickerBorder = 1;
constexpr float kPickerInset = 6;
constexpr float kPickerGap = 4;

// \a color's components as bytes.
std::uint8_t Byte(float component) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(component, 0.0f, 1.0f) * 255));
}

// \a color as BColorControl's value: red, green and blue in the upper three
// bytes.
int32 ToValue(const gfx::Color& color) {
  return static_cast<int32>((static_cast<std::uint32_t>(Byte(color.r)) << 24) |
                            (static_cast<std::uint32_t>(Byte(color.g)) << 16) |
                            (static_cast<std::uint32_t>(Byte(color.b)) << 8));
}

// BColorControl's \a value as an opaque color.
gfx::Color FromValue(int32 value) {
  const auto bits = static_cast<std::uint32_t>(value);
  return gfx::Color::from_rgba8(static_cast<std::uint8_t>(bits >> 24),
                                static_cast<std::uint8_t>(bits >> 16),
                                static_cast<std::uint8_t>(bits >> 8), 255);
}

}  // namespace

// The picker: a popup with a border around Haiku's color control, which
// sends each color to the well. It tells the well when it goes, however the
// popup closes.
class BColorWell::PickerView : public BView {
 public:
  explicit PickerView(BColorWell* well)
      : BView(gfx::Rect{0, 0, 10, 10}, "color well picker", kFollowLeftTop,
              BViewFlag::WillDraw),
        fWell(well) {
    auto control = std::make_unique<BColorControl>(
        gfx::Point{kPickerBorder + kPickerInset, kPickerBorder + kPickerInset},
        BColorControlLayout::Cells32x8, 8.0f, "color",
        std::make_unique<BMessage>(kPickerColor));
    control->SetValue(ToValue(well->Color()));
    fControl = static_cast<BColorControl*>(AddChild(std::move(control)));
    fControl->ResizeToPreferred();
    const gfx::Rect frame = fControl->Frame();
    ResizeTo(frame.x1 + kPickerInset + kPickerBorder,
             frame.y1 + kPickerInset + kPickerBorder);
  }

  void AttachedToWindow() override {
    BView::AttachedToWindow();
    (void)fControl->SetTarget(fWell);
  }

  void DetachedFromWindow() override {
    if (fWell != nullptr) {
      fWell->_PickerGone();
    }
    fWell = nullptr;
    BView::DetachedFromWindow();
  }

  void Draw(look::DrawContext& context) override {
    const gfx::Rect bounds = Bounds();
    context.canvas.fill_rect(
        bounds,
        {.color = context.palette.get(look::ColorRole::panel_background)});
    const gfx::Color edge =
        context.palette.get(look::ColorRole::control_border);
    // StrokeRect() strokes inside the bounds
    context.canvas.stroke_rect(bounds,
                               {.color = edge, .stroke_width = kPickerBorder});
  }

  BColorControl* Control() const { return fControl; }

  // The well goes first: the picker no longer reports to it.
  void Forget() { fWell = nullptr; }

 private:
  BColorWell* fWell;
  BColorControl* fControl = nullptr;
};

BColorWell::BColorWell(gfx::Rect frame, std::string_view name,
                       std::unique_ptr<BMessage> message,
                       look::ColorWellStyle style, BResizingMode resizingMode,
                       BViewFlags flags)
    : BControl(frame, name, "", std::move(message), resizingMode, flags),
      fStyle(style) {}

BColorWell::BColorWell(std::string_view name, std::unique_ptr<BMessage> message,
                       look::ColorWellStyle style, BViewFlags flags)
    : BControl(name, "", std::move(message),
               flags | BViewFlag::WillDraw | BViewFlag::Navigable),
      fStyle(style) {}

BColorWell::~BColorWell() {
  // a picker still open without a window forgets the well
  ClosePicker();
}

void BColorWell::SetColor(const gfx::Color& color) { SetValue(ToValue(color)); }

gfx::Color BColorWell::Color() const { return FromValue(Value()); }

void BColorWell::SetValue(int32 value) {
  // only the color's bytes
  value = static_cast<int32>(static_cast<std::uint32_t>(value) & 0xFFFFFF00u);
  if (value == Value()) {
    return;
  }
  BControl::SetValueNoUpdate(value);
  if (fPicker != nullptr && fPicker->Control()->Value() != value) {
    fPicker->Control()->SetValue(value);
  }
  Invalidate();
}

void BColorWell::SetStyle(look::ColorWellStyle style) {
  if (style == fStyle) {
    return;
  }
  fStyle = style;
  InvalidateLayout();
  Invalidate();
}

look::ColorWellStyle BColorWell::Style() const { return fStyle; }

void BColorWell::OpenPicker() {
  BWindow* window = Window();
  if (fPicker != nullptr || window == nullptr || !IsEnabled()) {
    return;
  }
  auto picker = std::make_unique<PickerView>(this);
  // below the well, at its left edge, on the screen
  const gfx::Rect bounds = Bounds();
  const gfx::Point at =
      ConvertToScreen(gfx::Point{bounds.x0, bounds.y1 + kPickerGap});
  picker->MoveTo(at);
  fPicker = picker.get();
  if (window->OpenPopup(std::move(picker)) == nullptr) {
    fPicker = nullptr;
    return;
  }
  // every press of the window and its popups, to close it outside
  SetEventMask(BEventMask::Pointer);
  if (!IsFocus()) {
    MakeFocus(true);
  }
  Invalidate();
}

void BColorWell::ClosePicker() {
  if (fPicker == nullptr) {
    return;
  }
  BWindow* window = Window();
  PickerView* picker = fPicker;
  if (window != nullptr) {
    (void)window->ClosePopup(picker);
  } else {
    // Open without a window only if a subclass's DetachedFromWindow()
    // did not call this class's, which closes it: the popup stays
    // with the window and must not tell this well, which may go now
    // (open question Q6 of the defect analysis of 2026-12-06).
    picker->Forget();
  }
  // with a window, the popup's view is gone now and has told the well
  // (_PickerGone())
  fPicker = nullptr;
}

bool BColorWell::IsPickerOpen() const { return fPicker != nullptr; }

BColorControl* BColorWell::Picker() const {
  return fPicker != nullptr ? fPicker->Control() : nullptr;
}

void BColorWell::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (fPressed) {
    flags |= look::ControlState::clicked;
  }
  if (fPicker != nullptr) {
    flags |= look::ControlState::activated;
  }
  look.draw_color_well(context, _WellFrame(), base, Color(), fStyle, flags);
}

void BColorWell::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (fPicker != nullptr) {
      ClosePicker();
    } else {
      OpenPicker();
    }
    Invalidate();
    return;
  }
  if (bytes.size() == 1 && bytes[0] == keys::kEscape && fPicker != nullptr) {
    ClosePicker();
    Invalidate();
    return;
  }
  // skip the BControl implementation, as BCheckBox does
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past BControl, see above
  BView::KeyDown(bytes);
}

void BColorWell::MouseDown(gfx::Point where) {
  const bool onWell = Bounds().contains(where);
  if (fPicker != nullptr) {
    // a press in the picker is the picker's
    const gfx::Point screen = ConvertToScreen(where);
    const gfx::Rect picker = fPicker->Frame();
    if (picker.contains(screen)) {
      return;
    }
    ClosePicker();
    if (onWell) {
      // the press that closes it does not open it again
      fPressed = true;
      SetTracking(true);
    }
    Invalidate();
    return;
  }
  if (!onWell || !IsEnabled()) {
    return;
  }
  fPressed = true;
  SetTracking(true);
  SetMouseEventMask(BEventMask::Pointer);
  OpenPicker();
  Invalidate();
}

void BColorWell::MouseUp(gfx::Point /* where*/) {
  if (!IsTracking()) {
    return;
  }
  fPressed = false;
  SetTracking(false);
  Invalidate();
}

void BColorWell::MessageReceived(BMessage* message) {
  if (message->what == kPickerColor) {
    if (fPicker != nullptr) {
      const int32 value = fPicker->Control()->Value();
      if (value != Value()) {
        SetValue(value);
        (void)Invoke();
      }
    }
    return;
  }
  BControl::MessageReceived(message);
}

void BColorWell::SetEnabled(bool enabled) {
  if (!enabled) {
    ClosePicker();
  }
  BControl::SetEnabled(enabled);
}

void BColorWell::WindowActivated(bool active) {
  if (!active) {
    ClosePicker();
  }
  BControl::WindowActivated(active);
}

void BColorWell::AttachedToWindow() {
  BControl::AttachedToWindow();
  // the window's look may size it otherwise (L18)
  InvalidateLayout();
}

void BColorWell::DetachedFromWindow() {
  ClosePicker();
  BControl::DetachedFromWindow();
}

void BColorWell::GetPreferredSize(float* width, float* height) {
  const gfx::Size size = _ValidatePreferredSize();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size BColorWell::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BColorWell::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           _ValidatePreferredSize());
}

gfx::Size BColorWell::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           _ValidatePreferredSize());
}

BAlignment BColorWell::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void BColorWell::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BControl::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::color_well;
  const gfx::Color color = Color();
  char hex[8];
  (void)std::snprintf(hex, sizeof hex, "#%02x%02x%02x", Byte(color.r),
                      Byte(color.g), Byte(color.b));
  info->value = hex;
  if (fPicker != nullptr) {
    info->states |= accessibility::AccessibleState::expanded;
  }
  if (IsEnabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> BColorWell::PerformAccessibleAction(
    accessibility::AccessibleAction action, const BMessage& data) {
  if (action == accessibility::AccessibleAction::click) {
    if (!IsEnabled()) {
      return Failure(ErrorCode::NotSupported, "the color well is disabled");
    }
    if (fPicker != nullptr) {
      ClosePicker();
    } else {
      OpenPicker();
    }
    Invalidate();
    return {};
  }
  if (action != accessibility::AccessibleAction::set_value) {
    return BControl::PerformAccessibleAction(action, data);
  }
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the color well is disabled");
  }
  const auto value = data.FindString("value");
  if (!value.has_value() || value->size() != 7 || (*value)[0] != '#') {
    return Failure(ErrorCode::InvalidArgument,
                   "SetValue needs a \"value\" as #rrggbb");
  }
  std::uint32_t bytes = 0;
  for (std::size_t i = 1; i < 7; i++) {
    const char c = (*value)[i];
    const int digit = c >= '0' && c <= '9'   ? c - '0'
                      : c >= 'a' && c <= 'f' ? c - 'a' + 10
                      : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                             : -1;
    if (digit < 0) {
      return Failure(ErrorCode::InvalidArgument,
                     "SetValue needs a \"value\" as #rrggbb");
    }
    bytes = (bytes << 4) | static_cast<std::uint32_t>(digit);
  }
  const auto packed = static_cast<int32>(bytes << 8);
  if (packed != Value()) {
    SetValue(packed);
    (void)Invoke();
  }
  return {};
}

void BColorWell::LayoutInvalidated(bool /* descendants*/) {
  fPreferredSize = layout::unset_size;
}

// The well's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect BColorWell::_WellFrame() const {
  const gfx::Size size =
      Look().color_well_size(text::TextSystem::get_default(), fStyle);
  const gfx::Rect bounds = Bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size BColorWell::_ValidatePreferredSize() {
  if (!layout::LayoutUtils::is_set(fPreferredSize.w)) {
    fPreferredSize =
        Look().color_well_size(text::TextSystem::get_default(), fStyle);
    ResetLayoutInvalidation();
  }
  return fPreferredSize;
}

// The picker's popup closed, by the well or by the window: the well shows it.
void BColorWell::_PickerGone() {
  fPicker = nullptr;
  SetEventMask({});
  Invalidate();
}

}  // namespace ngui
