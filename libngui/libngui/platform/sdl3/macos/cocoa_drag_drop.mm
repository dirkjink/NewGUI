/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/macos/private/cocoa_drag_drop.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/drag_data.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/platform_event.hpp>

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <objc/runtime.h>

using ngui::Message;
using ngui::Messenger;
using ngui::platform::extension::DragItem;

namespace {

// The NSWindows that take drops, with their SDL ids; main thread.
std::map<void*, SDL_WindowID>& drop_windows() {
  static std::map<void*, SDL_WindowID> windows;
  return windows;
}
// The SDL event type of a drop; main thread.
std::uint32_t& drop_event() {
  static std::uint32_t value = 0;
  return value;
}
// SDL's performDragOperation: of its window class, for windows not ours;
// main thread.
IMP& sdl_perform() {
  static IMP value = nullptr;
  return value;
}

std::vector<std::byte> to_bytes(NSData* data) {
  const auto* bytes = static_cast<const std::byte*>(data.bytes);
  return std::vector<std::byte>(bytes, bytes + data.length);
}

std::vector<std::byte> to_bytes(std::string_view text) {
  const auto* bytes = ngui::details::byte_pointer<std::byte>(text.data());
  return std::vector<std::byte>(bytes, bytes + text.size());
}

NSData* to_ns_data(const std::vector<std::byte>& bytes) {
  return [NSData dataWithBytes:bytes.data() length:bytes.size()];
}

NSString* to_ns_string(const std::vector<std::byte>& bytes) {
  NSString* string = [[NSString alloc] initWithBytes:bytes.data()
                                              length:bytes.size()
                                            encoding:NSUTF8StringEncoding];
  return string != nil ? string : @"";
}

// The pasteboard type of a MIME type other than text and files.
NSPasteboardType type_of(const std::string& mime) {
  if (mime == "image/png") {
    return NSPasteboardTypePNG;
  }
  if (mime == "image/tiff") {
    return NSPasteboardTypeTIFF;
  }
  if (mime == "text/html") {
    return NSPasteboardTypeHTML;
  }
  if (mime == "text/rtf") {
    return NSPasteboardTypeRTF;
  }
  if (mime == "application/pdf") {
    return NSPasteboardTypePDF;
  }
  // a type that is no UTF-8 has none (stringWithUTF8String gives nil)
  NSString* name = [NSString stringWithUTF8String:mime.c_str()];
  if (name == nil) {
    return nil;
  }
  UTType* type = [UTType typeWithMIMEType:name];
  return type != nil ? type.identifier : nil;
}

// What the items are for NSPasteboard: each file of a text/uri-list as its
// NSURL, everything else in one NSPasteboardItem.
NSArray<id<NSPasteboardWriting>>* writers_of(const std::vector<DragItem>& items) {
  NSMutableArray<id<NSPasteboardWriting>>* writers = [NSMutableArray array];
  NSPasteboardItem* rest = [[NSPasteboardItem alloc] init];
  bool rest_used = false;
  for (const DragItem& item : items) {
    if (item.type == "text/uri-list") {
      const std::string_view list(ngui::details::byte_pointer<char>(item.data.data()),
                                  item.data.size());
      // from the bytes of the path: a path of a URI list may be no
      // UTF-8 (%FF), and fileURLWithPath: raised an exception for the
      // nil string that made
      for (const std::string& path : ngui::platform::details::paths_of(list)) {
        if (path.empty() || path.find('\0') != std::string::npos) {
          continue;
        }
        [writers addObject:[NSURL fileURLWithFileSystemRepresentation:path.c_str()
                                                          isDirectory:NO
                                                        relativeToURL:nil]];
      }
      continue;
    }
    if (item.type == "text/plain") {
      rest_used =
          [rest setString:to_ns_string(item.data) forType:NSPasteboardTypeString] || rest_used;
      continue;
    }
    if (NSPasteboardType type = type_of(item.type)) {
      rest_used = [rest setData:to_ns_data(item.data) forType:type] || rest_used;
    }
  }
  if (rest_used) {
    [writers addObject:rest];
  }
  return writers;
}

// The window's content, top left origin, from a point of its base
// coordinates (bottom left origin).
ngui::gfx::Point content_point(NSWindow* window, NSPoint point) {
  const CGFloat height = window.contentView.frame.size.height;
  return {static_cast<float>(point.x), static_cast<float>(height - point.y)};
}

// In place of SDL's performDragOperation: on its window class: for the
// windows that take drops, all the data in a DropPayload in SDL's queue.
BOOL perform_drag_operation(id self, SEL selector, id<NSDraggingInfo> sender) noexcept {
  const auto found = drop_windows().find((__bridge void*)self);
  if (found == drop_windows().end()) {
    using Perform = BOOL (*)(id, SEL, id<NSDraggingInfo>);
    return sdl_perform() != nullptr
               // the Objective-C runtime hands a method out as an IMP
               // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
               ? reinterpret_cast<Perform>(sdl_perform())(self, selector, sender)
               : NO;
  }
  std::vector<DragItem> items =
      ngui::platform::details::read_drag_items((__bridge void*)[sender draggingPasteboard]);
  const bool any = !items.empty();
  SDL_Event event{};
  event.type = drop_event();
  event.user.windowID = found->second;
  auto payload =
      std::make_unique<ngui::platform::details::DropPayload>(ngui::platform::details::DropPayload{
          std::move(items), content_point((NSWindow*)self, [sender draggingLocation])});
  event.user.data1 = payload.get();
  if (SDL_PushEvent(&event)) {
    // the platform takes it back from SDL's queue
    (void)payload.release();
  }
  return any ? YES : NO;
}

}  // namespace

