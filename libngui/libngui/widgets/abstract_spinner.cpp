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

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

namespace {

// Haiku's margin of the text field's frame around its text view, which
// the buttons keep from the spinner's edges and sizes them by.
constexpr float frame_margin = 2.0f;

// NewGUI: how far the text view lies inside the frame the look draws
// around it, as in a text control (ControlLook::text_control_insets(), 18.13;
// Haiku's kFrameMargin by default).
look::Insets margin_of(const look::ControlLook& look) {
  return look.text_control_insets(text::TextSystem::get_default());
}

// Where a layout item has not been placed yet.
constexpr gfx::Rect no_frame = {0, 0, -1, -1};

// A button's repetition while it stays pressed (Haiku: 'rept' every 200 ms).
constexpr std::uint32_t msg_repeat = four_char_code("rept");
constexpr Clock::Time repeat_rate = std::chrono::milliseconds(200);

bool is_valid_frame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

// Ported from Haiku's sProperties ("Message" left out, see the header).
const std::vector<PropertyInfoEntry> spinner_properties = {
    {"Align",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "The alignment of the spinner label.",
     0,
     {TypeCode::int32}},
    {"ButtonStyle",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "The style of the spinner buttons.",
     0,
     {TypeCode::int32}},
    {"Divider",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "The divider position of the spinner.",
     0,
     {TypeCode::float32}},
};

enum class SpinnerDirection : std::uint8_t { increment, decrement };

}  // namespace

// #pragma mark - Button

// Haiku's SpinnerButton.
class AbstractSpinner::Button : public BView {
 public:
  Button(gfx::Rect frame, std::string_view name, SpinnerDirection direction)
      : BView(frame, name,
              BResizingMode{BHorizontalFollow::Right, BVerticalFollow::Top},
              BViewFlag::WillDraw),
        spinner_direction_(direction) {}

  void AttachedToWindow() override {
    parent_ = static_cast<AbstractSpinner*>(Parent());
    adopt_system_colors();
    BView::AttachedToWindow();
  }

  void DetachedFromWindow() override {
    parent_ = nullptr;
    repeater_.reset();
    BView::DetachedFromWindow();
  }

  void Draw(look::DrawContext& context) override {
    gfx::Rect rect(Bounds());
    if (rect.is_empty()) {
      return;
    }

    // NewGUI: a look's stepper, up above down (18.14)
    const look::ControlLook& stepper_look = Look();
    if (stepper_look.has_stepper()) {
      look::ControlStateFlags flags = look::ControlState::is_control;
      if (is_mouse_down_) {
        flags |= look::ControlState::activated;
      }
      if (!is_enabled_) {
        flags |= look::ControlState::disabled;
      }
      const gfx::Color base = ViewColor().value_or(
          context.palette.get(look::ColorRole::control_background));
      stepper_look.draw_stepper_button(
          context, rect, base, flags,
          spinner_direction_ == SpinnerDirection::increment
              ? look::ArrowDirection::up
              : look::ArrowDirection::down);
      return;
    }

    float frame_tint = is_enabled_ ? look::darken1_tint : look::no_tint;

    float fg_tint;
    if (!is_enabled_) {
      fg_tint = look::darken1_tint;
    } else if (is_mouse_down_) {
      fg_tint = look::darken_max_tint;
    } else {
      fg_tint = 1.777f;  // 216 --> 48.2 (48)
    }

    float bg_tint;
    if (is_enabled_ && is_mouse_over_) {
      bg_tint = look::darken1_tint;
    } else {
      bg_tint = look::no_tint;
    }

    const gfx::Color bg_color = ViewColor().value_or(
        context.palette.get(look::ColorRole::control_background));
    if (bg_color.r + bg_color.g + bg_color.b <= 128.0f / 255 * 3) {
      // if dark background make the tint lighter
      frame_tint = 2.0f - frame_tint;
      fg_tint = 2.0f - fg_tint;
      bg_tint = 2.0f - bg_tint;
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
    const look::ControlLook& look = Look();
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

        rect.inset_by(0.0f, 1.0f);
        look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                              fg_tint);
        break;
      }

