/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


#include "platform/sdl3/CocoaFrameTop.h"

#include <algorithm>
#include <format>
#include <mutex>
#include <vector>

#include "FrameTrace.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>


namespace ngui::platform::sdl3 {


namespace {


// The key of the height a window may rise by (an NSNumber in points).
char kFrameTopKey;


using ConstrainImp = NSRect (*)(id, SEL, NSRect, NSScreen*);


// AppKit's limit, then up to the height the window may rise by above it:
// where AppKit moved the frame down, it stays as high as asked, at most
// that height above the screen's visible top.
NSRect
Constrain(id self, SEL selector, NSRect frame, NSScreen* screen, ConstrainImp super)
{
	const NSRect constrained = super(self, selector, frame, screen);
	NSNumber* const value = objc_getAssociatedObject(self, &kFrameTopKey);
	const CGFloat top = value != nil ? value.doubleValue : 0;
	if (top <= 0 || screen == nil || NSMaxY(constrained) >= NSMaxY(frame))
		return constrained;
	const CGFloat limit = NSMaxY(screen.visibleFrame) + top;
	NSRect result = constrained;
	result.origin.y = std::max(constrained.origin.y,
		std::min(NSMaxY(frame), limit) - constrained.size.height);
	if (detail::FrameTraceOn()) {
		detail::FrameTrace(std::format("macOS: frame top {} limited to {}, allowed {}",
			NSMaxY(frame), NSMaxY(constrained), NSMaxY(result)));
	}
	return result;
}


// Gives the class of \a window an override of constrainFrameRect:toScreen:
// calling its superclass's, once per class (SDL's window class has none).
void
Install(NSWindow* window)
{
	static std::mutex lock;
	static std::vector<Class> installed;
	const Class cls = object_getClass(window);
	std::scoped_lock guard(lock);
	if (std::ranges::find(installed, cls) != installed.end())
		return;
	installed.push_back(cls);
	const SEL selector = @selector(constrainFrameRect:toScreen:);
	const Method method = class_getInstanceMethod(cls, selector);
	if (method == nullptr)
		return;
	const auto previous = reinterpret_cast<ConstrainImp>(method_getImplementation(method));
	const IMP override = imp_implementationWithBlock(^NSRect(id self, NSRect frame,
		NSScreen* screen) {
		return Constrain(self, selector, frame, screen, previous);
	});
	// added to the class itself if only a superclass has it, otherwise
	// replacing the class's own (previous calls it)
	if (!class_addMethod(cls, selector, override, method_getTypeEncoding(method)))
		(void)method_setImplementation(method, override);
}


} // namespace


void
SetFrameTopCocoa(std::uintptr_t handle, float top)
{
	NSWindow* window = (__bridge NSWindow*)reinterpret_cast<void*>(handle);
	if (window == nil)
		return;
	objc_setAssociatedObject(window, &kFrameTopKey, top > 0 ? @(top) : nil,
		OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	if (top > 0)
		Install(window);
}


} // namespace ngui::platform::sdl3