// The source of a drag that left the application: copies, and gives the
// window the release AppKit kept.
@interface NGUIDragSource : NSObject <NSDraggingSource> {
  Messenger _target;
}
- (instancetype)initWithTarget:(Messenger)target;
@end

namespace {

// The drag running, kept while AppKit runs it; main thread.
NGUIDragSource* __strong& running_source() {
  static NGUIDragSource* source = nil;
  return source;
}

}  // namespace

@implementation NGUIDragSource

- (instancetype)initWithTarget:(Messenger)target {
  self = [super init];
  if (self != nil) {
    _target = target;
  }
  return self;
}

- (NSDragOperation)draggingSession:(NSDraggingSession*)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
  (void)session;
  (void)context;
  return NSDragOperationCopy | NSDragOperationGeneric;
}

- (void)draggingSession:(NSDraggingSession*)session
           endedAtPoint:(NSPoint)point
              operation:(NSDragOperation)operation {
  (void)session;
  (void)point;
  (void)operation;
  Message up(ngui::msg_mouse_up);
  (void)up.add_int64("when", ngui::Clock::get_default().now().count());
  (void)up.add_int32("buttons", 0);
  ngui::details::PlatformEventMark::set(up);
  (void)_target.send_message(up);
  if (running_source() == self) {
    running_source() = nil;
  }
}

@end

namespace ngui::platform::details {

void accept_cocoa_drops(SDL_Window* window, std::uint32_t event_type) {
  auto* ns_window = (__bridge NSWindow*)SDL_GetPointerProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (ns_window == nil) {
    return;
  }
  drop_event() = event_type;
  drop_windows()[(__bridge void*)ns_window] = SDL_GetWindowID(window);
  if (sdl_perform() == nullptr) {
    // SDL's class, which -class names also when key-value observing put a
    // subclass of its own under the window
    sdl_perform() =
        class_replaceMethod([ns_window class], @selector(performDragOperation:),
                            // the Objective-C runtime takes a method as an IMP
                            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                            reinterpret_cast<IMP>(&perform_drag_operation), "c@:@");
  }
  [ns_window registerForDraggedTypes:@[
    NSPasteboardTypeFileURL, NSPasteboardTypeString, NSPasteboardTypePNG, NSPasteboardTypeTIFF,
    NSPasteboardTypeHTML, NSPasteboardTypeRTF, NSPasteboardTypePDF, NSPasteboardTypeURL
  ]];
}

void forget_cocoa_drops(SDL_Window* window) {
  void* ns_window = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                           SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  drop_windows().erase(ns_window);
}

bool start_cocoa_drag(SDL_Window* window, const std::vector<DragItem>& items, Messenger target) {
  auto* ns_window = (__bridge NSWindow*)SDL_GetPointerProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (ns_window == nil) {
    return false;
  }
  NSArray<id<NSPasteboardWriting>>* writers = writers_of(items);
  if (writers.count == 0) {
    return false;
  }
  NSView* view = ns_window.contentView;
  const NSPoint mouse = [ns_window mouseLocationOutsideOfEventStream];
  const NSPoint in_view = [view convertPoint:mouse fromView:nil];
  NSImage* image = [NSImage imageNamed:NSImageNameMultipleDocuments];
  NSMutableArray<NSDraggingItem*>* dragged = [NSMutableArray array];
  for (id<NSPasteboardWriting> writer in writers) {
    NSDraggingItem* item = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
    [item setDraggingFrame:NSMakeRect(in_view.x - 16, in_view.y - 16, 32, 32) contents:image];
    [dragged addObject:item];
  }
  // AppKit wants the mouse event the drag starts with
  NSEvent* event = NSApp.currentEvent;
  if (event == nil ||
      (event.type != NSEventTypeLeftMouseDragged && event.type != NSEventTypeLeftMouseDown)) {
    event = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                               location:mouse
                          modifierFlags:0
                              timestamp:NSProcessInfo.processInfo.systemUptime
                           windowNumber:ns_window.windowNumber
                                context:nil
                            eventNumber:0
                             clickCount:1
                               pressure:1];
  }
  NGUIDragSource* source = [[NGUIDragSource alloc] initWithTarget:target];
  NSDraggingSession* session = [view beginDraggingSessionWithItems:dragged
                                                             event:event
                                                            source:source];
  if (session == nil) {
    return false;
  }
  running_source() = source;
  return true;
}

void write_drag_items(const std::vector<DragItem>& items, void* pasteboard) {
  auto* board = (__bridge NSPasteboard*)pasteboard;
  [board clearContents];
  [board writeObjects:writers_of(items)];
}

std::vector<DragItem> read_drag_items(void* pasteboard) {
  auto* board = (__bridge NSPasteboard*)pasteboard;
  std::vector<DragItem> items;
  const auto add = [&items](std::string type, std::vector<std::byte> bytes) {
    for (const DragItem& item : items) {
      if (item.type == type) {
        return;
      }
    }
    items.push_back({std::move(type), std::move(bytes)});
  };
  // files as a text/uri-list
  NSArray<NSURL*>* files = [board readObjectsForClasses:@[ NSURL.class ]
                                                options:@{
                                                  NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                                }];
  std::string uris;
  for (NSURL* file in files) {
    if (const char* path = file.path.UTF8String) {
      uris += ngui::platform::details::file_uri(path) + "\r\n";
    }
  }
  if (!uris.empty()) {
    add("text/uri-list", to_bytes(uris));
  }
  if (NSString* text = [board stringForType:NSPasteboardTypeString]) {
    if (const char* utf8 = text.UTF8String) {
      add("text/plain", to_bytes(std::string_view(utf8)));
    }
  }
  // the other types by their MIME types
  for (NSPasteboardType type in board.types) {
    if ([type isEqualToString:NSPasteboardTypeString] ||
        [type isEqualToString:NSPasteboardTypeFileURL]) {
      continue;
    }
    std::string mime;
    if ([type isEqualToString:NSPasteboardTypePNG]) {
      mime = "image/png";
    } else if ([type isEqualToString:NSPasteboardTypeTIFF]) {
      mime = "image/tiff";
    } else if ([type isEqualToString:NSPasteboardTypeHTML]) {
      mime = "text/html";
    } else if ([type isEqualToString:NSPasteboardTypeRTF]) {
      mime = "text/rtf";
    } else if ([type isEqualToString:NSPasteboardTypePDF]) {
      mime = "application/pdf";
    } else if (UTType* uti = [UTType typeWithIdentifier:type];
               uti != nil && uti.preferredMIMEType != nil) {
      mime = uti.preferredMIMEType.UTF8String;
    }
    if (mime.empty()) {
      continue;
    }
    if (NSData* data = [board dataForType:type]) {
      add(std::move(mime), to_bytes(data));
    }
  }
  return items;
}

void accept_system_drops(WindowState& state, std::uint32_t event_type) {
  SDL_Window* const window = state.guarded.window;
  state.guarded.system_drops = nullptr;
  if (SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
                             nullptr) == nullptr) {
    return;
  }
  accept_cocoa_drops(window, event_type);
  state.guarded.system_drops = window;
}

void forget_system_drops(WindowState& state) {
  if (state.guarded.system_drops == nullptr) {
    return;
  }
  forget_cocoa_drops(state.guarded.window);
  state.guarded.system_drops = nullptr;
}

void start_system_drag(const std::shared_ptr<WindowState>& state,
                       const std::vector<extension::DragItem>& items) {
  // an NSDraggingSession from the window's content view; it runs on its own,
  // and gives the window the release when it ends
  SDL_Window* window = nullptr;
  Messenger target;
  {
    const std::scoped_lock lock(state->lock);
    window = state->guarded.window;
    target = state->guarded.target;
  }
  if (window != nullptr) {
    (void)start_cocoa_drag(window, items, target);
  }
}

void show_system_drag_cursor() {}

}  // namespace ngui::platform::details
