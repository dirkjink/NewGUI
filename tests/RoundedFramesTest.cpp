/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


// Round corners and a shadow (specification 18.16): a window frame that
// cuts the content to rounded corners (WindowDecorator::ContentShape()) and
// lets clicks through a shadow around it (WindowFrameLayout::input); open
// menus with the look's rounded corners (ControlLook::MenuCornerRadius()).


#include <atomic>
#include <chrono>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <ngui/AppDefs.h>
#include <ngui/Application.h>
#include <ngui/LookRegistry.h>
#include <ngui/Menu.h>
#include <ngui/MenuBar.h>
#include <ngui/MenuItem.h>
#include <ngui/Window.h>
#include <ngui/gfx/Dump.h>
#include <ngui/platform/HeadlessPlatform.h>
#include <ngui/test/Driver.h>

#include "look/StubDecorator.h"
#include "support/FixedTextSystem.h"
#include "support/PixelBackend.h"
#include "support/ScopedLook.h"


namespace {


using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;


// The dumps of the lists a RecordingBackend rendered, shared with the test.
struct Rendered {
	std::mutex lock;
	std::vector<std::string> dumps;

	bool Contains(const std::string& text)
	{
		std::scoped_lock locked(lock);
		for (const std::string& dump : dumps) {
			if (dump.find(text) != std::string::npos)
				return true;
		}
		return false;
	}
};


// The test raster, keeping the text of each list it renders.
class RecordingBackend : public PixelBackend {
public:
	explicit RecordingBackend(std::shared_ptr<Rendered> rendered)
		:
		fRendered(std::move(rendered))
	{
	}

	void Render(const gfx::DisplayList& list, gfx::Point origin) override
	{
		PixelBackend::Render(list, origin);
		std::scoped_lock locked(fRendered->lock);
		fRendered->dumps.push_back(gfx::DumpText(list));
	}

private:
	std::shared_ptr<Rendered> fRendered;
};


// The stub's frame with a shadow of 10 around it and the content's bottom
// corners rounded by 8.
class RoundDecorator : public StubDecorator {
public:
	using StubDecorator::StubDecorator;

	gfx::Rect Bounds() const override
	{
		const gfx::Rect frame = StubDecorator::Bounds();
		return {frame.x0 - 10, frame.y0 - 10, frame.x1 + 10, frame.y1 + 10};
	}

	gfx::RRect ContentShape() const override
	{
		const gfx::Size size = ContentSize();
		return {{0, 0, size.w, size.h}, {0, 0, 8, 8}};
	}
};


// The stub look "round", with the RoundDecorator as its frame and menus
// rounded by 6.
class RoundLook : public StubLook {
public:
	LookInfo Info() const override
	{
		return {"round", "Round", 1, ConformanceLevel::C1, {}};
	}

	std::unique_ptr<WindowDecorator> CreateWindowDecorator(
		const TextSystem& text) const override
	{
		return std::make_unique<RoundDecorator>(text);
	}

	float MenuCornerRadius() const override
	{
		return 6;
	}
};


// A window "Round" of 200 × 100 with a menu bar "File" (an item "New"),
// rendering with a RecordingBackend.
class RoundWindow : public BWindow {
public:
	explicit RoundWindow(std::shared_ptr<Rendered> rendered)
		:
		BWindow({100, 100, 300, 200}, "Round")
	{
		(void)UseBackend(std::make_unique<RecordingBackend>(std::move(rendered)));
		auto bar = std::make_unique<BMenuBar>(gfx::Rect{0, 0, 200, 20}, "bar");
		auto file = std::make_unique<BMenu>("File");
		(void)file->AddItem(std::make_unique<BMenuItem>("New", std::make_unique<BMessage>(1)));
		(void)bar->AddItem(std::move(file));
		AddChild(std::move(bar));
	}
};


// The application on the headless platform with frames of the look "round"
// and a RoundWindow.
class RoundApp {
public:
	RoundApp()
		:
		fApp("application/x-vnd.ngui-rounded-frames-test")
	{
		TextSystem::SetDefault(&fText);
		BApplication::SetWindowFrames(BWindowFrames::Look);
		fDriver = std::make_unique<Driver>(fApp);
		auto window = std::make_unique<RoundWindow>(rendered);
		window->Show();
		fWindow = *BLooper::Run(std::move(window));
		(void)fDriver->WaitForIdle();
	}

	~RoundApp()
	{
		(void)fWindow.SendMessage(kQuitRequested);
		(void)fWindow.WaitForLooperQuit(5s);
		fDriver.reset();
		BApplication::SetWindowFrames(BWindowFrames::System);
		TextSystem::SetDefault(nullptr);
	}

