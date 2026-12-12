/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * ColorWell has no Haiku original; it follows Switch in its handling of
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

namespace ngui::widgets {

namespace {

// What the picker's color control sends the well.
constexpr std::uint32_t picker_color = four_char_code("_cwc");

// The picker's border and the space between it and the color control, and
// how far below the well it opens.
constexpr float picker_border = 1;
constexpr float picker_inset = 6;
constexpr float picker_gap = 4;

// \a color's components as bytes.
std::uint8_t byte(float component) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(component, 0.0f, 1.0f) * 255));
}

// \a color as ColorControl's value: red, green and blue in the upper three
// bytes.
std::int32_t to_value(const gfx::Color& color) {
  return static_cast<std::int32_t>(
      (static_cast<std::uint32_t>(byte(color.r)) << 24) |
      (static_cast<std::uint32_t>(byte(color.g)) << 16) |
      (static_cast<std::uint32_t>(byte(color.b)) << 8));
}

// ColorControl's \a value as an opaque color.
gfx::Color from_value(std::int32_t value) {
  const auto bits = static_cast<std::uint32_t>(value);
  return gfx::Color::from_rgba8(static_cast<std::uint8_t>(bits >> 24),
                                static_cast<std::uint8_t>(bits >> 16),
                                static_cast<std::uint8_t>(bits >> 8), 255);
}

}  // namespace

// The picker: a popup with a border around Haiku's color control, which
// sends each color to the well. It tells the well when it goes, however the
// popup closes.
class ColorWell::PickerView : public BView {
 public:
  explicit PickerView(ColorWell* well)
      : BView(gfx::Rect{0, 0, 10, 10}, "color well picker", kFollowLeftTop,
              BViewFlag::WillDraw),
        well_(well) {
    auto control = std::make_unique<ColorControl>(
        gfx::Point{picker_border + picker_inset, picker_border + picker_inset},
        ColorControlLayout::cells32x8, 8.0f, "color",
        std::make_unique<Message>(picker_color));
    control->set_value(to_value(well->color()));
    control_ = static_cast<ColorControl*>(AddChild(std::move(control)));
    control_->ResizeToPreferred();
    const gfx::Rect frame = control_->Frame();
    ResizeTo(frame.x1 + picker_inset + picker_border,
             frame.y1 + picker_inset + picker_border);
  }

  void AttachedToWindow() override {
    BView::AttachedToWindow();
    (void)control_->set_target(well_);
  }

  void DetachedFromWindow() override {
    if (well_ != nullptr) {
      well_->picker_gone();
    }
    well_ = nullptr;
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
                               {.color = edge, .stroke_width = picker_border});
  }

  ColorControl* control() const { return control_; }

  // The well goes first: the picker no longer reports to it.
  void forget() { well_ = nullptr; }

 private:
  ColorWell* well_;
  ColorControl* control_ = nullptr;
};

ColorWell::ColorWell(gfx::Rect frame, std::string_view name,
                     std::unique_ptr<Message> message,
                     look::ColorWellStyle style, BResizingMode resizing_mode,
                     BViewFlags flags)
    : Control(frame, name, "", std::move(message), resizing_mode, flags),
      style_(style) {}

ColorWell::ColorWell(std::string_view name, std::unique_ptr<Message> message,
                     look::ColorWellStyle style, BViewFlags flags)
    : Control(name, "", std::move(message),
              flags | BViewFlag::WillDraw | BViewFlag::Navigable),
      style_(style) {}

ColorWell::~ColorWell() {
  // a picker still open without a window forgets the well
  close_picker();
}

void ColorWell::set_color(const gfx::Color& color) {
  set_value(to_value(color));
}

gfx::Color ColorWell::color() const { return from_value(value()); }

void ColorWell::set_value(std::int32_t value) {
  // only the color's bytes
  value = static_cast<std::int32_t>(static_cast<std::uint32_t>(value) &
                                    0xFFFFFF00u);
  if (value == this->value()) {
    return;
  }
  Control::set_value_no_update(value);
  if (picker_ != nullptr && picker_->control()->value() != value) {
    picker_->control()->set_value(value);
  }
  Invalidate();
}

void ColorWell::set_style(look::ColorWellStyle style) {
  if (style == style_) {
    return;
  }
  style_ = style;
  InvalidateLayout();
  Invalidate();
}

look::ColorWellStyle ColorWell::style() const { return style_; }

void ColorWell::open_picker() {
  BWindow* window = Window();
  if (picker_ != nullptr || window == nullptr || !is_enabled()) {
    return;
  }
  auto picker = std::make_unique<PickerView>(this);
  // below the well, at its left edge, on the screen
  const gfx::Rect bounds = Bounds();
  const gfx::Point at =
      ConvertToScreen(gfx::Point{bounds.x0, bounds.y1 + picker_gap});
  picker->MoveTo(at);
  picker_ = picker.get();
  if (window->OpenPopup(std::move(picker)) == nullptr) {
    picker_ = nullptr;
    return;
  }
  // every press of the window and its popups, to close it outside
  SetEventMask(BEventMask::Pointer);
  if (!IsFocus()) {
    MakeFocus(true);
  }
  Invalidate();
}

void ColorWell::close_picker() {
  if (picker_ == nullptr) {
    return;
  }
  BWindow* window = Window();
  PickerView* picker = picker_;
  if (window != nullptr) {
    (void)window->ClosePopup(picker);
  } else {
    // Open without a window only if a subclass's DetachedFromWindow()
    // did not call this class's, which closes it: the popup stays
    // with the window and must not tell this well, which may go now
    // (open question Q6 of the defect analysis of 2026-12-06).
    picker->forget();
  }
  // with a window, the popup's view is gone now and has told the well
  // (picker_gone())
  picker_ = nullptr;
}

