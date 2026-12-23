/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/macos/private/cocoa_notifications.hpp>

#include <libngui/error.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/system_notifications.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>

using ngui::Message;
using ngui::Messenger;
using ngui::platform::extension::NotificationSpec;

namespace {

// What a click on a notification sends where, and when it was kept.
struct Click {
  Messenger target;
  Message message;
  std::uint64_t order;
};

// The clicks by notification identifier; a click is forgotten once it was
// delivered, and beyond max_clicks the oldest goes: the center tells no
// closing, and a notification without an id has an identifier of its own
// each time.
constexpr std::size_t max_clicks = 256;
std::mutex clicks_lock;
std::map<std::string, Click> clicks;
std::uint64_t last_click = 0;

NSString* to_ns_string(const std::string& text) {
  NSString* string = [[NSString alloc] initWithBytes:text.data()
                                              length:text.size()
                                            encoding:NSUTF8StringEncoding];
  return string != nil ? string : @"";
}

// The icon as a PNG file in the temporary folder, for an attachment (the
// center moves it into its own store); nil without one.
NSURL* icon_file(const NotificationSpec& spec) {
  const auto pixels =
      static_cast<std::size_t>(spec.icon_width) * static_cast<std::size_t>(spec.icon_height);
  if (spec.icon_width <= 0 || spec.icon_height <= 0 || spec.icon.size() != pixels * 4) {
    return nil;
  }
  NSBitmapImageRep* image =
      [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                              pixelsWide:spec.icon_width
                                              pixelsHigh:spec.icon_height
                                           bitsPerSample:8
                                         samplesPerPixel:4
                                                hasAlpha:YES
                                                isPlanar:NO
                                          colorSpaceName:NSDeviceRGBColorSpace
                                            bitmapFormat:NSBitmapFormatAlphaNonpremultiplied
                                             bytesPerRow:spec.icon_width * 4
                                            bitsPerPixel:32];
  if (image == nil) {
    return nil;
  }
  std::copy(spec.icon.begin(), spec.icon.end(), image.bitmapData);
  NSData* png = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
  NSString* name = [NSUUID.UUID.UUIDString stringByAppendingPathExtension:@"png"];
  NSURL* file =
      [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:name]];
  return [png writeToURL:file atomically:YES] ? file : nil;
}

// Removes the icon's file of a request the center did not take; nil: none.
void remove_icon_file(NSURL* file) {
  if (file != nil) {
    (void)[NSFileManager.defaultManager removeItemAtURL:file error:nil];
  }
}

}  // namespace

// The center's delegate: shows notifications while the application is in
// front, and takes their clicks.
@interface NGUINotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation NGUINotificationDelegate

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler {
  (void)center;
  (void)notification;
  completionHandler(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
    didReceiveNotificationResponse:(UNNotificationResponse*)response
             withCompletionHandler:(void (^)(void))completionHandler {
  (void)center;
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier]) {
    if (const char* identifier = response.notification.request.identifier.UTF8String) {
      ngui::platform::details::CocoaNotifications::clicked(identifier);
    }
  }
  completionHandler();
}

@end

namespace {

NGUINotificationDelegate* center_delegate = nil;

}  // namespace

namespace ngui::platform::details {

CocoaNotificationContent content_of(const NotificationSpec& spec) {
  CocoaNotificationContent content;
  content.identifier = spec.id.empty() ? std::string(NSUUID.UUID.UUIDString.UTF8String) : spec.id;
  content.title = spec.title;
  content.body = spec.content;
  if (spec.kind == NotificationSpec::Kind::progress) {
    const long percent = std::lround(std::clamp(spec.progress, 0.0f, 1.0f) * 100);
    content.body += (content.body.empty() ? "" : "\n") + std::to_string(percent) + " %";
  }
  content.thread = spec.group.empty() ? spec.application : spec.group;
  content.time_sensitive =
      spec.kind == NotificationSpec::Kind::important || spec.kind == NotificationSpec::Kind::error;
  return content;
}

std::expected<std::unique_ptr<CocoaNotifications>, Error> CocoaNotifications::create() {
  // The center throws for a program without a bundle.
  if (NSBundle.mainBundle.bundleIdentifier == nil) {
    return failure(ErrorCode::not_supported, "notifications need an application bundle");
  }
  UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
  if (center_delegate == nil) {
    center_delegate = [[NGUINotificationDelegate alloc] init];
  }
  center.delegate = center_delegate;
  return std::unique_ptr<CocoaNotifications>(new CocoaNotifications());
}

CocoaNotifications::~CocoaNotifications() {
  const std::scoped_lock guard(clicks_lock);
  clicks.clear();
}

void CocoaNotifications::show(const NotificationSpec& spec) {
  const CocoaNotificationContent content = content_of(spec);
  remember(content.identifier, spec);
  UNMutableNotificationContent* request = [[UNMutableNotificationContent alloc] init];
  request.title = to_ns_string(content.title);
  request.body = to_ns_string(content.body);
  request.threadIdentifier = to_ns_string(content.thread);
  request.interruptionLevel = content.time_sensitive ? UNNotificationInterruptionLevelTimeSensitive
                                                     : UNNotificationInterruptionLevelActive;
  // the center moves the icon's file into its own store when it takes the
  // request; otherwise it is removed
  NSURL* file = icon_file(spec);
  if (file != nil) {
    UNNotificationAttachment* icon = [UNNotificationAttachment attachmentWithIdentifier:@"icon"
                                                                                    URL:file
                                                                                options:nil
                                                                                  error:nil];
    if (icon != nil) {
      request.attachments = @[ icon ];
    } else {
      remove_icon_file(file);
      file = nil;
    }
  }
  NSString* identifier = to_ns_string(content.identifier);
  UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
  // asked once; macOS remembers the answer
  [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                        completionHandler:^(BOOL granted, NSError* error) {
                          (void)error;
                          if (!granted) {
                            remove_icon_file(file);
                            return;
                          }
                          [center addNotificationRequest:[UNNotificationRequest
                                                             requestWithIdentifier:identifier
                                                                           content:request
                                                                           trigger:nil]
                                   withCompletionHandler:^(NSError* failed) {
                                     if (failed != nil) {
                                       remove_icon_file(file);
                                     }
                                   }];
                        }];
}

void CocoaNotifications::clicked(const std::string& identifier) {
  Messenger target;
  Message message;
  {
    const std::scoped_lock guard(clicks_lock);
    const auto found = clicks.find(identifier);
    if (found == clicks.end()) {
      return;
    }
    // the click removed the notification from the center
    target = found->second.target;
    message = std::move(found->second.message);
    clicks.erase(found);
  }
  (void)target.send_message(message);
}

void CocoaNotifications::remember(const std::string& identifier, const NotificationSpec& spec) {
  const std::scoped_lock guard(clicks_lock);
  if (!spec.on_click.has_value()) {
    clicks.erase(identifier);
    return;
  }
  clicks.insert_or_assign(identifier, Click{spec.target, *spec.on_click, ++last_click});
  if (clicks.size() > max_clicks) {
    clicks.erase(
        std::ranges::min_element(clicks, {}, [](const auto& entry) { return entry.second.order; }));
  }
}

std::expected<void, Error> CocoaNotifications::notify(const NotificationSpec& spec,
                                                      std::string_view /*app_id*/) {
  show(spec);
  return {};
}

std::expected<std::unique_ptr<SystemNotifications>, Error> create_system_notifications() {
  return CocoaNotifications::create();
}

}  // namespace ngui::platform::details
