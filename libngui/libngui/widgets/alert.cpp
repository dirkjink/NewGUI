/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Alert.cpp (commit b1d497bb69),
 * without archiving, scripting and the sound. The type icons
 * are NewGUI's own SVG icons (IconUtils::get_system_icon()), drawn anew at
 * the window's scale. NewGUI: go() is static and asynchronous; the key filter
 * reads the first byte of "bytes" (Haiku: "byte"); B_MODAL_WINDOW is a bordered
 * window with WindowFeel::modal_app.
 *
 * Authors (Haiku):
 *      Axel Dörfler, axeld@pinc-software.de
 *      Erik Jaesler, erik@cgsoftware.com
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/alert.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

constexpr std::uint32_t alert_button_msg = four_char_code("_ALB");

constexpr float button_offset_spacing = 62.0F;
constexpr float button_usual_width = 55.0F;
constexpr float icon_stripe_width_factor = 5.0F;

constexpr float window_min_width = 310.0F;
constexpr float window_offset_min_width = 335.0F;

// Haiku's BControlLook::ComposeIconSize(B_LARGE_ICON): 32 pixels, scaled
// with the plain font (12 pixels: 32).
float large_icon_size() {
  return std::ceil(
      32.0F * text::TextSystem::get_default().font_size(text::FontRole::plain) /
      12.0F);
}

// The screen the point is on (the primary one, without a platform 640 ×
// 480, as Haiku's fallback).
gfx::Rect screen_frame_at(std::optional<gfx::Point> where = std::nullopt) {
  const ngui::details::PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    const std::vector<platform::extension::DisplayInfo> displays =
        platform->displays();
    if (where.has_value()) {
      for (const platform::extension::DisplayInfo& display : displays) {
        if (display.frame.contains(*where)) {
          return display.frame;
        }
      }
    }
    for (const platform::extension::DisplayInfo& display : displays) {
      if (display.primary) {
        return display.frame;
      }
    }
    if (!displays.empty()) {
      return displays.front().frame;
    }
  }
  return {0, 0, 640, 480};
}

// The system icon of an alert type (Haiku's _CreateTypeIcon()), empty for
// none.
std::string_view type_icon_name(AlertType type) {
  switch (type) {
    case AlertType::info:
      return "Alert_Info";
    case AlertType::idea:
      return "Alert_Idea";
    case AlertType::warning:
      return "Alert_Warning";
    case AlertType::stop:
      return "Alert_Stop";
    case AlertType::empty:
      break;
  }
  return {};
}

// The space left of the text (Haiku's TAlertView): a darker stripe and the
// icon.
class AlertIconView : public View {
 public:
  AlertIconView() : View("TAlertView", ViewFlag::will_draw) {
    set_view_color(look::ColorRole::panel_background);
  }

  // Haiku's SetBitmap(); \a type_icon: the name of the system icon \a icon
  // is, which is drawn anew for a window scale other than 1; empty for an
  // icon of the program's.
  // The icon it replaces if that was not the type's; the type's is
  // destroyed.
  std::unique_ptr<gfx::Bitmap> set_bitmap(std::unique_ptr<gfx::Bitmap> icon,
                                          std::string_view type_icon = {}) {
    const bool resized = (icon_ == nullptr) != (icon == nullptr) ||
                         (icon != nullptr && icon_->bounds() != icon->bounds());
    std::unique_ptr<gfx::Bitmap> old = std::exchange(icon_, std::move(icon));
    if (!type_icon_.empty()) {
      old.reset();
    }
    type_icon_ = type_icon;
    scaled_icon_.reset();
    if (resized) {
      invalidate_layout();
    }
    invalidate();
    return old;
  }

  [[nodiscard]] gfx::Bitmap* bitmap() const { return icon_.get(); }

