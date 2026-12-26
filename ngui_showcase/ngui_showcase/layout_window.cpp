// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// Layout: a tab view with a page for each kind of layout. Groups share their
// room by the weights of their items, with glue between them; a grid lines
// labels and fields up in columns; split views have splitters to drag; a card
// layout shows one of its items. All of them follow the window's size, and
// the window cannot become smaller than they allow (auto_update_size_limits).

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>
#include <ngui_showcase/topic_windows.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/locale/catalog.hpp>
#include <libngui/message.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "Showcase";

namespace ngui_showcase_app {

namespace {

using namespace ngui;

// A radio button of the card page: the window shows the card of the one that
// sent it.
constexpr std::uint32_t msg_card = four_char_code("YCRD");
constexpr std::uint32_t msg_form_sent = four_char_code("YFRM");

// A pane with a label, filling the room it is given.
std::unique_ptr<View> pane(std::string_view label) {
  auto text = std::make_unique<widgets::Label>("", label);
  auto middle =
      std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
  layout::builder::Group<>(middle.get())
      .add_glue()
      .add(std::move(text))
      .add_glue();
  auto inner =
      std::make_unique<layout::GroupView>(layout::Orientation::vertical);
  layout::builder::Group<>(inner.get())
      .set_insets(layout::use_item_insets)
      .add_glue()
      .add(std::move(middle))
      .add_glue();
  auto box = std::make_unique<widgets::GroupBox>("");
  box->add_child(std::move(inner));
  box->set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  return box;
}

// A button that takes all the room its group gives it.
std::unique_ptr<View> wide_button(std::string_view label) {
  auto button = std::make_unique<widgets::Button>(label, nullptr);
  button->set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  return button;
}

// The content is LayoutContent of layout_window.ngui, built here by hand
// with the same names; its unnamed views have empty names (ADR-146, S4).
class LayoutWindow : public ShowcaseWindow {
 public:
  explicit LayoutWindow(gfx::Rect frame)
      : ShowcaseWindow(Topic::layout, frame) {
    // "Send" sounds as something that worked, from the button or by Enter
    sound::assign(msg_form_sent, sound::Cue::done);
    auto tabs = std::make_unique<widgets::TabView>("layouts");
    tabs->add_tab(make_groups());
    tabs->tab_at(0)->set_label(LIBNGUI_TRANSLATE("Groups"));
    tabs->add_tab(make_grid());
    tabs->tab_at(1)->set_label(LIBNGUI_TRANSLATE("Grid"));
    tabs->add_tab(make_splits());
    tabs->tab_at(2)->set_label(LIBNGUI_TRANSLATE("Split views"));
    tabs->add_tab(make_cards());
    tabs->tab_at(3)->set_label(LIBNGUI_TRANSLATE("Cards"));
    auto content =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(content.get()).add(std::move(tabs), 1.0F);
    set_content(
        LIBNGUI_TRANSLATE(
            "Views are placed by layouts, not by coordinates. Resize the\n"
            "window: the groups share the room by their weights, the grid\n"
            "keeps its columns, the split views keep the splitters' share."),
        std::move(content));
  }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_card:
        // the radio button that sent it, and its card
        for (std::int32_t index = 0;
             const widgets::RadioButton* radio : card_radios_) {
          if (message->get_pointer("source", nullptr) ==
              static_cast<const void*>(radio)) {
            cards_->set_visible_item(index);
            set_status(LIBNGUI_TRANSLATE("Card shown: ") + radio->label());
          }
          index++;
        }
        return;
      case msg_form_sent:
        set_status(LIBNGUI_TRANSLATE("The form was sent."));
        return;
      default:
        ShowcaseWindow::message_received(message);
    }
  }

 private:
  // Horizontal groups: glue, weights 1:2:1, and a vertical group.
  static std::unique_ptr<View> make_groups() {
    auto spread =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(spread.get())
        .add(std::make_unique<widgets::Button>(LIBNGUI_TRANSLATE("Left")))
        .add_glue()
        .add(std::make_unique<widgets::Button>(LIBNGUI_TRANSLATE("Middle")))
        .add_glue()
        .add(std::make_unique<widgets::Button>(LIBNGUI_TRANSLATE("Right")));
    auto weights =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(weights.get())
        .add(wide_button(LIBNGUI_TRANSLATE("Weight 1")), 1.0F)
        .add(wide_button(LIBNGUI_TRANSLATE("Weight 2")), 2.0F)
        .add(wide_button(LIBNGUI_TRANSLATE("Weight 1")), 1.0F);
    auto column =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    layout::builder::Group<>(column.get())
        .add(wide_button(LIBNGUI_TRANSLATE("Top")))
        .add_glue()
        .add(wide_button(LIBNGUI_TRANSLATE("Bottom")));
    auto heights =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<>(heights.get())
        .add(pane(LIBNGUI_TRANSLATE("A vertical group\nfills the height")),
             1.0F)
        .add(std::move(column));

    auto page =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    page->set_name("groups_page");
    layout::builder::Group<>(page.get())
        .set_insets(layout::use_window_insets)
        .add(std::make_unique<widgets::Label>(
            "", LIBNGUI_TRANSLATE("Glue pushes the buttons apart; below, the "
                                  "weights 1, 2 and 1 share the width.")))
        .add(std::move(spread))
        .add(std::make_unique<widgets::Separator>(""))
        .add(std::move(weights))
        .add(std::make_unique<widgets::Separator>(""))
        .add(std::move(heights));
    return page;
  }

