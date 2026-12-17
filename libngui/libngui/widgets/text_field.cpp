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
 * - set_text() has no InvokeKind() guard (NewGUI has no InvokeNotify()).
 * - The text view's colors are set whether or not the control is in a
 *   window (Haiku: in AttachedToWindow() and SetEnabled() with a window).
 * - frame_resized() is Control's: views are redrawn whole.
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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <libngui/widgets/text_field.hpp>
#include <memory>
#include <string_view>

#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/widgets/private/text_input.hpp>

namespace ngui::widgets {

namespace {

constexpr float label_input_spacing = 3;

// No frame yet (Haiku's invalid BRect()).
constexpr gfx::Rect no_frame = {0, 0, -1, -1};

bool is_valid_frame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

// Haiku's hsl_color, enough for mark_as_invalid(): \a color with the
// lightness of \a lightness_of, kept between 0.15 and 0.95.
gfx::Color with_lightness(const gfx::Color& color,
                          const gfx::Color& lightness_of) {
  const auto lightness = [](const gfx::Color& c) {
    return (std::max({c.r, c.g, c.b}) + std::min({c.r, c.g, c.b})) / 2;
  };

  // hue and saturation of color
  const float max_c = std::max({color.r, color.g, color.b});
  const float min_c = std::min({color.r, color.g, color.b});
  const float l = (max_c + min_c) / 2;
  float h = 0;
  float s = 0;
  if (max_c != min_c) {
    const float d = max_c - min_c;
    s = l > 0.5F ? d / (2 - max_c - min_c) : d / (max_c + min_c);
    if (max_c == color.r) {
      h = (color.g - color.b) / d + (color.g < color.b ? 6.0F : 0.0F);
    } else if (max_c == color.g) {
      h = (color.b - color.r) / d + 2;
    } else {
      h = (color.r - color.g) / d + 4;
    }
    h /= 6;
  }

  const float new_l = std::clamp(lightness(lightness_of), 0.15F, 0.95F);

  // back to RGB
  if (s == 0) {
    return {new_l, new_l, new_l, color.a};
  }
  const float q = new_l < 0.5F ? new_l * (1 + s) : new_l + s - (new_l * s);
  const float p = (2 * new_l) - q;
  const auto hue_to_rgb = [p, q](float t) {
    if (t < 0) {
      t += 1;
    }
    if (t > 1) {
      t -= 1;
    }
    if (t < 1.0F / 6) {
      return p + ((q - p) * 6 * t);
    }
    if (t < 0.5F) {
      return q;
    }
    if (t < 2.0F / 3) {
      return p + ((q - p) * (2.0F / 3 - t) * 6);
    }
    return p;
  };
  return {hue_to_rgb(h + (1.0F / 3)), hue_to_rgb(h), hue_to_rgb(h - (1.0F / 3)),
          color.a};
}

}  // namespace

// #pragma mark - LabelLayoutItem

class TextField::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(TextField* parent)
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

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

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
  TextField* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - TextViewLayoutItem

class TextField::TextViewLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit TextViewLayoutItem(TextField* parent)
      : parent_(parent), view_(parent) {
    // by default the part right of the divider shall have an unlimited
    // maximum width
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

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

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
    gfx::Size size = parent_->layout_data_.text_view_min;
    const look::Insets margin = parent_->margin();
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

  layout::Alignment base_alignment() override {
    return {.horizontal = layout::HorizontalAlignment::use_full_width,
            .vertical = layout::VerticalAlignment::use_full_height};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  TextField* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - TextField

TextField::TextField(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::string_view text,
                     std::unique_ptr<Message> message,
                     ResizingMode resizing_mode, ViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | ViewFlag::frame_events) {
  init_data(label);
  init_text(text);
  validate_layout();
}

TextField::TextField(std::string_view name, std::string_view label,
                     std::string_view text, std::unique_ptr<Message> message,
                     ViewFlags flags)
    : Control(name, label, std::move(message), flags | ViewFlag::frame_events) {
  init_data(label);
  init_text(text);
  validate_layout();
}

TextField::TextField(std::string_view label, std::string_view text,
                     std::unique_ptr<Message> message)
    : Control(
          std::string_view{}, label, std::move(message),
          ViewFlag::will_draw | ViewFlag::navigable | ViewFlag::frame_events) {
  init_data(label);
  init_text(text);
  validate_layout();
}

TextField::~TextField() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this part of the control any more.
  if (layout_data_.label_layout_item != nullptr) {
    layout_data_.label_layout_item->parent_gone();
  }
  if (layout_data_.text_view_layout_item != nullptr) {
    layout_data_.text_view_layout_item->parent_gone();
  }
}

void TextField::set_text(std::string_view text) {
  text_->set_text_quietly(text);

  if (text_->is_focus()) {
    text_->set_initial_text();
    text_->select_all();
  }

  text_->invalidate();
}

std::string_view TextField::text() const { return text_->text(); }

std::int32_t TextField::text_length() const { return text_->text_length(); }

void TextField::mark_as_invalid(bool invalid) {
  const look::ControlStateFlags look = look_;

  if (invalid) {
    look_ |= look::ControlState::invalid;
  } else {
    look_ = look::ControlStateFlags::from_raw(
        look_.raw() &
        ~look::ControlStateFlags(look::ControlState::invalid).raw());
  }

  if (look != look_) {
    update_text_view_colors(is_enabled());
    invalidate();
  }
}

TextView* TextField::text_view() const { return text_; }

void TextField::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* TextField::modification_message() const {
  return modification_message_.get();
}

void TextField::set_alignment(layout::HorizontalAlignment label_alignment,
                              layout::HorizontalAlignment text_alignment) {
  text_->set_alignment(text_alignment);

  if (label_align_ != label_alignment) {
    label_align_ = label_alignment;
    invalidate();
  }
}

void TextField::get_alignment(layout::HorizontalAlignment* label,
                              layout::HorizontalAlignment* text) const {
  if (label != nullptr) {
    *label = label_align_;
  }
  if (text != nullptr) {
    *text = text_->alignment();
  }
}

void TextField::set_divider(float position) {
  divider_ = std::floor(position + 0.5F);

  layout_text_view();

  if (window() != nullptr) {
    text_->invalidate();
    invalidate();
  }
}

float TextField::divider() const { return divider_; }

void TextField::draw(look::DrawContext& context) {
  const bool enabled = is_enabled();
  const bool active =
      text_->is_focus() && window() != nullptr && window()->is_active();

  const gfx::Rect text_frame = text_->frame();
  const look::Insets margin = this->margin();
  gfx::Rect rect = {text_frame.x0 - margin.left, text_frame.y0 - margin.top,
                    text_frame.x1 + margin.right,
                    text_frame.y1 + margin.bottom};
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);

  look::ControlStateFlags flags = look_;
  if (!enabled) {
    flags |= look::ControlState::disabled;
  }

  if (active) {
    flags |= look::ControlState::focused;
  }

  const look::ControlLook& look = this->look();
  look.draw_text_control_border(context, rect, base, flags);

  if (!label().empty()) {
    gfx::Rect label_rect{};
    if (layout_data_.label_layout_item != nullptr) {
      label_rect = layout_data_.label_layout_item->frame_in_parent();
    } else {
      // Haiku's inclusive right edge, one less
      label_rect = bounds();
      label_rect.x1 = divider_ - label_input_spacing + 1;
    }

    look.draw_label(
        context, label(), label_rect, base, flags,
        layout::Alignment{.horizontal = label_align_,
                          .vertical = layout::VerticalAlignment::middle},
        &text);
  }
}

void TextField::mouse_down(gfx::Point /* where*/) {
  if (!text_->is_focus()) {
    text_->make_focus(true);
  }
}

void TextField::attached_to_window() {
  Control::attached_to_window();

  update_text_view_colors(is_enabled());
  text_->make_editable(is_enabled());

  // NewGUI: the window's look may size it otherwise than the look it was
  // made with (18.13)
  invalidate_layout();
}

void TextField::make_focus(bool state) {
  if (state != text_->is_focus()) {
    text_->make_focus(state);

    if (state) {
      text_->select_all();
    }
  }
}

void TextField::set_enabled(bool enable) {
  if (is_enabled() == enable) {
    return;
  }

  text_->make_editable(enable);
  if (enable) {
    text_->set_flags(text_->flags() | ViewFlag::navigable);
  } else {
    text_->set_flags(ViewFlags::from_raw(
        text_->flags().raw() & ~ViewFlags(ViewFlag::navigable).raw()));
  }

  update_text_view_colors(enable);

  text_->invalidate();

  Control::set_enabled(enable);
}

void TextField::window_activated(bool active) {
  Control::window_activated(active);

  if (text_->is_focus()) {
    // invalidate to remove/show focus indication
    invalidate();
    text_->invalidate();
  }
}

void TextField::get_preferred_size(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    float min_width = layout_data_.min.w;
    if (label().empty() && !flags().has(ViewFlag::supports_layout)) {
      min_width = std::max(min_width, bounds().width());
    }
    *width = min_width;
  }

