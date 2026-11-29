/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


// What the application learns about itself: whether it is active
// (AppActivated(), Haiku's B_APP_ACTIVATED), its windows by index
// (WindowAt()) and what identifies it (GetAppInfo()).


#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <ngui/AppDefs.h>
#include <ngui/Application.h>
#include <ngui/Looper.h>
#include <ngui/Window.h>
#include <ngui/platform/HeadlessPlatform.h>
#include <ngui/test/Driver.h>

#include "support/PixelBackend.h"


namespace {


using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;


// An application that keeps what AppActivated() was told, and the thread
// it was told on.
class ActivationApp : public BApplication {
public:
	ActivationApp()
		:
		BApplication("application/x-vnd.ngui-activation-test")
	{
	}

	void AppActivated(bool active) override
	{
		std::scoped_lock lock(fLock);
		fCalls.push_back(active);
		fThread = std::this_thread::get_id();
	}

	// What AppActivated() was told since the last call, oldest first.
	std::vector<bool> TakeCalls()
	{
		std::scoped_lock lock(fLock);
		return std::exchange(fCalls, {});
	}

	std::thread::id CalledOn() const
	{
		std::scoped_lock lock(fLock);
		return fThread;
	}

private:
	mutable std::mutex fLock;
	std::vector<bool> fCalls;
	std::thread::id fThread;
};


// A shown window titled \a title, running.
BMessenger
ShowWindow(const char* title, float left)
{
	auto window = std::make_unique<BWindow>(gfx::Rect{left, 100, left + 100, 200}, title,
		BWindowLook::Titled);
	(void)window->UseBackend(std::make_unique<PixelBackend>());
	window->Show();
	return *BLooper::Run(std::move(window));
}


TEST(ApplicationActivationTest, TheApplicationHearsWhenItsFocusComesAndGoes)
{
	// What is tested: Two windows of an application on the headless
	// platform: none active, then one activated, then the other, then the
	// user switching to another application (DeactivateAll()), then the
	// first window activated again and closed while active.
	// Success criteria: AppActivated() is told true, false, true, false, on
	// the application's thread: once each time the focus enters the
	// application's windows or leaves them, not when it moves from one of
	// its windows to the other.
	// Why it matters: Haiku's applications react to B_APP_ACTIVATED (a
	// floating palette hides, a clock stops ticking); a focus move inside
	// the application must not look like leaving it.
	//
	// Given
	TestEnvironment environment;
	ActivationApp app;
	Driver driver(app);
	ASSERT_TRUE(driver.InitCheck().has_value());
	const BMessenger one = ShowWindow("One", 0);
	const BMessenger two = ShowWindow("Two", 200);
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	driver.Platform().DeactivateAll();
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	(void)app.TakeCalls();
	HeadlessWindow* first = driver.Window("One").PlatformWindow();
	HeadlessWindow* second = driver.Window("Two").PlatformWindow();
	ASSERT_NE(first, nullptr);
	ASSERT_NE(second, nullptr);

	// When
	first->Activate();
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	second->Activate();
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	const std::vector<bool> afterMove = app.TakeCalls();
	driver.Platform().DeactivateAll();
	driver.Platform().DeactivateAll();
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	const std::vector<bool> afterLeaving = app.TakeCalls();
	driver.Window("One").PlatformWindow()->Activate();
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	ASSERT_TRUE(one.SendMessage(kQuitRequested).has_value());
	ASSERT_TRUE(one.WaitForLooperQuit(5s).has_value());
	ASSERT_TRUE(driver.WaitForIdle().has_value());
	const std::vector<bool> afterClosing = app.TakeCalls();

	// Then
	EXPECT_EQ(afterMove, std::vector<bool>{true});
	EXPECT_EQ(afterLeaving, std::vector<bool>{false});
	EXPECT_EQ(afterClosing, (std::vector<bool>{true, false}));
	EXPECT_EQ(app.CalledOn(), app.Thread());
	(void)two.SendMessage(kQuitRequested);
	(void)two.WaitForLooperQuit(5s);
}


TEST(ApplicationActivationTest, WindowsByIndexAndTheApplicationsIdentity)
{
	// What is tested: WindowAt() of a running application with two windows,
	// at 0, 1, 2 and -1; GetAppInfo().
	// Success criteria: WindowAt() gives the windows in the order they were
	// made (as Windows()), an invalid messenger outside; the info has the
	// signature, this process's id (positive), the application's thread and
	// the test executable.
	// Why it matters: Haiku's code walks its windows with WindowAt() and
	// identifies itself with GetAppInfo() (signature, team, ref).
	//
	// Given
	TestEnvironment environment;
	ActivationApp app;
	Driver driver(app);
	ASSERT_TRUE(driver.InitCheck().has_value());
	const BMessenger one = ShowWindow("One", 0);
	const BMessenger two = ShowWindow("Two", 200);
	ASSERT_TRUE(driver.WaitForIdle().has_value());

	// When
	const BMessenger at0 = app.WindowAt(0);
	const BMessenger at1 = app.WindowAt(1);
	const BMessenger at2 = app.WindowAt(2);
	const BMessenger atMinus = app.WindowAt(-1);
	const BAppInfo info = app.GetAppInfo();

	// Then
	EXPECT_TRUE(at0 == one);
	EXPECT_TRUE(at1 == two);
	EXPECT_FALSE(at2.IsValid());
	EXPECT_FALSE(atMinus.IsValid());
	EXPECT_EQ(info.signature, "application/x-vnd.ngui-activation-test");
	EXPECT_GT(info.process, 0);
	EXPECT_EQ(info.thread, app.Thread());
	EXPECT_NE(info.thread, std::thread::id());
	EXPECT_NE(info.executable.filename().string().find("ngui_tests"), std::string::npos)
		<< info.executable;
	(void)one.SendMessage(kQuitRequested);
	(void)one.WaitForLooperQuit(5s);
	(void)two.SendMessage(kQuitRequested);
	(void)two.WaitForLooperQuit(5s);
}


} // namespace
