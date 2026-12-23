/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag & drop with other programs on macOS: the pasteboard data
// of a drag, and drops on SDL's Cocoa windows. A real drag needs a user's
// mouse; the drop is handed to the window as AppKit hands it. Cocoa wants
// the process's main thread, so the application runs on the test's own
// thread and the test steps on another one; without a window server the
// window test is skipped.

#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/sdl3/macos/private/cocoa_drag_drop.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#import <AppKit/AppKit.h>

// What AppKit hands a window's performDragOperation: of a drag, as far as
// NewGUI asks: the pasteboard and the point.
@interface NGUITestDraggingInfo : NSObject
@property(strong) NSPasteboard* draggingPasteboard;
@property NSPoint draggingLocation;
- (NSDragOperation)draggingSourceOperationMask;
@end

@implementation NGUITestDraggingInfo
- (NSDragOperation)draggingSourceOperationMask {
  return NSDragOperationCopy;
}
@end

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

std::vector<std::byte> to_bytes(std::string_view text) {
  const auto* bytes = ngui::details::byte_pointer<std::byte>(text.data());
  return std::vector<std::byte>(bytes, bytes + text.size());
}

std::string to_text(const std::vector<std::byte>& bytes) {
  return {ngui::details::byte_pointer<char>(bytes.data()), bytes.size()};
}

TEST(SdlCocoaDragDropTest, DragsWriteThePasteboardAsOtherProgramsReadIt) {
  // What is tested: The data of a drag (text/plain "héllo", the file
  // /tmp/a b.txt as a text/uri-list, a PNG, text/html) written to a
  // pasteboard of its own (write_drag_items()), read as other programs read
  // it, and read back by MIME type (read_drag_items()).
  // Success criteria: The pasteboard has the string "héllo", the file
  // URL of /tmp/a b.txt, the PNG's bytes as public.png and the HTML; read
  // back, the items begin with text/uri-list (file:///tmp/a%20b.txt) and
  // text/plain and have image/png and text/html.
  // Why it matters: Programs on macOS read drags from NSPasteboard in its
  // types; what NewGUI drags must be there in those types, and
  // what they drag in must come back as MIME data.
  //
  // Given
  NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
  const std::vector<std::byte> png = {std::byte{0x89}, std::byte{'P'}, std::byte{'N'},
                                      std::byte{'G'}};

  // When
  platform::details::write_drag_items({{"text/plain", to_bytes("h\xC3\xA9llo")},
                                       {"text/uri-list", to_bytes("file:///tmp/a%20b.txt\r\n")},
                                       {"image/png", png},
                                       {"text/html", to_bytes("<b>x</b>")}},
                                      (__bridge void*)board);
  NSString* string = [board stringForType:NSPasteboardTypeString];
  NSArray<NSURL*>* files = [board readObjectsForClasses:@[ NSURL.class ]
                                                options:@{
                                                  NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                                }];
  NSData* image = [board dataForType:NSPasteboardTypePNG];
  NSString* html = [board stringForType:NSPasteboardTypeHTML];
  const std::vector<extension::DragItem> items =
      platform::details::read_drag_items((__bridge void*)board);
  [board releaseGlobally];

  // Then
  EXPECT_TRUE([string isEqualToString:@"héllo"]);
  ASSERT_EQ(files.count, 1u);
  EXPECT_TRUE([files[0].path isEqualToString:@"/tmp/a b.txt"]);
  ASSERT_NE(image, nil);
  EXPECT_EQ(image.length, png.size());
  EXPECT_TRUE([html isEqualToString:@"<b>x</b>"]);
  const auto find = [&items](const char* type) -> const extension::DragItem* {
    for (const extension::DragItem& item : items) {
      if (item.type == type) {
        return &item;
      }
    }
    return nullptr;
  };
  ASSERT_GE(items.size(), 4u);
  EXPECT_EQ(items[0].type, "text/uri-list");
  EXPECT_EQ(to_text(items[0].data), "file:///tmp/a%20b.txt\r\n");
  EXPECT_EQ(items[1].type, "text/plain");
  EXPECT_EQ(to_text(items[1].data), "h\xC3\xA9llo");
  ASSERT_NE(find("image/png"), nullptr);
  EXPECT_EQ(find("image/png")->data, png);
  ASSERT_NE(find("text/html"), nullptr);
  EXPECT_EQ(to_text(find("text/html")->data), "<b>x</b>");
}

TEST(SdlCocoaDragDropTest, PathsAndTypesThatAreNoUtf8AreWritten) {
  // What is tested: A drag of the files /tmp/a\xFF and /tmp/b.txt as a
  // text/uri-list (file:///tmp/a%FF) and of data whose MIME type is no
  // UTF-8 ("x/\xFF"), written to a pasteboard of its own
  // (write_drag_items()).
  // Success criteria: Writing does not throw; the pasteboard has the file
  // URL of /tmp/b.txt (that of /tmp/a\xFF as far as the pasteboard keeps
  // it).
  // Why it matters: Open question Q7 of the defect analysis of 2026-11-30: paths_of()
  // decodes %FF to a byte that is no UTF-8; stringWithUTF8String then gave
  // nil, and fileURLWithPath: raised an Objective-C exception through C++
  // frames, which ends the program.
  //
  // Given
  NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];

  // When
  bool threw = false;
  @try {
    platform::details::write_drag_items(
        {{"text/uri-list", to_bytes("file:///tmp/a%FF\r\nfile:///tmp/b.txt\r\n")},
         {"x/\xFF", to_bytes("data")}},
        (__bridge void*)board);
  } @catch (NSException*) {
    threw = true;
  }
  NSArray<NSURL*>* files = [board readObjectsForClasses:@[ NSURL.class ]
                                                options:@{
                                                  NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                                }];
  [board releaseGlobally];

  // Then
  EXPECT_FALSE(threw);
  bool has_b = false;
  for (NSURL* file in files) {
    has_b = has_b || [file.path isEqualToString:@"/tmp/b.txt"];
  }
  EXPECT_TRUE(has_b);
}

