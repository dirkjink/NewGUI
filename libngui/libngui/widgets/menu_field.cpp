/*
 * Copyright 2001-2015 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuField.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI (see MenuField.h):
 * - Sizes are pixel counts; Haiku's inclusive rectangles become half-open
 *   ones with the same edges.
 * - The tracking runs on the window's thread (MenuTracker), which redraws
 *   the field when it starts and ends (Haiku: _MenuTask() polled it); no
 *   MouseDownFilter, since the tracking gets all mouse events anyway.
 * - The special rectangle given to start_menu_bar() is on the screen.
 * - all_attached() fits the height only without layout.
 * - Colors from the palette: the label on the panel background (or the
 *   view color), the bar on the control background.
 * - The layout items are owned by their layout; an item and the field
 *   forget each other when either goes. The label item's width is a pixel
 *   count, one more than Haiku's.
 *
 * Authors (Haiku):
 *      Marc Flerackers, mflerackers@androme.be
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <algorithm>
#include <cstdint>
#include <expected>
#include <libngui/widgets/menu_field.hpp>
#include <memory>
#include <string_view>

#include <cmath>
#include <utility>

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
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <libngui/private/view_text.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>

namespace ngui::widgets {

namespace {

constexpr float min_menu_bar_width = 20.0F;
// found by experimenting on BeOS R5
constexpr float v_margin = details::menu_field_margin;

// No frame yet (Haiku's invalid BRect()).
constexpr gfx::Rect no_frame = {0, 0, -1, -1};

bool is_valid_frame(const gfx::Rect& frame) {
  return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
}

}  // namespace

// #pragma mark - LabelLayoutItem

class MenuField::LabelLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(MenuField* parent)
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

  // The field is going: forget it (view() stays for the layout).
  void parent_gone() { parent_ = nullptr; }

 private:
  MenuField* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - MenuBarLayoutItem

class MenuField::MenuBarLayoutItem : public layout::AbstractLayoutItem {
 public:
  explicit MenuBarLayoutItem(MenuField* parent)
      : parent_(parent), view_(parent) {
    // by default the part right of the divider shall have an unlimited
    // maximum width
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~MenuBarLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.menu_bar_layout_item = nullptr;
    }
  }
  MenuBarLayoutItem(const MenuBarLayoutItem&) = delete;
  MenuBarLayoutItem& operator=(const MenuBarLayoutItem&) = delete;
  MenuBarLayoutItem(MenuBarLayoutItem&&) = delete;
  MenuBarLayoutItem& operator=(MenuBarLayoutItem&&) = delete;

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
    gfx::Size size = parent_->layout_data_.menu_bar_min;
    size.w += 2 * v_margin;
    size.h += 2 * v_margin;
    return size;
  }

  gfx::Size base_max_size() override {
    gfx::Size size(base_min_size());
    size.w = layout::size_unlimited;
    return size;
  }

  gfx::Size base_preferred_size() override { return base_min_size(); }

  layout::Alignment base_alignment() override {
    return {.horizontal = layout::HorizontalAlignment::use_full_width,
            .vertical = layout::VerticalAlignment::use_full_height};
  }

  // The field is going: forget it (view() stays for the layout).
  void parent_gone() { parent_ = nullptr; }

 private:
  MenuField* parent_;
  View* view_;
  gfx::Rect frame_ = no_frame;
};

// #pragma mark - MenuField

MenuField::MenuField(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::unique_ptr<Menu> menu,
                     ResizingMode resizing_mode, ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(label);
  init_menu_bar(std::move(menu), {0, 0, frame.width(), frame.height()}, false);
  init_object2();
}

MenuField::MenuField(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::unique_ptr<Menu> menu,
                     bool fixed_size, ResizingMode resizing_mode,
                     ViewFlags flags)
    : View(frame, name, resizing_mode, flags) {
  init_object(label);
  // As in Haiku, init_object() still sees false.
  // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
  fixed_size_mb_ = fixed_size;
  init_menu_bar(std::move(menu), {0, 0, frame.width(), frame.height()},
                fixed_size);
  init_object2();
}

MenuField::MenuField(std::string_view name, std::string_view label,
                     std::unique_ptr<Menu> menu, ViewFlags flags)
    : View(name, flags | ViewFlag::frame_events) {
  init_object(label);
  init_menu_bar(std::move(menu), {0, 0, 101, 16}, true);
  init_object2();
}

MenuField::MenuField(std::string_view name, std::string_view label,
                     std::unique_ptr<Menu> menu, bool fixed_size,
                     ViewFlags flags)
    : View(name, flags | ViewFlag::frame_events) {
  init_object(label);
  // As in Haiku, init_object() still sees false.
  // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
  fixed_size_mb_ = fixed_size;
  init_menu_bar(std::move(menu), {0, 0, 101, 16}, fixed_size);
  init_object2();
}

MenuField::MenuField(std::string_view label, std::unique_ptr<Menu> menu,
                     ViewFlags flags)
    : View(std::string_view{}, flags | ViewFlag::frame_events) {
  init_object(label);
  init_menu_bar(std::move(menu), {0, 0, 101, 16}, true);
  init_object2();
}

MenuField::~MenuField() {
  // NewGUI: the items stay in their layouts until BView's destructor
  // takes them out, but must not reach this part of the field any more.
  if (layout_data_.label_layout_item != nullptr) {
    layout_data_.label_layout_item->parent_gone();
  }
  if (layout_data_.menu_bar_layout_item != nullptr) {
    layout_data_.menu_bar_layout_item->parent_gone();
  }
}

void MenuField::draw(look::DrawContext& context) {
  draw_label(context);
  draw_menu_bar(context);
}

void MenuField::attached_to_window() {
  View::attached_to_window();

  // Our low color must match the parent's view color (Haiku's
  // adopt_parent_colors(), else AdoptSystemColors()).
  if (parent() != nullptr && parent()->view_color().has_value()) {
    adopt_parent_colors();
  } else {
    set_view_color(look::ColorRole::panel_background);
  }
}

void MenuField::all_attached() {
  View::all_attached();

  // NewGUI: only without layout, which sizes the field otherwise.
  if (flags().has(ViewFlag::supports_layout)) {
    return;
  }
  fit_without_layout();
}

void MenuField::message_received(Message* message) {
  // NewGUI: the look's font may be another (LookInfo::fonts): without a
  // layout the menu bar and the field take the heights they would have
  // had from the start (18.7)
  if (message->what == msg_look_changed &&
      !flags().has(ViewFlag::supports_layout)) {
    init_object2();
    fit_without_layout();
  }
  View::message_received(message);
}

void MenuField::fit_without_layout() {
  float width = bounds().width();
  if (!fixed_size_mb_ && menu_bar_width() < min_menu_bar_width) {
    // The menu bar is too narrow, resize it to fit the menu items
    MenuItem* item = menu_bar_->item_at(0);
    if (item != nullptr) {
      float right = 0.0F;
      menu_bar_->get_item_margins(nullptr, nullptr, &right, nullptr);
      width = item->frame().width() + v_margin + menu_bar_offset() + right;
    }
  }

  resize_to(width, menu_bar_->bounds().height() + (v_margin * 2));
}

void MenuField::mouse_down(gfx::Point /* where*/) {
  // NewGUI: not when disabled (Haiku: only the keyboard checked)
  if (!is_enabled()) {
    return;
  }

  const gfx::Rect bounds = this->bounds();
  const gfx::Point origin = convert_to_screen({bounds.x0, bounds.y0});
  gfx::Rect screen = {origin.x, origin.y, origin.x + bounds.width(),
                      origin.y + bounds.height()};
  menu_bar_->start_menu_bar(-1, false, true, &screen);
}

