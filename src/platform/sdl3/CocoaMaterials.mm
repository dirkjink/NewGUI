/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


#include "platform/sdl3/CocoaMaterials.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>


namespace ngui::platform::sdl3 {


namespace {


// The views' identifier, so that the next call finds and replaces them.
NSString* const kMaterialView = @"ngui.material";
// The key of whether this code turned the window's shadow on.
char kShadowKey;


// AppKit's material for \a material.
NSVisualEffectMaterial
EffectMaterial(Material material)
{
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
		NSVisualEffectView* view = [[NSVisualEffectView alloc] initWithFrame:frame];
		view.identifier = kMaterialView;
		view.material = EffectMaterial(area.material);
		view.blendingMode = NSVisualEffectBlendingModeBehindWindow;
		view.state = NSVisualEffectStateActive;
		if (area.radius > 0)
			view.maskImage = RoundedMask(area.radius);
		// behind SDL's view, which draws the window's pixels
		[content addSubview:view positioned:NSWindowBelow relativeTo:nil];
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