  if (height != nullptr) {
    *height = layout_data_.min.h;
  }
}

void TextField::resize_to_preferred() {
  View::resize_to_preferred();

  divider_ = 0.0F;
  if (!label().empty()) {
    divider_ = std::ceil(ngui::details::ViewText::width(
                   own_font(), text::TextSystem::get_default(), label())) +
               2.0F;
  }

  layout_text_view();
}

gfx::Size TextField::min_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           layout_data_.min);
}

gfx::Size TextField::max_size() {
  validate_layout_data();

  gfx::Size max = layout_data_.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(explicit_max_size(), max);
}

gfx::Size TextField::preferred_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           layout_data_.min);
}

layout::Alignment TextField::layout_alignment() {
  validate_layout_data();
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(), {.horizontal = layout::HorizontalAlignment::left,
                             .vertical = layout::VerticalAlignment::middle});
}

std::unique_ptr<layout::LayoutItem> TextField::create_label_layout_item() {
  if (layout_data_.label_layout_item != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  layout_data_.label_layout_item = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem> TextField::create_text_view_layout_item() {
  if (layout_data_.text_view_layout_item != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<TextViewLayoutItem>(this);
  layout_data_.text_view_layout_item = item.get();
  return item;
}

void TextField::layout_invalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void TextField::do_layout() {
  // Bail out, if we shan't do layout.
  if (!flags().has(ViewFlag::supports_layout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (get_layout() != nullptr) {
    View::do_layout();
    return;
  }

  validate_layout_data();

  // validate current size
  gfx::Size size = {bounds().width(), bounds().height()};
  size.w = std::max(size.w, layout_data_.min.w);

  size.h = std::max(size.h, layout_data_.min.h);

  gfx::Rect text_frame{};

  // divider
  float divider = 0;
  if (layout_data_.text_view_layout_item != nullptr) {
    if (layout_data_.label_layout_item != nullptr) {
      // We have layout items. They define the divider location.
      divider = std::abs(layout_data_.text_view_layout_item->frame().x0 -
                         layout_data_.label_layout_item->frame().x0);
    }
    text_frame = layout_data_.text_view_layout_item->frame_in_parent();
  } else {
    if (layout_data_.label_width > 0) {
      divider = layout_data_.label_width +
                look().default_label_spacing(text::TextSystem::get_default());
    }
    text_frame = {divider, 0, size.w, size.h};
  }

  // place the text view and set the divider
  const look::Insets margin = this->margin();
  text_frame = {text_frame.x0 + margin.left, text_frame.y0 + margin.top,
                text_frame.x1 - margin.right, text_frame.y1 - margin.bottom};
  layout::LayoutUtils::align_in_frame(text_, text_frame);
  text_->set_text_rect({0, 0, text_frame.width(), text_frame.height()});

  divider_ = divider;

  invalidate();
}

// #pragma mark - private

void TextField::update_text_view_colors(bool enable) {
  const look::Palette palette = look::Palette::current();
  gfx::Color text_color = palette.get(look::ColorRole::document_text);
  gfx::Color view_color = palette.get(look::ColorRole::document_background);
  const gfx::Color panel = this->view_color().value_or(
      palette.get(look::ColorRole::panel_background));

  if (!enable) {
    text_color = compat::to_color(compat::disable_color(
        compat::to_rgb_color(text_color), compat::to_rgb_color(panel)));
    view_color = compat::to_color(compat::disable_color(
        compat::to_rgb_color(panel), compat::to_rgb_color(view_color)));
  } else if (look_.has(look::ControlState::invalid)) {
    view_color =
        with_lightness(palette.get(look::ColorRole::failure), view_color);
  }

  text_->set_text_color(text_color);
  text_->set_view_color(view_color);
}

void TextField::init_data(std::string_view label) {
  text_ = nullptr;
  modification_message_.reset();
  label_align_ = layout::HorizontalAlignment::left;
  divider_ = 0.0F;
  layout_data_ = LayoutData();

  // NewGUI: Haiku's Width() is one less than the pixel count
  if (!label.empty()) {
    divider_ = std::floor((bounds().width() - 1) / 2.0F);
  }

  look_ = {};
}

void TextField::init_text(std::string_view initial_text) {
  const gfx::Rect bounds = this->bounds();
  const look::Insets margin = this->margin();
  const gfx::Rect frame = {divider_ + margin.left, bounds.y0 + margin.top,
                           bounds.x1 - margin.right, bounds.y1 - margin.bottom};
  const gfx::Rect text_rect = {0, 0, std::max(frame.width(), 0.0F),
                               std::max(frame.height(), 0.0F)};

  ViewFlags flags = ViewFlag::will_draw | ViewFlag::frame_events;
  if (this->flags().has(ViewFlag::navigable)) {
    flags |= ViewFlag::navigable;
  }
  auto text = std::make_unique<details::TextInput>(
      frame, text_rect,
      ResizingMode{.horizontal = HorizontalFollow::left_right,
                   .vertical = VerticalFollow::top_bottom},
      flags);
  text_ = dynamic_cast<details::TextInput*>(add_child(std::move(text)));

  TextField::set_text(initial_text);
  text_->set_alignment(layout::HorizontalAlignment::left);

  // Although this is not strictly initializing the text view,
  // it cannot be done while fText is NULL, so it resides here.
  if (this->flags().has(ViewFlag::navigable)) {
    View::set_flags(ViewFlags::from_raw(this->flags().raw() &
                                        ~ViewFlags(ViewFlag::navigable).raw()));
  }

  update_text_view_colors(is_enabled());
}

void TextField::validate_layout() {
  validate_layout_data();

  resize_to(bounds().width(), layout_data_.min.h);

  layout_text_view();
}

void TextField::layout_text_view() {
  gfx::Rect frame{};
  if (layout_data_.text_view_layout_item != nullptr) {
    frame = layout_data_.text_view_layout_item->frame_in_parent();
  } else {
    frame = bounds();
    frame.x0 = divider_;
  }

  // apply the frame margin
  const look::Insets margin = this->margin();
  frame = {frame.x0 + margin.left, frame.y0 + margin.top,
           frame.x1 - margin.right, frame.y1 - margin.bottom};

  text_->move_to({frame.x0, frame.y0});
  text_->resize_to(std::max(frame.width(), 0.0F),
                   std::max(frame.height(), 0.0F));
}

void TextField::update_frame() {
  if (layout_data_.text_view_layout_item == nullptr) {
    return;
  }

  const gfx::Rect text_frame = layout_data_.text_view_layout_item->frame();
  gfx::Rect label_frame = no_frame;
  if (layout_data_.label_layout_item != nullptr) {
    label_frame = layout_data_.label_layout_item->frame();
  }

  gfx::Rect frame{};
  if (is_valid_frame(label_frame)) {
    frame = {std::min(text_frame.x0, label_frame.x0),
             std::min(text_frame.y0, label_frame.y0),
             std::max(text_frame.x1, label_frame.x1),
             std::max(text_frame.y1, label_frame.y1)};

    // update divider
    divider_ = std::abs(text_frame.x0 - label_frame.x0);
  } else {
    frame = text_frame;
    divider_ = 0;
  }

  // update our frame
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

// The margin between the border and the text view: the look's (18.13),
// Haiku's kFrameMargin of 2 by default.
look::Insets TextField::margin() const {
  return look().text_control_insets(text::TextSystem::get_default());
}

void TextField::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const text::TextSystem& system = text::TextSystem::get_default();
  if (!label().empty()) {
    const text::FontHeight fh =
        ngui::details::ViewText::height(own_font(), system);
    layout_data_.label_width =
        std::ceil(ngui::details::ViewText::width(own_font(), system, label()));
    // NewGUI: a pixel count, one more than Haiku's height
    layout_data_.label_height =
        std::ceil(fh.ascent) + std::ceil(fh.descent) + 1;
  } else {
    layout_data_.label_width = 0;
    layout_data_.label_height = 0;
  }

  // compute the minimal divider
  float divider = 0;
  if (layout_data_.label_width > 0) {
    divider = layout_data_.label_width + look().default_label_spacing(system);
  }

  // If we shan't do real layout, we let the current divider take influence.
  if (!flags().has(ViewFlag::supports_layout)) {
    divider = std::max(divider, divider_);
  }

  // get the minimal (== preferred) text view size
  layout_data_.text_view_min = text_->min_size();
  // NewGUI: the look may set the height with the frame (18.13)
  const look::Insets margin = this->margin();
  if (const std::optional<float> height =
          look().control_height(look::ControlKind::text_control, system)) {
    layout_data_.text_view_min.h =
        std::max(0.0F, *height - margin.top - margin.bottom);
  }

  // compute our minimal (== preferred) size
  gfx::Size min(layout_data_.text_view_min);
  min.w += margin.left + margin.right;
  min.h += margin.top + margin.bottom;

  if (divider > 0) {
    min.w += divider;
  }

  min.h = std::max(layout_data_.label_height, min.h);

  layout_data_.min = min;

  layout_data_.valid = true;
  reset_layout_invalidation();
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/TextControl.cpp (commit
// b1d497bb69): the text as "Value"; "Text" as the specification names it
// (20.7).
const std::vector<PropertyInfoEntry> text_control_properties = {
    {.name = "Value",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its text.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "Text",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its text.",
     .extra_data = 0,
     .types = {TypeCode::string}},
};

}  // namespace

void TextField::message_received(Message* message) {
  if ((message->what == msg_get_property ||
       message->what == msg_set_property) &&
      message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value() &&
        (specifier->property == "Value" || specifier->property == "Text")) {
      Message reply(msg_reply);
      if (message->what == msg_get_property) {
        // Do not allow stealing passwords via scripting (Haiku's
        // BTextView)
        if (text_view()->is_typing_hidden()) {
          reply_scripting_error(*message,
                                Error{.code = ErrorCode::not_supported,
                                      .message = "the text is hidden"});
          return;
        }
        const auto added = reply.add_string("result", text());
        ngui::details::send_scripting_reply(*message, std::move(reply), added);
        return;
      }
      if (const auto text = message->find_string("data")) {
        set_text(*text);
        ngui::details::send_scripting_reply(*message, std::move(reply), {});
        return;
      }
    }
  }
  // the text view's colors of the application's new colors
  if (message->what == msg_colors_updated) {
    update_text_view_colors(is_enabled());
  }
  // NewGUI: the look's font may be another (LookInfo::fonts): without a
  // layout the control takes the height its constructor gives it now
  // (18.7), measured after its text view took the new fonts (the views
  // hear it parents first)
  if (message->what == msg_look_changed) {
    text_->message_received(message);
    if (!flags().has(ViewFlag::supports_layout)) {
      validate_layout();
    }
  }
  Control::message_received(message);
}

Handler* TextField::resolve_specifier(Message* message, std::int32_t index,
                                      const Message& specifier,
                                      std::uint32_t form,
                                      std::string_view property) {
  if (PropertyInfo(text_control_properties)
          .find_match(*message, 0, form, property) >= 0) {
    return this;
  }
  return Control::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> TextField::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-text-control");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(text_control_properties).to_message());
      !added) {
    return added;
  }
  return Control::get_supported_suites(data);
}

// #pragma mark - accessibility

void TextField::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Control::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  const TextView* text = text_view();
  const bool hidden = text != nullptr && text->is_typing_hidden();
  info->role = hidden ? accessibility::AccessibleRole::password_input
                      : accessibility::AccessibleRole::text_input;
  if (!hidden && text != nullptr) {
    info->value = text->text();
  }
  if (text != nullptr) {
    text->get_accessible_text(nullptr, &info->text_selection);
    if (text->is_selectable()) {
      info->actions |= accessibility::AccessibleAction::set_text_selection;
    }
    if (text->is_editable()) {
      info->actions |= accessibility::AccessibleAction::replace_selected_text;
    }
  }
  if (text != nullptr && !text->is_editable()) {
    info->states |= accessibility::AccessibleState::read_only;
  }
  if (is_enabled()) {
    info->states |= accessibility::AccessibleState::focusable;
    info->actions |= accessibility::AccessibleAction::focus;
    if (text != nullptr && text->is_editable()) {
      info->actions |= accessibility::AccessibleAction::set_value;
    }
  }
}

std::expected<void, Error> TextField::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the text control is disabled");
  }
  TextView* text = text_view();
  switch (action) {
    case accessibility::AccessibleAction::click:
    case accessibility::AccessibleAction::focus:
      text->make_focus(true);
      return {};
    case accessibility::AccessibleAction::set_value: {
      const auto value = data.find_string("value");
      if (!value.has_value()) {
        return failure(ErrorCode::invalid_argument,
                       "SetValue needs a \"value\"");
      }
      if (!text->is_editable()) {
        return failure(ErrorCode::not_supported, "the text cannot be edited");
      }
      // NewGUI: typed by the text view, under its max_bytes() and
      // disallow_char() (open question Q16 of the defect analysis); the
      // rest as set_text()
      if (auto typed = text->perform_accessible_action(action, data);
          !typed.has_value()) {
        return typed;
      }
      if (text_->is_focus()) {
        text_->set_initial_text();
        text_->select_all();
      }
      text_->invalidate();
      (void)invoke();
      return {};
    }
    case accessibility::AccessibleAction::set_text_selection:
    case accessibility::AccessibleAction::replace_selected_text:
      return text->perform_accessible_action(action, data);
    default:
      // NOLINTNEXTLINE(bugprone-parent-virtual-call): Control adds only Click
      return View::perform_accessible_action(action, data);
  }
}

void TextField::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  const TextView* text = text_view();
  if (items == nullptr || text == nullptr) {
    return;
  }
  // the text view's runs, moved into the control's coordinates
  const std::size_t first = items->size();
  text->get_accessible_text(items, nullptr);
  const gfx::Point origin = text->frame().left_top();
  for (std::size_t i = first; i < items->size(); i++) {
    (*items)[i].frame.offset_by(origin.x, origin.y);
  }
}

}  // namespace ngui::widgets