      case SpinnerButtonStyle::vertical_arrows: {
        const look::ArrowDirection arrow_direction =
            spinner_direction_ == SpinnerDirection::increment
                ? look::ArrowDirection::up
                : look::ArrowDirection::down;

        rect.inset_by(0.0f, 1.0f);
        look.draw_arrow_shape(context, rect, bg_color, arrow_direction, {},
                              fg_tint);
        break;
      }

      default:
      case SpinnerButtonStyle::plus_minus: {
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
        context.canvas.fill_rect({rect.x0, rect.y0 + half_height, rect.x1,
                                  rect.y0 + half_height + 1},
                                 paint);
        if (spinner_direction_ == SpinnerDirection::increment) {
          const float half_width = std::floor((rect.width() - 1) / 2);
          context.canvas.fill_rect({rect.x0 + half_width, rect.y0 + 1,
                                    rect.x0 + half_width + 1, rect.y1 - 1},
                                   paint);
        }
      }
    }
  }

  void adopt_system_colors() {
    SetViewUIColor(look::ColorRole::control_background);
  }

  void MouseDown(gfx::Point where) override {
    if (is_enabled_ && parent_ != nullptr) {
      is_mouse_down_ = true;
      spinner_direction_ == SpinnerDirection::increment ? parent_->increment()
                                                        : parent_->decrement();
      Invalidate();
      SetMouseEventMask(BEventMask::Pointer);
      repeater_ = std::make_unique<MessageRunner>(
          Messenger(this), Message(msg_repeat), repeat_rate);
    }

    BView::MouseDown(where);
  }

  void MouseMoved(gfx::Point where, BMouseTransit transit,
                  const Message* message) override {
    switch (transit) {
      case BMouseTransit::Entered:
      case BMouseTransit::Inside: {
        // NewGUI: the buttons of the message being handled (Haiku:
        // GetMouse())
        std::int32_t buttons = 0;
        if (Window() != nullptr && Window()->current_message() != nullptr) {
          buttons = Window()->current_message()->get_int32("buttons", 0);
        }
        const bool over = Bounds().contains(where) && buttons == 0;
        if (over != is_mouse_over_) {
          is_mouse_over_ = over;
          Invalidate();
        }
        break;
      }

      case BMouseTransit::Exited:
      case BMouseTransit::Outside:
        is_mouse_over_ = false;
        MouseUp({Bounds().x0, Bounds().y0});
        break;
    }

    BView::MouseMoved(where, transit, message);
  }

  void MouseUp(gfx::Point where) override {
    is_mouse_down_ = false;
    repeater_.reset();
    Invalidate();

    BView::MouseUp(where);
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_repeat: {
        if (is_mouse_down_ && repeater_ != nullptr && parent_ != nullptr) {
          spinner_direction_ == SpinnerDirection::increment
              ? parent_->increment()
              : parent_->decrement();
        }

        break;
      }

      default:
        BView::message_received(message);
    }
  }

  bool is_enabled() const { return is_enabled_; }

  void set_enabled(bool enable) { is_enabled_ = enable; }

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner offers the steps; its buttons are not exposed
    BView::GetAccessibleInfo(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  SpinnerDirection spinner_direction_;
  AbstractSpinner* parent_ = nullptr;
  bool is_enabled_ = true;
  bool is_mouse_down_ = false;
  bool is_mouse_over_ = false;
  std::unique_ptr<MessageRunner> repeater_;
};

// #pragma mark - Field

// Haiku's SpinnerTextView.
class AbstractSpinner::Field : public TextView {
 public:
  Field(gfx::Rect rect, gfx::Rect text_rect)
      : TextView(rect, "textview", text_rect, kFollowAll,
                 BViewFlag::WillDraw | BViewFlag::Navigable) {
    make_resizable(true);
  }

  void AttachedToWindow() override {
    parent_ = static_cast<AbstractSpinner*>(Parent());
    TextView::AttachedToWindow();
  }

  void DetachedFromWindow() override {
    parent_ = nullptr;
    TextView::DetachedFromWindow();
  }

