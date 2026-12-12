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
 * - FrameResized() is Control's: views are redrawn whole.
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

#include <libngui/widgets/text_field.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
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
    s = l > 0.5f ? d / (2 - max_c - min_c) : d / (max_c + min_c);
    if (max_c == color.r) {
      h = (color.g - color.b) / d + (color.g < color.b ? 6.0f : 0.0f);
    } else if (max_c == color.g) {
      h = (color.b - color.r) / d + 2;
    } else {
      h = (color.r - color.g) / d + 4;
    }
    h /= 6;
  }

  const float new_l = std::clamp(lightness(lightness_of), 0.15f, 0.95f);

  // back to RGB
  if (s == 0) {
    return {new_l, new_l, new_l, color.a};
  }
  const float q = new_l < 0.5f ? new_l * (1 + s) : new_l + s - new_l * s;
  const float p = 2 * new_l - q;
  const auto hue_to_rgb = [p, q](float t) {
    if (t < 0) {
      t += 1;
    }
    if (t > 1) {
      t -= 1;
    }
    if (t < 1.0f / 6) {
      return p + (q - p) * 6 * t;
    }
    if (t < 0.5f) {
      return q;
    }
    if (t < 2.0f / 3) {
      return p + (q - p) * (2.0f / 3 - t) * 6;
    }
    return p;
  };
  return {hue_to_rgb(h + 1.0f / 3), hue_to_rgb(h), hue_to_rgb(h - 1.0f / 3),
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

  gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->Frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->IsHidden();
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
  TextField* parent_;
  BView* view_;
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

  gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->Frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->IsHidden();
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

  BView* view() override { return view_; }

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

  BAlignment base_alignment() override {
    return {BHorizontalAlignment::UseFullWidth,
            BVerticalAlignment::UseFullHeight};
  }

  void parent_gone() { parent_ = nullptr; }

 private:
  TextField* parent_;
  BView* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - TextField

TextField::TextField(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::string_view text,
                     std::unique_ptr<Message> message,
                     BResizingMode resizing_mode, BViewFlags flags)
    : Control(frame, name, label, std::move(message), resizing_mode,
              flags | BViewFlag::FrameEvents) {
  _InitData(label);
  init_text(text);
  validate_layout();
}

TextField::TextField(std::string_view name, std::string_view label,
                     std::string_view text, std::unique_ptr<Message> message,
                     BViewFlags flags)
    : Control(name, label, std::move(message), flags | BViewFlag::FrameEvents) {
  _InitData(label);
  init_text(text);
  validate_layout();
}

TextField::TextField(std::string_view label, std::string_view text,
                     std::unique_ptr<Message> message)
    : Control(
          std::string_view{}, label, std::move(message),
          BViewFlag::WillDraw | BViewFlag::Navigable | BViewFlag::FrameEvents) {
  _InitData(label);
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
  text_->set_text(text);

  if (text_->IsFocus()) {
    text_->set_initial_text();
    text_->select_all();
  }

  text_->Invalidate();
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
    Invalidate();
  }
}

TextView* TextField::text_view() const { return text_; }

void TextField::set_modification_message(std::unique_ptr<Message> message) {
  modification_message_ = std::move(message);
}

Message* TextField::modification_message() const {
  return modification_message_.get();
}

void TextField::set_alignment(BHorizontalAlignment label_alignment,
                              BHorizontalAlignment text_alignment) {
  text_->set_alignment(text_alignment);

  if (label_align_ != label_alignment) {
    label_align_ = label_alignment;
    Invalidate();
  }
}

void TextField::get_alignment(BHorizontalAlignment* label,
                              BHorizontalAlignment* text) const {
  if (label != nullptr) {
    *label = label_align_;
  }
  if (text != nullptr) {
    *text = text_->alignment();
  }
}

void TextField::set_divider(float position) {
  divider_ = std::floor(position + 0.5f);

  layout_text_view();

  if (Window() != nullptr) {
    text_->Invalidate();
    Invalidate();
  }
}