  void get_preferred_size(float* width, float* height) override {
    const float spacing =
        look().default_label_spacing(text::TextSystem::get_default());
    const gfx::Rect icon = icon_ != nullptr ? icon_->bounds()
                                            : gfx::Rect{0, 0, large_icon_size(),
                                                        large_icon_size()};
    if (width != nullptr) {
      *width = spacing * 3 + icon.width();
    }
    if (height != nullptr) {
      *height = spacing + icon.height();
    }
  }

  gfx::Size min_size() override {
    float width = 0.0F;
    float height = 0.0F;
    get_preferred_size(&width, &height);
    return {width, height};
  }

  gfx::Size preferred_size() override { return min_size(); }

  gfx::Size max_size() override {
    return {min_size().w, layout::size_unlimited};
  }

  void draw(look::DrawContext& context) override {
    const gfx::Rect bounds = this->bounds();
    const float stripe_right =
        icon_stripe_width_factor * look().default_label_spacing(context.text);
    const gfx::Color base = view_color().value_or(
        context.palette.get(look::ColorRole::panel_background));
    const gfx::Color stripe = compat::to_color(
        compat::tint_color(compat::to_rgb_color(base), look::darken1_tint));
    // Haiku's inclusive right edge
    context.canvas.fill_rect(
        {bounds.x0, bounds.y0, bounds.x0 + stripe_right + 1, bounds.y1},
        gfx::Paint{.color = stripe});

    if (icon_ == nullptr) {
      return;
    }

    // Haiku draws the bitmap at (3 spacings, 1 spacing), B_OP_ALPHA.
    const float spacing = look().default_label_spacing(context.text);
    const gfx::Rect icon_bounds = icon_->bounds();
    const gfx::Rect target{spacing * 3, spacing,
                           (spacing * 3) + icon_bounds.width(),
                           spacing + icon_bounds.height()};
    const gfx::Bitmap* icon = icon_.get();
    // NewGUI: a type icon is drawn for the device pixels
    if (!type_icon_.empty() && context.scale != 1) {
      if (scaled_icon_ == nullptr || scale_ != context.scale) {
        auto scaled = std::make_unique<gfx::Bitmap>(
            gfx::Rect{0, 0, std::ceil(icon_bounds.width() * context.scale),
                      std::ceil(icon_bounds.height() * context.scale)},
            gfx::ColorSpace::rgba32);
        if (gfx::IconUtils::get_system_icon(type_icon_, *scaled).has_value()) {
          scaled_icon_ = std::move(scaled);
          scale_ = context.scale;
        }
      }
      if (scaled_icon_ != nullptr) {
        icon = scaled_icon_.get();
      }
    }
    const gfx::Rect pixels = icon->bounds();
    context.canvas.draw_image(icon->image(),
                              {0, 0, pixels.width(), pixels.height()}, target);
  }

 private:
  std::unique_ptr<gfx::Bitmap> icon_;
  std::string_view type_icon_;
  std::unique_ptr<gfx::Bitmap> scaled_icon_;
  float scale_ = 1;
};

}  // namespace

// Presses the button whose key was typed (Haiku's _BAlertFilter_).
class Alert::KeyFilter : public MessageFilter {
 public:
  explicit KeyFilter(Alert* alert)
      : MessageFilter(msg_key_down), alert_(alert) {}

  FilterResult filter(Message* message, Handler** /* target*/) override {
    if (message->what != msg_key_down) {
      return FilterResult::dispatch;
    }

    const auto bytes = message->find_string("bytes");
    if (!bytes.has_value() || bytes->size() != 1) {
      return FilterResult::dispatch;
    }

    const char byte = (*bytes)[0];
    for (std::int32_t i = 0; i < alert_->count_buttons(); ++i) {
      if (byte == alert_->shortcut(i) && alert_->button_at(i) != nullptr) {
        alert_->button_at(i)->key_down(" ");
        return FilterResult::skip;
      }
    }
    return FilterResult::dispatch;
  }

 private:
  Alert* alert_;
};

Alert::Alert()
    : Window({0, 0, 100, 100}, "", WindowLook::modal, WindowFeel::modal_app,
             WindowFlag::not_closable | WindowFlag::not_resizable) {
  init({}, {}, {}, {}, ButtonWidth::from_widest, ButtonSpacing::even,
       AlertType::info);
}

