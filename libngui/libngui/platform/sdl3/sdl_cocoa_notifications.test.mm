/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The system's notifications on macOS (module P5): what a notification
// becomes for UNUserNotificationCenter, the refusal outside an application
// bundle (the test program has none) and the way a click goes. A delivered
// notification needs a bundle and the user's permission.

#include <libngui/platform/sdl3/private/cocoa_notifications.hpp>

#import <Foundation/Foundation.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>

#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::platform::details;
using namespace ngui::test;

constexpr std::uint32_t opened_message = 0x6f70656e;  // 'open'

TEST(SdlCocoaNotificationsTest, ANotificationBecomesARequest) {
  // What is tested: Notifications as content of requests (content_of()):
  // an Important one from "example-mail" in the group "Mail" with the id
  // "mail"; a Progress one at 0.75 with the text "Fetching" and no id; an
  // Information one.
  // Success criteria: The first has the identifier "mail", its texts, the
  // thread "Mail" and is time sensitive; the second a new identifier of
  // 36 characters (a UUID), the body "Fetching\n75 %", the thread
  // "example-mail", not time sensitive; the third another new identifier.
  // Why it matters: The identifier makes a notification with the same id
  // take the place of the one delivered, and the thread groups them as
  // Haiku's groups do (module P5).
  //
  // Given
  extension::NotificationSpec mail;
  mail.kind = extension::NotificationSpec::Kind::important;
  mail.application = "example-mail";
  mail.group = "Mail";
  mail.id = "mail";
  mail.title = "New mail";
  mail.content = "From Ada";
  extension::NotificationSpec progress;
  progress.kind = extension::NotificationSpec::Kind::progress;
  progress.application = "example-mail";
  progress.content = "Fetching";
  progress.progress = 0.75f;
  extension::NotificationSpec plain;

  // When
  const CocoaNotificationContent first = content_of(mail);
  const CocoaNotificationContent second = content_of(progress);
  const CocoaNotificationContent third = content_of(plain);

  // Then
  EXPECT_EQ(first.identifier, "mail");
  EXPECT_EQ(first.title, "New mail");
  EXPECT_EQ(first.body, "From Ada");
  EXPECT_EQ(first.thread, "Mail");
  EXPECT_TRUE(first.time_sensitive);
  EXPECT_EQ(second.identifier.size(), 36u);
  EXPECT_EQ(second.body, "Fetching\n75 %");
  EXPECT_EQ(second.thread, "example-mail");
  EXPECT_FALSE(second.time_sensitive);
  EXPECT_NE(third.identifier, second.identifier);
}

TEST(SdlCocoaNotificationsTest, WithoutABundleThereAreNone) {
  // What is tested: CocoaNotifications::create() in the test program,
  // which is no application bundle (no bundle identifier).
  // Success criteria: It fails with not_supported (instead of
  // UNUserNotificationCenter throwing).
  // Why it matters: macOS gives notifications to bundles only; a program
  // without one must hear so from send() rather than crash (module P5).
  //
  // Given
  if (NSBundle.mainBundle.bundleIdentifier != nil) {
    GTEST_SKIP() << "the test runs in a bundle";
  }

  // When
  const auto created = CocoaNotifications::create();

  // Then
  ASSERT_FALSE(created.has_value());
  EXPECT_EQ(created.error().code, ErrorCode::not_supported);
}

TEST(SdlCocoaNotificationsTest, AClickSendsTheClickMessage) {
  // What is tested: The click messages kept by identifier (remember(), as
  // show() keeps them): "mail" with opened_message to a looper of the test, then
  // "done" without one; the user clicks "done", "mail" and "unknown"
  // (clicked(), as the center's delegate does for the default action).
  // Success criteria: The looper gets opened_message once.
  // Why it matters: A click on a notification must reach the application
  // (module P5), and only for the notification that has a click message.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger looper = *started;
  extension::NotificationSpec mail;
  mail.target = looper;
  mail.on_click = Message(opened_message);
  extension::NotificationSpec done;

  // When
  CocoaNotifications::remember("mail", mail);
  CocoaNotifications::remember("done", done);
  CocoaNotifications::clicked("done");
  CocoaNotifications::clicked("mail");
  CocoaNotifications::clicked("unknown");
  const bool clicked = record->wait_for(1);

  // Then
  ASSERT_TRUE(clicked);
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"looper:" + std::to_string(opened_message)}));
  (void)looper.send_message(msg_quit_requested);
}

TEST(SdlCocoaNotificationsTest, ClicksAreForgottenOnceDeliveredOrOld) {
  // What is tested: The click messages kept by identifier: "first" with
  // 'frst', then 256 more ("n0" to "n255") with 'othr'; the user clicks
  // "first", then "n255" twice; then "last" with 'last' is kept and
  // clicked.
  // Success criteria: The looper gets 'othr' once, then 'last': "first"
  // was forgotten as the oldest beyond 256, "n255" once its click was
  // delivered.
  // Why it matters: A click message was kept for each notification for
  // the life of the process, and a notification without an id has a new
  // identifier each time: an application sending them now and then grew
  // without end (finding 29 of the defect analysis of 2026-12-06).
  //
  // Given
  constexpr std::uint32_t first_message = 0x66727374;  // 'frst'
  constexpr std::uint32_t other_message = 0x6f746872;  // 'othr'
  constexpr std::uint32_t last_message = 0x6c617374;   // 'last'
  auto record = std::make_shared<LooperRecord>();
  const auto started = Looper::run(std::make_unique<RecordingLooper>(record));
  ASSERT_TRUE(started.has_value());
  const Messenger looper = *started;
  extension::NotificationSpec first;
  first.target = looper;
  first.on_click = Message(first_message);
  extension::NotificationSpec other;
  other.target = looper;
  other.on_click = Message(other_message);
  extension::NotificationSpec last;
  last.target = looper;
  last.on_click = Message(last_message);
  CocoaNotifications::remember("first", first);
  for (int i = 0; i < 256; i++) {
    CocoaNotifications::remember("n" + std::to_string(i), other);
  }

  // When
  CocoaNotifications::clicked("first");
  CocoaNotifications::clicked("n255");
  CocoaNotifications::clicked("n255");
  CocoaNotifications::remember("last", last);
  CocoaNotifications::clicked("last");
  const bool clicked = record->wait_for(2);

  // Then
  ASSERT_TRUE(clicked);
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"looper:" + std::to_string(other_message),
                                      "looper:" + std::to_string(last_message)}));
  (void)looper.send_message(msg_quit_requested);
}

}  // namespace