float TextField::divider() const { return divider_; }

void TextField::Draw(look::DrawContext& context) {
  const bool enabled = is_enabled();
  const bool active =
      text_->IsFocus() && Window() != nullptr && Window()->IsActive();

  const gfx::Rect text_frame = text_->Frame();
  const look::Insets margin = this->margin();
  gfx::Rect rect = {text_frame.x0 - margin.left, text_frame.y0 - margin.top,
                    text_frame.x1 + margin.right,
                    text_frame.y1 + margin.bottom};
  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const gfx::Color text = context.palette.get(look::ColorRole::panel_text);

  look::ControlStateFlags flags = look_;
  if (!enabled) {
    flags |= look::ControlState::disabled;
  }

  if (active) {
    flags |= look::ControlState::focused;
  }

  const look::ControlLook& look = Look();
  look.draw_text_control_border(context, rect, base, flags);

  if (!label().empty()) {
    gfx::Rect label_rect;
    if (layout_data_.label_layout_item != nullptr) {
      label_rect = layout_data_.label_layout_item->frame_in_parent();
    } else {
      // Haiku's inclusive right edge, one less
      label_rect = Bounds();
      label_rect.x1 = divider_ - label_input_spacing + 1;
    }

    look.draw_label(context, label(), label_rect, base, flags,
                    BAlignment{label_align_, BVerticalAlignment::Middle},
                    &text);
  }
}

void TextField::MouseDown(gfx::Point /* where*/) {
  if (!text_->IsFocus()) {
    text_->MakeFocus(true);
  }
}

void TextField::AttachedToWindow() {
  Control::AttachedToWindow();

  update_text_view_colors(is_enabled());
  text_->make_editable(is_enabled());

  // NewGUI: the window's look may size it otherwise than the look it was
  // made with (18.13)
  InvalidateLayout();
}

void TextField::MakeFocus(bool state) {
  if (state != text_->IsFocus()) {
    text_->MakeFocus(state);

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
    text_->SetFlags(text_->Flags() | BViewFlag::Navigable);
  } else {
    text_->SetFlags(BViewFlags::from_raw(
        text_->Flags().raw() & ~BViewFlags(BViewFlag::Navigable).raw()));
  }

  update_text_view_colors(enable);

  text_->Invalidate();

  Control::set_enabled(enable);
}

void TextField::WindowActivated(bool active) {
  Control::WindowActivated(active);

  if (text_->IsFocus()) {
    // invalidate to remove/show focus indication
    Invalidate();
    text_->Invalidate();
  }
}

void TextField::GetPreferredSize(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    float min_width = layout_data_.min.w;
    if (label().empty() && !Flags().has(BViewFlag::SupportsLayout)) {
      min_width = std::max(min_width, Bounds().width());
    }
    *width = min_width;
  }

  if (height != nullptr) {
    *height = layout_data_.min.h;
  }
}

void TextField::ResizeToPreferred() {
  BView::ResizeToPreferred();

  divider_ = 0.0f;
  if (!label().empty()) {
    divider_ = std::ceil(detail::ViewText::Width(
                   _OwnFont(), text::TextSystem::get_default(), label())) +
               2.0f;
  }

  layout_text_view();
}

gfx::Size TextField::MinSize() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), layout_data_.min);
}

gfx::Size TextField::MaxSize() {
  validate_layout_data();

  gfx::Size max = layout_data_.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), max);
}

gfx::Size TextField::PreferredSize() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           layout_data_.min);
}

BAlignment TextField::LayoutAlignment() {
  validate_layout_data();
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(),
      {BHorizontalAlignment::Left, BVerticalAlignment::Middle});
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