  // A form: labels and fields in two columns of a grid.
  static std::unique_ptr<View> make_grid() {
    auto countries = std::make_unique<widgets::PopUpMenu>("countries");
    for (const char* country :
         {LIBNGUI_TRANSLATE("Germany"), LIBNGUI_TRANSLATE("Austria"),
          LIBNGUI_TRANSLATE("Switzerland")}) {
      countries->add_item(
          std::make_unique<widgets::MenuItem>(country, nullptr));
    }
    countries->item_at(0)->set_marked(true);
    auto grid = std::make_unique<layout::GridView>("form");
    layout::builder::Grid<>(grid.get())
        .set_insets(layout::use_window_insets)
        .add_text_control(std::make_unique<widgets::TextField>(
                              "name", LIBNGUI_TRANSLATE("Name:"), "", nullptr),
                          0, 0)
        .add_text_control(
            std::make_unique<widgets::TextField>(
                "street", LIBNGUI_TRANSLATE("Street:"), "", nullptr),
            0, 1)
        .add_text_control(
            std::make_unique<widgets::TextField>(
                "city", LIBNGUI_TRANSLATE("Postal code and city:"), "",
                nullptr),
            0, 2)
        .add_menu_field(
            std::make_unique<widgets::MenuField>(
                "country", LIBNGUI_TRANSLATE("Country:"), std::move(countries)),
            0, 3)
        .add(std::make_unique<widgets::Button>(
                 "send", LIBNGUI_TRANSLATE("Send"),
                 std::make_unique<Message>(msg_form_sent)),
             1, 4)
        .add_glue(0, 5, 2);
    return grid;
  }

  // Split views, one inside the other.
  static std::unique_ptr<View> make_splits() {
    auto inner =
        std::make_unique<layout::SplitView>(layout::Orientation::vertical);
    layout::builder::Split<>(inner.get())
        .add(pane(LIBNGUI_TRANSLATE("Top right")), 1.0F)
        .add(pane(LIBNGUI_TRANSLATE("Bottom right")), 1.0F);
    auto outer =
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal);
    outer->set_name("splits_page");
    layout::builder::Split<>(outer.get())
        .set_insets(layout::use_window_insets)
        .add(pane(LIBNGUI_TRANSLATE("Left: drag the splitters")), 1.0F)
        .add(std::move(inner), 2.0F);
    return outer;
  }

  // A card layout with three cards, chosen by radio buttons.
  std::unique_ptr<View> make_cards() {
    auto cards = std::make_unique<layout::CardView>("cards");
    layout::builder::Cards<>(cards.get())
        .add(pane(LIBNGUI_TRANSLATE("The first card")))
        .add(pane(LIBNGUI_TRANSLATE("The second card")))
        .add(pane(LIBNGUI_TRANSLATE("The third card")));
    cards_ = cards->card_layout();
    cards_->set_visible_item(0);

    auto choices =
        std::make_unique<layout::GroupView>(layout::Orientation::horizontal);
    layout::builder::Group<> builder(choices.get());
    for (std::size_t index = 0;
         const auto& [name, label] :
         std::to_array<std::pair<const char*, const char*>>(
             {{"first_card", LIBNGUI_TRANSLATE("First")},
              {"second_card", LIBNGUI_TRANSLATE("Second")},
              {"third_card", LIBNGUI_TRANSLATE("Third")}})) {
      auto radio = std::make_unique<widgets::RadioButton>(
          name, label, std::make_unique<Message>(msg_card));
      if (index == 0) {
        radio->set_value(widgets::control_on);
      }
      card_radios_.at(index++) = radio.get();
      builder.add(std::move(radio));
    }
    builder.add_glue();
    auto page =
        std::make_unique<layout::GroupView>(layout::Orientation::vertical);
    page->set_name("cards_page");
    layout::builder::Group<>(page.get())
        .set_insets(layout::use_window_insets)
        .add(std::move(choices))
        .add(std::move(cards), 1.0F);
    return page;
  }

  layout::CardLayout* cards_ = nullptr;
  std::array<widgets::RadioButton*, 3> card_radios_{};
};

}  // namespace

std::unique_ptr<ShowcaseWindow> make_layout_window(gfx::Rect frame) {
  return std::make_unique<LayoutWindow>(frame);
}

}  // namespace ngui_showcase_app