void MenuField::key_down(std::string_view bytes) {
  if (!bytes.empty()) {
    switch (bytes[0]) {
      case keys::space:
      case keys::right_arrow:
      case keys::down_arrow: {
        if (!is_enabled()) {
          break;
        }

        const gfx::Rect bounds = this->bounds();
        const gfx::Point origin = convert_to_screen({bounds.x0, bounds.y0});
        gfx::Rect screen = {origin.x, origin.y, origin.x + bounds.width(),
                            origin.y + bounds.height()};
        menu_bar_->start_menu_bar(0, true, true, &screen);
        invalidate();
        break;
      }
      default:
        break;
    }
  }

  // As Haiku's (which fell through): Tab still navigates.
  View::key_down(bytes);
}

void MenuField::make_focus(bool focused) {
  if (is_focus() == focused) {
    return;
  }

  View::make_focus(focused);

  if (window() != nullptr) {
    invalidate();  // TODO: use fLayoutData.labelWidth
  }
}

void MenuField::window_activated(bool active) {
  View::window_activated(active);

  if (is_focus()) {
    invalidate();
  }
}

void MenuField::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);

  if (fixed_size_mb_) {
    // we have let the menubar resize itself, but
    // in fixed size mode, the menubar is supposed to
    // be at the right end of the view always. Since
    // the menu bar is in follow left/right mode then,
    // resizing ourselves might have caused the menubar
    // to be outside now
    menu_bar_->resize_to(menu_bar_width(), menu_bar_->frame().height());
  }

  if (new_height != layout_data_.previous_height && !label_.empty()) {
    // The height changed, which means the label has to move and we
    // probably also invalidate a part of the borders around the menu bar.
    // So don't be shy and invalidate the whole thing.
    invalidate();
  }

  layout_data_.previous_height = new_height;
}