void TextField::LayoutInvalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void TextField::DoLayout() {
  // Bail out, if we shan't do layout.
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (GetLayout() != nullptr) {
    BView::DoLayout();
    return;
  }

  validate_layout_data();

  // validate current size
  gfx::Size size = {Bounds().width(), Bounds().height()};
  if (size.w < layout_data_.min.w) {
    size.w = layout_data_.min.w;
  }

  if (size.h < layout_data_.min.h) {
    size.h = layout_data_.min.h;
  }

  gfx::Rect text_frame;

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
                Look().default_label_spacing(text::TextSystem::get_default());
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

  Invalidate();
}

// #pragma mark - private

void TextField::update_text_view_colors(bool enable) {
  const look::Palette palette = look::Palette::current();
  gfx::Color text_color = palette.get(look::ColorRole::document_text);
  gfx::Color view_color = palette.get(look::ColorRole::document_background);
  const gfx::Color panel =
      ViewColor().value_or(palette.get(look::ColorRole::panel_background));

  if (!enable) {
    text_color = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(text_color), compat::ToRgbColor(panel)));
    view_color = compat::ToColor(compat::disable_color(
        compat::ToRgbColor(panel), compat::ToRgbColor(view_color)));
  } else if (look_.has(look::ControlState::invalid)) {
    view_color =
        with_lightness(palette.get(look::ColorRole::failure), view_color);
  }

  text_->set_text_color(text_color);
  text_->SetViewColor(view_color);
}

void TextField::_InitData(std::string_view label) {
  text_ = nullptr;
  modification_message_.reset();
  label_align_ = BHorizontalAlignment::Left;
  divider_ = 0.0f;
  layout_data_ = LayoutData();

  // NewGUI: Haiku's Width() is one less than the pixel count
  if (!label.empty()) {
    divider_ = std::floor((Bounds().width() - 1) / 2.0f);
  }

  look_ = {};
}

void TextField::init_text(std::string_view initial_text) {
  const gfx::Rect bounds = Bounds();
  const look::Insets margin = this->margin();
  const gfx::Rect frame = {divider_ + margin.left, bounds.y0 + margin.top,
                           bounds.x1 - margin.right, bounds.y1 - margin.bottom};
  const gfx::Rect text_rect = {0, 0, std::max(frame.width(), 0.0f),
                               std::max(frame.height(), 0.0f)};

  BViewFlags flags = BViewFlag::WillDraw | BViewFlag::FrameEvents;
  if (Flags().has(BViewFlag::Navigable)) {
    flags |= BViewFlag::Navigable;
  }
  auto text = std::make_unique<details::TextInput>(
      frame, text_rect,
      BResizingMode{BHorizontalFollow::LeftRight, BVerticalFollow::TopBottom},
      flags);
  text_ = static_cast<details::TextInput*>(AddChild(std::move(text)));

  set_text(initial_text);
  text_->set_alignment(BHorizontalAlignment::Left);

  // Although this is not strictly initializing the text view,
  // it cannot be done while fText is NULL, so it resides here.
  if (Flags().has(BViewFlag::Navigable)) {
    BView::SetFlags(BViewFlags::from_raw(
        Flags().raw() & ~BViewFlags(BViewFlag::Navigable).raw()));
  }

  update_text_view_colors(is_enabled());
}

void TextField::validate_layout() {
  validate_layout_data();

  ResizeTo(Bounds().width(), layout_data_.min.h);

  layout_text_view();
}

