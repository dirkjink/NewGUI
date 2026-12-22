/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_default.hpp"
#include <libngui/application.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/notification.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/test/driver.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;

// The RGBA bytes of the system icon \a name at 64 × 64, as send() hands an
// icon on.
std::vector<std::uint8_t> rgba_of(std::string_view name) {
  gfx::Bitmap icon({0, 0, 64, 64}, gfx::ColorSpace::rgba32);
  if (!gfx::IconUtils::get_system_icon(name, icon).has_value()) {
    return {};
  }
  std::vector<std::uint8_t> rgba;
  const auto row = static_cast<std::size_t>(icon.bytes_per_row());
  const std::span<const std::uint8_t> bits = std::as_const(icon).bits();
  for (std::size_t y = 0; y < 64; y++) {
    for (std::size_t x = 0; x < 64; x++) {
      const std::span<const std::uint8_t> pixel =
          bits.subspan((y * row) + (x * 4), 4);
      rgba.insert(rgba.end(), {pixel[2], pixel[1], pixel[0], pixel[3]});
    }
  }
  return rgba;
}

TEST(NotificationIconTest, WithoutAnIconTheTypeGivesOne) {
  // What is tested: With the lunasvg renderer on the headless platform:
  // notifications of each type without an icon of their own, one with
  // its own 2 × 1 icon; then, without a renderer, one without an icon.
  // Success criteria: Information and progress show Haiku's Notify_Notice,
  // important ones Notify_Achtung, errors Notify_Danger, each 64 × 64 as
  // RGBA; the one with its own icon keeps it; without a renderer there is
  // none, and the notification is still sent. icon() stays nullptr.
  // Why it matters: A notification tells at a glance how much it matters,
  // with Haiku's own notification icons (Humdinger's grading from notice
  // to danger), where Haiku shows the application's icon NewGUI lacks.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.example-notify");
  auto owned = std::make_unique<HeadlessPlatform>();
  HeadlessPlatform* platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  const Driver driver(app);
  const svg::LunaSvgRenderer renderer;
  const ScopedDefault<gfx::VectorIconRenderer> scoped_renderer(&renderer);
  const gfx::Bitmap own({0, 0, 2, 1}, gfx::ColorSpace::rgba32);
  Notification with_own(NotificationType::error);
  ASSERT_TRUE(with_own.set_icon(&own).has_value());
  const Notification information(NotificationType::information);

  // When
  for (const NotificationType type :
       {NotificationType::information, NotificationType::progress,
        NotificationType::important, NotificationType::error}) {
    ASSERT_TRUE(Notification(type).send().has_value());
  }
  ASSERT_TRUE(with_own.send().has_value());
  gfx::VectorIconRenderer::set_default(nullptr);
  const auto without_renderer = information.send();
  const std::vector<extension::NotificationSpec> shown =
      platform->notifications();

  // Then
  ASSERT_TRUE(without_renderer.has_value());
  ASSERT_EQ(shown.size(), 6U);
  gfx::VectorIconRenderer::set_default(&renderer);
  const std::vector<std::uint8_t> notice = rgba_of("Notify_Notice");
  const std::vector<std::uint8_t> achtung = rgba_of("Notify_Achtung");
  const std::vector<std::uint8_t> danger = rgba_of("Notify_Danger");
  ASSERT_FALSE(notice.empty());
  EXPECT_EQ(shown[0].icon_width, 64);
  EXPECT_EQ(shown[0].icon_height, 64);
  EXPECT_EQ(shown[0].icon, notice);
  EXPECT_EQ(shown[1].icon, notice);
  EXPECT_EQ(shown[2].icon, achtung);
  EXPECT_EQ(shown[3].icon, danger);
  EXPECT_NE(achtung, notice);
  EXPECT_NE(danger, achtung);
  EXPECT_EQ(shown[4].icon_width, 2);
  EXPECT_EQ(shown[4].icon_height, 1);
  EXPECT_TRUE(shown[5].icon.empty());
  EXPECT_EQ(information.icon(), nullptr);
}

}  // namespace
