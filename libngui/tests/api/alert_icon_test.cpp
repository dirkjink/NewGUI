/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/alert.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");

// An alert that answers msg_ask with the bounds of its icon, if it has one.
class IconAlert : public widgets::Alert {
 public:
  using widgets::Alert::Alert;

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      widgets::Alert::message_received(message);
      return;
    }
    Message reply(msg_ask);
    if (gfx::Bitmap* icon = this->icon()) {
      (void)reply.add_rect("icon", icon->bounds());
    }
    (void)message->send_reply(reply);
  }
};

// The bounds of the icon of the alert of \a type shown by go(), optionally
// with the icon \a given; std::nullopt for none.
std::optional<gfx::Rect> icon_of(widgets::AlertType type,
                                 std::unique_ptr<gfx::Bitmap> given = nullptr) {
  auto alert = std::make_unique<IconAlert>("Title", "Text", "OK", "", "",
                                           ButtonWidth::as_usual, type);
  if (given != nullptr) {
    alert->set_icon(std::move(given));
  }
  const Messenger shown =
      *widgets::Alert::go(std::move(alert), [](std::int32_t) {});
  Message reply;
  (void)shown.send_message(Message(msg_ask), &reply);
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\n");
  (void)shown.send_message(key);
  (void)shown.wait_for_looper_quit(5s);
  if (!reply.has_rect("icon")) {
    return std::nullopt;
  }
  return reply.get_rect("icon", {});
}

TEST(AlertIconTest, TheTypeGivesTheIcon) {
  // What is tested: With the fixed text system (plain font 12) and the
  // lunasvg renderer: alerts of every type shown by go(); a warning alert
  // given a 16 × 16 icon by set_icon(); an info alert without a renderer.
  // Success criteria: Info, idea, warning and stop alerts show their
  // system icon at Haiku's large icon size, 32 × 32 for a 12 pixel font;
  // an empty alert shows none. An icon given by set_icon() takes the type
  // icon's place at its own size. Without a renderer there is no icon,
  // and the alert still shows.
  // Why it matters: The type icon tells at a glance what an alert is
  // about, as in Haiku; NewGUI draws its own SVG icons.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const svg::LunaSvgRenderer renderer;
  gfx::VectorIconRenderer::set_default(&renderer);
  const gfx::Rect large{0, 0, 32, 32};

  // When
  const auto info = icon_of(widgets::AlertType::info);
  const auto idea = icon_of(widgets::AlertType::idea);
  const auto warning = icon_of(widgets::AlertType::warning);
  const auto stop = icon_of(widgets::AlertType::stop);
  const auto empty = icon_of(widgets::AlertType::empty);
  const auto given =
      icon_of(widgets::AlertType::warning,
              std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, 16, 16},
                                            gfx::ColorSpace::rgba32));
  gfx::VectorIconRenderer::set_default(nullptr);
  const auto without_renderer = icon_of(widgets::AlertType::info);

  // Then
  EXPECT_EQ(info, large);
  EXPECT_EQ(idea, large);
  EXPECT_EQ(warning, large);
  EXPECT_EQ(stop, large);
  EXPECT_EQ(empty, std::nullopt);
  EXPECT_EQ(given, (gfx::Rect{0, 0, 16, 16}));
  EXPECT_EQ(without_renderer, std::nullopt);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
