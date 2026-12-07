/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <libngui/Clock.hpp>
#include <libngui/Error.hpp>
#include <libngui/Export.hpp>
#include <libngui/Looper.hpp>
#include <libngui/MessageRunner.hpp>
#include <libngui/Messenger.hpp>
#include <libngui/platform/Platform.hpp>


namespace ngui {


class BCursor;

namespace remote::detail {
class RemoteServer;
}


/*!	Which colors the application shows (Haiku's light or dark ui colors). */
enum class BColorScheme : std::uint8_t {
	System,	/*!< As the user chose for the system (light without a choice). */
	Light,	/*!< Haiku's light colors (Palette::Default()). */
	Dark	/*!< Haiku's dark colors (Palette::Dark()). */
};


/*!	NewGUI: whose accent color the application shows. */
enum class BAccentColor : std::uint8_t {
	System,	/*!< The system's, as the user chose it, while the application
				follows the system's colors (BColorScheme::System;
				Palette::WithAccent(), or the look's colors with it,
				ControlLook::Colors()). */
	Look,	/*!< The look's own: no system accent reaches the colors, so a look
				with colors of its own shows its accent roles as it brings them
				(the macOS look its measured blues) and any other Haiku's. */
	Custom	/*!< The application's own (BApplication::SetAccentColor() with a
				color), in every color scheme and whatever the system's is. */
};


/*!	Which key of a PC keyboard is the Command key (BModifier::Command), the key
	of the shortcuts: Command+C copies, Command+Q quits. */
enum class BCommandKey : std::uint8_t {
	Alt,	/*!< Alt is Command and Ctrl is Control, as in Haiku's default
				keymap. */
	Control	/*!< Ctrl is Command and Alt is Control, as usual under Windows and
				Linux (Haiku's keymap option for Windows/Linux shortcuts). */
};


/*!	Who draws the frames of the windows (title tab, borders). */
enum class BWindowFrames : std::uint8_t {
	System,	/*!< The window system, as it draws them for other programs. */
	Look	/*!< NewGUI, as the look's decorator: Haiku's (the yellow tab of
				"be") where the platform has transparent windows and the look a
				decorator, the window system's otherwise. */
};


/*!	What identifies a running application (Haiku's app_info, without the
	launch flags and the port, which have no counterpart here). */
struct BAppInfo {
	std::string				signature;	/*!< The MIME type (Signature()). */
	std::int64_t			process = 0;
										/*!< The id of its process (Haiku's team). */
	std::thread::id			thread;		/*!< The thread that runs the application's
											loop (Thread()); std::thread::id() before
											Run(). */
	std::filesystem::path	executable;	/*!< The running executable (Haiku's ref),
											empty if the system does not tell it. */
};


/*!	The application (module G4), as Haiku's BApplication: a looper whose
	loop runs on the thread that calls Run(), the main thread, as macOS and
	SDL require. There is one per process.

	\code
	int
	main(int argc, char** argv)
	{
		MyApp app("application/x-vnd.example", argc, argv);
		return app.Run();
	}
	\endcode

	Differences to Haiku, from the rules on ownership and threads
	(CONVENTIONS.md 3.3, 3.4):
	- The application belongs to main: an object on its stack, no `new`
	  and no `delete be_app`. Run() blocks until the application quits and
	  returns an exit code instead of a thread id.
	- There is no global `be_app` pointer. Other threads reach the
	  application through AppMessenger(), Haiku's be_app_messenger.
	- ArgvReceived() takes the arguments as strings.
	- The pulse is timed by Clock::Default() (rule T1).
	- Windows are reached through messengers (Windows()); windows left when
	  Run() ends are quit without being asked, and Run() waits for them.
	  So are the other loopers that run on threads of their own, which in
	  Haiku end with the team: Run() returns once their threads have ended,
	  thread_local objects destroyed, so nothing of theirs runs on while
	  main() returns. A window that never ran (made, but not handed to
	  BLooper::Run()) is neither asked nor quit: it has no thread to
	  answer, its owner destroys it.
	- The cursor functions are static (there is no be_app to call them on):
	  any thread may call them, and they act on the process's cursor.
*/
class NGUI_EXPORT BApplication : public BLooper {
public:
	/*!	The default pulse rate of Haiku: 0.5 s. */
	static constexpr Clock::Time kDefaultPulseRate = Clock::Time(500000);