	Driver& Drive()
	{
		return *fDriver;
	}

	std::shared_ptr<Rendered> rendered = std::make_shared<Rendered>();

private:
	static bool _Register()
	{
		static const bool registered = LookRegistry::Default().Register("round",
			[] { return std::make_shared<const RoundLook>(); });
		return registered;
	}

	ScopedLook fLook{(_Register(), "round")};
	FixedTextSystem fText;
	BApplication fApp;
	std::unique_ptr<Driver> fDriver;
	BMessenger fWindow;
};


// Whether \a point lies in one of \a areas.
bool
InAny(const std::vector<gfx::Rect>& areas, gfx::Point point)
{
	for (const gfx::Rect& area : areas) {
		if (area.Contains(point))
			return true;
	}
	return false;
}


TEST(RoundedFramesTest, TheFrameCutsTheContentAndLetsClicksThroughItsShadow)
{
	// What is tested: A window of 200 × 100 in a look whose frame is a title
	//   bar of 24 with a shadow of 10 around everything, the content's bottom
	//   corners rounded by 8; its frame as the window shows it and as it tells
	//   the platform.
	// Success criteria: The content lies 10 right and 34 down in the window;
	//   it is drawn under the rounded clip (10, 34, 210, 134) with radii
	//   0, 0, 8, 8. The window takes the mouse on the title bar and the
	//   content, not in the shadow beside them.
	// Why it matters: macOS's windows have round bottom corners and a soft
	//   shadow; the views fill their rectangles to the corners, and a click on
	//   the shadow belongs to the window below.
	//
	// Given
	RoundApp app;

	// When
	HeadlessWindow* window = app.Drive().Window("Round").PlatformWindow();
	ASSERT_NE(window, nullptr);
	const WindowFrameLayout layout = window->FrameLayout();

	// Then
	EXPECT_EQ(layout.contentOffset, (gfx::Point{10, 34}));
	EXPECT_TRUE(app.rendered->Contains("rrect=[10 34 210 134] radii=(0 0 8 8)"));
	EXPECT_TRUE(InAny(layout.input, {100, 20}));
	EXPECT_TRUE(InAny(layout.input, {100, 80}));
	EXPECT_FALSE(InAny(layout.input, {5, 80}));
	EXPECT_FALSE(InAny(layout.input, {100, 139}));
}


TEST(RoundedFramesTest, AnOpenMenuHasTheLooksRoundedCorners)
{
	// What is tested: The menu "File" of the window above, opened with a
	//   click on its title, in a look whose menus are rounded by 6.
	// Success criteria: The menu's popup window is transparent, and the menu
	//   is drawn under a rounded clip of its popup's size with radius 6.
	// Why it matters: macOS's menus have round corners; the views of a menu
	//   fill their rectangles, so the popup must be cut to them and see
	//   through beside them.
	//
	// Given
	RoundApp app;
	WindowRef window = app.Drive().Window("Round");
	HeadlessWindow* main = window.PlatformWindow();
	ASSERT_NE(main, nullptr);
	const gfx::Point offset = main->FrameLayout().contentOffset;
	const gfx::Point title{offset.x + 15, offset.y + 10};
	const auto mouse = [&](std::uint32_t what, std::int32_t buttons) {
		BMessage message(what);
		(void)message.AddPoint("where", title);
		(void)message.AddInt32("buttons", buttons);
		(void)message.AddInt32("modifiers", 0);
		if (what == kMouseDown)
			(void)message.AddInt32("clicks", 1);
		return main->Send(message);
	};

	// When
	ASSERT_TRUE(mouse(kMouseMoved, 0).has_value());
	ASSERT_TRUE(mouse(kMouseDown, 1).has_value());
	ASSERT_TRUE(mouse(kMouseUp, 0).has_value());
	ASSERT_TRUE(app.Drive().WaitForIdle().has_value());

	// Then
	HeadlessWindow* popup = nullptr;
	for (HeadlessWindow* candidate : app.Drive().Platform().Windows()) {
		if (candidate->IsPopup() && candidate->Parent() == main)
			popup = candidate;
	}
	ASSERT_NE(popup, nullptr);
	EXPECT_TRUE(popup->IsTransparent());
	const gfx::Rect frame = popup->Frame();
	EXPECT_TRUE(app.rendered->Contains(std::format("rrect=[0 0 {} {}] radii=(6 6 6 6)",
		frame.Width(), frame.Height())));
}


} // namespace
