/*
 * Copyright 2004 DarkWyrm <darkwyrm@earthlink.net>
 * Copyright 2013 FeemanLou
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractSpinner.cpp (commit
 * b1d497bb69), without archiving. NewGUI: half-open rectangles and pixel
 * counts (Haiku's sizes plus 1); the buttons and the text field are owned
 * children; drawing through the look of the view; strings measured with
 * the plain font of the text system; the scripting properties Haiku lists
 * are answered (Haiku answered only BControl's), "Message" left out.
 *
 * Authors (Haiku):
 *      DarkWyrm, darkwyrm@earthlink.net
 *      FeemanLou
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/abstract_spinner.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Haiku's margin of the text field's frame around its text view, which
// the buttons keep from the spinner's edges and sizes them by.
constexpr float frame_margin = 2.0F;

// NewGUI: how far the text view lies inside the frame the look draws
// around it, as in a text control (ControlLook::text_control_insets(), 18.13;
// Haiku's kFrameMargin by default).
look::Insets margin_of(const look::ControlLook& look) {
  return look.text_control_insets(text::TextSystem::get_default());
}

// Where a layout item has not been placed yet.
constexpr gfx::Rect no_frame = {0, 0, -1, -1};

// A button's repetition while it stays pressed (Haiku: 'rept' every 200 ms;
// a toolkit code here, Message::is_system()).
constexpr std::uint32_t msg_repeat = four_char_code("_SPR");
constexpr Clock::Time repeat_rate = std::chrono::milliseconds(200);

bool is_valid_frame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

// Ported from Haiku's sProperties ("Message" left out, see the header).
const std::vector<PropertyInfoEntry> spinner_properties = {
    {.name = "Align",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The alignment of the spinner label.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "ButtonStyle",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The style of the spinner buttons.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "Divider",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "The divider position of the spinner.",
     .extra_data = 0,
     .types = {TypeCode::float32}},
};

enum class SpinnerDirection : std::uint8_t { increment, decrement };

}  // namespace

// Haiku's SpinnerButton.
class AbstractSpinner::Button : public View {
 public:
  Button(gfx::Rect frame, std::string_view name, SpinnerDirection direction)
      : View(frame, name,
             ResizingMode{.horizontal = HorizontalFollow::right,
                          .vertical = VerticalFollow::top},
             ViewFlag::will_draw),
        spinner_direction_(direction) {}

  void attached_to_window() override {
    parent_ = dynamic_cast<AbstractSpinner*>(parent());
    adopt_system_colors();
    View::attached_to_window();
  }

  void detached_from_window() override {
    parent_ = nullptr;
    repeater_.reset();
    View::detached_from_window();
  }

  void draw(look::DrawContext& context) override {
    gfx::Rect rect(bounds());
    if (rect.is_empty()) {
      return;
    }

    // NewGUI: a look's stepper, up above down (18.14)
    const look::ControlLook& stepper_look = look();
    if (stepper_look.has_stepper()) {
      draw_stepper(context, rect, stepper_look);
      return;
    }

    float frame_tint = is_enabled_ ? look::darken1_tint : look::no_tint;

    float fg_tint = 0.0F;
    if (!is_enabled_) {
      fg_tint = look::darken1_tint;
    } else if (is_mouse_down_) {
      fg_tint = look::darken_max_tint;
    } else {
      fg_tint = 1.777F;  // 216 --> 48.2 (48)
    }

    float bg_tint = 0.0F;
    if (is_enabled_ && is_mouse_over_) {
      bg_tint = look::darken1_tint;
    } else {
      bg_tint = look::no_tint;
    }

    const gfx::Color bg_color = view_color().value_or(
        context.palette.get(look::ColorRole::control_background));
    if (bg_color.r + bg_color.g + bg_color.b <= 128.0F / 255 * 3) {
      // if dark background make the tint lighter
      frame_tint = 2.0F - frame_tint;
      fg_tint = 2.0F - fg_tint;
      bg_tint = 2.0F - bg_tint;
    }

    look::BorderFlags borders = look::Border::top | look::Border::bottom;
    if (spinner_direction_ == SpinnerDirection::increment) {
      borders |= look::Border::right;
    } else {
      borders |= look::Border::left;
    }

    look::ControlStateFlags flags;
    if (is_mouse_down_) {
      flags |= look::ControlState::activated;
    }
    if (!is_enabled_) {
      flags |= look::ControlState::disabled;
    }

    // set buttons flags for control look
    flags |= look::ControlState::is_control;

    // draw the button
    const look::ControlLook& look = this->look();
    look.draw_button_frame(context, rect,
                           look::tint_color(bg_color, frame_tint), bg_color,
                           flags, borders);
    look.draw_button_background(
        context, rect, look::tint_color(bg_color, bg_tint), flags, borders);

    const SpinnerButtonStyle style = parent_ != nullptr
                                         ? parent_->button_style()
                                         : SpinnerButtonStyle::plus_minus;
    switch (style) {
      case SpinnerButtonStyle::horizontal_arrows: {
        const look::ArrowDirection arrow_direction =
            spinner_direction_ == SpinnerDirection::increment
                ? look::ArrowDirection::right
                : look::ArrowDirection::left;

        rect.inset_by(0.0F, 1.0F);
        look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                              fg_tint);
        break;
      }

      case SpinnerButtonStyle::vertical_arrows: {
        const look::ArrowDirection arrow_direction =
            spinner_direction_ == SpinnerDirection::increment
                ? look::ArrowDirection::up
                : look::ArrowDirection::down;

        rect.inset_by(0.0F, 1.0F);
        look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                              fg_tint);
        break;
      }

      default:
      case SpinnerButtonStyle::plus_minus:
        draw_plus_minus(context, rect);
    }
  }

  void adopt_system_colors() {
    set_view_color(look::ColorRole::control_background);
  }

  void mouse_down(gfx::Point where) override {
    View::mouse_down(where);

    if (is_enabled_ && parent_ != nullptr) {
      is_mouse_down_ = true;
      invalidate();
      set_mouse_event_mask(EventMask::pointer);
      repeater_ = std::make_unique<MessageRunner>(
          Messenger(this), Message(msg_repeat), repeat_rate);
      // The step last, and nothing of the button after it: the spinner's
      // value_changed() may remove the spinner from its parent and destroy
      // it, and this button with it.
      spinner_direction_ == SpinnerDirection::increment ? parent_->increment()
                                                        : parent_->decrement();
    }
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* message) override {
    switch (transit) {
      case MouseTransit::entered:
      case MouseTransit::inside: {
        // NewGUI: the buttons of the message being handled (Haiku:
        // mouse())
        std::int32_t buttons = 0;
        if (window() != nullptr && window()->current_message() != nullptr) {
          buttons = window()->current_message()->get_int32("buttons", 0);
        }
        const bool over = bounds().contains(where) && buttons == 0;
        if (over != is_mouse_over_) {
          is_mouse_over_ = over;
          invalidate();
        }
        break;
      }

      case MouseTransit::exited:
      case MouseTransit::outside:
        is_mouse_over_ = false;
        mouse_up({bounds().x0, bounds().y0});
        break;
    }

    View::mouse_moved(where, transit, message);
  }

  void mouse_up(gfx::Point where) override {
    is_mouse_down_ = false;
    repeater_.reset();
    invalidate();

    View::mouse_up(where);
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_repeat: {
        // the step last, as in mouse_down()
        if (is_mouse_down_ && repeater_ != nullptr && parent_ != nullptr) {
          spinner_direction_ == SpinnerDirection::increment
              ? parent_->increment()
              : parent_->decrement();
        }

        break;
      }

      default:
        View::message_received(message);
    }
  }

  [[nodiscard]] bool is_enabled() const { return is_enabled_; }

  void set_enabled(bool enable) { is_enabled_ = enable; }

  void get_accessible_info(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner offers the steps; its buttons are not exposed
    View::get_accessible_info(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  // Draws the stepper button of a look that has one (18.14).
  void draw_stepper(look::DrawContext& context, gfx::Rect& rect,
                    const look::ControlLook& stepper_look) {
    look::ControlStateFlags flags = look::ControlState::is_control;
    if (is_mouse_down_) {
      flags |= look::ControlState::activated;
    }
    if (!is_enabled_) {
      flags |= look::ControlState::disabled;
    }
    const gfx::Color base = view_color().value_or(
        context.palette.get(look::ColorRole::control_background));
    stepper_look.draw_stepper_button(
        context, rect, base, flags,
        spinner_direction_ == SpinnerDirection::increment
            ? look::ArrowDirection::up
            : look::ArrowDirection::down);
  }

  // Draws the + or - of the plus_minus style in \a rect.
  void draw_plus_minus(look::DrawContext& context, gfx::Rect rect) const {
    // NewGUI: the plain font's size; the lines in the control
    // text color (Haiku's high color)
    const float inset = std::floor(text::Font::plain().size() / 4);
    rect.inset_by(inset, inset);
    // Haiku's inclusive width and height: one less
    if (static_cast<int>(rect.width() - 1) % 2 != 0) {
      rect.x1 -= 1;
    }
    if (static_cast<int>(rect.height() - 1) % 2 != 0) {
      rect.y1 -= 1;
    }

    // draw the +/-
    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::control_text)};
    const float half_height = std::floor((rect.height() - 1) / 2);
    context.canvas.fill_rect(
        {rect.x0, rect.y0 + half_height, rect.x1, rect.y0 + half_height + 1},
        paint);
    if (spinner_direction_ == SpinnerDirection::increment) {
      const float half_width = std::floor((rect.width() - 1) / 2);
      context.canvas.fill_rect({rect.x0 + half_width, rect.y0 + 1,
                                rect.x0 + half_width + 1, rect.y1 - 1},
                               paint);
    }
  }

  SpinnerDirection spinner_direction_;
  AbstractSpinner* parent_ = nullptr;
  bool is_enabled_ = true;
  bool is_mouse_down_ = false;
  bool is_mouse_over_ = false;
  std::unique_ptr<MessageRunner> repeater_;
};

// Haiku's SpinnerTextView.
class AbstractSpinner::Field : public TextView {
 public:
  Field(gfx::Rect rect, gfx::Rect text_rect)
      : TextView(rect, "textview", text_rect, follow_all,
                 ViewFlag::will_draw | ViewFlag::navigable) {
    make_resizable(true);
  }

  void attached_to_window() override {
    parent_ = dynamic_cast<AbstractSpinner*>(parent());
    TextView::attached_to_window();
  }

  void detached_from_window() override {
    parent_ = nullptr;
    TextView::detached_from_window();
  }

  void key_down(std::string_view bytes) override {
    if (parent_ == nullptr || bytes.empty()) {
      TextView::key_down(bytes);
      return;
    }

    // NewGUI: while an input method composes, Enter, Space, Tab and the
    // arrows are its keys, as in a text field: a step would replace the
    // text under the composition, and Enter would take a number that is
    // not entered yet.
    if (is_composing()) {
      TextView::key_down(bytes);
      return;
    }

    // NewGUI: the modifiers of the message being handled (Haiku:
    // modifiers())
    std::int32_t modifiers = 0;
    if (window() != nullptr && window()->current_message() != nullptr) {
      modifiers = window()->current_message()->get_int32("modifiers", 0);
    }
    const bool control =
        ModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers))
            .has(Modifier::control);

    // Every case ends with its call: a step or the text may change the
    // value, and the spinner's value_changed() may remove the spinner from
    // its parent and destroy it, and this field with it.
    switch (bytes[0]) {
      case keys::enter:
      case keys::space:
        parent_->set_value_from_text();
        break;

      case keys::tab:
        parent_->key_down(bytes);
        break;

      case keys::left_arrow:
        if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          parent_->decrement();
        } else {
          TextView::key_down(bytes);
        }
        break;

      case keys::up_arrow:
        if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
          parent_->increment();
        } else {
          TextView::key_down(bytes);
        }
        break;

      case keys::right_arrow:
        if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          parent_->increment();
        } else {
          TextView::key_down(bytes);
        }
        break;

      case keys::down_arrow:
        if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
          parent_->decrement();
        } else {
          TextView::key_down(bytes);
        }
        break;

      default:
        TextView::key_down(bytes);
        break;
    }
  }

  void make_focus(bool focus = true) override {
    TextView::make_focus(focus);

    if (parent_ == nullptr) {
      return;
    }

    // NewGUI: the frame with the focus is the spinner's
    parent_->invalidate();

    if (focus) {
      select_all();
    } else {
      // The text last, and nothing of the field after it: it may change
      // the value, and the spinner's value_changed() may remove the
      // spinner from its parent and destroy it, and this field with it.
      parent_->set_value_from_text();
    }
  }

  void get_accessible_info(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner is the node, with the text as its value
    TextView::get_accessible_info(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  AbstractSpinner* parent_ = nullptr;
};

class AbstractSpinner::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(AbstractSpinner* parent)
      : parent_(parent), view_(parent) {}

  ~LabelLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.label_layout_item = nullptr;
    }
  }
  LabelLayoutItem(const LabelLayoutItem&) = delete;
  LabelLayoutItem& operator=(const LabelLayoutItem&) = delete;
  LabelLayoutItem(LabelLayoutItem&&) = delete;
  LabelLayoutItem& operator=(LabelLayoutItem&&) = delete;

  [[nodiscard]] gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->is_hidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override {
    frame_ = frame;
    if (parent_ != nullptr) {
      parent_->update_frame();
    }
  }

  View* view() override { return view_; }

  gfx::Size base_min_size() override {
    if (parent_ == nullptr) {
      return {0, 0};
    }

    parent_->validate_layout_data();

    if (parent_->label().empty()) {
      return {0, 0};
    }

    // NewGUI: a pixel count
    return {parent_->layout_data_.label_width +
                parent_->look().default_label_spacing(
                    text::TextSystem::get_default()) +
                1,
            parent_->layout_data_.label_height};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  layout::Alignment base_alignment() override {
    return {.horizontal = layout::HorizontalAlignment::use_full_width,
            .vertical = layout::VerticalAlignment::use_full_height};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  AbstractSpinner* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

class AbstractSpinner::TextViewLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit TextViewLayoutItem(AbstractSpinner* parent)
      : parent_(parent), view_(parent) {
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~TextViewLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.text_view_layout_item = nullptr;
    }
  }
  TextViewLayoutItem(const TextViewLayoutItem&) = delete;
  TextViewLayoutItem& operator=(const TextViewLayoutItem&) = delete;
  TextViewLayoutItem(TextViewLayoutItem&&) = delete;
  TextViewLayoutItem& operator=(TextViewLayoutItem&&) = delete;

  [[nodiscard]] gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->is_hidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override {
    frame_ = frame;
    if (parent_ != nullptr) {
      parent_->update_frame();
    }
  }

  View* view() override { return view_; }

  gfx::Size base_min_size() override {
    if (parent_ == nullptr) {
      return {0, 0};
    }

    parent_->validate_layout_data();

    return {parent_->layout_data_.text_view_width,
            parent_->layout_data_.text_view_height};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  layout::Alignment base_alignment() override {
    return {.horizontal = layout::HorizontalAlignment::use_full_width,
            .vertical = layout::VerticalAlignment::use_full_height};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  AbstractSpinner* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

AbstractSpinner::AbstractSpinner(gfx::Rect frame, std::string_view name,
                                 std::string_view label,
                                 std::unique_ptr<Message> message,
                                 ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | ViewFlag::will_draw | ViewFlag::frame_events) {
  init_object();
}

AbstractSpinner::AbstractSpinner(std::string_view name, std::string_view label,
                                 std::unique_ptr<Message> message,
                                 ViewFlags flags)
    : Control(name, label, std::move(message),
              flags | ViewFlag::will_draw | ViewFlag::frame_events) {
  init_object();
}

AbstractSpinner::~AbstractSpinner() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this spinner any more.
  if (layout_data_.label_layout_item != nullptr) {
    layout_data_.label_layout_item->parent_gone();
  }
  if (layout_data_.text_view_layout_item != nullptr) {
    layout_data_.text_view_layout_item->parent_gone();
  }
}

std::expected<void, Error> AbstractSpinner::get_supported_suites(
    Message* message) {
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = message->add_string("suites", "suite/vnd.Haiku-spinner");
      !added) {
    return added;
  }
  if (auto added = message->add_message(
          "messages", PropertyInfo(spinner_properties).to_message());
      !added) {
    return added;
  }
  return Control::get_supported_suites(message);
}

Handler* AbstractSpinner::resolve_specifier(Message* message,
                                            std::int32_t index,
                                            const Message& specifier,
                                            std::uint32_t form,
                                            std::string_view property) {
  if (PropertyInfo(spinner_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return Control::resolve_specifier(message, index, specifier, form, property);
}

void AbstractSpinner::attached_to_window() {
  // NewGUI: Control::attached_to_window() targets the window
  adopt_parent_colors();

  update_text_view_colors(is_enabled());
  text_view_->make_editable(is_enabled());

  Control::attached_to_window();

  // NewGUI: the window's look may have a stepper (18.14, L18)
  invalidate_layout();
  layout_text_view();
}

void AbstractSpinner::draw(look::DrawContext& context) {
  draw_label(context);
  draw_text_view(context);
  // NewGUI: the buttons draw themselves
}

void AbstractSpinner::frame_resized(float width, float height) {
  Control::frame_resized(width, height);

  // NewGUI: views are redrawn whole (Haiku invalidated the borders)
  invalidate();
}

void AbstractSpinner::value_changed() {
  // hook method - does nothing
}

void AbstractSpinner::message_received(Message* message) {
  if (message->what == msg_colors_updated) {
    update_text_view_colors(is_enabled());
  }

  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value()) {
      const bool get = message->what == msg_get_property;
      Message reply(msg_reply);
      std::optional<std::expected<void, Error>> result;
      if (specifier->property == "Align") {
        result = script_alignment(*message, get, reply);
      } else if (specifier->property == "ButtonStyle") {
        result = script_button_style(*message, get, reply);
      } else if (specifier->property == "Divider") {
        result = script_divider(*message, get, reply);
      }
      if (result.has_value()) {
        ngui::details::send_scripting_reply(*message, std::move(reply),
                                            *result);
        return;
      }
    }
  }

  Control::message_received(message);
}

// Scripting: gets or sets "Align"; none without data to set.
std::optional<std::expected<void, Error>> AbstractSpinner::script_alignment(
    const Message& message, bool get, Message& reply) {
  if (get) {
    return reply.add_int32("result", static_cast<std::int32_t>(alignment_));
  }
  if (const auto align = message.find_int32("data")) {
    // a number from outside: only an enumerator becomes the alignment
    if (*align < 0 ||
        *align > static_cast<std::int32_t>(
                     layout::HorizontalAlignment::use_full_width)) {
      return failure(ErrorCode::out_of_range, "no such alignment");
    }
    set_alignment(static_cast<layout::HorizontalAlignment>(*align));
    return std::expected<void, Error>();
  }
  return std::nullopt;
}

// Scripting: gets or sets "ButtonStyle"; none without data to set.
std::optional<std::expected<void, Error>> AbstractSpinner::script_button_style(
    const Message& message, bool get, Message& reply) {
  if (get) {
    return reply.add_int32("result", static_cast<std::int32_t>(button_style_));
  }
  if (const auto style = message.find_int32("data")) {
    if (*style < 0 ||
        *style > static_cast<std::int32_t>(SpinnerButtonStyle::plus_minus)) {
      return failure(ErrorCode::out_of_range, "no such button style");
    }
    set_button_style(static_cast<SpinnerButtonStyle>(*style));
    return std::expected<void, Error>();
  }
  return std::nullopt;
}

// Scripting: gets or sets "Divider"; none without data to set.
std::optional<std::expected<void, Error>> AbstractSpinner::script_divider(
    const Message& message, bool get, Message& reply) {
  if (get) {
    return reply.add_float("result", divider_);
  }
  if (const auto divider = message.find_float("data")) {
    set_divider(*divider);
    return std::expected<void, Error>();
  }
  return std::nullopt;
}

void AbstractSpinner::make_focus(bool focus) { text_view_->make_focus(focus); }

void AbstractSpinner::resize_to_preferred() {
  Control::resize_to_preferred();

  if (!label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    divider_ =
        std::ceil(ngui::details::ViewText::width(own_font(), text, label())) +
        look().default_label_spacing(text);
  } else {
    divider_ = 0.0F;
  }

  layout_text_view();
}

void AbstractSpinner::window_activated(bool active) {
  Control::window_activated(active);
  // NewGUI: views are redrawn whole
  invalidate();
}

layout::HorizontalAlignment AbstractSpinner::alignment() const {
  return alignment_;
}

void AbstractSpinner::set_alignment(layout::HorizontalAlignment align) {
  alignment_ = align;
  // NewGUI: drawn anew (Haiku waited for the next drawing)
  invalidate();
}

SpinnerButtonStyle AbstractSpinner::button_style() const {
  return button_style_;
}

void AbstractSpinner::set_button_style(SpinnerButtonStyle button_style) {
  button_style_ = button_style;
  // NewGUI: the buttons drawn anew (Haiku waited for the next drawing)
  increment_->invalidate();
  decrement_->invalidate();
}

float AbstractSpinner::divider() const { return divider_; }

void AbstractSpinner::set_divider(float position) {
  // NewGUI: a position that is no finite number keeps the divider
  // (ADR-138); the text field would be laid out from it
  if (!std::isfinite(position)) {
    return;
  }
  position = std::round(position);

  const float delta = divider_ - position;
  if (delta == 0.0F) {
    return;
  }

  divider_ = position;

  if (flags().has(ViewFlag::supports_layout)) {
    // We should never get here, since layout support means, we also
    // layout the divider, and don't use this method at all.
    relayout();
  } else {
    layout_text_view();
    invalidate();
  }
}

void AbstractSpinner::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  Control::set_enabled(enable);

  text_view_->make_editable(enable);
  ViewFlags flags = text_view_->flags();
  if (enable) {
    flags |= ViewFlag::navigable;
  } else {
    flags = ViewFlags::from_raw(flags.raw() &
                                ~ViewFlags(ViewFlag::navigable).raw());
  }
  text_view_->set_flags(flags);

  update_text_view_colors(enable);
  text_view_->invalidate();

  layout_text_view();
  invalidate();
}

void AbstractSpinner::set_label(std::string_view label) {
  Control::set_label(label);
  // NewGUI: no update_if_needed(); the layout data follows the label
  invalidate_layout();
}

bool AbstractSpinner::is_decrement_enabled() const {
  return decrement_->is_enabled();
}

void AbstractSpinner::set_decrement_enabled(bool enable) {
  if (is_decrement_enabled() == enable) {
    return;
  }

  decrement_->set_enabled(enable);
  decrement_->invalidate();
}

bool AbstractSpinner::is_increment_enabled() const {
  return increment_->is_enabled();
}

void AbstractSpinner::set_increment_enabled(bool enable) {
  if (is_increment_enabled() == enable) {
    return;
  }

  increment_->set_enabled(enable);
  increment_->invalidate();
}

gfx::Size AbstractSpinner::min_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           layout_data_.min);
}

gfx::Size AbstractSpinner::max_size() {
  validate_layout_data();

  gfx::Size max = layout_data_.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(explicit_max_size(), max);
}

gfx::Size AbstractSpinner::preferred_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           layout_data_.min);
}

layout::Alignment AbstractSpinner::layout_alignment() {
  validate_layout_data();
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(), {.horizontal = layout::HorizontalAlignment::left,
                             .vertical = layout::VerticalAlignment::middle});
}

std::unique_ptr<layout::LayoutItem>
AbstractSpinner::create_label_layout_item() {
  if (layout_data_.label_layout_item != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  layout_data_.label_layout_item = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem>
AbstractSpinner::create_text_view_layout_item() {
  if (layout_data_.text_view_layout_item != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<TextViewLayoutItem>(this);
  layout_data_.text_view_layout_item = item.get();
  return item;
}

TextView* AbstractSpinner::text_view() const { return text_view_; }

void AbstractSpinner::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::spin_button;
  info->value = text_view_->text();
  info->actions.clear(accessibility::AccessibleAction::click);
  info->actions |= accessibility::AccessibleAction::focus;
  if (is_enabled()) {
    info->actions |= accessibility::AccessibleAction::set_value;
  }
  if (is_enabled() && is_increment_enabled()) {
    info->actions |= accessibility::AccessibleAction::increment;
  }
  if (is_enabled() && is_decrement_enabled()) {
    info->actions |= accessibility::AccessibleAction::decrement;
  }
}

std::expected<void, Error> AbstractSpinner::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  switch (action) {
    case accessibility::AccessibleAction::focus:
      make_focus(true);
      return {};

    case accessibility::AccessibleAction::increment:
    case accessibility::AccessibleAction::decrement:
    case accessibility::AccessibleAction::set_value:
      break;

    default:
      return Control::perform_accessible_action(action, data);
  }

  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the spinner is disabled");
  }

  if (action == accessibility::AccessibleAction::increment) {
    if (!is_increment_enabled()) {
      return failure(ErrorCode::out_of_range, "the spinner is at its maximum");
    }
    increment();
  } else if (action == accessibility::AccessibleAction::decrement) {
    if (!is_decrement_enabled()) {
      return failure(ErrorCode::out_of_range, "the spinner is at its minimum");
    }
    decrement();
  } else {
    const auto value = data.find_string("value");
    if (!value.has_value()) {
      return failure(ErrorCode::invalid_argument, "SetValue needs a \"value\"");
    }
    text_view_->set_text(*value);
    set_value_from_text();
  }
  return {};
}

void AbstractSpinner::do_layout() {
  if (!flags().has(ViewFlag::supports_layout)) {
    return;
  }

  if (get_layout() != nullptr) {
    Control::do_layout();
    return;
  }

  validate_layout_data();

  float divider = 0;
  if (layout_data_.label_layout_item != nullptr &&
      layout_data_.text_view_layout_item != nullptr &&
      is_valid_frame(layout_data_.label_layout_item->frame()) &&
      is_valid_frame(layout_data_.text_view_layout_item->frame())) {
    divider = layout_data_.text_view_layout_item->frame().x0 -
              layout_data_.label_layout_item->frame().x0;
  } else if (layout_data_.label_width > 0) {
    divider = layout_data_.label_width +
              look().default_label_spacing(text::TextSystem::get_default());
  }
  divider_ = divider;

  layout_text_view();

  // NewGUI: views are redrawn whole
  invalidate();
}

void AbstractSpinner::layout_invalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void AbstractSpinner::draw_label(look::DrawContext& context) {
  if (label().empty()) {
    return;
  }

  validate_layout_data();

  // horizontal position
  float x = 0.0F;
  switch (alignment_) {
    case layout::HorizontalAlignment::right:
      x = divider_ - layout_data_.label_width - 3.0F;
      break;

    case layout::HorizontalAlignment::center:
      x = divider_ - std::round(layout_data_.label_width / 2.0F);
      break;

    default:
      x = 0.0F;
      break;
  }

  // vertical position
  const text::FontHeight font_height =
      ngui::details::ViewText::height(context.font, context.text);
  const gfx::Rect rect = bounds();
  const float y =
      rect.y0 +
      std::round((rect.height() - font_height.ascent - font_height.descent) /
                 2.0F) +
      font_height.ascent;

  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color high_color =
      context.palette.get(look::ColorRole::panel_text);
  look().draw_label(context, label(), base, flags, {x, y}, &high_color);
}

void AbstractSpinner::draw_text_view(look::DrawContext& context) {
  const gfx::Rect frame = text_view_->frame();
  const look::Insets margin = margin_of(look());
  gfx::Rect rect = {frame.x0 - margin.left, frame.y0 - margin.top,
                    frame.x1 + margin.right, frame.y1 + margin.bottom};
  if (rect.is_empty()) {
    return;
  }

  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  if (text_view_->is_focus() && window() != nullptr && window()->is_active()) {
    flags |= look::ControlState::focused;
  }

  look().draw_text_control_border(context, rect, base, flags);
}

void AbstractSpinner::init_object() {
  alignment_ = layout::HorizontalAlignment::left;
  button_style_ = SpinnerButtonStyle::plus_minus;

  if (!label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    divider_ = ngui::details::ViewText::width(own_font(), text, label()) +
               look().default_label_spacing(text);
  } else {
    divider_ = 0.0F;
  }

  Control::set_enabled(true);
  Control::set_value(0);

  // NewGUI: the same geometry as layout_text_view(), in pixel counts
  gfx::Rect rect(bounds());
  rect.x0 = divider_;
  gfx::Rect text_frame{};
  gfx::Rect decrement_frame{};
  gfx::Rect increment_frame{};
  geometry(rect, text_frame, decrement_frame, increment_frame);
  const gfx::Rect text_rect = {0, 0, text_frame.width(),
                               std::max(text_frame.height(), 0.0F)};
  text_view_ = dynamic_cast<Field*>(
      add_child(std::make_unique<Field>(text_frame, text_rect)));

  decrement_ = dynamic_cast<Button*>(add_child(std::make_unique<Button>(
      decrement_frame, "decrement", SpinnerDirection::decrement)));
  increment_ = dynamic_cast<Button*>(add_child(std::make_unique<Button>(
      increment_frame, "increment", SpinnerDirection::increment)));

  if (flags().has(ViewFlag::navigable)) {
    Control::set_flags(ViewFlags::from_raw(
        flags().raw() & ~ViewFlags(ViewFlag::navigable).raw()));
  }
}

void AbstractSpinner::layout_text_view() {
  gfx::Rect rect{};
  if (layout_data_.text_view_layout_item != nullptr) {
    rect = layout_data_.text_view_layout_item->frame_in_parent();
  } else {
    rect = bounds();
    rect.x0 = divider_;
  }

  gfx::Rect text_frame{};
  gfx::Rect decrement_frame{};
  gfx::Rect increment_frame{};
  geometry(rect, text_frame, decrement_frame, increment_frame);
  const float height = std::max(text_frame.height(), 0.0F);

  text_view_->move_to({text_frame.x0, text_frame.y0});
  text_view_->resize_to(text_frame.width(), height);
  text_view_->set_text_rect({0, 0, text_frame.width(), height});

  decrement_->move_to({decrement_frame.x0, decrement_frame.y0});
  decrement_->resize_to(decrement_frame.width(), decrement_frame.height());

  increment_->move_to({increment_frame.x0, increment_frame.y0});
  increment_->resize_to(increment_frame.width(), increment_frame.height());
}

// The text view's and the buttons' frames in \a rect, the spinner without
// its label. NewGUI: in pixel counts; the buttons keep Haiku's frame margin
// from the right and are as wide as a text field of that margin is high
// (Haiku's inclusive height is one less), side by side after the field; a
// look's stepper (18.14) is one button wide, the increment above the
// decrement, both as high as \a rect. The field's frame ends a pixel
// before them, and the text view lies inside it by the look's margin
// (margin_of()), so that the look's frame and focus ring fit around it as
// around a text control's.
void AbstractSpinner::geometry(const gfx::Rect& rect, gfx::Rect& text_frame,
                               gfx::Rect& decrement_frame,
                               gfx::Rect& increment_frame) const {
  const float width = std::max(rect.height() - (2 * frame_margin), 0.0F);
  const float right = rect.x1 - frame_margin;
  const float buttons = look().has_stepper() ? 1.0F : 2.0F;
  const float field_right = std::max(rect.x0, right - (buttons * width) - 1);
  const look::Insets margin = margin_of(look());
  text_frame = {rect.x0 + margin.left, rect.y0 + margin.top,
                std::max(rect.x0 + margin.left, field_right - margin.right),
                std::max(rect.y0 + margin.top, rect.y1 - margin.bottom)};
  if (look().has_stepper()) {
    const float middle = std::floor((rect.y0 + rect.y1) / 2);
    increment_frame = {right - width, rect.y0, right, middle};
    decrement_frame = {right - width, middle, right, rect.y1};
    return;
  }
  decrement_frame = {right - (2 * width), rect.y0, right - width, rect.y1};
  increment_frame = {right - width, rect.y0, right, rect.y1};
}

void AbstractSpinner::update_frame() {
  if (layout_data_.label_layout_item == nullptr ||
      layout_data_.text_view_layout_item == nullptr) {
    return;
  }

  const gfx::Rect label_frame = layout_data_.label_layout_item->frame();
  const gfx::Rect text_view_frame = layout_data_.text_view_layout_item->frame();

  if (!is_valid_frame(label_frame) || !is_valid_frame(text_view_frame)) {
    return;
  }

  // update divider
  divider_ = text_view_frame.x0 - label_frame.x0;

  const gfx::Rect frame = {std::min(text_view_frame.x0, label_frame.x0),
                           std::min(text_view_frame.y0, label_frame.y0),
                           std::max(text_view_frame.x1, label_frame.x1),
                           std::max(text_view_frame.y1, label_frame.y1)};
  move_to({frame.x0, frame.y0});
  const gfx::Rect old_bounds = bounds();
  resize_to(frame.width(), frame.height());
  const gfx::Rect new_bounds = bounds();

  // If the size changes, resize_to() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (new_bounds.width() == old_bounds.width() &&
      new_bounds.height() == old_bounds.height()) {
    relayout();
  }
}

void AbstractSpinner::update_text_view_colors(bool enable) {
  // Mimic TextField's appearance.
  const look::Palette palette = look::Palette::current();
  gfx::Color text_color = palette.get(look::ColorRole::document_text);
  gfx::Color view_color = palette.get(look::ColorRole::document_background);

  if (!enable) {
    const gfx::Color panel = this->view_color().value_or(
        palette.get(look::ColorRole::panel_background));
    view_color = compat::to_color(compat::disable_color(
        compat::to_rgb_color(panel), compat::to_rgb_color(view_color)));
    text_color = compat::to_color(compat::disable_color(
        compat::to_rgb_color(text_color), compat::to_rgb_color(panel)));
  }

  text_view_->set_view_color(view_color);
  text_view_->set_text_color(text_color);
}

void AbstractSpinner::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  if (!label().empty()) {
    const text::FontHeight font_height =
        ngui::details::ViewText::height(own_font(), text);
    layout_data_.label_width =
        ngui::details::ViewText::width(own_font(), text, label());
    // NewGUI: a pixel count
    layout_data_.label_height =
        std::ceil(font_height.ascent + font_height.descent +
                  font_height.leading) +
        1;
  } else {
    layout_data_.label_width = 0;
    layout_data_.label_height = 0;
  }

  float divider = 0;
  if (layout_data_.label_width > 0) {
    divider = std::ceil(layout_data_.label_width +
                        look().default_label_spacing(text));
  }

  if (!flags().has(ViewFlag::supports_layout)) {
    divider = std::max(divider, divider_);
  }

  const float min_text_width =
      ngui::details::ViewText::width(own_font(), text, "99999");

  // NewGUI: pixel counts, one more than Haiku's; the field's frame as a
  // text control's, with the look's margin and height (18.13)
  const look::Insets margin = margin_of(look());
  float text_view_height =
      std::ceil(text_view_->line_height(0)) + margin.top + margin.bottom + 1;
  if (const std::optional<float> height =
          look().control_height(look::ControlKind::text_control, text)) {
    text_view_height = *height;
  }
  // NewGUI: a look's stepper takes one button's width (18.14)
  const float buttons = look().has_stepper() ? 1.0F : 2.0F;
  const float text_view_width = min_text_width + margin.left + margin.right -
                                (2 * frame_margin) +
                                (text_view_height * buttons) + 1;

  layout_data_.text_view_width = text_view_width;
  layout_data_.text_view_height = text_view_height;

  gfx::Size min(text_view_width, text_view_height);
  if (divider > 0.0F) {
    min.w += divider;
  }

  min.h = std::max(layout_data_.label_height, min.h);

  layout_data_.min = min;
  layout_data_.valid = true;

  reset_layout_invalidation();
}

}  // namespace ngui::widgets