								BApplication(std::string_view signature, int argc = 0,
									char** argv = nullptr);
									/*!< The application with MIME type \a signature;
										\a argc and \a argv as main got them. InitCheck()
										tells whether it can run. */
								~BApplication() override;
									/*!< Ends AppMessenger(). */

			std::expected<void, Error> UsePlatform(
									std::unique_ptr<platform::Platform> platform);
									/*!< The window system for this application, before
										Run(); its loop then waits for the platform's events
										and the messages together, and platform::Current()
										gives it to other threads. InvalidArgument for
										nullptr or while it runs. */
			std::expected<void, Error> UsePlatform(std::string_view name);
									/*!< The platform \a name of
										platform::PlatformRegistry::Default(), or with an
										empty name the one it prefers (NGUI_PLATFORM, e.g.
										"headless" for tests, else the first that can
										run); its error otherwise. */
			platform::Platform*	Platform() const;
									/*!< The platform, nullptr without one. */

			std::expected<void, Error> InitCheck() const;
									/*!< InvalidArgument for a signature that is not an
										application MIME type ("application/..."), or if
										another application exists in the process. */
			int					Run();
									/*!< Runs the loop on the calling thread until the
										application quits; first ArgvReceived() (if there
										are arguments) and ReadyToRun(). At its end it
										quits the windows that ran, then the other
										loopers with threads of their own, without
										asking, and waits until their threads have ended
										(a looper that does not end within 10 s is
										reported on stderr); then it waits for the calls
										of other threads that use the platform
										(platform::Current()). 0, or 1 if InitCheck()
										fails. */

	virtual	void				ArgvReceived(std::span<const std::string> arguments);
									/*!< The arguments after the program name. */
	virtual	void				RefsReceived(BMessage* message);
									/*!< Files to open (kRefsReceived, their paths in
										"paths"): from a BFilePanel whose target is the
										application, or from the system, such as documents
										opened with it in the Finder or dropped on its Dock
										icon (macOS; SDL reports them as a drop without a
										window). Nothing by default. */
	virtual	void				ReadyToRun();
									/*!< The application is about to process messages. */
	virtual	void				Pulse();
									/*!< Called at the pulse rate. */
	virtual	void				AppActivated(bool active);
									/*!< The application became active (one of its windows
										has the input focus) or inactive (none has it);
										nothing by default. Not called when the focus moves
										between its windows. */
	virtual	void				AboutRequested();
									/*!< The user asks for the about box; nothing by
										default until alerts exist (W6). */
			bool				QuitRequested() override;
									/*!< Asks the windows in the order they were made, as
										Haiku's: each that agrees quits at once, the first
										that refuses ends the asking with false. True if all
										agreed. A window that never ran (BLooper::Run())
										is not asked. Waits for each answer, so a window
										must not wait for the application meanwhile. The
										platform's work for the main thread goes on
										(platform::Platform::RunQueuedWork()), so the
										window may make an alert or use the clipboard. */
			std::int32_t		CountWindows() const;
									/*!< The windows of the application. */
			std::vector<BMessenger> Windows() const;
									/*!< Messengers to its windows, in the order they were
										made; there are no pointers to them (CONVENTIONS.md
										3.4). */
			BMessenger			WindowAt(std::int32_t index) const;
									/*!< Window \a index of Windows(), an invalid messenger
										if there is none (Haiku returns a BWindow*). */

	// Cursor control

	static	void				SetCursor(const BCursor& cursor);
									/*!< The cursor shown where no view has one of its own
										(BView::SetViewCursor()); the arrow by default. */
	static	void				ShowCursor();
									/*!< Undoes one HideCursor(). */
	static	void				HideCursor();
									/*!< Hides the cursor until as many ShowCursor()
										calls. */
	static	void				ObscureCursor();
									/*!< Hides the cursor until the mouse moves. */
	static	bool				IsCursorHidden();
									/*!< HideCursor() was called more often than
										ShowCursor(). */

