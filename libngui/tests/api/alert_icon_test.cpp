/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>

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
    (void)alert->set_icon(std::move(given));
  }
  const Messenger shown =
      *widgets::Alert::go(std::move(alert), [](std::int32_t) {});
  Message reply;
  (void)shown.send_message(Message(msg_ask), &reply);
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\n");
  (void)shown.send_message(key);
  EXPECT_TRUE(shown.wait_for_looper_quit(5s).has_value());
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

TEST(AlertIconTest, SetIconReplacesTheIconOrBringsBackTheType) {
  // What is tested: set_icon() on a warning alert before go(): nullptr, a
  // 16 × 16 icon, another 16 × 16 one, a 24 × 24 one, then nullptr; shown
  // with the lunasvg renderer.
  // Success criteria: icon() is the last icon given at each step (24 × 24
  // after the third); after nullptr there is none until go(), which shows
  // the type's icon, 32 × 32. Each set_icon() gives back the icon the one
  // before gave: nothing at first, then the 16 × 16 icons, then the 24 × 24
  // one.
  // Why it matters: Haiku's SetIcon(NULL) brings back the type's icon; a
  // program may change the icon until the alert shows. A setter of an
  // owned object gives the old one back (ADR-138).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const svg::LunaSvgRenderer renderer;
  gfx::VectorIconRenderer::set_default(&renderer);
  auto alert = std::make_unique<IconAlert>("Title", "Text", "OK", "", "",
                                           ButtonWidth::as_usual,
                                           widgets::AlertType::warning);
  const auto icon = [](float size) {
    return std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, size, size},
                                         gfx::ColorSpace::rgba32);
  };

  // When
  const bool nothing_back = alert->set_icon(nullptr) == nullptr;
  const bool none_at_first = alert->icon() == nullptr;
  const bool nothing_before_first = alert->set_icon(icon(16)) == nullptr;
  gfx::Bitmap* const first_icon = alert->icon();
  const gfx::Rect first = first_icon->bounds();
  const std::unique_ptr<gfx::Bitmap> first_back = alert->set_icon(icon(16));
  const gfx::Rect same = alert->icon()->bounds();
  const std::unique_ptr<gfx::Bitmap> second_back = alert->set_icon(icon(24));
  const gfx::Rect larger = alert->icon()->bounds();
  const std::unique_ptr<gfx::Bitmap> larger_back = alert->set_icon(nullptr);
  const bool none = alert->icon() == nullptr;
  const Messenger shown =
      *widgets::Alert::go(std::move(alert), [](std::int32_t) {});
  Message reply;
  (void)shown.send_message(Message(msg_ask), &reply);
  (void)shown.send_message(msg_quit_requested);
  EXPECT_TRUE(shown.wait_for_looper_quit(5s).has_value());
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(nothing_back);
  EXPECT_TRUE(nothing_before_first);
  EXPECT_EQ(first_back.get(), first_icon);
  ASSERT_NE(second_back, nullptr);
  EXPECT_EQ(second_back->bounds(), (gfx::Rect{0, 0, 16, 16}));
  ASSERT_NE(larger_back, nullptr);
  EXPECT_EQ(larger_back->bounds(), (gfx::Rect{0, 0, 24, 24}));
  EXPECT_TRUE(none_at_first);
  EXPECT_EQ(first, (gfx::Rect{0, 0, 16, 16}));
  EXPECT_EQ(same, (gfx::Rect{0, 0, 16, 16}));
  EXPECT_EQ(larger, (gfx::Rect{0, 0, 24, 24}));
  EXPECT_TRUE(none);
  EXPECT_EQ(reply.get_rect("icon", {}), (gfx::Rect{0, 0, 32, 32}));
}

// A backend that draws nothing but keeps the source rectangles of the images
// drawn, as the display list dump gives it ("[x0 y0 x1 y1]").
class ImageSourceBackend : public test::PixelBackend {
 public:
  void render(const gfx::DisplayList& list, gfx::Point origin) override {
    test::PixelBackend::render(list, origin);
    const std::string dump = gfx::dump_text(list);
    const std::scoped_lock guard(lock_);
    for (std::size_t at = dump.find("DrawImage"); at != std::string::npos;
         at = dump.find("DrawImage", at + 1)) {
      const std::size_t src = dump.find(" src=", at) + 5;
      sources_.insert(dump.substr(src, dump.find(" dst=", src) - src));
    }
  }

  // The sources since the last call.
  std::set<std::string> take() {
    const std::scoped_lock guard(lock_);
    return std::exchange(sources_, {});
  }

 private:
  std::mutex lock_;
  std::set<std::string> sources_;
};

TEST(AlertIconTest, TheTypeIconIsDrawnForTheDevicePixels) {
  // What is tested: A warning alert shown with the lunasvg renderer, its
  // window's scale changed (msg_window_resized with "be:scale") and drawn
  // for a snapshot after each change: at 2 without a renderer, then with
  // it at 3, 2, 1 and 2 again.
  // Success criteria: Without a renderer the icon cannot be drawn anew:
  // the 32 × 32 one is drawn (stretched). With the renderer it is drawn
  // from 96 × 96 pixels at scale 3, from 64 × 64 at scale 2, from the 32 ×
  // 32 icon at scale 1, and from 64 × 64 again at scale 2.
  // Why it matters: On a HiDPI screen the icon is drawn for the device
  // pixels, sharp, not a blurred enlargement; moving the window between
  // screens draws it for the new one.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const svg::LunaSvgRenderer renderer;
  gfx::VectorIconRenderer::set_default(&renderer);
  auto alert = std::make_unique<IconAlert>("Title", "Text", "OK", "", "",
                                           ButtonWidth::as_usual,
                                           widgets::AlertType::warning);
  auto backend = std::make_unique<ImageSourceBackend>();
  ImageSourceBackend* sources = backend.get();
  ASSERT_TRUE(alert->use_backend(std::move(backend)).has_value());
  const Messenger shown =
      *widgets::Alert::go(std::move(alert), [](std::int32_t) {});
  // The icon's sources drawn at \a scale.
  const auto drawn_at = [&](float scale) {
    Message resized(msg_window_resized);
    (void)resized.add_float("be:scale", scale);
    (void)shown.send_message(resized);
    (void)sources->take();
    (void)Window::snapshot(shown).get();
    return sources->take();
  };

  // When
  gfx::VectorIconRenderer::set_default(nullptr);
  const std::set<std::string> stretched = drawn_at(2);
  gfx::VectorIconRenderer::set_default(&renderer);
  const std::set<std::string> three = drawn_at(3);
  const std::set<std::string> two = drawn_at(2);
  const std::set<std::string> one = drawn_at(1);
  const std::set<std::string> two_again = drawn_at(2);
  (void)shown.send_message(msg_quit_requested);
  EXPECT_TRUE(shown.wait_for_looper_quit(5s).has_value());
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  const std::set<std::string> small = {"[0 0 32 32]"};
  EXPECT_EQ(stretched, small);
  EXPECT_EQ(three, (std::set<std::string>{"[0 0 96 96]"}));
  EXPECT_EQ(two, (std::set<std::string>{"[0 0 64 64]"}));
  EXPECT_EQ(one, small);
  EXPECT_EQ(two_again, two);
}

}  // namespace
