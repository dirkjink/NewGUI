// SPDX-FileCopyrightText: 2003-2006 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stefano Ceccherini <burton666@libero.it>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/OptionPopUp.cpp (commit
// b1d497bb69), without archiving. NewGUI: the menu field is owned as a child;
// strings measured with the view's font (the plain role until
// View::set_font()); sizes are pixel counts (Haiku's plus 1).

#include <libngui/widgets/option_pop_up.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_control.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

namespace {

constexpr float label_space = 8.0;
constexpr float width_modifier = 25.0;
constexpr float height_modifier = 10.0;

}  // namespace

OptionPopUp::OptionPopUp(gfx::Rect frame, std::string_view name,
                         std::string_view label,
                         std::unique_ptr<Message> message,
                         ResizingMode resizing_mode, ViewFlags flags)
    : OptionControl(frame, name, label, std::move(message), resizing_mode,
                    flags) {
  auto pop_up = std::make_unique<PopUpMenu>(label, true, true);
  menu_field_ = dynamic_cast<MenuField*>(add_child(std::make_unique<MenuField>(
      bounds(), "_menu", label, std::move(pop_up))));
}

OptionPopUp::OptionPopUp(gfx::Rect frame, std::string_view name,
                         std::string_view label,
                         std::unique_ptr<Message> message, bool fixed,
                         ResizingMode resizing_mode, ViewFlags flags)
    : OptionControl(frame, name, label, std::move(message), resizing_mode,
                    flags) {
  auto pop_up = std::make_unique<PopUpMenu>(label, true, true);
  menu_field_ = dynamic_cast<MenuField*>(add_child(std::make_unique<MenuField>(
      bounds(), "_menu", label, std::move(pop_up), fixed)));
}

OptionPopUp::OptionPopUp(std::string_view name, std::string_view label,
                         std::unique_ptr<Message> message, ViewFlags flags)
    : OptionControl(name, label, std::move(message), flags) {
  // Haiku: without a layout of its own the view is not laid out properly
  (void)set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal));

  auto pop_up = std::make_unique<PopUpMenu>(label, true, true);
  menu_field_ = dynamic_cast<MenuField*>(add_child(
      std::make_unique<MenuField>("_menu", label, std::move(pop_up))));
}

MenuField* OptionPopUp::menu_field() { return menu_field_; }

const MenuField* OptionPopUp::menu_field() const { return menu_field_; }

std::optional<OptionControl::Option> OptionPopUp::option_at(
    std::int32_t index) const {
  Menu* menu = menu_field_->menu();
  MenuItem* item = menu != nullptr ? menu->item_at(index) : nullptr;
  if (item == nullptr) {
    return std::nullopt;
  }
  Option option{.name = std::string(item->label()), .value = std::nullopt};
  // NewGUI: no value without "be:value" (Haiku's FindInt32() left the
  // variable as it was)
  if (item->message() != nullptr) {
    if (const auto value = item->message()->find_int32("be:value")) {
      option.value = *value;
    }
  }
  return option;
}

std::expected<void, Error> OptionPopUp::remove_option_at(std::int32_t index) {
  Menu* menu = menu_field_->menu();
  if (menu == nullptr || index < 0 || index >= menu->count_items()) {
    return failure(ErrorCode::out_of_range, "no option at this index");
  }
  (void)menu->remove_item(index);
  return {};
}

std::int32_t OptionPopUp::count_options() const {
  const Menu* menu = menu_field_->menu();
  return (menu != nullptr) ? menu->count_items() : 0;
}

