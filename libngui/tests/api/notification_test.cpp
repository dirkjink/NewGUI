/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Notifications of the system: Notification and what it hands
// to the platform, on the headless platform, which keeps them and clicks
// them as a user would.

#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/message.hpp>
#include <libngui/notification.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_open_mail = 0x6f6d616c;  // 'omal'

// An application that counts the msg_open_mail it gets.
class MailApp : public Application {
 public:
  MailApp() : Application("application/x-vnd.example-mail") {}

  void message_received(Message* message) override {
    if (message->what == msg_open_mail) {
      if (message->get_string("mailbox", "") == "inbox") {
        clicks++;
      }
      return;
    }
    Application::message_received(message);
  }

  std::atomic<int> clicks = 0;  // with "mailbox" "inbox"
};

TEST(NotificationTest, ANotificationKeepsWhatItIsGiven) {
  // What is tested: A Notification of type Progress made while the
  // application "application/x-vnd.example-mail" exists: group, title,
  // content and id set; progress set to 0.5, then 1.5, -1 and NaN; a 2 × 2
  // icon set, the notification copied, the icon removed and an invalid
  // bitmap given as icon.
  // Success criteria: It keeps the values; its source is the application's
  // signature with the name "example-mail"; the progress stays within 0
  // to 1 (1.5 gives 1, -1 and NaN give 0); the copy has an icon of its
  // own; set_icon(nullptr) removes it; the invalid bitmap fails with
  // invalid_argument.
  // Why it matters: Notification is Haiku's; what it keeps is
  // what the system shows.
  //
  // Given
  const MailApp app;
  Notification notification(NotificationType::progress);
  const gfx::Bitmap icon(gfx::Rect{0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap invalid(gfx::Rect{0, 0, 0, 0}, gfx::ColorSpace::rgba32);

  // When
  notification.set_group("Mail");
  notification.set_title("New mail");
  notification.set_content("3 messages");
  notification.set_message_id("fetch");
  notification.set_progress(0.5F);
  const float half = notification.progress();
  notification.set_progress(1.5F);
  const float over = notification.progress();
  notification.set_progress(-1);
  const float under = notification.progress();
  notification.set_progress(std::nanf(""));
  const float nan = notification.progress();
  const bool icon_set = notification.set_icon(&icon).has_value();
  const Notification copy(notification);
  notification.set_icon(nullptr).value();
  const auto refused = notification.set_icon(&invalid);

  // Then
  EXPECT_EQ(notification.type(), NotificationType::progress);
  EXPECT_EQ(notification.source_signature(), "application/x-vnd.example-mail");
  EXPECT_EQ(notification.source_name(), "example-mail");
  EXPECT_EQ(notification.group(), "Mail");
  EXPECT_EQ(notification.title(), "New mail");
  EXPECT_EQ(notification.content(), "3 messages");
  EXPECT_EQ(notification.message_id(), "fetch");
  EXPECT_FLOAT_EQ(half, 0.5F);
  EXPECT_FLOAT_EQ(over, 1);
  EXPECT_FLOAT_EQ(under, 0);
  EXPECT_FLOAT_EQ(nan, 0);
  EXPECT_TRUE(icon_set);
  ASSERT_NE(copy.icon(), nullptr);
  EXPECT_NE(copy.icon(), &icon);
  EXPECT_EQ(copy.title(), "New mail");
  EXPECT_EQ(notification.icon(), nullptr);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
}

TEST(NotificationTest, NotificationsAreCopiedAndMovedWithTheirClick) {
  // What is tested: A notification of type Error with a title, a click
  // message and an icon: copy-assigned to another, assigned to itself,
  // move-constructed and move-assigned; then its click message cleared.
  // Success criteria: Every copy and move keeps type, title, click
  // message and an icon; the copy's icon is its own; self-assignment
  // changes nothing; set_on_click_message(nullptr) leaves on_click_message()
  // nullptr.
  // Why it matters: Programs keep notifications in containers and update
  // them (Haiku's BNotification is copied by value through BMessages);
  // the click message decides what the application gets when the user
  // clicks.
  //
  // Given
  const MailApp app;
  Notification original(NotificationType::error);
  original.set_title("Failed");
  Message click(msg_open_mail);
  (void)click.add_string("mailbox", "inbox");
  original.set_on_click_message(&click);
  const gfx::Bitmap icon(gfx::Rect{0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  ASSERT_TRUE(original.set_icon(&icon).has_value());
  Notification assigned(NotificationType::information);

  // When
  assigned = original;
  const Notification& same = assigned;
  assigned = same;
  Notification moved(std::move(assigned));
  Notification move_assigned(NotificationType::information);
  move_assigned = std::move(moved);
  const bool click_kept =
      move_assigned.on_click_message() != nullptr &&
      move_assigned.on_click_message()->get_string("mailbox", "") == "inbox";
  move_assigned.set_on_click_message(nullptr);

  // Then
  EXPECT_EQ(move_assigned.type(), NotificationType::error);
  EXPECT_EQ(move_assigned.title(), "Failed");
  EXPECT_TRUE(click_kept);
  ASSERT_NE(move_assigned.icon(), nullptr);
  EXPECT_NE(move_assigned.icon(), original.icon());
  EXPECT_EQ(move_assigned.on_click_message(), nullptr);
  EXPECT_NE(original.on_click_message(), nullptr);
}

TEST(NotificationTest, SendHandsItToThePlatform) {
  // What is tested: The application "application/x-vnd.example-mail" on
  // the headless platform; an Important notification with group, title,
  // content, a click message (msg_open_mail with "mailbox" "inbox") and a 2 × 1
  // icon in B_RGB32 (red, then half blue) sent for 5 s; an Information
  // notification without anything more sent with the default time.
  // Success criteria: The platform shows two: the first of kind Important
  // from "example-mail" with the texts, 5000 ms, the application as target
  // and the click message, and the icon as RGBA bytes 255 0 0 255, 0 0 128
  // 255; the second of kind Information with a timeout of -1 ms, no click
  // and no icon.
  // Why it matters: The platform's notifications show what send() hands
  // on; the icon goes to the systems as plain RGBA.
  //
  // Given
  const TestEnvironment environment;
  MailApp app;
  auto owned = std::make_unique<HeadlessPlatform>();
  HeadlessPlatform* platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  const Driver driver(app);
  gfx::Bitmap icon(gfx::Rect{0, 0, 2, 1}, gfx::ColorSpace::rgb32);
  // B_RGB32 lies as B, G, R, unused
  const auto pixels = std::to_array<std::uint8_t>({0, 0, 255, 0, 128, 0, 0, 0});
  ASSERT_TRUE(
      icon.import_bits(pixels, 8, 0, gfx::ColorSpace::rgb32).has_value());
  Notification mail(NotificationType::important);
  mail.set_group("Mail");
  mail.set_title("New mail");
  mail.set_content("From Ada");
  Message open(msg_open_mail);
  (void)open.add_string("mailbox", "inbox");
  mail.set_on_click_message(&open);
  ASSERT_TRUE(mail.set_icon(&icon).has_value());
  Notification plain(NotificationType::information);
  plain.set_title("Done");

  // When
  const auto sent = mail.send(5s);
  const auto sent_plain = plain.send();
  const std::vector<extension::NotificationSpec> shown =
      platform->notifications();

  // Then
  ASSERT_TRUE(sent.has_value()) << sent.error().message;
  ASSERT_TRUE(sent_plain.has_value());
  ASSERT_EQ(shown.size(), 2U);
  EXPECT_EQ(shown[0].kind, extension::NotificationSpec::Kind::important);
  EXPECT_EQ(shown[0].application, "example-mail");
  EXPECT_EQ(shown[0].group, "Mail");
  EXPECT_EQ(shown[0].title, "New mail");
  EXPECT_EQ(shown[0].content, "From Ada");
  EXPECT_EQ(shown[0].timeout, 5000ms);
  EXPECT_EQ(shown[0].target, app_messenger());
  ASSERT_TRUE(shown[0].on_click.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(shown[0].on_click->what, msg_open_mail);
  EXPECT_EQ(shown[0].icon_width, 2);
  EXPECT_EQ(shown[0].icon_height, 1);
  EXPECT_EQ(shown[0].icon,
            (std::vector<std::uint8_t>{255, 0, 0, 255, 0, 0, 128, 255}));
  EXPECT_EQ(shown[1].kind, extension::NotificationSpec::Kind::information);
  EXPECT_EQ(shown[1].timeout, -1ms);
  EXPECT_FALSE(shown[1].on_click.has_value());
  EXPECT_TRUE(shown[1].icon.empty());
}

TEST(NotificationTest, AnIconAwayFromTheOriginKeepsEveryPixel) {
  // What is tested: A notification sent on the headless platform with an icon
  //   whose bounds are {4048.1877, 0, 4219.6436, 2}, 172 × 2 pixels, the last
  //   pixel of its first row opaque red.
  // Success criteria: The platform gets 172 × 2 pixels with red at (171, 0).
  // Why it matters: bounds().width() is 171.99976 in float; cut off, it gave
  //   an icon one column short.
  //
  // Given
  const TestEnvironment environment;
  MailApp app;
  auto owned = std::make_unique<HeadlessPlatform>();
  HeadlessPlatform* platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  const Driver driver(app);
  gfx::Bitmap icon({4048.1877F, 0, 4219.6436F, 2}, gfx::ColorSpace::rgba32);
  const std::span<std::uint8_t> last =
      icon.bits().subspan(std::size_t{171} * 4, 4);
  last[2] = 255;
  last[3] = 255;
  Notification notification(NotificationType::information);
  ASSERT_TRUE(notification.set_icon(&icon).has_value());

  // When
  ASSERT_TRUE(notification.send().has_value());

  // Then
  const std::vector<extension::NotificationSpec> shown =
      platform->notifications();
  ASSERT_EQ(shown.size(), 1U);
  EXPECT_EQ(shown[0].icon_width, 172);
  EXPECT_EQ(shown[0].icon_height, 2);
  ASSERT_EQ(shown[0].icon.size(), std::size_t{172} * 2 * 4);
  EXPECT_EQ(std::vector<std::uint8_t>(shown[0].icon.begin() + 684,
                                      shown[0].icon.begin() + 688),
            (std::vector<std::uint8_t>{255, 0, 0, 255}));
}

TEST(NotificationTest, SendHandsTextOnAsWellFormedUtf8) {
  // What is tested: A notification on the headless platform whose title is
  // "März" in Latin-1 (the byte E4), whose content holds a stray
  // continuation byte, an overlong "/" (C0 AF), a surrogate (ED A0 80) and
  // a sequence cut off at the end (E2 82), whose group is the byte FF and
  // whose message id is "id" and the byte 80; a second one with the
  // well-formed "Grüße € 😀".
  // Success criteria: The platform gets each byte that is no UTF-8 as
  // U+FFFD (EF BF BD) and everything else unchanged; the getters still
  // give what was set.
  // Why it matters: Titles come from file names and other programs' data.
  // The desktop's notification service is reached over D-Bus, whose
  // library ends the process when it is handed a string that is no UTF-8,
  // after send() has already returned success.
  //
  // Given
  const TestEnvironment environment;
  MailApp app;
  auto owned = std::make_unique<HeadlessPlatform>();
  HeadlessPlatform* platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  const Driver driver(app);
  const std::string replacement = "\xef\xbf\xbd";
  Notification broken(NotificationType::information);
  broken.set_title("M\xe4rz");
  broken.set_content("a\x80 b\xc0\xaf c\xed\xa0\x80 d\xe2\x82");
  broken.set_group("\xff");
  broken.set_message_id("id\x80");
  Notification fine(NotificationType::information);
  const std::string greeting =
      "Gr\xc3\xbc\xc3\x9f"
      "e \xe2\x82\xac \xf0\x9f\x98\x80";
  fine.set_title(greeting);

  // When
  const auto sent = broken.send();
  const auto sent_fine = fine.send();
  const std::vector<extension::NotificationSpec> shown =
      platform->notifications();

  // Then
  ASSERT_TRUE(sent.has_value()) << sent.error().message;
  ASSERT_TRUE(sent_fine.has_value());
  ASSERT_EQ(shown.size(), 2U);
  EXPECT_EQ(shown[0].title, "M" + replacement + "rz");
  EXPECT_EQ(shown[0].content, "a" + replacement + " b" + replacement +
                                  replacement + " c" + replacement +
                                  replacement + replacement + " d" +
                                  replacement + replacement);
  EXPECT_EQ(shown[0].group, replacement);
  EXPECT_EQ(shown[0].id, "id" + replacement);
  EXPECT_EQ(broken.title(), "M\xe4rz");
  EXPECT_EQ(shown[1].title, greeting);
}

TEST(NotificationTest, AnIconWithTooManyPixelsIsRefused) {
  // What is tested: set_icon() of a notification that has a 2 × 1 icon,
  // with a bitmap of 4097 × 4096 pixels, then with one of 4096 × 4096.
  // Success criteria: The first is invalid_argument and the 2 × 1 icon
  // stays; the second is taken.
  // Why it matters: The icon reaches the desktop as the bytes of a D-Bus
  // message, whose arrays hold 64 MiB at most (4096 × 4096 pixels of four
  // bytes); the D-Bus library ends the process over a longer one, after
  // send() has already returned success.
  //
  // Given
  const gfx::Bitmap small(gfx::Rect{0, 0, 2, 1}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap too_large(gfx::Rect{0, 0, 4097, 4096},
                              gfx::ColorSpace::rgba32);
  const gfx::Bitmap largest(gfx::Rect{0, 0, 4096, 4096},
                            gfx::ColorSpace::rgba32);
  ASSERT_TRUE(too_large.is_valid());
  ASSERT_TRUE(largest.is_valid());
  Notification notification(NotificationType::information);
  ASSERT_TRUE(notification.set_icon(&small).has_value());

  // When
  const auto refused = notification.set_icon(&too_large);
  const gfx::Bitmap* kept = notification.icon();
  const std::int32_t kept_width = kept != nullptr ? kept->pixel_width() : 0;
  const auto taken = notification.set_icon(&largest);

  // Then
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(kept_width, 2);
  ASSERT_TRUE(taken.has_value()) << taken.error().message;
  ASSERT_NE(notification.icon(), nullptr);
  EXPECT_EQ(notification.icon()->pixel_width(), 4096);
}

TEST(NotificationTest, AClickReachesTheApplication) {
  // What is tested: The application on the headless platform sends a
  // progress notification with the id "fetch" (progress 0.25) and a
  // click message, then again with the same id (progress 0.75), then one
  // without a click; the user clicks the first and the last
  // (click_notification()).
  // Success criteria: The platform shows two notifications: the second
  // sending took the place of the first (progress 0.75). The click on it
  // gives the application msg_open_mail with "mailbox" "inbox" once; the
  // click on the one without a click message fails with invalid_argument.
  // Why it matters: A progress is one notification that changes, and a
  // click must reach the application, as Haiku's notifications
  // do.
  //
  // Given
  const TestEnvironment environment;
  MailApp app;
  auto owned = std::make_unique<HeadlessPlatform>();
  HeadlessPlatform* platform = owned.get();
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  Driver driver(app);
  Notification progress(NotificationType::progress);
  progress.set_message_id("fetch");
  Message open(msg_open_mail);
  (void)open.add_string("mailbox", "inbox");
  progress.set_on_click_message(&open);
  const Notification plain(NotificationType::information);

  // When
  progress.set_progress(0.25F);
  ASSERT_TRUE(progress.send().has_value());
  progress.set_progress(0.75F);
  ASSERT_TRUE(progress.send().has_value());
  ASSERT_TRUE(plain.send().has_value());
  const std::vector<extension::NotificationSpec> shown =
      platform->notifications();
  const auto clicked = platform->click_notification(0);
  const auto refused = platform->click_notification(1);
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // Then
  ASSERT_EQ(shown.size(), 2U);
  EXPECT_EQ(shown[0].id, "fetch");
  EXPECT_FLOAT_EQ(shown[0].progress, 0.75F);
  EXPECT_TRUE(clicked.has_value());
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (app.clicks == 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  EXPECT_EQ(app.clicks, 1);
}

TEST(NotificationTest, SendNeedsARunningApplication) {
  // What is tested: A notification sent while no application runs.
  // Success criteria: send() fails with not_supported.
  // Why it matters: Without a platform there are no notifications to show
  // it; the caller must hear so rather than lose it silently.
  //
  // Given
  Notification notification(NotificationType::error);
  notification.set_title("Failed");

  // When
  const auto sent = notification.send();

  // Then
  ASSERT_FALSE(sent.has_value());
  EXPECT_EQ(sent.error().code, ErrorCode::not_supported);
}

}  // namespace
