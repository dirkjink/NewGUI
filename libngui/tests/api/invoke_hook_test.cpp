/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Widgets whose invoke() is overridden and destroys them (ADR-150). The other
// hooks of the widgets are in widget_hook_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/color_well.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

constexpr std::uint32_t msg_changed = four_char_code("CHNG");
constexpr gfx::Rect frame = {0, 0, 200, 60};

// A widget that ends as it invokes.
template <typename Widget>
class Ending : public Widget {
 public:
  using Widget::Widget;

  std::expected<void, Error> invoke(const Message* /*message*/) override {
    // the last use of this widget
    this->remove_self().reset();
    return {};
  }
};

// The same of a channel slider, which invokes with invoke_channel().
class EndingChannels : public widgets::ChannelSlider {
 public:
  using widgets::ChannelSlider::ChannelSlider;

  std::expected<void, Error> invoke_channel(
      const Message* /*message*/, std::int32_t /*from_channel*/,
      std::int32_t /*channel_count*/, std::span<const bool> /*mask*/) override {
    // the last use of this slider
    remove_self().reset();
    return {};
  }
};

std::unique_ptr<Message> changed() {
  return std::make_unique<Message>(msg_changed);
}

// A color well with its picker open, in which another color was chosen.
widgets::ColorWell* chosen_well(Window& window) {
  auto* well = dynamic_cast<widgets::ColorWell*>(window.add_child(
      std::make_unique<Ending<widgets::ColorWell>>(frame, "ends", changed())));
  well->open_picker();
  well->picker()->set_value(static_cast<std::int32_t>(0x20406000U));
  // what the picker sends, here without a running window
  Message picked(four_char_code("_CWC"));
  well->message_received(&picked);
  return well;
}

TEST(InvokeHookTest, AWidgetMayEndInItsInvoke) {
  // What is tested: Widgets in a window whose invoke() takes them out of it
  //   and destroys them, each used as the user does: Enter in a text field; a
  //   step of both spinners; press and release of a slider, a color control
  //   and a channel slider, with and without a modification message; a double
  //   click in a list; a color well whose picker closes by a key, a press, the
  //   window's deactivation, disabling it and taking it out.
  // Success criteria: Each widget is gone afterwards; the address sanitizer
  //   sees no access to a destroyed one.
  // Why it matters: A field that closes its own editor on Enter does this. The
  //   widgets went on with themselves after invoke() (defect analysis
  //   2026-12-23T20-33-14, finding 24).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  using Use = std::function<void(Window&)>;
  const auto drag = [](View* view, gfx::Point from, gfx::Point to) {
    Window* window = view->window();
    view->mouse_down(from);
    // gone already with a modification message
    if (View* still = window->find_view("ends"); still != nullptr) {
      still->mouse_moved(to, MouseTransit::inside, nullptr);
      still->mouse_up(to);
    }
  };
  const auto slide = [drag](Window& window, bool modification) {
    auto slider = std::make_unique<Ending<widgets::Slider>>(frame, "ends", "",
                                                            changed(), 0, 100);
    if (modification) {
      slider->set_modification_message(changed());
    }
    drag(window.add_child(std::move(slider)), {100, 20}, {150, 20});
  };
  const auto choose = [drag](Window& window, bool modification) {
    auto control = std::make_unique<Ending<widgets::ColorControl>>(
        gfx::Point{0, 0}, widgets::ColorControlLayout::cells32x8, 8.0F, "ends",
        changed());
    if (modification) {
      control->set_modification_message(changed());
    }
    drag(window.add_child(std::move(control)), {100, 8}, {120, 8});
  };
  const auto mix = [drag](Window& window, bool modification) {
    auto channels = std::make_unique<EndingChannels>(
        frame, "ends", "", changed(), layout::Orientation::horizontal, 1);
    if (modification) {
      channels->set_modification_message(changed());
    }
    View* view = window.add_child(std::move(channels));
    // one of them is on the only channel
    for (float y = 5; y < 60 && window.find_view("ends") != nullptr; y += 5) {
      drag(view, {100, y}, {120, y});
    }
  };
  const std::vector<std::pair<std::string, Use>> uses = {
      {"text field",
       [](Window& window) {
         auto* field = dynamic_cast<widgets::TextField*>(
             window.add_child(std::make_unique<Ending<widgets::TextField>>(
                 frame, "ends", "", "text", changed())));
         field->text_view()->key_down(std::string(1, keys::enter));
       }},
      {"spinner",
       [](Window& window) {
         dynamic_cast<widgets::Spinner*>(
             window.add_child(std::make_unique<Ending<widgets::Spinner>>(
                 frame, "ends", "", changed())))
             ->increment();
       }},
      {"decimal spinner",
       [](Window& window) {
         dynamic_cast<widgets::DecimalSpinner*>(
             window.add_child(std::make_unique<Ending<widgets::DecimalSpinner>>(
                 frame, "ends", "", changed())))
             ->increment();
       }},
      {"slider", [slide](Window& window) { slide(window, false); }},
      {"slider, modified", [slide](Window& window) { slide(window, true); }},
      {"color control", [choose](Window& window) { choose(window, false); }},
      {"color control, modified",
       [choose](Window& window) { choose(window, true); }},
      {"channel slider", [mix](Window& window) { mix(window, false); }},
      {"channel slider, modified",
       [mix](Window& window) { mix(window, true); }},
      {"list",
       [](Window& window) {
         auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
             std::make_unique<Ending<widgets::ListView>>(frame, "ends")));
         list->add_item(std::make_unique<widgets::StringItem>("item"));
         list->mouse_down({10, 5});
         list->mouse_up({10, 5});
         list->mouse_down({10, 5});
       }},
      {"color well, key",
       [](Window& window) {
         chosen_well(window)->key_down(std::string(1, keys::escape));
       }},
      {"color well, press",
       [](Window& window) { chosen_well(window)->mouse_down({5, 5}); }},
      {"color well, deactivated",
       [](Window& window) { chosen_well(window)->window_activated(false); }},
      {"color well, disabled",
       [](Window& window) { chosen_well(window)->set_enabled(false); }},
  };

  for (const auto& [name, use] : uses) {
    Window window({0, 0, 400, 300}, "ending");

    // When
    use(window);

    // Then
    EXPECT_EQ(window.find_view("ends"), nullptr) << name;
  }
}

}  // namespace