Menu* MenuField::menu() const { return menu_; }

MenuBar* MenuField::menu_bar() const { return menu_bar_; }

MenuItem* MenuField::menu_item() const { return menu_bar_->item_at(0); }

void MenuField::set_label(std::string_view label) {
  if (label_ == label) {
    return;
  }

  label_ = label;

  if (window() != nullptr) {
    invalidate();
  }

  invalidate_layout();
}

const std::string& MenuField::label() const { return label_; }

void MenuField::set_enabled(bool on) {
  if (enabled_ == on) {
    return;
  }

  enabled_ = on;
  menu_bar_->set_enabled(on);

  if (window() != nullptr) {
    menu_bar_->invalidate();
    invalidate();
  }
}

bool MenuField::is_enabled() const { return enabled_; }

void MenuField::set_alignment(layout::HorizontalAlignment label) {
  align_ = label;
}

layout::HorizontalAlignment MenuField::alignment() const { return align_; }

void MenuField::set_divider(float position) {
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
    menu_bar_->move_to({menu_bar_offset(), v_margin});
    if (fixed_size_mb_) {
      menu_bar_->resize_to(menu_bar_width(), menu_bar_->frame().height());
    }
    invalidate();
  }
}

float MenuField::divider() const { return divider_; }

void MenuField::show_pop_up_marker() {
  if (auto* menu_bar = dynamic_cast<details::MenuFieldBar*>(menu_bar_)) {
    menu_bar->toggle_pop_up_marker(true);
    menu_bar->invalidate();
  }
}

void MenuField::hide_pop_up_marker() {
  if (auto* menu_bar = dynamic_cast<details::MenuFieldBar*>(menu_bar_)) {
    menu_bar->toggle_pop_up_marker(false);
    menu_bar->invalidate();
  }
}

void MenuField::resize_to_preferred() {
  menu_bar_->resize_to_preferred();

  View::resize_to_preferred();

  invalidate();
}

void MenuField::get_preferred_size(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    *width = layout_data_.min.w;
  }

  if (height != nullptr) {
    *height = layout_data_.min.h;
  }
}

gfx::Size MenuField::min_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           layout_data_.min);
}

gfx::Size MenuField::max_size() {
  validate_layout_data();

  gfx::Size max = layout_data_.min;
  max.w = layout::size_unlimited;

  return layout::LayoutUtils::compose_size(explicit_max_size(), max);
}

gfx::Size MenuField::preferred_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           layout_data_.min);
}

std::unique_ptr<layout::LayoutItem> MenuField::create_label_layout_item() {
  if (layout_data_.label_layout_item != nullptr) {
    return nullptr;
  }

  auto item = std::make_unique<LabelLayoutItem>(this);
  layout_data_.label_layout_item = item.get();
  return item;
}

std::unique_ptr<layout::LayoutItem> MenuField::create_menu_bar_layout_item() {
  if (layout_data_.menu_bar_layout_item != nullptr) {
    return nullptr;
  }

  // align the menu bar in the full available space
  menu_bar_->set_explicit_alignment(
      {.horizontal = layout::HorizontalAlignment::use_full_width,
       .vertical = layout::VerticalAlignment::unset});
  auto item = std::make_unique<MenuBarLayoutItem>(this);
  layout_data_.menu_bar_layout_item = item.get();
  return item;
}