  void KeyDown(std::string_view bytes) override {
    if (parent_ == nullptr || bytes.empty()) {
      TextView::KeyDown(bytes);
      return;
    }

    // NewGUI: the modifiers of the message being handled (Haiku:
    // modifiers())
    std::int32_t modifiers = 0;
    if (Window() != nullptr && Window()->current_message() != nullptr) {
      modifiers = Window()->current_message()->get_int32("modifiers", 0);
    }
    const bool control =
        BModifierFlags::from_raw(static_cast<std::uint32_t>(modifiers))
            .has(BModifier::Control);

    switch (bytes[0]) {
      case keys::kEnter:
      case keys::kSpace:
        parent_->set_value_from_text();
        break;

      case keys::kTab:
        parent_->KeyDown(bytes);
        break;

      case keys::kLeftArrow:
        if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          parent_->decrement();
        } else {
          TextView::KeyDown(bytes);
        }
        break;

      case keys::kUpArrow:
        if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
          parent_->increment();
        } else {
          TextView::KeyDown(bytes);
        }
        break;

      case keys::kRightArrow:
        if (parent_->button_style() == SpinnerButtonStyle::horizontal_arrows &&
            control) {
          // need to hold down control, otherwise can't move cursor
          parent_->increment();
        } else {
          TextView::KeyDown(bytes);
        }
        break;

      case keys::kDownArrow:
        if (parent_->button_style() != SpinnerButtonStyle::horizontal_arrows) {
          parent_->decrement();
        } else {
          TextView::KeyDown(bytes);
        }
        break;

      default:
        TextView::KeyDown(bytes);
        break;
    }
  }

  void MakeFocus(bool focus = true) override {
    TextView::MakeFocus(focus);

    if (parent_ == nullptr) {
      return;
    }

    if (focus) {
      select_all();
    } else {
      parent_->set_value_from_text();
    }

    // NewGUI: the frame with the focus is the spinner's
    parent_->Invalidate();
  }

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override {
    // NewGUI: the spinner is the node, with the text as its value
    TextView::GetAccessibleInfo(info);
    if (info != nullptr) {
      info->role = accessibility::AccessibleRole::none;
    }
  }

 private:
  AbstractSpinner* parent_ = nullptr;
};

// #pragma mark - LabelLayoutItem

class AbstractSpinner::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(AbstractSpinner* parent)
      : parent_(parent), view_(parent) {}

  ~LabelLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.label_layout_item = nullptr;
    }
  }

  gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->Frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->IsHidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override {
    frame_ = frame;
    if (parent_ != nullptr) {
      parent_->update_frame();
    }
  }

  BView* view() override { return view_; }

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
                parent_->Look().default_label_spacing(
                    text::TextSystem::get_default()) +
                1,
            parent_->layout_data_.label_height};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  AbstractSpinner* parent_;
  BView* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - TextViewLayoutItem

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

  gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->Frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->IsHidden();
  }

  void set_visible(bool /* visible*/) override {}

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override {
    frame_ = frame;
    if (parent_ != nullptr) {
      parent_->update_frame();
    }
  }

  BView* view() override { return view_; }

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

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  AbstractSpinner* parent_;
  BView* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - AbstractSpinner

AbstractSpinner::AbstractSpinner(gfx::Rect frame, std::string_view name,
                                 std::string_view label,
                                 std::unique_ptr<Message> message,
                                 BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | BViewFlag::WillDraw | BViewFlag::FrameEvents) {
  init_object();
}