bool ColorWell::is_picker_open() const { return picker_ != nullptr; }

ColorControl* ColorWell::picker() const {
  return picker_ != nullptr ? picker_->control() : nullptr;
}

void ColorWell::Draw(look::DrawContext& context) {
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = Look();
  look::ControlStateFlags flags = look.flags(*this);
  if (pressed_) {
    flags |= look::ControlState::clicked;
  }
  if (picker_ != nullptr) {
    flags |= look::ControlState::activated;
  }
  look.draw_color_well(context, well_frame(), base, color(), style_, flags);
}

void ColorWell::KeyDown(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::kEnter || bytes[0] == keys::kSpace)) {
    if (picker_ != nullptr) {
      close_picker();
    } else {
      open_picker();
    }
    Invalidate();
    return;
  }
  if (bytes.size() == 1 && bytes[0] == keys::kEscape && picker_ != nullptr) {
    close_picker();
    Invalidate();
    return;
  }
  // skip the Control implementation, as CheckBox does
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, see above
  BView::KeyDown(bytes);
}

void ColorWell::MouseDown(gfx::Point where) {
  const bool on_well = Bounds().contains(where);
  if (picker_ != nullptr) {
    // a press in the picker is the picker's
    const gfx::Point screen = ConvertToScreen(where);
    const gfx::Rect picker = picker_->Frame();
    if (picker.contains(screen)) {
      return;
    }
    close_picker();
    if (on_well) {
      // the press that closes it does not open it again
      pressed_ = true;
      set_tracking(true);
    }
    Invalidate();
    return;
  }
  if (!on_well || !is_enabled()) {
    return;
  }
  pressed_ = true;
  set_tracking(true);
  SetMouseEventMask(BEventMask::Pointer);
  open_picker();
  Invalidate();
}

void ColorWell::MouseUp(gfx::Point /* where*/) {
  if (!is_tracking()) {
    return;
  }
  pressed_ = false;
  set_tracking(false);
  Invalidate();
}

void ColorWell::message_received(Message* message) {
  if (message->what == picker_color) {
    if (picker_ != nullptr) {
      const std::int32_t value = picker_->control()->value();
      if (value != this->value()) {
        set_value(value);
        (void)invoke();
      }
    }
    return;
  }
  Control::message_received(message);
}

void ColorWell::set_enabled(bool enabled) {
  if (!enabled) {
    close_picker();
  }
  Control::set_enabled(enabled);
}

void ColorWell::WindowActivated(bool active) {
  if (!active) {
    close_picker();
  }
  Control::WindowActivated(active);
}

void ColorWell::AttachedToWindow() {
  Control::AttachedToWindow();
  // the window's look may size it otherwise (L18)
  InvalidateLayout();
}

void ColorWell::DetachedFromWindow() {
  close_picker();
  Control::DetachedFromWindow();
}

void ColorWell::GetPreferredSize(float* width, float* height) {
  const gfx::Size size = validate_preferred_size();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size ColorWell::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           validate_preferred_size());
}

gfx::Size ColorWell::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           validate_preferred_size());
}

gfx::Size ColorWell::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           validate_preferred_size());
}

BAlignment ColorWell::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      BAlignment{BHorizontalAlignment::Left, BVerticalAlignment::Middle});
}

void ColorWell::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::color_well;
  const gfx::Color color = this->color();
  char hex[8];
  (void)std::snprintf(hex, sizeof hex, "#%02x%02x%02x", byte(color.r),
                      byte(color.g), byte(color.b));
  info->value = hex;
  if (picker_ != nullptr) {
    info->states |= accessibility::AccessibleState::expanded;
  }
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> ColorWell::PerformAccessibleAction(
    accessibility::AccessibleAction action, const Message& data) {
  if (action == accessibility::AccessibleAction::click) {
    if (!is_enabled()) {
      return failure(ErrorCode::not_supported, "the color well is disabled");
    }
    if (picker_ != nullptr) {
      close_picker();
    } else {
      open_picker();
    }
    Invalidate();
    return {};
  }
  if (action != accessibility::AccessibleAction::set_value) {
    return Control::PerformAccessibleAction(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the color well is disabled");
  }
  const auto value = data.find_string("value");
  if (!value.has_value() || value->size() != 7 || (*value)[0] != '#') {
    return failure(ErrorCode::invalid_argument,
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
      return failure(ErrorCode::invalid_argument,
                     "SetValue needs a \"value\" as #rrggbb");
    }
    bytes = (bytes << 4) | static_cast<std::uint32_t>(digit);
  }
  const auto packed = static_cast<std::int32_t>(bytes << 8);
  if (packed != this->value()) {
    set_value(packed);
    (void)invoke();
  }
  return {};
}

void ColorWell::LayoutInvalidated(bool /* descendants*/) {
  preferred_size_ = layout::unset_size;
}

// The well's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect ColorWell::well_frame() const {
  const gfx::Size size =
      Look().color_well_size(text::TextSystem::get_default(), style_);
  const gfx::Rect bounds = Bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size ColorWell::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    preferred_size_ =
        Look().color_well_size(text::TextSystem::get_default(), style_);
    ResetLayoutInvalidation();
  }
  return preferred_size_;
}

// The picker's popup closed, by the well or by the window: the well shows it.
void ColorWell::picker_gone() {
  picker_ = nullptr;
  SetEventMask({});
  Invalidate();
}

}  // namespace ngui::widgets