std::expected<void, Error> OptionPopUp::add_option_at(std::string_view name,
                                                      std::int32_t value,
                                                      std::int32_t index) {
  Menu* menu = menu_field_->menu();
  if (menu == nullptr) {
    return failure(ErrorCode::not_found, "no menu");
  }

  const std::int32_t num_items = menu->count_items();
  if (index < 0 || index > num_items) {
    return failure(ErrorCode::out_of_range, "no such index");
  }

  std::unique_ptr<Message> message = make_value_message(value);
  if (message == nullptr) {
    return failure(ErrorCode::out_of_memory, "no message");
  }

  auto new_item = std::make_unique<MenuItem>(name, std::move(message));
  MenuItem* item = new_item.get();
  if (!menu->add_item(std::move(new_item), index)) {
    return failure(ErrorCode::out_of_memory, "the item was not added");
  }
  // in a window or not yet: attached_to_window() targets it again
  (void)item->set_target(this);

  // We didn't have any items before, so select the newly added one
  if (num_items == 0) {
    set_value(value);
  }

  return {};
}

// Only calls the base (Haiku keeps the override for binary compatibility with
// BeOS).
void OptionPopUp::all_attached() { OptionControl::all_attached(); }

void OptionPopUp::attached_to_window() {
  OptionControl::attached_to_window();

  Menu* menu = menu_field_->menu();
  if (menu != nullptr) {
    float label_width = string_width(menu_field_->label());
    if (label_width > 0.F) {
      label_width += label_space;
    }
    menu_field_->set_divider(label_width);
    (void)menu->set_target_for_items(this);  // attached: never fails
  }
}

void OptionPopUp::message_received(Message* message) {
  OptionControl::message_received(message);
}

void OptionPopUp::set_label(std::string_view text) {
  Control::set_label(text);
  menu_field_->set_label(text);
  // We are not sure the menu can keep the whole
  // string as label, so we check against the current label
  float new_width = string_width(menu_field_->label());
  if (new_width > 0.F) {
    new_width += label_space;
  }
  menu_field_->set_divider(new_width);
}

void OptionPopUp::set_value(std::int32_t value) {
  Control::set_value(value);
  Menu* menu = menu_field_->menu();
  if (menu == nullptr) {
    return;
  }

  const std::int32_t num_items = menu->count_items();
  for (std::int32_t i = 0; i < num_items; i++) {
    MenuItem* item = menu->item_at(i);
    if (item == nullptr || item->message() == nullptr) {
      continue;
    }
    // NewGUI: an item without "be:value" is no option, as for option_at()
    // (Haiku took it for the option with value 0)
    const auto item_value = item->message()->find_int32("be:value");
    if (item_value && *item_value == value) {
      item->set_marked(true);
      break;
    }
  }
}

void OptionPopUp::set_enabled(bool state) {
  OptionControl::set_enabled(state);
  if (menu_field_ != nullptr) {
    menu_field_->set_enabled(state);
  }
}

void OptionPopUp::get_preferred_size(float* width, float* height) {
  float preferred_width = 0;
  float preferred_height = 0;
  menu_field_->get_preferred_size(&preferred_width, &preferred_height);

  if (height != nullptr) {
    const text::FontHeight font_height =
        details::ViewText::height(own_font(), text::TextSystem::get_default());

    // NewGUI: a pixel count
    *height = std::max(preferred_height,
                       font_height.ascent + font_height.descent +
                           font_height.leading + height_modifier + 1);
  }

  if (width != nullptr) {
    preferred_width +=
        string_width(Control::label()) + label_space + width_modifier;
    *width = preferred_width;
  }
}

void OptionPopUp::resize_to_preferred() {
  float width = 0;
  float height = 0;
  get_preferred_size(&width, &height);
  resize_to(width, height);

  const float new_width = string_width(Control::label());
  menu_field_->set_divider(new_width + label_space);
}

std::int32_t OptionPopUp::selected_option(std::string_view* out_name,
                                          std::int32_t* out_value) const {
  Menu* menu = menu_field_->menu();
  if (menu == nullptr) {
    return -1;
  }

  MenuItem* marked = menu->find_marked();
  if (marked == nullptr) {
    return -1;
  }

  if (out_name != nullptr) {
    *out_name = marked->label();
  }
  // NewGUI: left as it is without a value, as in option_at()
  if (out_value != nullptr && marked->message() != nullptr) {
    if (const auto value = marked->message()->find_int32("be:value")) {
      *out_value = *value;
    }
  }

  return menu->index_of(marked);
}

void OptionPopUp::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  OptionControl::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets
