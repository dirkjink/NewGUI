/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/macos/private/cocoa_menu_bar.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/private/application_link.hpp>

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

#import <AppKit/AppKit.h>

using ngui::Message;
using ngui::Messenger;
using ngui::Modifier;
using ngui::platform::extension::SystemMenuItem;

// What the items and menus report to: the window whose menus they are,
// and the application for "About".
@interface NGUIMenuTarget : NSObject <NSMenuDelegate> {
  Messenger _window;
}
- (instancetype)initWithWindow:(Messenger)window;
- (void)choose:(NSMenuItem*)item;
- (void)about:(id)sender;
@end

@implementation NGUIMenuTarget

- (instancetype)initWithWindow:(Messenger)window {
  self = [super init];
  if (self != nil) {
    _window = window;
  }
  return self;
}

- (void)choose:(NSMenuItem*)item {
  Message message(ngui::platform::extension::system_menu_invoked);
  (void)message.add_int64("id", static_cast<std::int64_t>([static_cast<NSNumber*>(
                                    item.representedObject) unsignedLongLongValue]));
  (void)_window.send_message(message);
}

- (void)about:(id)sender {
  (void)sender;
  (void)ngui::platform::details::application_messenger().send_message(ngui::msg_about_requested);
}

- (void)menuWillOpen:(NSMenu*)menu {
  (void)menu;
  (void)_window.send_message(ngui::platform::extension::system_menus_beginning);
}

- (void)menuDidClose:(NSMenu*)menu {
  (void)menu;
  (void)_window.send_message(ngui::platform::extension::system_menus_ended);
}

@end

namespace {

// NSMenu keeps neither its items' targets nor its delegate: the target of
// the menus shown stays here, with the window they are of.
NGUIMenuTarget* menu_target = nil;
Messenger menu_window;

NSString* to_ns_string(const std::string& text) {
  NSString* string = [NSString stringWithUTF8String:text.c_str()];
  return string != nil ? string : @"";
}

// The key equivalent of a shortcut: Cocoa reads an upper-case letter as one
// with Shift, Haiku's shortcuts are upper-case without it.
void set_shortcut(NSMenuItem* item, const SystemMenuItem& entry) {
  if (entry.shortcut < 0x21 || entry.shortcut > 0x7e) {
    return;
  }
  const unichar character = static_cast<unichar>(std::tolower(static_cast<int>(entry.shortcut)));
  item.keyEquivalent = [NSString stringWithCharacters:&character length:1];
  NSEventModifierFlags mask = 0;
  if (!entry.modifiers.has(Modifier::no_command)) {
    mask |= NSEventModifierFlagCommand;
  }
  if (entry.modifiers.has(Modifier::shift)) {
    mask |= NSEventModifierFlagShift;
  }
  if (entry.modifiers.has(Modifier::control)) {
    mask |= NSEventModifierFlagControl;
  }
  if (entry.modifiers.has(Modifier::option)) {
    mask |= NSEventModifierFlagOption;
  }
  item.keyEquivalentModifierMask = mask;
}

// Title, state, enabling and key of \a item as \a entry has them.
void set_attributes(NSMenuItem* item, const SystemMenuItem& entry) {
  item.title = to_ns_string(entry.label);
  if (item.submenu != nil) {
    item.submenu.title = item.title;
  } else {
    item.representedObject = @(entry.id);
    item.keyEquivalent = @"";
    item.keyEquivalentModifierMask = 0;
    set_shortcut(item, entry);
  }
  item.enabled = entry.enabled;
  item.state = entry.marked ? NSControlStateValueOn : NSControlStateValueOff;
}

// Whether \a menu's items from \a first on are \a entries in shape: as many,
// separators and submenus at the same places.
bool same_shape(NSMenu* menu, NSInteger first, const std::vector<SystemMenuItem>& entries) {
  if (menu.numberOfItems - first != static_cast<NSInteger>(entries.size())) {
    return false;
  }
  for (std::size_t index = 0; index < entries.size(); index++) {
    NSMenuItem* item = [menu itemAtIndex:first + static_cast<NSInteger>(index)];
    const SystemMenuItem& entry = entries[index];
    if (item.isSeparatorItem != entry.separator || (item.submenu != nil) != !entry.items.empty()) {
      return false;
    }
    if (item.submenu != nil && !same_shape(item.submenu, 0, entry.items)) {
      return false;
    }
  }
  return true;
}

// \a menu's items from \a first on as \a entries say, in place: a menu that
// is open stays open (the window passes its menus on again when one opens,
// after menus_beginning()).
void update(NSMenu* menu, NSInteger first, const std::vector<SystemMenuItem>& entries) {
  for (std::size_t index = 0; index < entries.size(); index++) {
    NSMenuItem* item = [menu itemAtIndex:first + static_cast<NSInteger>(index)];
    const SystemMenuItem& entry = entries[index];
    if (entry.separator) {
      continue;
    }
    set_attributes(item, entry);
    if (item.submenu != nil) {
      update(item.submenu, 0, entry.items);
    }
  }
}

NSMenuItem* make_item(const SystemMenuItem& entry) {
  if (entry.separator) {
    return [NSMenuItem separatorItem];
  }
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:to_ns_string(entry.label)
                                                action:nil
                                         keyEquivalent:@""];
  if (!entry.items.empty()) {
    NSMenu* submenu = [[NSMenu alloc] initWithTitle:to_ns_string(entry.label)];
    submenu.autoenablesItems = NO;
    for (const SystemMenuItem& child : entry.items) {
      [submenu addItem:make_item(child)];
    }
    item.submenu = submenu;
  } else {
    item.action = @selector(choose:);
    item.target = menu_target;
    item.representedObject = @(entry.id);
    set_shortcut(item, entry);
  }
  item.enabled = entry.enabled;
  item.state = entry.marked ? NSControlStateValueOn : NSControlStateValueOff;
  return item;
}