Alert::Alert(std::string_view title, std::string_view text,
             std::string_view button1, std::string_view button2,
             std::string_view button3, ButtonWidth width, AlertType type)
    : Window({0, 0, 100, 100}, title, WindowLook::modal, WindowFeel::modal_app,
             WindowFlag::not_closable | WindowFlag::not_resizable) {
  init(text, button1, button2, button3, width, ButtonSpacing::even, type);
}

Alert::Alert(std::string_view title, std::string_view text,
             std::string_view button1, std::string_view button2,
             std::string_view button3, ButtonWidth width, ButtonSpacing spacing,
             AlertType type)
    : Window({0, 0, 100, 100}, title, WindowLook::modal, WindowFeel::modal_app,
             WindowFlag::not_closable | WindowFlag::not_resizable) {
  init(text, button1, button2, button3, width, spacing, type);
}

AlertType Alert::type() const { return type_; }

void Alert::set_type(AlertType type) { type_ = type; }

std::unique_ptr<gfx::Bitmap> Alert::set_icon(
    std::unique_ptr<gfx::Bitmap> bitmap) {
  // NewGUI: an icon set_icon() gave goes back to the caller (ADR-138)
  return dynamic_cast<AlertIconView*>(icon_view_)
      ->set_bitmap(std::move(bitmap));
}

gfx::Bitmap* Alert::icon() const {
  return dynamic_cast<AlertIconView*>(icon_view_)->bitmap();
}

void Alert::create_type_icon() {
  // Haiku's icons as SVG, built into the library (Haiku: the app_server's
  // resources); without a vector icon renderer there is none.
  const std::string_view name = type_icon_name(type_);
  if (name.empty()) {
    return;
  }
  const float size = large_icon_size();
  auto icon = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, size, size},
                                            gfx::ColorSpace::rgba32);
  if (!gfx::IconUtils::get_system_icon(name, *icon).has_value()) {
    return;
  }
  (void)dynamic_cast<AlertIconView*>(icon_view_)
      ->set_bitmap(std::move(icon), name);
}

// The text is the alert's state, though the text view holds it: a const
// alert does not change its text (API consistency analysis 2026-12-16T15-02-14,
// finding 82). NOLINTNEXTLINE(readability-make-member-function-const)
void Alert::set_text(std::string_view text) { text_view()->set_text(text); }

void Alert::set_button_spacing(ButtonSpacing spacing) {
  button_spacing_ = spacing;
}

void Alert::set_button_width(ButtonWidth width) { button_width_ = width; }

void Alert::set_shortcut(std::int32_t index, char key) {
  if (index >= 0 && static_cast<std::size_t>(index) < keys_.size()) {
    keys_[static_cast<std::size_t>(index)] = key;
  }
}

char Alert::shortcut(std::int32_t index) const {
  if (index >= 0 && static_cast<std::size_t>(index) < keys_.size()) {
    return keys_[static_cast<std::size_t>(index)];
  }

  return 0;
}

std::expected<Messenger, Error> Alert::go(std::unique_ptr<Alert> alert,
                                          std::unique_ptr<Invoker> invoker) {
  if (alert == nullptr) {
    return failure(ErrorCode::invalid_argument, "no alert");
  }
  alert->invoker_ = std::move(invoker);
  return show_alert(std::move(alert));
}

std::expected<Messenger, Error> Alert::go(
    std::unique_ptr<Alert> alert,
    std::function<void(std::int32_t which)> done) {
  if (alert == nullptr) {
    return failure(ErrorCode::invalid_argument, "no alert");
  }
  alert->done_ = std::move(done);
  return show_alert(std::move(alert));
}