			void				SetPulseRate(Clock::Time rate);
									/*!< The interval of Pulse(); 0 stops it. */
	static	void				SetWindowFrames(BWindowFrames frames);
									/*!< NewGUI: who draws the frames of the windows made
										from now on; System by default, Look with the
										environment variable NGUI_WINDOW_FRAMES=look. With
										Look, each window's frame is its own look's. */
	static	void				SetWindowFrames(BWindowFrames frames,
									std::string_view frameLook);
									/*!< NewGUI: as SetWindowFrames(frames), but with Look
										the frames of the look \a frameLook (its id in
										LookRegistry::Default()), whatever look the windows
										draw their controls in, as Haiku chooses its
										decorator apart from its control look; also
										NGUI_WINDOW_FRAMES=look:haiku for "haiku". An empty
										id, or a look that is not registered, does not fit
										the backend (L9) or has no frame, leaves each window
										its own look's frame. A window keeps this frame when
										the looks change. */
	static	BWindowFrames		WindowFrames();
									/*!< Who draws the frames of new windows. */
	static	std::string			WindowFramesLook();
									/*!< The id of the look whose frames new windows get
										with Look; empty for each window's own look. */
	static	void				SetColorScheme(BColorScheme scheme);
									/*!< NewGUI: which colors the application shows
										(Palette::Current()); System by default, or as the
										environment variable NGUI_COLOR_SCHEME=light, dark
										or system says. With System the colors follow the
										user's choice while the application runs, with the
										system's accent color (Palette::WithAccent()).
										From any thread, at any time; without a running
										application System shows the light colors. */
	static	BColorScheme		ColorScheme();
									/*!< Which colors the application shows. */
	static	void				SetAccentColor(BAccentColor accent);
									/*!< NewGUI: whose accent color the application shows
										while it follows the system's colors: System by
										default, or as the environment variable
										NGUI_ACCENT_COLOR=system or look says; Custom with
										the color of SetAccentColor(const gfx::Color&).
										The colors change at once. From any thread, at any
										time. */
	static	void				SetAccentColor(const gfx::Color& color);
									/*!< NewGUI: \a color as the application's own accent
										color (BAccentColor::Custom), light and dark, in
										every color scheme; a change of the system's accent
										or scheme keeps it. As the environment variable
										NGUI_ACCENT_COLOR=\#rrggbb. The colors change at
										once. From any thread, at any time. */
	static	BAccentColor		AccentColor();
									/*!< Whose accent color the application shows. */
	static	gfx::Color			CustomAccentColor();
									/*!< The color of the last SetAccentColor() with a
										color, or of NGUI_ACCENT_COLOR=\#rrggbb; what
										AccentColor() Custom shows. Transparent black
										before any. */
	static	void				SetBlending(gfx::Blending blending);
									/*!< NewGUI: how the windows blend colors and
										interpolate gradients (specification 24.1):
										Encoded (gamma-naive, as Haiku's app_server) by
										default, or as the environment variable
										NGUI_BLENDING=encoded or linear says. Every window
										draws anew; a backend without
										gfx::Caps::linearBlending stays Encoded. Icons
										always blend in linear light, as Haiku's. */
	static	gfx::Blending		Blending();
									/*!< How the windows blend. */
	static	void				SetCommandKey(BCommandKey key);
									/*!< NewGUI: which key of a PC keyboard is Command,
										for the keys pressed from now on: Alt by default
										(as Haiku), or as the environment variable
										NGUI_COMMAND_KEY=alt or ctrl says. With Control,
										Ctrl and Alt swap their roles: Ctrl+C copies and
										Alt is Control. Menus show the key's symbol
										beside their shortcuts. Without effect on macOS,
										whose keyboards have their own Command key (Cmd,
										⌘ in menus). */
	static	BCommandKey			CommandKey();
									/*!< Which key of a PC keyboard is Command. */
			Clock::Time			PulseRate() const;
									/*!< The interval of Pulse(), 0 if stopped. */
			bool				IsLaunching() const;
									/*!< True until ReadyToRun() has returned. */
			const std::string&	Signature() const;
									/*!< The MIME type given to the constructor. */
			BAppInfo			GetAppInfo() const;
									/*!< What identifies the running application (Haiku's
										GetAppInfo() into an app_info). */
			std::expected<void, Error> SetAppMetadata(std::string_view name,
									std::string_view version, std::string_view id);
									/*!< NewGUI: what the desktop knows the application by:
										its name for people ("Beezer"), its version and its
										ID in reverse DNS ("io.github.example.App"), the
										name of its desktop file without ".desktop". With
										SDL under Linux the ID names its windows (Wayland's
										app_id, X11's WM_CLASS), so that the desktop shows
										them with the desktop file's name and icon, and its
										notifications (desktop-entry). Before Run(), best
										before UsePlatform(); the platform gets it either
										way. Empty values leave the platform's defaults.
										InvalidArgument for an ID that is not reverse DNS
										(at least two parts of letters, digits, "_" and "-"
										joined by ".", none starting with a digit, at most
										255 characters), or while the application runs. */
			const platform::AppMetadata& AppMetadata() const;
									/*!< NewGUI: as SetAppMetadata() set it; empty values
										before. */

