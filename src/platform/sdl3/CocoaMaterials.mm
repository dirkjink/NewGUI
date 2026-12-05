/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


#include "platform/sdl3/CocoaMaterials.h"

#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

#include "FrameTrace.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>


namespace ngui::platform::sdl3 {


namespace {


// The views' identifier, so that the next call finds and replaces them.
NSString* const kMaterialView = @"ngui.material";
// The key of whether this code turned the window's shadow on.
char kShadowKey;


// Which of AppKit's views draws the materials: NGUI_MATERIAL, for comparing
// them on the desktop (18.20): "menu" (the default: NSVisualEffectView with
// the material of Material), "popover", "hud", "sheet" (NSVisualEffectView
// with that material instead), "glass" or "glass-clear" (macOS 26's
// NSGlassEffectView, regular or clear, where AppKit has it, else "menu").
std::string_view
MaterialStyle()
{
	const char* style = std::getenv("NGUI_MATERIAL");
	return style != nullptr ? std::string_view(style) : std::string_view("menu");
}


// AppKit's material for \a material, or the one NGUI_MATERIAL names.
NSVisualEffectMaterial
EffectMaterial(Material material, std::string_view style)
{
	if (style == "popover")
		return NSVisualEffectMaterialPopover;
	if (style == "hud")
		return NSVisualEffectMaterialHUDWindow;
	if (style == "sheet")
		return NSVisualEffectMaterialSheet;
	switch (material) {
		case Material::Menu:
			return NSVisualEffectMaterialMenu;
	}
	return NSVisualEffectMaterialMenu;
}


// A mask of corners of \a radius, stretched in the middle to any size.
NSImage*
RoundedMask(CGFloat radius)
{
	const CGFloat side = 2 * radius + 1;
	NSImage* image = [NSImage imageWithSize:NSMakeSize(side, side) flipped:NO
		drawingHandler:^BOOL(NSRect rect) {
			[[NSColor blackColor] setFill];
			[[NSBezierPath bezierPathWithRoundedRect:rect xRadius:radius yRadius:radius] fill];
			return YES;
		}];
	image.capInsets = NSEdgeInsetsMake(radius, radius, radius, radius);
	image.resizingMode = NSImageResizingModeStretch;
	return image;
}


} // namespace


void
SetMaterialsCocoa(std::uintptr_t handle, const std::vector<MaterialArea>& areas)
{
	NSWindow* window = (__bridge NSWindow*)reinterpret_cast<void*>(handle);
	if (window == nil || window.contentView == nil)
		return;
	NSView* content = window.contentView;
	for (NSView* view in [content.subviews copy]) {
		if ([view.identifier isEqualToString:kMaterialView])
			[view removeFromSuperview];
	}
	const CGFloat height = content.bounds.size.height;
	for (const MaterialArea& area : areas) {
		const gfx::Rect& rect = area.rect;
		if (!(rect.x1 > rect.x0) || !(rect.y1 > rect.y0))
			continue;
		// AppKit's y goes up unless the view is flipped
		const NSRect frame = NSMakeRect(rect.x0, content.isFlipped ? rect.y0 : height - rect.y1,
			rect.x1 - rect.x0, rect.y1 - rect.y0);
		const std::string_view style = MaterialStyle();
		NSView* view = nil;
		// macOS 26's glass, looked up at run time: the SDK of the build may
		// not have it
		Class glass = NSClassFromString(@"NSGlassEffectView");
		const bool wantsGlass = style == "glass" || style == "glass-clear";
		if (wantsGlass && glass != nil) {
			view = [[glass alloc] initWithFrame:frame];
			if ([view respondsToSelector:@selector(setCornerRadius:)])
				[view setValue:@(area.radius) forKey:@"cornerRadius"];
			if (style == "glass-clear" && [view respondsToSelector:@selector(setStyle:)])
				[view setValue:@1 forKey:@"style"];
		} else {
			NSVisualEffectView* effect = [[NSVisualEffectView alloc] initWithFrame:frame];
			effect.material = EffectMaterial(area.material, style);
			effect.blendingMode = NSVisualEffectBlendingModeBehindWindow;
			effect.state = NSVisualEffectStateActive;
			if (area.radius > 0)
				effect.maskImage = RoundedMask(area.radius);
			view = effect;
		}
		view.identifier = kMaterialView;
		// in the colors the window draws in, not the system's
		view.appearance = [NSAppearance appearanceNamed:area.dark ? NSAppearanceNameDarkAqua
			: NSAppearanceNameAqua];
		// behind SDL's view, which draws the window's pixels
		[content addSubview:view positioned:NSWindowBelow relativeTo:nil];
		if (detail::FrameTraceOn()) {
			detail::FrameTrace(std::format("macOS: material {} ({}) at {} {} {} {}, radius {}{}",
				[NSStringFromClass([view class]) UTF8String], std::string(style), rect.x0,
				rect.y0, rect.x1, rect.y1, area.radius, area.dark ? ", dark" : ""));
		}
	}
	// the window system's shadow around the material, as around macOS's
	// menus; off again once this code turned it on and there are none
	NSNumber* const turnedOn = objc_getAssociatedObject(window, &kShadowKey);
	if (!areas.empty()) {
		if (!window.hasShadow) {
			window.hasShadow = YES;
			objc_setAssociatedObject(window, &kShadowKey, @YES,
				OBJC_ASSOCIATION_RETAIN_NONATOMIC);
		}
	} else if (turnedOn.boolValue) {
		window.hasShadow = NO;
		objc_setAssociatedObject(window, &kShadowKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	}
	[window invalidateShadow];
	// and once more after the window's pixels are shown, which shape it
	__weak NSWindow* weak = window;
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
		dispatch_get_main_queue(), ^{
			[weak invalidateShadow];
		});
}


} // namespace ngui::platform::sdl3