void Alert::message_received(Message* message) {
  if (message->what != alert_button_msg) {
    Window::message_received(message);
    return;
  }

  const std::int32_t which = message->get_int32("which", -1);
  if (which < 0 || reported_) {
    return;
  }

  // NewGUI: reported once, even if a second button is pressed before the
  // alert has quit
  reported_ = true;
  if (invoker_ != nullptr) {
    if (Message* out = invoker_->message()) {
      if (!out->replace_int32("which", 0, which).has_value()) {
        (void)out->add_int32("which", which);
      }
      (void)invoker_->invoke();
    }
  }
  if (done_) {
    done_(which);
  }

  (void)post_message(msg_quit_requested);
}

void Alert::add_button(std::string_view label, char key) {
  if (label.empty()) {
    return;
  }

  std::unique_ptr<Button> button = create_button(count_buttons(), label);
  Button* added = button.get();
  buttons_.push_back(added);
  keys_.push_back(key);
  (void)button_layout_->add_view(std::move(button));
  set_default_button(added);
}

std::int32_t Alert::count_buttons() const {
  return static_cast<std::int32_t>(buttons_.size());
}

Button* Alert::button_at(std::int32_t index) const {
  if (index >= 0 && static_cast<std::size_t>(index) < buttons_.size()) {
    return buttons_[static_cast<std::size_t>(index)];
  }

  return nullptr;
}

TextView* Alert::text_view() const { return text_view_; }

gfx::Point Alert::alert_position(float width, float height) {
  // Haiku's static AlertPosition(): on the screen of the calling window
  gfx::Point result{100, 100};

  std::optional<gfx::Point> where;
  if (Window* window =
          ngui::details::WidgetWindowAccess::dispatching_window()) {
    where = gfx::Point{window->frame().x0, window->frame().y0};
  }
  const gfx::Rect screen_frame = screen_frame_at(where);

  result.x = screen_frame.x0 + (screen_frame.width() / 2.0F) - (width / 2.0F);
  result.y = screen_frame.y0 + (screen_frame.height() / 4.0F) -
             std::ceil(height / 3.0F);

  return result;
}

void Alert::init(std::string_view text, std::string_view button1,
                 std::string_view button2, std::string_view button3,
                 ButtonWidth button_width, ButtonSpacing spacing,
                 AlertType type) {
  auto icon_view = std::make_unique<AlertIconView>();
  icon_view_ = icon_view.get();

  auto text_view = std::make_unique<TextView>("_tv_");
  text_view_ = text_view.get();
  text_view_->make_editable(false);
  text_view_->make_selectable(false);
  // NewGUI: after make_editable(), which adopts the document colors
  text_view_->set_view_color(look::ColorRole::panel_background);
  text_view_->set_text_color(look::ColorRole::panel_text);
  text_view_->set_word_wrap(true);
  text_view_->set_explicit_max_size(
      {layout::size_unlimited, layout::size_unlimited});

  auto button_layout = std::make_unique<layout::GroupLayout>(
      layout::Orientation::horizontal, layout::use_half_item_spacing);
  button_layout_ = button_layout.get();

  set_type(type);
  set_button_width(button_width);
  set_button_spacing(spacing);
  set_text(text);

  layout::builder::Group<>(this, layout::Orientation::horizontal, 0)
      .add(std::move(icon_view))
      .add_group(layout::Orientation::vertical, layout::use_half_item_spacing)
      .set_insets(layout::use_half_item_insets)
      .add(std::move(text_view))
      .add_group(layout::Orientation::horizontal, 0)
      .add_glue()
      .add(std::unique_ptr<layout::LayoutItem>(std::move(button_layout)))
      .end()
      .end();

  add_button(button1);
  add_button(button2);
  add_button(button3);

  (void)add_common_filter(std::make_unique<KeyFilter>(this));
}

std::unique_ptr<Button> Alert::create_button(std::int32_t which,
                                             std::string_view label) {
  auto message = std::make_unique<Message>(alert_button_msg);
  (void)message->add_int32("which", which);

  const std::string name = "_b" + std::to_string(which) + "_";
  return std::make_unique<Button>(name, label, std::move(message));
}

