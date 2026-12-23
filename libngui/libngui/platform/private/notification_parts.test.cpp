/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/private/notification_parts.hpp>

#include <libngui/platform/extension/platform.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace ngui::platform::details {
namespace {

using extension::NotificationSpec;

TEST(NotificationPartsTest, ProgressIsAPercentageOfWholeNumbers) {
  // What is tested: The percent of the progress 0, 0.456, 1, 1.5, -0.5, NaN and
  //   infinity; the text of a progress of 0.456 with "Copying", without text,
  //   and of an information.
  // Success criteria: 0, 46, 100, 100, 0, 0 and 100. "Copying\n46 %", "46 %",
  //   and the information's text as it is.
  // Why it matters: A program's progress is a quotient, 0 / 0 at the start:
  //   the D-Bus server was sent any number, Windows and macOS an undefined
  //   one.
  //
  // Given
  const float infinity = std::numeric_limits<float>::infinity();
  const std::vector<float> progress = {
      0,       0.456F, 1, 1.5F, -0.5F, std::numeric_limits<float>::quiet_NaN(),
      infinity};
  NotificationSpec copying;
  copying.kind = NotificationSpec::Kind::progress;
  copying.progress = 0.456F;
  const NotificationSpec silent = copying;
  copying.content = "Copying";
  NotificationSpec information = copying;
  information.kind = NotificationSpec::Kind::information;

  // When
  std::vector<int> percent;
  for (const float value : progress) {
    NotificationSpec spec;
    spec.progress = value;
    percent.push_back(notification_percent(spec));
  }
  const std::string text = notification_text_with_percent(copying);
  const std::string without = notification_text_with_percent(silent);
  const std::string plain = notification_text_with_percent(information);

  // Then
  EXPECT_EQ(percent, (std::vector<int>{0, 46, 100, 100, 0, 0, 100}));
  EXPECT_EQ(text, "Copying\n46 %");
  EXPECT_EQ(without, "46 %");
  EXPECT_EQ(plain, "Copying");
}

TEST(NotificationPartsTest, TheSenderAndTheIconAreChecked) {
  // What is tested: The sender with a group and without; the icon of 2 × 3
  //   pixels with 24 bytes, with 23, 28 and none, and with a width of 0 and
  //   of -2.
  // Success criteria: The group, then the application. Only the icon of 24
  //   bytes counts.
  // Why it matters: The systems read as many bytes as width and height say.
  //
  // Given
  NotificationSpec spec;
  spec.application = "Mail";
  const std::string application = notification_sender(spec);
  spec.group = "Inbox";
  const auto has_icon = [&spec](std::int32_t width, std::size_t bytes) {
    spec.icon_width = width;
    spec.icon_height = 3;
    spec.icon.assign(bytes, 0);
    return has_notification_icon(spec);
  };

  // When
  const std::string group = notification_sender(spec);
  const std::vector<bool> icons = {has_icon(2, 24), has_icon(2, 23),
                                   has_icon(2, 28), has_icon(2, 0),
                                   has_icon(0, 24), has_icon(-2, 24)};

  // Then
  EXPECT_EQ(application, "Mail");
  EXPECT_EQ(group, "Inbox");
  EXPECT_EQ(icons,
            (std::vector<bool>{true, false, false, false, false, false}));
}

}  // namespace
}  // namespace ngui::platform::details