			void				DispatchMessage(BMessage* message, BHandler* handler) override;
									/*!< The system commands of AppDefs.h, then as
										BLooper's. */

	// Scripting (specification 20.7)

			void				MessageReceived(BMessage* message) override;
									/*!< Answers "Name" (its signature) and the count of
										"Window"; otherwise as BLooper's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< "Window" by index, reverse index or title passes the
										message on to that window (Haiku forwards it so);
										otherwise as BLooper's. */
			std::expected<void, Error> GetSupportedSuites(BMessage* data) override;
									/*!< "suite/vnd.Be-application" and BLooper's. */

	// Remote control (specification 20.7, rule T4)

			std::expected<std::filesystem::path, Error> EnableRemoteControl(
									const std::filesystem::path& directory = {});
									/*!< Lets other processes of the user send scripting
										messages (ngui/RemoteControl.h): listens at
										remote::EndpointPath() in \a directory
										(remote::DefaultDirectory() if empty) and returns the
										socket. Off until this is called or the application
										starts with NGUI_REMOTE_CONTROL=1. Again moves it. */
			void				DisableRemoteControl();
									/*!< Stops listening and removes the socket. */
			std::filesystem::path RemoteControlPath() const;
									/*!< The socket, empty while remote control is off. */

	// Record & Replay (specification 20.8, rule T5)

			std::expected<void, Error> StartRecording(const std::filesystem::path& file);
									/*!< Records the events of the platform into \a file
										(ngui/Recording.h), only the user may read it, until
										StopRecording(): what they type is in it. Call it only
										after the user agreed (rule T5); starting with
										NGUI_RECORD=\<file\> is that agreement. Typing into
										password fields and views marked private
										(BView::SetInputPrivate()) is masked. InvalidArgument
										while a recording runs, IoError if \a file cannot be
										written. Test::Driver::Replay() plays it back. */
			std::expected<void, Error> StopRecording();
									/*!< Ends the recording and closes its file (also when
										the application goes, which writes the error to
										stderr). IoError if writing the file failed: the
										recording ends with the last event written whole
										before it. Nothing to do without a recording. */
			bool				IsRecording() const;
									/*!< Whether a recording runs. */

private:
			class PlatformEvents;

			std::string			fSignature;
			platform::AppMetadata fAppMetadata;
			std::unique_ptr<platform::Platform> fPlatform;
			std::vector<std::string> fArguments;
			Clock::Time			fPulseRate = kDefaultPulseRate;
			std::unique_ptr<BMessageRunner> fPulseRunner;
			bool				fLaunching = true;
			bool				fRegistered = false;
			bool				fValidSignature;
			std::unique_ptr<remote::detail::RemoteServer> fRemote;
			bool				fRecording = false;
			std::vector<std::string> fDroppedPaths;
									// the files of a drop without a window, until it
									// completes (kRefsReceived)
};


/*!	The messenger of the application, from any thread: Haiku's
	be_app_messenger. Invalid when there is no application or it has quit. */
NGUI_EXPORT
BMessenger						AppMessenger();


} // namespace ngui