void Alert::prepare(const gfx::Rect* parent_frame) {
  // Tweaks the layout according to the configuration.
  const float font_factor =
      text::TextSystem::get_default().font_size(text::FontRole::plain) / 11.0F;

  auto* icon_view = dynamic_cast<AlertIconView*>(icon_view_);
  if (icon_view->bitmap() == nullptr) {
    create_type_icon();
  }

  if (button_width_ == ButtonWidth::as_usual) {
    const float usual_width = button_usual_width * font_factor;
    for (std::int32_t index = 0; index < count_buttons(); index++) {
      Button* button = button_at(index);
      if (button->min_size().w < usual_width) {
        button->set_explicit_size({usual_width, layout::size_unset});
      }
    }
  } else if (button_width_ == ButtonWidth::from_widest) {
    // Get width of widest label
    float max_width = 0;
    for (std::int32_t index = 0; index < count_buttons(); index++) {
      Button* button = button_at(index);
      float width = 0.0F;
      button->get_preferred_size(&width, nullptr);

      max_width = std::max(width, max_width);
    }
    for (std::int32_t index = 0; index < count_buttons(); index++) {
      Button* button = button_at(index);
      button->set_explicit_size({max_width, layout::size_unset});
    }
  }

  if (button_spacing_ == ButtonSpacing::offset && count_buttons() > 1) {
    // Insert some strut
    (void)button_layout_->add_item(
        1, layout::SpaceLayoutItem::create_horizontal_strut(
               button_offset_spacing * font_factor));
  }

  // Position the alert so that it is centered vertically but offset a bit
  // horizontally in the parent window's frame or, if unavailable, the
  // screen frame.
  const float min_window_width =
      (button_spacing_ == ButtonSpacing::offset ? window_offset_min_width
                                                : window_min_width) *
      font_factor;
  get_layout()->set_explicit_min_size({min_window_width, layout::size_unset});

  resize_to_preferred();

  move_to(
      position_in(parent_frame != nullptr ? *parent_frame : screen_frame_at()));
}

gfx::Point Alert::position_in(const gfx::Rect& frame) const {
  // Haiku's private Window::AlertPosition(frame), without a decorator
  // (the alert has no tab)
  const float width = bounds().width();
  const float height = bounds().height();

  gfx::Point point{
      frame.x0 + (frame.width() / 2.0F) - (width / 2.0F),
      frame.y0 + (frame.height() / 4.0F) - std::ceil(height / 3.0F)};

  const gfx::Rect screen_frame =
      screen_frame_at(gfx::Point{frame.x0, frame.y0});
  if (frame == screen_frame) {
    // reference frame is screen frame, skip the below adjustments
    return point;
  }

  // clip the x position within the horizontal edges of the screen
  if (point.x < screen_frame.x0) {
    point.x = screen_frame.x0;
  } else if (point.x + width > screen_frame.x1) {
    point.x = screen_frame.x1 - width;
  }

  // lower the window down if it is covering the window tab
  point.y = std::max(point.y, frame.y0);

  // clip the y position within the vertical edges of the screen
  if (point.y < screen_frame.y0) {
    point.y = screen_frame.y0;
  } else if (point.y + height > screen_frame.y1) {
    point.y = screen_frame.y1 - height;
  }

  return point;
}

std::expected<Messenger, Error> Alert::show_alert(
    std::unique_ptr<Alert> alert) {
  if (alert->count_buttons() == 0) {
    return failure(ErrorCode::invalid_argument,
                   "an alert must have at least one button");
  }

  // in front of the window whose thread calls, if any
  std::optional<gfx::Rect> parent_frame;
  if (Window* window =
          ngui::details::WidgetWindowAccess::dispatching_window()) {
    parent_frame = window->frame();
  }

  alert->prepare(parent_frame.has_value() ? &*parent_frame : nullptr);
  alert->show();
  return Looper::run(std::move(alert));
}

void Alert::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Window::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::alert;
  if (const TextView* text = text_view();
      text != nullptr && info->description.empty()) {
    info->description = text->text();
  }
}

}  // namespace ngui::widgets