// The application menu: About, Services, Hide, Hide Others, Show All, Quit.
NSMenuItem* application_menu() {
  NSString* name = [[NSProcessInfo processInfo] processName];
  NSMenu* menu = [[NSMenu alloc] initWithTitle:name];
  NSMenuItem* about = [menu addItemWithTitle:[@"About " stringByAppendingString:name]
                                      action:@selector(about:)
                               keyEquivalent:@""];
  about.target = menu_target;
  [menu addItem:[NSMenuItem separatorItem]];
  NSMenuItem* services = [menu addItemWithTitle:@"Services" action:nil keyEquivalent:@""];
  NSMenu* services_menu = [[NSMenu alloc] initWithTitle:@"Services"];
  services.submenu = services_menu;
  NSApp.servicesMenu = services_menu;
  [menu addItem:[NSMenuItem separatorItem]];
  [menu addItemWithTitle:[@"Hide " stringByAppendingString:name]
                  action:@selector(hide:)
           keyEquivalent:@"h"];
  NSMenuItem* others = [menu addItemWithTitle:@"Hide Others"
                                       action:@selector(hideOtherApplications:)
                                keyEquivalent:@"h"];
  others.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
  [menu addItemWithTitle:@"Show All" action:@selector(unhideAllApplications:) keyEquivalent:@""];
  [menu addItem:[NSMenuItem separatorItem]];
  // terminate: asks SDL, which asks the application (msg_quit_requested)
  [menu addItemWithTitle:[@"Quit " stringByAppendingString:name]
                  action:@selector(terminate:)
           keyEquivalent:@"q"];
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:name action:nil keyEquivalent:@""];
  item.submenu = menu;
  return item;
}

}  // namespace

void ngui::platform::details::install_menu_bar(const std::vector<SystemMenuItem>& menus,
                                               Messenger window) {
  // the same window's menus in the same shape: in place (index 0 is the
  // application menu)
  NSMenu* shown = NSApp.mainMenu;
  if (menu_target != nil && window == menu_window && shown != nil && same_shape(shown, 1, menus)) {
    update(shown, 1, menus);
    return;
  }
  menu_window = window;
  menu_target = [[NGUIMenuTarget alloc] initWithWindow:window];
  NSMenu* bar = [[NSMenu alloc] initWithTitle:@""];
  [bar addItem:application_menu()];
  for (const SystemMenuItem& entry : menus) {
    NSMenuItem* item = make_item(entry);
    if (item.submenu != nil) {
      item.submenu.delegate = menu_target;
    }
    [bar addItem:item];
  }
  NSApp.mainMenu = bar;
}
