/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/macos/private/cocoa_materials.hpp>

#include <libngui/private/foundation/frame_trace.hpp>

#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

#import <AppKit/AppKit.h>

namespace ngui::platform::details {

namespace {

// The views' identifier, so that the next call finds and replaces them.
NSString* const material_view = @"ngui.material";

// Which of AppKit's views draws the materials (18.20): "glass" (the default:
// macOS 26's NSGlassEffectView, regular, as macOS 26's menus; where AppKit
// does not have it, "menu"), and for comparing them on the desktop with
// NGUI_MATERIAL: "glass-clear" (NSGlassEffectView, clear), "menu"
// (NSVisualEffectView with the material of Material), "popover", "hud",
// "sheet" (NSVisualEffectView with that material instead). Compared with
// macOS's menus on the desktop (docs/adr/128-materials.md), the regular glass
// came closest.
std::string_view material_style() {
  const char* style = std::getenv("NGUI_MATERIAL");
  return style != nullptr && *style != '\0' ? std::string_view(style) : std::string_view("glass");
}

// AppKit's material for \a material, or the one NGUI_MATERIAL names.
NSVisualEffectMaterial effect_material(look::Material material, std::string_view style) {
  if (style == "popover") {
    return NSVisualEffectMaterialPopover;
  }
  if (style == "hud") {
    return NSVisualEffectMaterialHUDWindow;
  }
  if (style == "sheet") {
    return NSVisualEffectMaterialSheet;
  }
  switch (material) {
    case look::Material::menu:
      return NSVisualEffectMaterialMenu;
  }
  return NSVisualEffectMaterialMenu;
}

// A mask of corners of \a radius, stretched in the middle to any size.
NSImage* rounded_mask(CGFloat radius) {
  const CGFloat side = 2 * radius + 1;
  NSImage* image = [NSImage imageWithSize:NSMakeSize(side, side)
                                  flipped:NO
                           drawingHandler:^BOOL(NSRect rect) {
                             [[NSColor blackColor] setFill];
                             [[NSBezierPath bezierPathWithRoundedRect:rect
                                                              xRadius:radius
                                                              yRadius:radius] fill];
                             return YES;
                           }];
  image.capInsets = NSEdgeInsetsMake(radius, radius, radius, radius);
  image.resizingMode = NSImageResizingModeStretch;
  return image;
}

}  // namespace

void set_materials_cocoa(std::uintptr_t handle, const std::vector<extension::MaterialArea>& areas) {
  // the platform layer passes the NSWindow as an integer
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  NSWindow* window = (__bridge NSWindow*)reinterpret_cast<void*>(handle);
  if (window == nil || window.contentView == nil) {
    return;
  }
  NSView* content = window.contentView;
  for (NSView* view in [content.subviews copy]) {
    if ([view.identifier isEqualToString:material_view]) {
      [view removeFromSuperview];
    }
  }
  const CGFloat height = content.bounds.size.height;
  for (const extension::MaterialArea& area : areas) {
    const gfx::Rect& rect = area.rect;
    if (!(rect.x1 > rect.x0) || !(rect.y1 > rect.y0)) {
      continue;
    }
    // AppKit's y goes up unless the view is flipped
    const NSRect frame = NSMakeRect(rect.x0, content.isFlipped ? rect.y0 : height - rect.y1,
                                    rect.x1 - rect.x0, rect.y1 - rect.y0);
    const std::string_view style = material_style();
    NSView* view = nil;
    // macOS 26's glass, looked up at run time: the SDK of the build may
    // not have it
    Class glass = NSClassFromString(@"NSGlassEffectView");
    const bool wants_glass = style == "glass" || style == "glass-clear";
    if (wants_glass && glass != nil) {
      view = [[glass alloc] initWithFrame:frame];
      if ([view respondsToSelector:@selector(setCornerRadius:)]) {
        [view setValue:@(area.radius) forKey:@"cornerRadius"];
      }
      if (style == "glass-clear" && [view respondsToSelector:@selector(setStyle:)]) {
        [view setValue:@1 forKey:@"style"];
      }
    } else {
      NSVisualEffectView* effect = [[NSVisualEffectView alloc] initWithFrame:frame];
      effect.material = effect_material(area.material, style);
      effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
      effect.state = NSVisualEffectStateActive;
      if (area.radius > 0) {
        effect.maskImage = rounded_mask(area.radius);
      }
      view = effect;
    }
    view.identifier = material_view;
    // in the colors the window draws in, not the system's
    view.appearance =
        [NSAppearance appearanceNamed:area.dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
    // behind SDL's view, which draws the window's pixels
    [content addSubview:view positioned:NSWindowBelow relativeTo:nil];
    if (ngui::details::frame_trace_on()) {
      ngui::details::frame_trace(std::format("macOS: material {} ({}) at {} {} {} {}, radius {}{}",
                                             [NSStringFromClass([view class]) UTF8String],
                                             std::string(style), rect.x0, rect.y0, rect.x1, rect.y1,
                                             area.radius, area.dark ? ", dark" : ""));
    }
  }
  // No shadow of the window system: around a borderless window macOS 26
  // draws a dark rim (light in dark windows), which its menus do not have;
  // the look draws the menu's shadow beside the material.
}

}  // namespace ngui::platform::details