AbstractSpinner::AbstractSpinner(std::string_view name, std::string_view label,
                                 std::unique_ptr<Message> message,
                                 BViewFlags flags)
    : Control(name, label, std::move(message),
              flags | BViewFlag::WillDraw | BViewFlag::FrameEvents) {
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

void AbstractSpinner::AttachedToWindow() {
  // NewGUI: Control::AttachedToWindow() targets the window
  AdoptParentColors();

  update_text_view_colors(is_enabled());
  text_view_->make_editable(is_enabled());

  Control::AttachedToWindow();

  // NewGUI: the window's look may have a stepper (18.14, L18)
  InvalidateLayout();
  layout_text_view();
}

void AbstractSpinner::Draw(look::DrawContext& context) {
  draw_label(context);
  draw_text_view(context);
  // NewGUI: the buttons draw themselves
}

void AbstractSpinner::FrameResized(float width, float height) {
  Control::FrameResized(width, height);

  // NewGUI: views are redrawn whole (Haiku invalidated the borders)
  Invalidate();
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
        if (get) {
          result =
              reply.add_int32("result", static_cast<std::int32_t>(alignment_));
        } else if (const auto align = message->find_int32("data")) {
          set_alignment(static_cast<BHorizontalAlignment>(*align));
          result = std::expected<void, Error>();
        }
      } else if (specifier->property == "ButtonStyle") {
        if (get) {
          result = reply.add_int32("result",
                                   static_cast<std::int32_t>(button_style_));
        } else if (const auto style = message->find_int32("data")) {
          if (*style < 0 || *style > static_cast<std::int32_t>(
                                         SpinnerButtonStyle::plus_minus)) {
            result = failure(ErrorCode::out_of_range, "no such button style");
          } else {
            set_button_style(static_cast<SpinnerButtonStyle>(*style));
            result = std::expected<void, Error>();
          }
        }
      } else if (specifier->property == "Divider") {
        if (get) {
          result = reply.add_float("result", divider_);
        } else if (const auto divider = message->find_float("data")) {
          set_divider(*divider);
          result = std::expected<void, Error>();
        }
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

void AbstractSpinner::MakeFocus(bool focus) { text_view_->MakeFocus(focus); }

void AbstractSpinner::ResizeToPreferred() {
  Control::ResizeToPreferred();

  if (!label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    divider_ = std::ceil(detail::ViewText::Width(_OwnFont(), text, label())) +
               Look().default_label_spacing(text);
  } else {
    divider_ = 0.0f;
  }

  layout_text_view();
}

void AbstractSpinner::WindowActivated(bool active) {
  Control::WindowActivated(active);
  // NewGUI: views are redrawn whole
  Invalidate();
}

BHorizontalAlignment AbstractSpinner::alignment() const { return alignment_; }

void AbstractSpinner::set_alignment(BHorizontalAlignment align) {
  alignment_ = align;
  // NewGUI: drawn anew (Haiku waited for the next drawing)
  Invalidate();
}

SpinnerButtonStyle AbstractSpinner::button_style() const {
  return button_style_;
}

void AbstractSpinner::set_button_style(SpinnerButtonStyle button_style) {
  button_style_ = button_style;
  // NewGUI: the buttons drawn anew (Haiku waited for the next drawing)
  increment_->Invalidate();
  decrement_->Invalidate();
}

float AbstractSpinner::divider() const { return divider_; }

void AbstractSpinner::set_divider(float position) {
  position = std::round(position);

  const float delta = divider_ - position;
  if (delta == 0.0f) {
    return;
  }

  divider_ = position;

  if (Flags().has(BViewFlag::SupportsLayout)) {
    // We should never get here, since layout support means, we also
    // layout the divider, and don't use this method at all.
    Relayout();
  } else {
    layout_text_view();
    Invalidate();
  }
}

void AbstractSpinner::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  Control::set_enabled(enable);

  text_view_->make_editable(enable);
  BViewFlags flags = text_view_->Flags();
  if (enable) {
    flags |= BViewFlag::Navigable;
  } else {
    flags = BViewFlags::from_raw(flags.raw() &
                                 ~BViewFlags(BViewFlag::Navigable).raw());
  }
  text_view_->SetFlags(flags);

  update_text_view_colors(enable);
  text_view_->Invalidate();

  layout_text_view();
  Invalidate();
}

void AbstractSpinner::set_label(std::string_view label) {
  Control::set_label(label);
  // NewGUI: no UpdateIfNeeded(); the layout data follows the label
  InvalidateLayout();
}

bool AbstractSpinner::is_decrement_enabled() const {
  return decrement_->is_enabled();
}

void AbstractSpinner::set_decrement_enabled(bool enable) {
  if (is_decrement_enabled() == enable) {
    return;
  }

  decrement_->set_enabled(enable);
  decrement_->Invalidate();
}

bool AbstractSpinner::is_increment_enabled() const {
  return increment_->is_enabled();
}

void AbstractSpinner::set_increment_enabled(bool enable) {
  if (is_increment_enabled() == enable) {
    return;
  }

  increment_->set_enabled(enable);
  increment_->Invalidate();
}

gfx::Size AbstractSpinner::MinSize() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), layout_data_.min);
}

gfx::Size AbstractSpinner::MaxSize() {
  validate_layout_data();

  gfx::Size max = layout_data_.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max);
}

gfx::Size AbstractSpinner::PreferredSize() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           layout_data_.min);
}

BAlignment AbstractSpinner::LayoutAlignment() {
  validate_layout_data();
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      {BHorizontalAlignment::Left, BVerticalAlignment::Middle});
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

