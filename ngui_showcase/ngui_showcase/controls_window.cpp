/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The controls: each sends its message to the window when it is used (its
// Invoker), which the monitor shows with the value in "be:value"; the window
// answers in the status line. A slider drives a status bar and a spinner, a
// switch enables and disables all of them.

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/switch.hpp>

#include <array>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

constexpr std::uint32_t msg_pushed = four_char_code("CPSH");
constexpr std::uint32_t msg_checked = four_char_code("CCHK");
constexpr std::uint32_t msg_switched = four_char_code("CSWT");
constexpr std::uint32_t msg_size = four_char_code("CSIZ");
constexpr std::uint32_t msg_slid = four_char_code("CSLD");
constexpr std::uint32_t msg_sliding = four_char_code("CSLM");
constexpr std::uint32_t msg_spun = four_char_code("CSPN");
constexpr std::uint32_t msg_decimal = four_char_code("CDEC");
constexpr std::uint32_t msg_fruit = four_char_code("CFRT");
constexpr std::uint32_t msg_option = four_char_code("COPT");
constexpr std::uint32_t msg_enable_all = four_char_code("CENA");

// \a content in a box named \a name, labeled \a label.
std::unique_ptr<widgets::GroupBox> boxed(std::string_view name,
                                         std::string_view label,
                                         std::unique_ptr<View> content) {
  auto box = std::make_unique<widgets::GroupBox>(name);
  box->set_label(label);
  box->add_child(std::move(content));
  return box;
}

// The content is ControlsContent of controls_window.ngui, built here by hand
// with the same names; its unnamed views have empty names (ADR-146, S4).
class ControlsWindow : public ShowcaseWindow {
 public:
  explicit ControlsWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::controls, frame) {
    auto enable_all = std::make_unique<widgets::Switch>(
        "enable_all", LIBNGUI_TRANSLATE("All controls enabled"),
        std::make_unique<Message>(msg_enable_all));
    enable_all->set_value(widgets::control_on);
    set_content(
        LIBNGUI_TRANSLATE(
            "Each control sends its message to the window when it is used;\n"
            "the monitor shows it with the new value in \"be:value\". The\n"
            "slider also sends one while it moves (its modification message)."),
        make_content(std::move(enable_all)));
    // Enter pushes it; only a button in the window can be the default
    push_->make_default(true);
  }

  void message_received(Message* message) override {
    const std::int32_t value = message->get_int32("be:value", 0);
    switch (message->what) {
      case msg_pushed:
        pushes_++;
        set_status(
            std::format("{} {}", LIBNGUI_TRANSLATE("Pushed, times:"), pushes_));
        return;
      case msg_checked:
        set_status(value == widgets::control_on
                       ? LIBNGUI_TRANSLATE("The check box is on.")
                       : LIBNGUI_TRANSLATE("The check box is off."));
        return;
      case msg_switched:
        set_status(value == widgets::control_on
                       ? LIBNGUI_TRANSLATE("The switch is on.")
                       : LIBNGUI_TRANSLATE("The switch is off."));
        return;
      case msg_size:
        // the radio button that sent it
        if (const auto* radio = static_cast<const widgets::Control*>(
                message->get_pointer("source", nullptr))) {
          set_status(LIBNGUI_TRANSLATE("Size: ") + radio->label());
        }
        return;
      case msg_slid:
      case msg_sliding:
        show_level(slider_->value());
        spinner_->set_value(slider_->value());
        return;
      case msg_spun:
        slider_->set_value(spinner_->value());
        show_level(spinner_->value());
        return;
      case msg_decimal:
        set_status(std::format("{} {:.2f}", LIBNGUI_TRANSLATE("Factor:"),
                               decimal_->value()));
        return;
      case msg_fruit:
        // the menu item that sent it
        if (const auto* item = static_cast<const widgets::MenuItem*>(
                message->get_pointer("source", nullptr))) {
          set_status(LIBNGUI_TRANSLATE("Chosen: ") + item->label());
        }
        return;
      case msg_option:
        // an option pop-up's value is the chosen option's
        set_status(
            std::format("{} {}", LIBNGUI_TRANSLATE("Option value:"), value));
        return;
      case msg_enable_all:
        for (widgets::Control* control : controls_) {
          control->set_enabled(value == widgets::control_on);
        }
        fruit_->set_enabled(value == widgets::control_on);
        set_status(value == widgets::control_on
                       ? LIBNGUI_TRANSLATE("All controls enabled.")
                       : LIBNGUI_TRANSLATE("All controls disabled."));
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 private:
  // The boxes of controls, with the switch that enables them on top.
  std::unique_ptr<layout::GroupView> make_content(
      std::unique_ptr<widgets::Switch> enable) {
    auto boxes =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(boxes.get())
        .add(make_buttons())
        .add(make_choices());
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get())
        .add(std::move(enable))
        .add(std::move(boxes))
        .add(make_values())
        .add_glue();
    return content;
  }

  // Buttons, a check box, a switch and radio buttons.
  std::unique_ptr<View> make_buttons() {
    auto push = std::make_unique<widgets::Button>(
        "push", LIBNGUI_TRANSLATE("Push me"),
        std::make_unique<Message>(msg_pushed));
    push->set_tool_tip(
        LIBNGUI_TRANSLATE("The default button: Enter pushes it"));
    push_ = push.get();
    auto disabled = std::make_unique<widgets::Button>(
        "disabled", LIBNGUI_TRANSLATE("Disabled"),
        std::make_unique<Message>(msg_pushed));
    disabled->set_enabled(false);
    auto check = std::make_unique<widgets::CheckBox>(
        "check", LIBNGUI_TRANSLATE("Check me"),
        std::make_unique<Message>(msg_checked));
    auto toggle = std::make_unique<widgets::Switch>(
        "switch_me", LIBNGUI_TRANSLATE("Switch me"),
        std::make_unique<Message>(msg_switched));
    keep({push.get(), check.get(), toggle.get()});

    auto buttons =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(buttons.get())
        .add(std::move(push))
        .add(std::move(disabled))
        .add_glue();
    // radio buttons: siblings, so one of them is on
    auto sizes =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    sizes->set_name("sizes");
    layout::builder::Group<> size_builder(sizes.get());
    for (const auto& [name, label] :
         std::to_array<std::pair<const char*, const char*>>(
             {{"small_size", LIBNGUI_TRANSLATE("Small")},
              {"medium_size", LIBNGUI_TRANSLATE("Medium")},
              {"large_size", LIBNGUI_TRANSLATE("Large")}})) {
      auto radio = std::make_unique<widgets::RadioButton>(
          name, label, std::make_unique<Message>(msg_size));
      if (std::string_view(name) == "medium_size") {
        radio->set_value(widgets::control_on);
      }
      keep({radio.get()});
      size_builder.add(std::move(radio));
    }
    size_builder.add_glue();

    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(buttons))
        .add(std::move(check))
        .add(std::move(toggle))
        .add(std::move(sizes));
    return boxed("buttons_box", LIBNGUI_TRANSLATE("Buttons and marks"),
                 std::move(group));
  }

  // A menu field and an option pop-up.
  std::unique_ptr<View> make_choices() {
    auto fruits = std::make_unique<widgets::PopUpMenu>("fruits");
    for (const char* fruit :
         {LIBNGUI_TRANSLATE("Apple"), LIBNGUI_TRANSLATE("Pear"),
          LIBNGUI_TRANSLATE("Plum"), LIBNGUI_TRANSLATE("Quince")}) {
      fruits->add_item(std::make_unique<widgets::MenuItem>(
          fruit, std::make_unique<Message>(msg_fruit)));
    }
    fruits->item_at(0)->set_marked(true);
    auto fruit = std::make_unique<widgets::MenuField>(
        "fruit", LIBNGUI_TRANSLATE("Fruit:"), std::move(fruits));
    auto option = std::make_unique<widgets::OptionPopUp>(
        "option", LIBNGUI_TRANSLATE("Option:"),
        std::make_unique<Message>(msg_option));
    // the options, which the language has no property for
    std::int32_t index = 1;
    for (const char* name :
         {LIBNGUI_TRANSLATE("First"), LIBNGUI_TRANSLATE("Second"),
          LIBNGUI_TRANSLATE("Third")}) {
      (void)option->add_option(name, index++);
    }
    // a menu field is a view with a menu, not a control
    fruit_ = fruit.get();
    keep({option.get()});

    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(fruit))
        .add(std::move(option))
        .add_glue();
    return boxed("choices_box", LIBNGUI_TRANSLATE("Choices"), std::move(group));
  }

  // A slider with a status bar and a spinner, and a decimal spinner.
  std::unique_ptr<View> make_values() {
    auto slider = std::make_unique<widgets::Slider>(
        "level", LIBNGUI_TRANSLATE("Level"),
        std::make_unique<Message>(msg_slid), 0, 100,
        layout::Orientation::horizontal);
    slider->set_modification_message(std::make_unique<Message>(msg_sliding));
    slider->set_limit_labels("0", "100");
    slider->set_hash_marks(HashMarkLocation::bottom_or_right);
    slider->set_hash_mark_count(11);
    slider_ = slider.get();
    auto spinner = std::make_unique<widgets::Spinner>(
        "exact_level", LIBNGUI_TRANSLATE("Exact level:"),
        std::make_unique<Message>(msg_spun));
    spinner->set_range(0, 100);
    spinner_ = spinner.get();
    auto decimal = std::make_unique<widgets::DecimalSpinner>(
        "factor", LIBNGUI_TRANSLATE("Factor:"),
        std::make_unique<Message>(msg_decimal));
    decimal->set_range(0.0, 2.0);
    decimal->set_step(0.05);
    decimal->set_precision(2);
    decimal->set_value(1.0);
    decimal_ = decimal.get();
    auto status = std::make_unique<widgets::StatusBar>(
        "level_bar", LIBNGUI_TRANSLATE("Level: "), " %");
    status->set_to(0, {}, "0");
    status_bar_ = status.get();
    keep({slider.get(), spinner.get(), decimal.get()});

    auto spinners =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(spinners.get())
        .add(std::move(spinner))
        .add(std::move(decimal));
    auto group =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(group.get())
        .set_insets(layout::use_item_insets)
        .add(std::move(slider))
        .add(std::move(spinners))
        .add(std::move(status));
    return boxed("values_box", LIBNGUI_TRANSLATE("Values"), std::move(group));
  }

  // Remembers controls for "All controls enabled".
  void keep(std::initializer_list<widgets::Control*> controls) {
    controls_.insert(controls_.end(), controls);
  }

  // The level in the status bar.
  void show_level(std::int32_t level) {
    status_bar_->set_to(static_cast<float>(level), {}, std::to_string(level));
  }

  widgets::Button* push_ = nullptr;
  widgets::MenuField* fruit_ = nullptr;
  widgets::Slider* slider_ = nullptr;
  widgets::Spinner* spinner_ = nullptr;
  widgets::DecimalSpinner* decimal_ = nullptr;
  widgets::StatusBar* status_bar_ = nullptr;
  std::vector<widgets::Control*> controls_;
  std::int32_t pushes_ = 0;
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_controls_window(gfx::Rect frame) {
  return std::make_unique<ControlsWindow>(frame);
}

}  // namespace ngui_showcase_app
