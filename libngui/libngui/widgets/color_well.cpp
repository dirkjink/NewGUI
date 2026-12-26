// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// ColorWell has no Haiku original; it follows Switch in its handling of
// the mouse and the keyboard and opens Haiku's BColorControl in a popup
// (Window::open_popup()).

#include <libngui/widgets/color_well.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/private/hex_color.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace ngui::widgets {

namespace {

// What the picker's color control sends the well.
constexpr std::uint32_t picker_color = four_char_code("_CWC");

// The picker's border and the space between it and the color control, and
// how far below the well it opens.
constexpr float picker_border = 1;
constexpr float picker_inset = 6;
constexpr float picker_gap = 4;

// \a component, from 0 to 1, as a byte (clamped).
std::uint8_t byte(float component) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(component, 0.0F, 1.0F) * 255));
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
class ColorWell::PickerView : public View {
 public:
  explicit PickerView(ColorWell* well)
      : View(gfx::Rect{0, 0, 10, 10}, "color well picker", follow_left_top,
             ViewFlag::will_draw),
        well_(well) {
    auto control = std::make_unique<ColorControl>(
        gfx::Point{picker_border + picker_inset, picker_border + picker_inset},
        ColorControlLayout::cells32x8, 8.0F, "color",
        std::make_unique<Message>(picker_color));
    // the well hears each color while the user drags, too
    control->set_modification_message(std::make_unique<Message>(picker_color));
    control->set_value(to_value(well->color()));
    control_ = dynamic_cast<ColorControl*>(add_child(std::move(control)));
    control_->resize_to_preferred();
    const gfx::Rect frame = control_->frame();
    resize_to(frame.x1 + picker_inset + picker_border,
              frame.y1 + picker_inset + picker_border);
  }

  void attached_to_window() override {
    View::attached_to_window();
    (void)control_->set_target(well_);  // both attached now
  }

  void detached_from_window() override {
    if (well_ != nullptr) {
      well_->picker_gone();
    }
    well_ = nullptr;
    View::detached_from_window();
  }

  void draw(look::DrawContext& context) override {
    const gfx::Rect bounds = this->bounds();
    context.canvas.fill_rect(
        bounds,
        {.color = context.palette.get(look::ColorRole::panel_background)});
    const gfx::Color edge =
        context.palette.get(look::ColorRole::control_border);
    // StrokeRect() strokes inside the bounds
    context.canvas.stroke_rect(bounds,
                               {.color = edge, .stroke_width = picker_border});
  }

  [[nodiscard]] ColorControl* control() const { return control_; }

  // The well goes first: the picker no longer reports to it.
  void forget() { well_ = nullptr; }

 private:
  ColorWell* well_;
  ColorControl* control_ = nullptr;
};

ColorWell::ColorWell(gfx::Rect frame, std::string_view name,
                     std::unique_ptr<Message> message,
                     look::ColorWellStyle style, ResizingMode resizing_mode,
                     ViewFlags flags)
    : Control(frame, name, "", std::move(message), resizing_mode, flags),
      style_(style) {}

ColorWell::ColorWell(std::string_view name, std::unique_ptr<Message> message,
                     look::ColorWellStyle style, ViewFlags flags)
    : Control(name, "", std::move(message),
              flags | ViewFlag::will_draw | ViewFlag::navigable),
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
                                    0xFFFFFF00U);
  if (value == this->value()) {
    return;
  }
  Control::set_value_no_update(value);
  if (picker_ != nullptr && picker_->control()->value() != value) {
    picker_->control()->set_value(value);
  }
  invalidate();
}

void ColorWell::set_style(look::ColorWellStyle style) {
  if (style == style_) {
    return;
  }
  style_ = style;
  invalidate();
  invalidate_layout();
}

look::ColorWellStyle ColorWell::style() const { return style_; }

void ColorWell::open_picker() {
  Window* window = this->window();
  if (picker_ != nullptr || window == nullptr || !is_enabled()) {
    return;
  }
  auto picker = std::make_unique<PickerView>(this);
  // below the well, at its left edge, on the screen
  const gfx::Rect bounds = this->bounds();
  const gfx::Point at =
      convert_to_screen(gfx::Point{bounds.x0, bounds.y1 + picker_gap});
  picker->move_to(at);
  picker_ = picker.get();
  value_at_open_ = value();
  chosen_in_picker_ = false;
  if (window->open_popup(std::move(picker)) == nullptr) {
    picker_ = nullptr;
    return;
  }
  // every press of the window and its popups, to close it outside
  set_event_mask(EventMask::pointer);
  if (!is_focus()) {
    // the hook of the view that had the focus may destroy this one or take
    // it out (ADR-150)
    const ngui::details::ViewWatch watch(this);
    make_focus(true);
    if (watch.left_window()) {
      return;
    }
  }
  invalidate();
}

void ColorWell::close_picker() {
  if (picker_ == nullptr) {
    return;
  }
  Window* window = this->window();
  PickerView* picker = std::exchange(picker_, nullptr);
  if (window != nullptr) {
    // the popup's view tells the well as it goes (picker_gone()), whose
    // invoke() may destroy the well (ADR-150): the last use of it here
    (void)window->close_popup(picker);
  } else {
    // Open without a window only if a subclass's detached_from_window()
    // did not call this class's, which closes it: the popup stays
    // with the window and must not tell this well, which may go now
    // (open question Q6 of the defect analysis of 2026-12-06).
    picker->forget();
  }
}

bool ColorWell::is_picker_open() const { return picker_ != nullptr; }

ColorControl* ColorWell::picker() {
  return picker_ != nullptr ? picker_->control() : nullptr;
}

const ColorControl* ColorWell::picker() const {
  return picker_ != nullptr ? picker_->control() : nullptr;
}

void ColorWell::draw(look::DrawContext& context) {
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags = look_state();
  if (pressed_) {
    flags |= look::ControlState::clicked;
  }
  if (picker_ != nullptr) {
    flags |= look::ControlState::activated;
  }
  look.draw_color_well(context, well_frame(), base, color(), style_, flags);
}

void ColorWell::key_down(std::string_view bytes) {
  if (bytes.size() == 1 &&
      (bytes[0] == keys::enter || bytes[0] == keys::space)) {
    // last: closing invokes, and the focus that opening takes calls a hook;
    // both may destroy the well (ADR-150)
    if (picker_ != nullptr) {
      close_picker();
    } else {
      invalidate();
      open_picker();
    }
    return;
  }
  if (bytes.size() == 1 && bytes[0] == keys::escape && picker_ != nullptr) {
    close_picker();
    return;
  }
  // skip the Control implementation, as CheckBox does
  // NOLINTNEXTLINE(bugprone-parent-virtual-call): past Control, see above
  View::key_down(bytes);
}

void ColorWell::mouse_down(gfx::Point where) {
  const bool on_well = bounds().contains(where);
  if (picker_ != nullptr) {
    // a press in the picker is the picker's
    const gfx::Point screen = convert_to_screen(where);
    const gfx::Rect picker = picker_->frame();
    if (picker.contains(screen)) {
      return;
    }
    // closing invokes, which may destroy the well (ADR-150)
    const ngui::details::ViewWatch watch(this);
    close_picker();
    if (watch.destroyed()) {
      return;
    }
    if (on_well) {
      // the press that closes it does not open it again
      pressed_ = true;
      set_tracking(true);
      // the release arrives also outside the well
      set_mouse_event_mask(EventMask::pointer);
    }
    invalidate();
    return;
  }
  if (!on_well || !is_enabled()) {
    return;
  }
  pressed_ = true;
  set_tracking(true);
  set_mouse_event_mask(EventMask::pointer);
  invalidate();
  // last: the focus it takes may destroy the well (ADR-150)
  open_picker();
}

void ColorWell::mouse_up(gfx::Point /* where*/) {
  if (!is_tracking()) {
    return;
  }
  pressed_ = false;
  set_tracking(false);
  invalidate();
}

void ColorWell::message_received(Message* message) {
  if (message->what == picker_color) {
    if (picker_ != nullptr) {
      const std::int32_t value = picker_->control()->value();
      // NewGUI: the modification message while the picker is open, the
      // message once it closes (ADR-140; it invoked on every change)
      if (value != this->value()) {
        set_value(value);
        chosen_in_picker_ = true;
        if (modification_message_ != nullptr) {
          (void)invoke(modification_message_.get());
        }
      }
    }
    return;
  }
  Control::message_received(message);
}

void ColorWell::cancel_press() { pressed_ = false; }

void ColorWell::set_enabled(bool enabled) {
  if (!enabled) {
    // closing invokes, which may destroy the well (ADR-150)
    const ngui::details::ViewWatch watch(this);
    close_picker();
    if (watch.destroyed()) {
      return;
    }
  }
  Control::set_enabled(enabled);
}

void ColorWell::window_activated(bool active) {
  if (!active) {
    // closing invokes, which may destroy the well (ADR-150)
    const ngui::details::ViewWatch watch(this);
    close_picker();
    if (watch.destroyed()) {
      return;
    }
  }
  Control::window_activated(active);
}

void ColorWell::attached_to_window() {
  Control::attached_to_window();
  // the window's look may size it otherwise (L18)
  invalidate_layout();
}

void ColorWell::detached_from_window() {
  // closing invokes, which may destroy the well (ADR-150)
  const ngui::details::ViewWatch watch(this);
  close_picker();
  if (watch.destroyed()) {
    return;
  }
  Control::detached_from_window();
}

void ColorWell::get_preferred_size(float* width, float* height) {
  const gfx::Size size = validate_preferred_size();
  if (width != nullptr) {
    *width = size.w;
  }
  if (height != nullptr) {
    *height = size.h;
  }
}

gfx::Size ColorWell::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           validate_preferred_size());
}

gfx::Size ColorWell::max_size() {
  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           validate_preferred_size());
}

gfx::Size ColorWell::preferred_size() {
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           validate_preferred_size());
}

layout::Alignment ColorWell::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(),
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::middle});
}

void ColorWell::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::color_well;
  const gfx::Color color = this->color();
  info->value = std::format("#{:02x}{:02x}{:02x}", byte(color.r), byte(color.g),
                            byte(color.b));
  if (picker_ != nullptr) {
    info->states |= accessibility::AccessibleState::expanded;
  }
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
}

std::expected<void, Error> ColorWell::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action == accessibility::AccessibleAction::click) {
    if (!is_enabled()) {
      return failure(ErrorCode::not_supported, "the color well is disabled");
    }
    if (picker_ != nullptr) {
      close_picker();
    } else {
      invalidate();
      // last: the focus it takes may destroy the well (ADR-150)
      open_picker();
      return {};
    }
    invalidate();
    return {};
  }
  if (action != accessibility::AccessibleAction::set_value) {
    return Control::perform_accessible_action(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the color well is disabled");
  }
  const auto value = data.find_string("value");
  const std::optional<gfx::Color> color =
      value.has_value() ? gfx::details::parse_hex_color(*value) : std::nullopt;
  if (!color.has_value()) {
    return failure(ErrorCode::invalid_argument,
                   "SetValue needs a \"value\" as #rrggbb");
  }
  const std::int32_t packed = to_value(*color);
  if (packed != this->value()) {
    set_value(packed);
    (void)invoke();
  }
  return {};
}

void ColorWell::layout_invalidated(bool /* descendants*/) {
  preferred_size_ = layout::unset_size;
}

// The well's own part: the look's size at the left, vertically in the
// middle.
gfx::Rect ColorWell::well_frame() const {
  const gfx::Size size =
      look().color_well_size(text::TextSystem::get_default(), style_);
  const gfx::Rect bounds = this->bounds();
  const float top = std::floor((bounds.y0 + bounds.y1 - size.h) / 2);
  return {bounds.x0, top, bounds.x0 + size.w, top + size.h};
}

gfx::Size ColorWell::validate_preferred_size() {
  if (!layout::LayoutUtils::is_set(preferred_size_.w)) {
    preferred_size_ =
        look().color_well_size(text::TextSystem::get_default(), style_);
    reset_layout_invalidation();
  }
  return preferred_size_;
}

// The picker's popup closed, by the well or by the window: the well shows it.
void ColorWell::picker_gone() {
  picker_ = nullptr;
  set_event_mask({});
  invalidate();
  // only a color the user chose; set_value() meanwhile invokes nothing
  const bool chosen = std::exchange(chosen_in_picker_, false);
  // last: an override may destroy the well (ADR-150)
  if (chosen && value() != value_at_open_) {
    (void)invoke();
  }
}

void ColorWell::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* ColorWell::modification_message() {
  return modification_message_.get();
}

const Message* ColorWell::modification_message() const {
  return modification_message_.get();
}

}  // namespace ngui::widgets