void TextField::layout_text_view() {
  gfx::Rect frame;
  if (layout_data_.text_view_layout_item != nullptr) {
    frame = layout_data_.text_view_layout_item->frame_in_parent();
  } else {
    frame = Bounds();
    frame.x0 = divider_;
  }

  // apply the frame margin
  const look::Insets margin = this->margin();
  frame = {frame.x0 + margin.left, frame.y0 + margin.top,
           frame.x1 - margin.right, frame.y1 - margin.bottom};

  text_->MoveTo({frame.x0, frame.y0});
  text_->ResizeTo(std::max(frame.width(), 0.0f),
                  std::max(frame.height(), 0.0f));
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

  gfx::Rect frame;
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

// The margin between the border and the text view: the look's (18.13),
// Haiku's kFrameMargin of 2 by default.
look::Insets TextField::margin() const {
  return Look().text_control_insets(text::TextSystem::get_default());
}

void TextField::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const text::TextSystem& system = text::TextSystem::get_default();
  if (!label().empty()) {
    const text::FontHeight fh = detail::ViewText::Height(_OwnFont(), system);
    layout_data_.label_width =
        std::ceil(detail::ViewText::Width(_OwnFont(), system, label()));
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
    divider = layout_data_.label_width + Look().default_label_spacing(system);
  }

  // If we shan't do real layout, we let the current divider take influence.
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    divider = std::max(divider, divider_);
  }

  // get the minimal (== preferred) text view size
  layout_data_.text_view_min = text_->MinSize();
  // NewGUI: the look may set the height with the frame (18.13)
  const look::Insets margin = this->margin();
  if (const std::optional<float> height =
          Look().control_height(look::ControlKind::text_control, system)) {
    layout_data_.text_view_min.h =
        std::max(0.0f, *height - margin.top - margin.bottom);
  }

  // compute our minimal (== preferred) size
  gfx::Size min(layout_data_.text_view_min);
  min.w += margin.left + margin.right;
  min.h += margin.top + margin.bottom;

  if (divider > 0) {
    min.w += divider;
  }

  if (layout_data_.label_height > min.h) {
    min.h = layout_data_.label_height;
  }

  layout_data_.min = min;

  layout_data_.valid = true;
  ResetLayoutInvalidation();
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/TextControl.cpp (commit
// b1d497bb69): the text as "Value"; "Text" as the specification names it
// (20.7).
const std::vector<PropertyInfoEntry> text_control_properties = {
    {"Value",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Its text.",
     0,
     {TypeCode::string}},
    {"Text",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Its text.",
     0,
     {TypeCode::string}},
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
          reply_scripting_error(
              *message, Error{ErrorCode::not_supported, "the text is hidden"});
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
    if (!Flags().has(BViewFlag::SupportsLayout)) {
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

void TextField::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Control::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  const TextView* text = text_view();
  const bool hidden = text != nullptr && text->is_typing_hidden();
  info->role = hidden ? accessibility::AccessibleRole::password_input
                      : accessibility::AccessibleRole::text_input;
  if (!hidden) {
    info->value = this->text();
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

std::expected<void, Error> TextField::PerformAccessibleAction(
    accessibility::AccessibleAction action, const Message& data) {
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the text control is disabled");
  }
  TextView* text = text_view();
  switch (action) {
    case accessibility::AccessibleAction::click:
    case accessibility::AccessibleAction::focus:
      text->MakeFocus(true);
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
      if (auto typed = text->PerformAccessibleAction(action, data);
          !typed.has_value()) {
        return typed;
      }
      if (text_->IsFocus()) {
        text_->set_initial_text();
        text_->select_all();
      }
      text_->Invalidate();
      (void)invoke();
      return {};
    }
    case accessibility::AccessibleAction::set_text_selection:
    case accessibility::AccessibleAction::replace_selected_text:
      return text->PerformAccessibleAction(action, data);
    default:
      // NOLINTNEXTLINE(bugprone-parent-virtual-call): Control adds only Click
      return BView::PerformAccessibleAction(action, data);
  }
}

void TextField::GetAccessibleItems(
    std::vector<accessibility::AccessibleItem>* items) const {
  const TextView* text = text_view();
  if (items == nullptr || text == nullptr) {
    return;
  }
  // the text view's runs, moved into the control's coordinates
  const std::size_t first = items->size();
  text->get_accessible_text(items, nullptr);
  const gfx::Point origin = text->Frame().left_top();
  for (std::size_t i = first; i < items->size(); i++) {
    (*items)[i].frame.offset_by(origin.x, origin.y);
  }
}

}  // namespace ngui::widgets