// #pragma mark - accessibility

void AbstractSpinner::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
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

std::expected<void, Error> AbstractSpinner::PerformAccessibleAction(
    accessibility::AccessibleAction action, const Message& data) {
  switch (action) {
    case accessibility::AccessibleAction::focus:
      MakeFocus(true);
      return {};

    case accessibility::AccessibleAction::increment:
    case accessibility::AccessibleAction::decrement:
    case accessibility::AccessibleAction::set_value:
      break;

    default:
      return Control::PerformAccessibleAction(action, data);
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

// #pragma mark - protected/private

void AbstractSpinner::DoLayout() {
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    return;
  }

  if (GetLayout() != nullptr) {
    Control::DoLayout();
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
              Look().default_label_spacing(text::TextSystem::get_default());
  }
  divider_ = divider;

  layout_text_view();

  // NewGUI: views are redrawn whole
  Invalidate();
}

void AbstractSpinner::LayoutInvalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void AbstractSpinner::draw_label(look::DrawContext& context) {
  if (label().empty()) {
    return;
  }

  validate_layout_data();

  // horizontal position
  float x;
  switch (alignment_) {
    case BHorizontalAlignment::Right:
      x = divider_ - layout_data_.label_width - 3.0f;
      break;

    case BHorizontalAlignment::Center:
      x = divider_ - std::round(layout_data_.label_width / 2.0f);
      break;

    default:
      x = 0.0f;
      break;
  }

  // vertical position
  const text::FontHeight font_height =
      detail::ViewText::Height(context.font, context.text);
  const gfx::Rect rect = Bounds();
  const float y =
      rect.y0 +
      std::round((rect.height() - font_height.ascent - font_height.descent) /
                 2.0f) +
      font_height.ascent;

  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color high_color =
      context.palette.get(look::ColorRole::panel_text);
  Look().draw_label(context, label(), base, flags, {x, y}, &high_color);
}

void AbstractSpinner::draw_text_view(look::DrawContext& context) {
  const gfx::Rect frame = text_view_->Frame();
  const look::Insets margin = margin_of(Look());
  gfx::Rect rect = {frame.x0 - margin.left, frame.y0 - margin.top,
                    frame.x1 + margin.right, frame.y1 + margin.bottom};
  if (rect.is_empty()) {
    return;
  }

  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  if (text_view_->IsFocus() && Window() != nullptr && Window()->IsActive()) {
    flags |= look::ControlState::focused;
  }

  Look().draw_text_control_border(context, rect, base, flags);
}

void AbstractSpinner::init_object() {
  alignment_ = BHorizontalAlignment::Left;
  button_style_ = SpinnerButtonStyle::plus_minus;

  if (!label().empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    divider_ = detail::ViewText::Width(_OwnFont(), text, label()) +
               Look().default_label_spacing(text);
  } else {
    divider_ = 0.0f;
  }

  Control::set_enabled(true);
  Control::set_value(0);

  // NewGUI: the same geometry as layout_text_view(), in pixel counts
  gfx::Rect rect(Bounds());
  rect.x0 = divider_;
  gfx::Rect text_frame;
  gfx::Rect decrement_frame;
  gfx::Rect increment_frame;
  geometry(rect, text_frame, decrement_frame, increment_frame);
  const gfx::Rect text_rect = {0, 0, text_frame.width(),
                               std::max(text_frame.height(), 0.0f)};
  text_view_ = static_cast<Field*>(
      AddChild(std::make_unique<Field>(text_frame, text_rect)));

  decrement_ = static_cast<Button*>(AddChild(std::make_unique<Button>(
      decrement_frame, "decrement", SpinnerDirection::decrement)));
  increment_ = static_cast<Button*>(AddChild(std::make_unique<Button>(
      increment_frame, "increment", SpinnerDirection::increment)));

  if (Flags().has(BViewFlag::Navigable)) {
    Control::SetFlags(BViewFlags::from_raw(
        Flags().raw() & ~BViewFlags(BViewFlag::Navigable).raw()));
  }
}

void AbstractSpinner::layout_text_view() {
  gfx::Rect rect;
  if (layout_data_.text_view_layout_item != nullptr) {
    rect = layout_data_.text_view_layout_item->frame_in_parent();
  } else {
    rect = Bounds();
    rect.x0 = divider_;
  }

  gfx::Rect text_frame;
  gfx::Rect decrement_frame;
  gfx::Rect increment_frame;
  geometry(rect, text_frame, decrement_frame, increment_frame);
  const float height = std::max(text_frame.height(), 0.0f);

  text_view_->MoveTo({text_frame.x0, text_frame.y0});
  text_view_->ResizeTo(text_frame.width(), height);
  text_view_->set_text_rect({0, 0, text_frame.width(), height});

  decrement_->MoveTo({decrement_frame.x0, decrement_frame.y0});
  decrement_->ResizeTo(decrement_frame.width(), decrement_frame.height());

  increment_->MoveTo({increment_frame.x0, increment_frame.y0});
  increment_->ResizeTo(increment_frame.width(), increment_frame.height());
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
  const float width = std::max(rect.height() - 2 * frame_margin, 0.0f);
  const float right = rect.x1 - frame_margin;
  const float buttons = Look().has_stepper() ? 1.0f : 2.0f;
  const float field_right = std::max(rect.x0, right - buttons * width - 1);
  const look::Insets margin = margin_of(Look());
  text_frame = {rect.x0 + margin.left, rect.y0 + margin.top,
                std::max(rect.x0 + margin.left, field_right - margin.right),
                std::max(rect.y0 + margin.top, rect.y1 - margin.bottom)};
  if (Look().has_stepper()) {
    const float middle = std::floor((rect.y0 + rect.y1) / 2);
    increment_frame = {right - width, rect.y0, right, middle};
    decrement_frame = {right - width, middle, right, rect.y1};
    return;
  }
  decrement_frame = {right - 2 * width, rect.y0, right - width, rect.y1};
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
  MoveTo({frame.x0, frame.y0});
  const gfx::Rect old_bounds = Bounds();
  ResizeTo(frame.width(), frame.height());
  const gfx::Rect new_bounds = Bounds();

  // If the size changes, ResizeTo() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (new_bounds.width() == old_bounds.width() &&
      new_bounds.height() == old_bounds.height()) {
    Relayout();
  }
}