void MenuField::layout_invalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void MenuField::do_layout() {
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

  // divider
  float divider = 0;
  if (layout_data_.label_layout_item != nullptr &&
      layout_data_.menu_bar_layout_item != nullptr &&
      is_valid_frame(layout_data_.label_layout_item->frame()) &&
      is_valid_frame(layout_data_.menu_bar_layout_item->frame())) {
    // We have valid layout items, they define the divider location.
    divider = std::abs(layout_data_.menu_bar_layout_item->frame().x0 -
                       layout_data_.label_layout_item->frame().x0);
  } else if (layout_data_.label_width > 0) {
    divider = layout_data_.label_width +
              look().default_label_spacing(text::TextSystem::get_default());
  }

  // menu bar
  const gfx::Rect menu_bar_frame = {divider + v_margin, v_margin,
                                    size.w - v_margin, size.h - v_margin};

  // place the menu bar and set the divider
  layout::LayoutUtils::align_in_frame(menu_bar_, menu_bar_frame);

  divider_ = divider;

  invalidate();
}

// #pragma mark - private

void MenuField::init_object(std::string_view label) {
  set_label(label);

  // NewGUI: Haiku's Frame().width() is one less than the pixel count
  if (!label.empty()) {
    divider_ = std::floor((frame().width() - 1) / 2.0F);
  } else {
    divider_ = 0;
  }
}

void MenuField::init_object2() {
  if (!fixed_size_mb_) {
    float height = 0.0F;
    menu_bar_->get_preferred_size(nullptr, &height);
    menu_bar_->resize_to(menu_bar_width(), height);
  }
}

void MenuField::draw_label(look::DrawContext& context) {
  validate_layout_data();

  if (label_.empty()) {
    return;
  }

  gfx::Rect rect{};
  if (layout_data_.label_layout_item != nullptr) {
    rect = layout_data_.label_layout_item->frame_in_parent();
  } else {
    // Haiku's inclusive rectangle up to the divider
    rect = bounds();
    rect.x1 = divider_ + 1;
  }
  if (rect.x1 <= rect.x0 || rect.y1 <= rect.y0) {
    return;
  }

  const look::ControlLook& look = this->look();
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  gfx::Color text_color{};
  if (menu_bar_->is_tracking() && look.highlights_menu_field_label()) {
    // highlight the background of the label gray (like BeOS R5);
    // NewGUI: unless the look leaves it (18.18)
    base = context.palette.get(look::ColorRole::menu_selected_background);
    const gfx::Rect fill_rect = {rect.x0, rect.y0 + v_margin, rect.x1,
                                 rect.y1 - v_margin};
    context.canvas.fill_rect(fill_rect, gfx::Paint{.color = base});
    text_color = context.palette.get(look::ColorRole::menu_selected_item_text);
  } else {
    text_color = context.palette.get(look::ColorRole::panel_text);
  }

  look.draw_label(
      context, label_, rect, base, flags,
      layout::Alignment{.horizontal = align_,
                        .vertical = layout::VerticalAlignment::middle},
      &text_color);
}

void MenuField::draw_menu_bar(look::DrawContext& context) {
  const gfx::Rect frame = menu_bar_->frame();
  gfx::Rect rect = {frame.x0 - v_margin, frame.y0 - v_margin,
                    frame.x1 + v_margin, frame.y1 + v_margin};
  if (rect.x1 <= rect.x0 || rect.y1 <= rect.y0) {
    return;
  }

  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  if (is_focus() && window() != nullptr && window()->is_active()) {
    flags |= look::ControlState::focused;
  }

  look().draw_menu_field_frame(
      context, rect, context.palette.get(look::ColorRole::control_background),
      view_color().value_or(
          context.palette.get(look::ColorRole::panel_background)),
      flags);
}

void MenuField::init_menu_bar(std::unique_ptr<Menu> menu, gfx::Rect frame,
                              bool fixed_size) {
  std::unique_ptr<details::MenuFieldBar> menu_bar;
  if (flags().has(ViewFlag::supports_layout)) {
    menu_bar = std::make_unique<details::MenuFieldBar>(this);
  } else {
    frame.x0 = menu_bar_offset();
    frame.y0 = v_margin;
    frame.x1 -= v_margin;
    frame.y1 -= v_margin;

    menu_bar = std::make_unique<details::MenuFieldBar>(frame, fixed_size, this);
  }

  if (fixed_size) {
    // align the menu bar in the full available space
    menu_bar->set_explicit_alignment(
        {.horizontal = layout::HorizontalAlignment::use_full_width,
         .vertical = layout::VerticalAlignment::unset});
  } else {
    // align the menu bar left in the available space
    menu_bar->set_explicit_alignment(
        {.horizontal = layout::HorizontalAlignment::left,
         .vertical = layout::VerticalAlignment::unset});
  }

  menu_bar_ = dynamic_cast<MenuBar*>(add_child(std::move(menu_bar)));

  add_menu(std::move(menu));
}