// A window "Drops" whose view keeps what is dropped on it.
class DropWindow : public Window {
 public:
  DropWindow(std::mutex& lock, Message& dropped, std::atomic<bool>& done)
      : Window({200, 200, 400, 320}, "Drops", WindowLook::titled) {
    class DropView : public View {
     public:
      DropView(std::mutex& lock, Message& dropped, std::atomic<bool>& done)
          : View(gfx::Rect{0, 0, 200, 120}, "drop", follow_all, ViewFlag::will_draw),
            lock_(lock),
            dropped_(dropped),
            done_(done) {}

      void message_received(Message* message) override {
        if (message->what == msg_simple_data || message->what == msg_mime_data) {
          const std::scoped_lock guard(lock_);
          dropped_ = *message;
          done_ = true;
          return;
        }
        View::message_received(message);
      }

     private:
      std::mutex& lock_;
      Message& dropped_;
      std::atomic<bool>& done_;
    };
    add_child(std::make_unique<DropView>(lock, dropped, done));
  }
};

TEST(SdlCocoaDragDropTest, AWindowTakesDropsWithAllTheirData) {
  // What is tested: An application on the SDL platform with SDL's Cocoa
  // driver and a window "Drops" with a view; a drop of a file URL
  // (/tmp/a b.txt), a string and a PNG handed to its NSWindow
  // (performDragOperation:) at (50, 40) of its content, as AppKit hands it.
  // Success criteria: performDragOperation: takes it (YES); the view gets
  // msg_simple_data with the path "/tmp/a b.txt", text/plain "hi" and the PNG
  // as image/png, was_dropped(). Skipped without a window server.
  // Why it matters: SDL takes only files and text on macOS; NewGUI's
  // windows must get images and other data from other programs too, after
  // the positions SDL reported during the drag.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "cocoa");
  auto platform = SdlPlatform::create();
  if (!platform.has_value()) {
    GTEST_SKIP() << "no Cocoa video: " << platform.error().message;
  }
  SdlPlatform* raw = platform->get();
  Application app("application/x-vnd.ngui-cocoa-drop-test");
  app.set_pulse_rate(Clock::Time::zero());
  (void)app.use_platform(std::move(*platform));
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  bool taken = false;
  bool found = false;

  // When
  std::thread steps([&] {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    // until run() has made the platform the current one: the
    // application's messenger is valid before, but a window made then
    // gets no Cocoa window
    while (ngui::platform::extension::current() != raw &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    auto owned = std::make_unique<DropWindow>(lock, dropped, done);
    owned->show();
    (void)Looper::run(std::move(owned));
    const auto on_main = [raw](std::function<void()> work) {
      std::promise<void> finished;
      raw->run_on_main_thread([&work, &finished] {
        work();
        finished.set_value();
      });
      finished.get_future().wait();
    };
    while (!found && std::chrono::steady_clock::now() < deadline) {
      on_main([&] {
        for (NSWindow* window in [NSApp windows]) {
          if (![window.title isEqualToString:@"Drops"]) {
            continue;
          }
          found = true;
          NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
          [board clearContents];
          const unsigned char png[] = {0x89, 'P', 'N', 'G'};
          NSPasteboardItem* item = [[NSPasteboardItem alloc] init];
          [item setString:@"hi" forType:NSPasteboardTypeString];
          [item setData:[NSData dataWithBytes:png length:4] forType:NSPasteboardTypePNG];
          [board writeObjects:@[ [NSURL fileURLWithPath:@"/tmp/a b.txt"], item ]];
          NGUITestDraggingInfo* info = [[NGUITestDraggingInfo alloc] init];
          info.draggingPasteboard = board;
          info.draggingLocation = NSMakePoint(50, window.contentView.frame.size.height - 40);
          // SDL's window class is the drag destination, not NSWindow
          taken = [(id<NSDraggingDestination>)window performDragOperation:(id<NSDraggingInfo>)info];
          [board releaseGlobally];
        }
      });
      if (!found) {
        std::this_thread::sleep_for(50ms);
      }
    }
    while (found && !done && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    (void)app_messenger().send_message(msg_quit_requested);
  });
  (void)app.run();
  steps.join();

  // Then
  ASSERT_TRUE(found);
  EXPECT_TRUE(taken);
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  EXPECT_EQ(dropped.what, msg_simple_data);
  EXPECT_TRUE(dropped.was_dropped());
  EXPECT_EQ(dropped.get_string("paths", ""), "/tmp/a b.txt");
  const auto text = dropped.find_data("text/plain", TypeCode::mime);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(std::string_view(ngui::details::byte_pointer<char>(text->data()), text->size()), "hi");
  EXPECT_TRUE(dropped.has_data("image/png", TypeCode::mime));
}

}  // namespace