void AbstractSpinner::update_text_view_colors(bool enable) {
  // Mimic TextField's appearance.
  const look::Palette palette = look::Palette::current();
  gfx::Color text_color = palette.get(look::ColorRole::document_text);
  gfx::Color view_color = palette.get(look::ColorRole::document_background);

  if (!enable) {
    const gfx::Color panel =
        ViewColor().value_or(palette.get(look::ColorRole::panel_background));
    view_color = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(panel), compat::ToRgbColor(view_color)));
    text_color = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(text_color), compat::ToRgbColor(panel)));
  }

  text_view_->SetViewColor(view_color);
  text_view_->set_text_color(text_color);
}

void AbstractSpinner::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  if (!label().empty()) {
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text);
    layout_data_.label_width =
        detail::ViewText::Width(_OwnFont(), text, label());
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
                        Look().default_label_spacing(text));
  }

  if (!Flags().has(BViewFlag::SupportsLayout)) {
    divider = std::max(divider, divider_);
  }

  const float min_text_width =
      detail::ViewText::Width(_OwnFont(), text, "99999");

  // NewGUI: pixel counts, one more than Haiku's; the field's frame as a
  // text control's, with the look's margin and height (18.13)
  const look::Insets margin = margin_of(Look());
  float text_view_height =
      std::ceil(text_view_->line_height(0)) + margin.top + margin.bottom + 1;
  if (const std::optional<float> height =
          Look().control_height(look::ControlKind::text_control, text)) {
    text_view_height = *height;
  }
  // NewGUI: a look's stepper takes one button's width (18.14)
  const float buttons = Look().has_stepper() ? 1.0f : 2.0f;
  const float text_view_width = min_text_width + margin.left + margin.right -
                                2 * frame_margin + text_view_height * buttons +
                                1;

  layout_data_.text_view_width = text_view_width;
  layout_data_.text_view_height = text_view_height;

  gfx::Size min(text_view_width, text_view_height);
  if (divider > 0.0f) {
    min.w += divider;
  }

  if (layout_data_.label_height > min.h) {
    min.h = layout_data_.label_height;
  }

  layout_data_.min = min;
  layout_data_.valid = true;

  ResetLayoutInvalidation();
}

}  // namespace ngui::widgets