void MenuField::add_menu(std::unique_ptr<Menu> menu) {
  if (menu == nullptr || menu_bar_ == nullptr) {
    return;
  }

  menu_ = menu.get();

  MenuItem* item = nullptr;
  // NOLINTNEXTLINE(bugprone-assignment-in-if-condition): as in Haiku
  if (!menu->is_radio_mode() || (item = menu->find_marked()) == nullptr) {
    // find the first enabled non-seperator item
    const std::int32_t item_count = menu->count_items();
    for (std::int32_t i = 0; i < item_count; i++) {
      item = menu->item_at(i);
      if (item == nullptr || !item->is_enabled() ||
          dynamic_cast<SeparatorItem*>(item) != nullptr) {
        item = nullptr;
        continue;
      }
      break;
    }
  }

  if (item == nullptr) {
    (void)menu_bar_->add_item(std::move(menu));
    return;
  }

  // NewGUI: an item for the menu with the item's label (Haiku: an empty
  // archived copy of the item, uninstalled, with the menu as submenu)
  const std::string label = item->label();
  auto new_item = std::make_unique<MenuItem>(std::move(menu));
  new_item->set_label(label);
  (void)menu_bar_->add_item(std::move(new_item));
}

void MenuField::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  const text::TextSystem& text = text::TextSystem::get_default();
  if (!label_.empty()) {
    const text::FontHeight fh =
        ngui::details::ViewText::height(own_font(), text);
    layout_data_.label_width =
        std::ceil(ngui::details::ViewText::width(own_font(), text, label_));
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
    divider = layout_data_.label_width + look().default_label_spacing(text);
  }

  // If we shan't do real layout, we let the current divider take influence.
  if (!flags().has(ViewFlag::supports_layout)) {
    divider = std::max(divider, divider_);
  }

  // get the minimal (== preferred) menu bar size
  layout_data_.menu_bar_min = menu_bar_->min_size();

  // compute our minimal (== preferred) size
  gfx::Size min(layout_data_.menu_bar_min);
  min.w += 2 * v_margin;
  min.h += 2 * v_margin;

  if (divider > 0) {
    min.w += divider;
  }

  min.h = std::max(layout_data_.label_height, min.h);

  layout_data_.min = min;
  layout_data_.valid = true;

  reset_layout_invalidation();
}

void MenuField::update_frame() {
  if (layout_data_.label_layout_item == nullptr ||
      layout_data_.menu_bar_layout_item == nullptr) {
    return;
  }

  const gfx::Rect label_frame = layout_data_.label_layout_item->frame();
  const gfx::Rect menu_frame = layout_data_.menu_bar_layout_item->frame();

  if (!is_valid_frame(label_frame) || !is_valid_frame(menu_frame)) {
    return;
  }

  // update divider
  divider_ = menu_frame.x0 - label_frame.x0;

  // update our frame
  move_to({label_frame.x0, label_frame.y0});
  const gfx::Rect old_bounds = bounds();
  resize_to(menu_frame.x1 - label_frame.x0, menu_frame.y1 - label_frame.y0);
  const gfx::Rect new_bounds = bounds();

  // If the size changes, resize_to() will trigger a relayout, otherwise
  // we need to do that explicitly.
  if (new_bounds.width() == old_bounds.width() &&
      new_bounds.height() == old_bounds.height()) {
    relayout();
  }
}

float MenuField::menu_bar_offset() const {
  return std::max(divider_ + v_margin, v_margin);
}

float MenuField::menu_bar_width() const {
  return bounds().width() - (menu_bar_offset() + v_margin);
}

// #pragma mark - accessibility

void MenuField::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::combo_box;
  if (info->name.empty()) {
    info->name = label();
  }
  if (const Menu* menu = this->menu()) {
    if (const MenuItem* marked = menu->find_marked()) {
      info->value = marked->label();
    }
  }
  if (!is_enabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  } else {
    info->actions |= accessibility::AccessibleAction::click;
  }
}

std::expected<void, Error> MenuField::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_action(action, data);
  }
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the menu field is disabled");
  }
  // as Space does
  key_down(std::string(1, keys::space));
  return {};
}

}  // namespace ngui::widgets
