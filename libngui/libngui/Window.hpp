/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

#include <libngui/Clock.hpp>
#include <libngui/Error.hpp>
#include <libngui/Export.hpp>
#include <libngui/Flags.hpp>
#include <libngui/Looper.hpp>
#include <libngui/View.hpp>
#include <libngui/gfx/Backend.hpp>
#include <libngui/gfx/DisplayList.hpp>
#include <libngui/gfx/IntRect.hpp>
#include <libngui/gfx/Rect.hpp>
#include <libngui/platform/Platform.hpp>


namespace ngui {


class BButton;
struct WindowAccess;
class BMenuBar;
class BMenuItem;
class BMessageRunner;
class MenuTracking;
class ToolTipPopup;
class WindowDecorator;


/*!	How a window looks (Haiku's window_look, as far as the platform can
	show it). */
enum class BWindowLook : std::uint8_t {
	Titled,		/*!< B_TITLED_WINDOW_LOOK */
	Bordered,	/*!< B_BORDERED_WINDOW_LOOK: a frame without a title bar. */
	NoBorder,	/*!< B_NO_BORDER_WINDOW_LOOK */
	Document,	/*!< B_DOCUMENT_WINDOW_LOOK: titled, with the resize knob in the
					content's corner (where scroll bars meet). */
	Modal,		/*!< B_MODAL_WINDOW_LOOK: the border of a titled window without a
					title bar, for dialogs. */
	Floating	/*!< B_FLOATING_WINDOW_LOOK: a thinner border and a smaller title
					bar, for palettes; with the window system's frame its
					utility window (SDL_WINDOW_UTILITY: not in the task bar). */
};


/*!	How a window behaves towards the other windows (Haiku's window_feel). */
enum class BWindowFeel : std::uint8_t {
	Normal,		/*!< B_NORMAL_WINDOW_FEEL */
	ModalApp,	/*!< B_MODAL_APP_WINDOW_FEEL: while it is shown, the other windows of the
					application take no mouse and keyboard input, their popups neither;
					a click on one of them brings it to the front. Of several, the one
					shown last has the input. */
	FloatingApp,	/*!< B_FLOATING_APP_WINDOW_FEEL: above the application's other
					windows (a palette) while the application is active; hidden while
					it is not, without IsHidden() changing (Haiku's app_server does
					so). */
	FloatingAll,	/*!< B_FLOATING_ALL_WINDOW_FEEL: above all windows, of all
					applications. */
	ModalSubset,	/*!< B_MODAL_SUBSET_WINDOW_FEEL: as ModalApp, but it takes the input
					only of the windows of its subset (AddToSubset()). */
	ModalAll,	/*!< B_MODAL_ALL_WINDOW_FEEL: as ModalApp, and above all windows
					(Haiku blocks all applications; here the others go on). */
	FloatingSubset	/*!< B_FLOATING_SUBSET_WINDOW_FEEL: floats while the front window
					of the application is one of its subset (AddToSubset()), hidden
					otherwise, IsHidden() unchanged. */
};


/*!	A look and a feel together (Haiku's window_type), for SetType(). */
enum class BWindowType : std::uint8_t {
	Titled,		/*!< B_TITLED_WINDOW: BWindowLook::Titled, BWindowFeel::Normal. */
	Document,	/*!< B_DOCUMENT_WINDOW: BWindowLook::Document, BWindowFeel::Normal. */
	Modal,		/*!< B_MODAL_WINDOW: BWindowLook::Modal, BWindowFeel::ModalApp. */
	Bordered,	/*!< B_BORDERED_WINDOW: BWindowLook::Bordered, BWindowFeel::Normal. */
	Untyped		/*!< B_UNTYPED_WINDOW: any other pair; SetType() leaves the
					window as it is. */
};


/*!	Window options (Haiku's B_NOT_RESIZABLE ...). */
enum class BWindowFlag : std::uint32_t {
	NotResizable = 1u << 0,		/*!< B_NOT_RESIZABLE */
	NotClosable = 1u << 1,		/*!< B_NOT_CLOSABLE: the close button does nothing. */
	QuitOnWindowClose = 1u << 2,	/*!< B_QUIT_ON_WINDOW_CLOSE: the application quits
									with it. */
	AutoUpdateSizeLimits = 1u << 3,	/*!< B_AUTO_UPDATE_SIZE_LIMITS: the size limits follow
									the root view's minimum and maximum size. */
	NotZoomable = 1u << 4,		/*!< B_NOT_ZOOMABLE: no zoom button in the frame
									NewGUI draws (BWindowFrames::Look); Zoom() still
									works. */
	NotMinimizable = 1u << 5	/*!< B_NOT_MINIMIZABLE: no minimize button in the
									frame NewGUI draws (BWindowFrames::Look), where
									its look has one; Minimize() still works. */
};
NGUI_FLAG_ENUM(BWindowFlag)

/*!	A set of BWindowFlag. */
using BWindowFlags = Flags<BWindowFlag>;


/*!	How BWindow::MoveOnScreen() brings a window onto the screen. */
enum class BMoveOnScreenFlag : std::uint32_t {
	DoNotResizeToFit = 1u << 0,	/*!< B_DO_NOT_RESIZE_TO_FIT: keeps the size, also if the
									window is larger than the screen. */
	MoveIfPartiallyOffscreen = 1u << 1
								/*!< B_MOVE_IF_PARTIALLY_OFFSCREEN: moves a window that is
									partly off the screen just as far as needed (else it
									is centered). */
};
NGUI_FLAG_ENUM(BMoveOnScreenFlag)

/*!	A set of BMoveOnScreenFlag. */
using BMoveOnScreenFlags = Flags<BMoveOnScreenFlag>;


/*!	What BWindow::SetWindowAlignment() counts in (Haiku's
	window_alignment). */
enum class BWindowAlignment : std::uint8_t {
	Byte,		/*!< B_BYTE_ALIGNMENT: bytes of the frame buffer. */
	Pixel		/*!< B_PIXEL_ALIGNMENT: pixels. */
};


/*!	A window alignment as BWindow::GetWindowAlignment() gives it: steps and
	offsets of the content area's left edge, width, top edge and height. */
struct BWindowAlignmentInfo {
			BWindowAlignment	mode = BWindowAlignment::Pixel;
									/*!< What the values count. */
			int32				h = 0;			/*!< Step of the left edge; 0 none. */
			int32				hOffset = 0;	/*!< Offset of the left edge. */
			int32				width = 0;		/*!< Step of the width; 0 none. */
			int32				widthOffset = 0;	/*!< Offset of the width. */
			int32				v = 0;			/*!< Step of the top edge; 0 none. */
			int32				vOffset = 0;	/*!< Offset of the top edge. */
			int32				height = 0;		/*!< Step of the height; 0 none. */
			int32				heightOffset = 0;	/*!< Offset of the height. */

			bool				operator==(const BWindowAlignmentInfo&) const = default;
									/*!< All the same. */
};


/*!	A window (module G9), as Haiku's BWindow: a looper with a window of the
	platform and a tree of views below its root view, which covers the
	content area. It distributes the platform's events to the views and
	draws them.

	Life: made on any thread before it runs, then handed to its thread with
	BLooper::Run() (CONVENTIONS.md 3.4); Show() makes it visible. Its
	platform window is created in the constructor if an application with a
	platform runs; without one the window still records and renders, for
	tests.

	Frames: an Invalidate() of a view, a change of the tree or of a frame
	asks for a frame. The window puts the views' DisplayLists together
	(specification 11.4), renders them with its backend into its window
	surface and hands the changed areas to the platform's presenter.

	Events, as in Haiku: mouse events go to the view under the mouse,
	unless a view asked for them with SetMouseEventMask() in MouseDown(),
	which then gets them until the buttons are up (controls track a click
	this way). Key events go to the focus view; Tab moves the focus through
	the views with BViewFlag::Navigable (a view's default KeyDown() does
	that, so views that use Tab themselves override it), Option+Tab through
	those with NavigableJump, Shift goes backwards. The close button asks
	QuitRequested().

	The application knows its windows: BApplication::QuitRequested() asks
	them, and windows left when the application ends are quit.
*/
class NGUI_EXPORT BWindow : public BLooper {
public:
								BWindow(gfx::Rect frame, std::string_view title,
									BWindowLook look = BWindowLook::Titled,
									BWindowFlags flags = {});
									/*!< A hidden window; \a frame is the content area on the
										desktop. */
								BWindow(gfx::Rect frame, std::string_view title,
									BWindowLook look, BWindowFeel feel, BWindowFlags flags = {});
									/*!< A hidden window with \a feel. */
								~BWindow() override;
									/*!< Destroys its views and closes its platform window. */

			std::expected<void, Error> UseBackend(std::unique_ptr<gfx::Backend> backend);
									/*!< The backend to render with, before the first frame;
										otherwise the one of BackendRegistry::Default() with
										the highest priority. The window adds the fonts of
										TextSystem::Default() to it (Backend::AddFont()). */

	// Views

			BView*				AddChild(std::unique_ptr<BView> child, BView* before = nullptr);
									/*!< Adds \a child to the root view. */
			std::unique_ptr<BView> RemoveChild(BView* child);
									/*!< Takes a child of the root view back. */
			std::int32_t		CountChildren() const;
									/*!< The children of the root view. */
			BView*				ChildAt(std::int32_t index) const;
									/*!< Child \a index of the root view. */
			BView*				FindView(std::string_view name) const;
									/*!< The first view called \a name. */
			BView*				FindView(gfx::Point where) const;
									/*!< The visible view deepest in the tree at \a where
										(content-area coordinates), the root view if no other;
										nullptr outside. */
			BView*				CurrentFocus() const;
									/*!< The view with the focus, nullptr if none. */
			BView*				LastMouseMovedView() const;
									/*!< The view the mouse was last over in the content
										area (the one that got MouseMoved()), nullptr if
										none or it was removed. On the window's thread. */
			BView*				RootView() const;
									/*!< The view that covers the content area. */

	// Look and default button (module W2)

			const ControlLook&	Look() const;
									/*!< The look of this cycle: taken at the start of each
										layout and drawing cycle (rule L10), the window's own
										(SetControlLook()) or LookRegistry::DefaultLook(), and
										kept until the next one. */
			std::expected<void, Error> SetControlLook(std::string_view id);
									/*!< Gives the window a look of its own that overrides the
										current one (18.5), e.g. for a live preview; an empty
										\a id goes back to the current one. Lays out and draws
										anew. NotFound or NotSupported as
										LookRegistry::Find() for the window's backend; the
										look is unchanged then. Call with the window locked. */
			BButton*			DefaultButton() const;
									/*!< The button Enter invokes, or nullptr; while the
										focus is in a popup, Enter goes to the focus. */
			void				SetDefaultButton(BButton* button);
									/*!< Makes \a button (a view of this window) the default
										button, the old one an ordinary one; nullptr for
										none. */

	// Layout (module G10)

			BLayout*			SetLayout(std::unique_ptr<BLayout> layout);
									/*!< The layout of the root view (BView::SetLayout()). */
			BLayout*			GetLayout() const;
									/*!< The root view's layout, or nullptr. */
			BLayoutItem*		AddChild(std::unique_ptr<BLayoutItem> child);
									/*!< Adds \a child to the root view's layout. */
			void				InvalidateLayout(bool descendants = false);
									/*!< BView::InvalidateLayout() of the root view. */
			void				Layout(bool force);
									/*!< Updates the size limits (AutoUpdateSizeLimits) and
										lays out the views. Done before each frame in which
										a layout was invalidated. */
			void				ResizeToPreferred();
									/*!< Resizes to the root view's preferred size within its
										minimum and maximum. */
			void				SetSizeLimits(float minWidth, float maxWidth,
									float minHeight, float maxHeight);
									/*!< Limits the size of the content area (ignored if a
										minimum is above its maximum; a negative minimum
										becomes 0, a maximum below it the minimum); resizes
										the window into the limits. */
			void				GetSizeLimits(float* minWidth, float* maxWidth,
									float* minHeight, float* maxHeight) const;
									/*!< The limits; each pointer may be nullptr. */
			void				UpdateSizeLimits();
									/*!< With AutoUpdateSizeLimits: the limits from the root
										view's minimum and maximum size. */

	// The window

			void				Show();
									/*!< Makes it visible; nested with Hide(), as in Haiku. */
			void				Hide();
									/*!< Hides it. */
			bool				IsHidden() const;
									/*!< Hidden. */
			gfx::Rect			Frame() const;
									/*!< The content area on the desktop. */
			gfx::Rect			DecoratorFrame() const;
									/*!< The window with its frame (border and tab) on the
										desktop: the one NewGUI draws (BWindowFrames::Look),
										else the window system's if it tells it; else, as
										Haiku without decorator settings, a border of 5
										(Bordered: 1, NoBorder: none) and no tab. */
			gfx::Rect			Bounds() const;
									/*!< The content area in its own coordinates. */
			void				MoveTo(gfx::Point where);
									/*!< Moves the content area's left top corner. */
			void				ResizeTo(float width, float height);
									/*!< Resizes the content area, within the size limits. */
			void				MoveBy(float dx, float dy);
									/*!< Moves the content area by \a dx, \a dy. */
			void				ResizeBy(float dw, float dh);
									/*!< Grows the content area by \a dw, \a dh, within the
										size limits. */
			void				CenterIn(const gfx::Rect& rect);
									/*!< Moves the content area into the middle of \a rect (on
										the desktop), on whole pixels; it keeps its size. */
			void				CenterOnScreen();
									/*!< CenterIn() the screen the window is on (its middle;
										else the first screen), without the system's panels
										(Haiku: the whole screen). Nothing without a
										platform. */
			void				MoveOnScreen(BMoveOnScreenFlags flags = {});
									/*!< Brings the window with its frame (DecoratorFrame())
										onto the screen it is on, without the system's
										panels, as Haiku's: first shrinks it to fit (unless
										DoNotResizeToFit); a window wholly off the screen,
										or partly without MoveIfPartiallyOffscreen, is
										centered (CenterOnScreen()), else moved just as far
										as needed. Nothing without a platform. */
			gfx::Point			ConvertToScreen(gfx::Point point) const;
									/*!< \a point of the content area on the desktop. */
			gfx::Rect			ConvertToScreen(const gfx::Rect& rect) const;
									/*!< \a rect of the content area on the desktop. */
			gfx::Point			ConvertFromScreen(gfx::Point point) const;
									/*!< \a point of the desktop in the content area. */
			gfx::Rect			ConvertFromScreen(const gfx::Rect& rect) const;
									/*!< \a rect of the desktop in the content area. */
			void				Zoom();
									/*!< Haiku's Zoom(): makes the window as large as the
										screen allows without the system's panels (Haiku:
										Deskbar), within the zoom and size limits and with
										its frame, or puts it back where it was if it has
										that size; through the hook Zoom(origin, width,
										height). The zoom button calls it. */
	virtual	void				Zoom(gfx::Point origin, float width, float height);
									/*!< The hook of Zoom(): moves the content area's left top
										corner to \a origin and resizes it. */
			void				SetZoomLimits(float maxWidth, float maxHeight);
									/*!< The largest content area Zoom() gives. */
			const std::string&	Title() const;
									/*!< The title. */
			void				SetTitle(std::string_view title);
									/*!< Changes the title. */
			BWindowFlags		Flags() const;
									/*!< Its flags. */
			bool				IsActive() const;
									/*!< It has the focus of the window system. */
			bool				IsFront() const;
									/*!< It is shown, not minimized, and in front of the
										application's other such windows (the one activated
										or shown last). Haiku asks the app_server for the
										front window of the whole screen; other programs'
										windows are not known here. */
	virtual	void				Minimize(bool minimize);
									/*!< Minimizes it, or with false brings it back, as
										Haiku's: not a modal or hidden window. Also the hook
										of kMinimize: called so when the user minimizes it
										or brings it back. */
			bool				IsMinimized() const;
									/*!< It is minimized. */
			std::expected<void, Error> SendBehind(const BMessenger& window);
									/*!< Puts it right behind \a window, another window of
										the application (Haiku takes a BWindow*), or with an
										invalid messenger behind all windows; IsFront()
										follows. InvalidArgument for itself or a messenger
										that is no window of the application;
										NotSupported where the window system does not let a
										program restack its windows (Wayland), the order then
										unchanged. */
			void				Activate(bool active = true);
									/*!< Brings it to the front with the focus (Haiku: false
										gives the focus away; NewGUI: does nothing). */
			void				SetLook(BWindowLook look);
									/*!< Changes how it looks while it is there, as Haiku's:
										the frame NewGUI draws (BWindowFrames::Look) or the
										window system's follows, the content keeps its
										place and size. A window made without a frame of
										NewGUI's gets the system's; the system's utility
										window of Floating comes only with the window as
										made (SDL). */
			BWindowLook			WindowLook() const;
									/*!< How it looks (Haiku's Look(); here Look() is the
										control look of its views). */
			void				SetType(BWindowType type);
									/*!< Its look and feel as \a type says (Haiku's
										SetType()); nothing for BWindowType::Untyped. */
			BWindowType			Type() const;
									/*!< The type of its look and feel, Untyped for a pair
										no type has. */
			void				SetFeel(BWindowFeel feel);
									/*!< How it behaves towards the other windows. */
			BWindowFeel			Feel() const;
									/*!< Its feel. */
			bool				IsModal() const;
									/*!< Its feel is modal (ModalApp, ModalSubset,
										ModalAll). */
			bool				IsFloating() const;
									/*!< Its feel is floating (FloatingApp, FloatingAll,
										FloatingSubset). */
			bool				IsOffscreenWindow() const;
									/*!< Always false: NewGUI has no windows that draw into
										a bitmap (Haiku: those of BBitmap's views). */
			std::expected<void, Error> AddToSubset(const BMessenger& window);
									/*!< Adds \a window, another window of the application
										with the normal feel, to its subset, as Haiku's
										(which takes a BWindow*): a ModalSubset window then
										takes its input, a FloatingSubset window floats
										above it. InvalidArgument for another feel of
										either, or a messenger that is no window. */
			std::expected<void, Error> RemoveFromSubset(const BMessenger& window);
									/*!< Takes \a window out of its subset; InvalidArgument
										if it is not in it. */

			gfx::DisplayListRef	DisplayList() const;
									/*!< The DisplayList of the last frame (for screenshots,
										specification 19.1); nullptr before the first. */
			std::uint64_t		FrameCount() const;
									/*!< Frames drawn so far. */
			void				UpdateIfNeeded();
									/*!< Draws a frame now if one is due, as Haiku's. */
			void				DisableUpdates();
									/*!< Draws no frames until EnableUpdates(), as Haiku's:
										the changes meanwhile (invalidations, layout) show
										together afterwards. Not counted: one
										EnableUpdates() ends any number of these. */
			void				EnableUpdates();
									/*!< Draws again, at once what changed meanwhile. */
			bool				NeedsUpdate() const;
									/*!< Whether a frame is due that has not been drawn yet
										(also one DisableUpdates() or a view transaction
										holds back). */
			void				BeginViewTransaction();
									/*!< Holds the frames back, like DisableUpdates(), until
										EndViewTransaction(), so that changes to several
										views show together (Haiku: they reach the
										app_server together). */
			void				EndViewTransaction();
									/*!< Ends it; a held back frame is drawn. */
			bool				InViewTransaction() const;
									/*!< Between the two. */
			void				Flush() const;
									/*!< Nothing: NewGUI talks to no app_server; each frame
										goes out when it is drawn. */
			void				Sync() const;
									/*!< Nothing, as Flush(). */
			std::expected<void, Error> SetDecoratorSettings(const BMessage& settings);
									/*!< Sets the float "tab location" (pixels from the left
										of the frame) of the frame NewGUI draws, as Haiku's
										decorators take it. NotSupported for a window in the
										window system's frame. */
			std::expected<void, Error> GetDecoratorSettings(BMessage* settings) const;
									/*!< The rect "tab frame" (on the desktop, as Haiku's),
										float "border width" and float "tab location" of the
										frame NewGUI draws, added to \a settings.
										NotSupported for a window in the window system's
										frame. */
			std::expected<void, Error> SetWindowAlignment(BWindowAlignment mode, int32 h,
									int32 hOffset = 0, int32 width = 0,
									int32 widthOffset = 0, int32 v = 0, int32 vOffset = 0,
									int32 height = 0, int32 heightOffset = 0);
									/*!< Keeps the alignment for GetWindowAlignment(); it
										does not move or size the window, as Haiku's
										app_server does not either. InvalidArgument for a
										negative step or an offset not below its step. */
			BWindowAlignmentInfo GetWindowAlignment() const;
									/*!< As set; no steps at first. */

			void				SetPulseRate(Clock::Time rate);
									/*!< The interval at which the views with
										BViewFlag::PulseNeeded get BView::Pulse(); 0 stops
										it. 500 ms by default, as Haiku's. The pulse runs
										only while such a view is in the window. */
			Clock::Time			PulseRate() const;
									/*!< The interval of the views' Pulse(). */

			std::future<std::expected<BBitmap, Error>> Snapshot(
									const BSnapshotOptions& options = {});
									/*!< The window rendered anew into a bitmap (B_RGBA32,
										specification 19.1, level a): its current views,
										after pending layout and drawing (S1), as its
										backend draws them in CPU raster at the same scale,
										bit for bit (S2); also hidden. From any thread while
										it lives (see the BMessenger form). */
	static	std::future<std::expected<BBitmap, Error>> Snapshot(const BMessenger& window,
									const BSnapshotOptions& options = {});
									/*!< Snapshot() of the window \a window; NotFound if it
										is gone. On that window's own thread the result is
										ready at once, also in its message filters. On the
										main thread of a running application the call waits
										for the window, doing the platform's work for the
										main thread meanwhile (the window may need it), and
										the result is ready then. From another window's
										thread, waiting for the future deadlocks if
										\a window waits for that one at the same time. */
			std::future<std::expected<BBitmap, Error>> CaptureFrame();
									/*!< The frame shown last, as it is (level b); NotFound
										before the first. From any thread while it lives. */
	static	std::future<std::expected<BBitmap, Error>> CaptureFrame(const BMessenger& window);
									/*!< CaptureFrame() of the window \a window; on its
										own thread and on the main thread at once, as
										Snapshot(). */
			std::future<std::expected<gfx::DisplayListRef, Error>> Record(
									const BSnapshotOptions& options = {});
									/*!< The window recorded anew as a DisplayList, for an
										export (gfx::ExportSvg(), gfx::ExportPdf(),
										printing; specification 19): its current views
										after pending layout and drawing (S1) on the panel
										background, over its bounds or \a options' area,
										which become the list's Bounds(); drawn for
										\a options' backend (the window's if empty) at its
										scale. From any thread while it lives. */
	static	std::future<std::expected<gfx::DisplayListRef, Error>> Record(
									const BMessenger& window,
									const BSnapshotOptions& options = {});
									/*!< Record() of the window \a window; NotFound if it
										is gone. On its own thread and on the main thread at
										once, as Snapshot(). */

	// Keyboard shortcuts

			void				AddShortcut(std::uint32_t key, BModifierFlags modifiers,
									std::unique_ptr<BMessage> message);
									/*!< Sends \a message to the window when \a key is typed
										with \a modifiers; Command is always needed, unless
										BModifier::NoCommand is given. Replaces a shortcut
										of the same keys. */
			void				AddShortcut(std::uint32_t key, BModifierFlags modifiers,
									std::unique_ptr<BMessage> message, BHandler* target);
									/*!< As above, to \a target; nullptr for the focus view
										(or the window without one). A shortcut for a view
										is removed when the view leaves the window. */
			void				RemoveShortcut(std::uint32_t key, BModifierFlags modifiers);
									/*!< Removes the shortcut; Command+Q too, which is not a
										real one. */
			bool				HasShortcut(std::uint32_t key, BModifierFlags modifiers) const;
									/*!< Whether there is such a shortcut. */

			void				SetKeyMenuBar(BMenuBar* bar);
									/*!< The menu bar Command+Escape opens (a menu bar
										sets itself when attached). */
			BMenuBar*			KeyMenuBar() const;
									/*!< The menu bar Command+Escape opens, or nullptr. */

	// Popups (NewGUI): menus and tooltips of the window

			BView*				OpenPopup(std::unique_ptr<BView> view);
									/*!< Shows \a view in a popup of the window, at its frame,
										which is on the screen: a surface without frame
										above the window that gets no keyboard focus; keys
										go to the window's focus, also in the popup, and
										Enter there not to the default button. It is
										drawn and gets its mouse events in the window's
										thread; moving or resizing \a view moves or
										resizes the popup. From the window's thread. */
			std::unique_ptr<BView> ClosePopup(BView* view);
									/*!< Closes the popup of \a view and gives the view back;
										nullptr if \a view has no popup, or if it is one of
										the window's own (an open menu, the tooltip, a drag
										image), which close with what opened them. */
			std::int32_t		CountPopups() const;
									/*!< The open popups. */
			BView*				PopupAt(std::int32_t index) const;
									/*!< The view of popup \a index, or nullptr. */

	// Hooks

	virtual	void				FrameMoved(gfx::Point newPosition);
									/*!< The window moved. */
	virtual	void				FrameResized(float newWidth, float newHeight);
									/*!< The content area changed its size. */
	virtual	void				WindowActivated(bool active);
									/*!< It became active or inactive; then the views'
										hooks are called. */
	virtual	void				ScreenChanged(gfx::Rect screenFrame, float scale);
									/*!< Its screen changed (kScreenChanged): it moved to
										another one, or the screen's size or scale changed;
										\a screenFrame on the desktop, \a scale device pixels
										per logical pixel (Haiku: a color space). Nothing by
										default. */
	virtual	void				MenusBeginning();
									/*!< Hook: a menu of the window is about to open. */
	virtual	void				MenusEnded();
									/*!< Hook: the menus of the window have closed. */
			void				Quit() override;
									/*!< As BLooper's, and ends the menus, the tooltip and a
										drag and closes the popups at once, while the window
										is whole: done callbacks and MenusEnded() may use the
										subclass. */
			void				DispatchMessage(BMessage* message, BHandler* handler) override;
									/*!< The platform's events to the views, then as
										BLooper's. */
			void				MessageReceived(BMessage* message) override;
									/*!< Answers its scripting properties "Active", "Frame",
										"Hidden" and "Title" (get and set); otherwise as
										BLooper's. */
			BHandler*			ResolveSpecifier(BMessage* message, std::int32_t index,
									const BMessage& specifier, std::uint32_t form,
									std::string_view property) override;
									/*!< Its properties; "View" leads to the root view, whose
										children are the top views (Haiku: the top view),
										without taking the specifier. */
			std::expected<void, Error> GetSupportedSuites(BMessage* data) override;
									/*!< "suite/vnd.Be-window" and BLooper's. */

	// Accessibility (toolkit scope 11.3, ngui/Accessibility.h)

	virtual	void				GetAccessibleInfo(AccessibleInfo* info) const;
									/*!< The window's: role Window (Dialog and Modal for
										BWindowFeel::ModalApp), its title as name. */
			void				Announce(std::string_view text,
									AccessibleLive live = AccessibleLive::Polite);
									/*!< Has assistive technology announce \a text ("Saved",
										"3 results"): a node of its own below the window,
										new for each announcement, so that the same text
										is announced again; empty \a text takes the last
										one away. On the window's thread; other threads
										send kAnnounce to its messenger. */
			AccessibleTree		GetAccessibleTree() const;
									/*!< The accessibility tree of the window, on its
										thread: the window, then its shown views whose role
										is not None, each under the nearest such parent,
										with its bounds in window coordinates. The focus
										is the focus view or the nearest exposed view it is
										in, Focused while the window is active.
										kAccessibleAction does an action of a node. */

private:
	friend class BApplication;
	friend class BView;

			class PopupSurface;
			struct Shortcut;
	friend class MenuTracker;
	friend class BMenu;
	friend class BMenuItem;
	friend class BMenuBar;
	friend class BAlert;
	friend class BPopUpMenu;
	friend class BTextView;
	friend class BFilePanel;
	friend class BPrintJob;
	friend class BToolTipManager;
	friend class ToolTipPopup;
	friend struct WindowAccess;

			void				_AddDirty(const gfx::Rect& rect);
			void				_AddDirty(const BView* root, const gfx::Rect& rect);
			gfx::Point			_SurfaceOrigin(const BView* root) const;
			void				_RootFrameChanged(BView* root);
			PopupSurface*		_PopupOf(const BView* root) const;
			bool				_InPopup(const BView* view) const;
			BView*				_ViewWithToken(std::int32_t token) const;
			void				_AccessibleAction(BMessage* message);
			void				_UpdateAccessibility();
			void				_PopupEvent(PopupSurface* popup, BMessage* message);
			void				_WheelToMenus(const BMessage* message);
			BView*				_OpenPopup(std::unique_ptr<BView> view, bool tooltip);
			std::unique_ptr<BView> _ClosePopup(BView* view);
			void				_ClosePopups();
			void				_MouseMovedForToolTip(gfx::Point screen);
			void				_MouseIdleCheck();
			void				_CheckToolTipOwner(const BView* under);
			void				_UpdateCursor(const BView* under);
			void				_DropEvent(BMessage* message);
			void				_DragMoved(gfx::Point where, const BMessage& drag);
			void				_StartDrag(const BMessage& message,
									std::unique_ptr<BBitmap> image, gfx::Point offset,
									BMessenger replyTo);
			void				_DragTo(gfx::Point screen, bool drop);
			void				_EndDrag();
			void				_DragTrack(BMessage* track);
			void				_PublishPlace(bool toFront);
			void				_ViewCursorChanged(const BView* view);
			void				_UpdatePopup(PopupSurface& popup,
									const gfx::Caps& caps, const TextSystem& text);
			void				_AddFonts(const TextSystem& text);
			std::expected<BBitmap, Error> _Snapshot(const BSnapshotOptions& options,
									BView* view);
			std::expected<BBitmap, Error> _CaptureFrame();
			std::expected<gfx::DisplayListRef, Error> _Record(
									const BSnapshotOptions& options, BView* view,
									const gfx::Caps& caps, float scale, bool background);
			std::expected<gfx::DisplayListRef, Error> _RecordForExport(
									const BSnapshotOptions& options, BView* view);
			std::expected<gfx::DisplayListRef, Error> _RecordForPrint(
									const BSnapshotOptions& options, BView* view);
			void				_ScheduleUpdate();
			void				_UpdateSystemMenuBar();
			BMenuItem*			_SystemMenuItem(std::uint64_t id) const;
	static	BWindow*			_DispatchingWindow();
			void				_SetTextInputArea(gfx::Rect rect, int32 cursor);
			void				_ClearComposition();
			void				_DisposeLater(std::unique_ptr<BView> view);
			gfx::Rect			_PlatformFrame(gfx::Rect content) const;
			gfx::Point			_ContentOffset() const;
			void				_ToContent(BMessage* message) const;
			bool				_FrameMouse(BMessage* message);
			void				_FrameChanged();
			gfx::DisplayListRef	_WithFrame(const gfx::DisplayListRef& content,
									const DrawEnvironment& environment);
			bool				_HandleKeyDown(BMessage* event);
			void				_AddShortcut(std::uint32_t* key, BModifierFlags* modifiers,
									BMenuItem* item);
			Shortcut*			_FindShortcut(std::uint32_t key, BModifierFlags modifiers) const;
			void				_ViewDetached(BView* view);
			void				_SetFocus(BView* view);
			void				_SetMouseCapture(BView* view);
			void				_Update();
			void				_MouseEvent(BMessage* message, BView* root);
			void				_KeyEvent(BMessage* message);
			void				_KeyboardNavigation();
			BView*				_FindNextNavigable(BView* focus, BViewFlags flags) const;
			BView*				_FindPreviousNavigable(BView* focus, BViewFlags flags) const;
			BView*				_LastViewChild(BView* parent) const;

	static	std::vector<BMessenger> _Windows();
			void				_UpdateModal();
			bool				_BlockedByModal(BMessenger* modal) const;
			void				_Resized(float width, float height, float scale);
			void				_LayoutInvalidated();
			void				_TakeLook();
			std::shared_ptr<const ControlLook> _FrameLook() const;
			std::optional<gfx::Rect> _ScreenArea() const;
			void				_NeedPulse();
			void				_ApplyFeel();
			bool				_FrontInSubset() const;
			void				_TellFloatingSubsets() const;
			void				_SetEventMask(BView* view, BEventMaskFlags mask);
			void				_SetKeyCapture(BView* view);
			void				_BeginRectTracking(gfx::Rect rect, BRectTracking style);
			void				_EndRectTracking();
			void				_TrackRect(gfx::Point screen);
			gfx::DisplayListRef	_WithTracking(gfx::DisplayListRef content) const;
			void				_ToListeners(const std::vector<BView*>& listeners,
									const BView* skip, const std::function<void(BView&)>& send);
			bool				_Pulse(BView* view);
			const Palette&		_FramePalette() const;
			void				_LookChanged();

			std::string			fTitle;
			std::uint64_t		fSerial = 0;
									// its place in the order the windows were made
			BWindowFlags		fFlags;
			BWindowFeel			fFeel = BWindowFeel::Normal;
			std::unique_ptr<BView> fRoot;
			std::unique_ptr<platform::PlatformWindow> fPlatformWindow;
			std::vector<platform::SystemMenuItem> fSystemMenus;
									// passed on last (module P3)
			std::unique_ptr<gfx::Backend> fBackend;
			gfx::SurfaceRef		fSurface;
			const TextSystem*	fFontsOf = nullptr;
			std::size_t			fFontsAdded = 0;
									// The text system whose fonts fBackend has.
			gfx::Rect			fFrame;
			float				fScale = 1;
			std::vector<gfx::Rect> fDirty;
			gfx::DisplayListRef	fLastFrame;
			std::optional<AccessibleTree> fAccessibleTree;
			std::string			fAnnouncement;
			AccessibleLive		fAnnouncementLive = AccessibleLive::Polite;
			std::uint32_t		fAnnouncements = 0;
									// the last announcement and how many there were
									// what the platform has, while it listens
			std::uint64_t		fFrameCount = 0;
			BView*				fFocus = nullptr;
			BView*				fMouseView = nullptr;
			BView*				fCapture = nullptr;
			std::uint32_t		fButtons = 0;
			// SetEventMask(): the views that get every mouse or key event;
			// SetMouseEventMask(Keyboard): the one that gets the keys until
			// the buttons are up
			std::vector<BView*>	fPointerListeners;
			std::vector<BView*>	fKeyListeners;
			BView*				fKeyCapture = nullptr;
			// BeginRectTracking(): the rectangle over the content
			struct RectTracking {
				gfx::Rect		rect;
				BRectTracking	style;
			};
			std::optional<RectTracking> fRectTracking;
			int					fHideLevel = 1;
			bool				fUpdatePending = false;
			bool				fMinimized = false;
			bool				fHiddenByFeel = false;
									// FloatingApp while the application is inactive
			bool				fOnTop = false;
			std::vector<BMessenger> fSubset;
									// AddToSubset(): the windows a subset feel is for
			BWindowLook			fWindowLook = BWindowLook::Titled;
			bool				fLookFrames = false;
									// made for NewGUI's frames (transparent): SetLook()
									// may add and remove them
			bool				fUpdatesDisabled = false;
									// DisableUpdates(); a frame waits meanwhile
			bool				fUpdateDeferred = false;
			Clock::Time			fPulseRate = std::chrono::milliseconds(500);
			std::unique_ptr<BMessageRunner> fPulseRunner;
			std::shared_ptr<const ControlLook> fLook;
			Palette				fPalette;
									// the application's colors for this frame
			std::shared_ptr<const ControlLook> fOwnLook;
									// SetControlLook(), or nullptr for the current one.
			BButton*			fDefaultButton = nullptr;
			gfx::Size			fMinSize = {0, 0};
			gfx::Size			fMaxSize = {kSizeUnlimited, kSizeUnlimited};
			bool				fActive = false;
			std::vector<std::unique_ptr<PopupSurface>> fPopups;
			MenuTracking*		fMenuTracking = nullptr;
									// the menu tracking that gets the events, while it runs
			std::vector<std::unique_ptr<Shortcut>> fShortcuts;
			BMenuBar*			fKeyMenuBar = nullptr;
			bool				fNoQuitShortcut = false;
			std::optional<gfx::Point> fLastMouse;
									// on the screen, from the last mouse event
			std::vector<std::unique_ptr<BView>> fDisposals;
									// destroyed after the message being dispatched
			const BView*		fCursorView = nullptr;
			std::optional<std::uint8_t> fFrameCursor;
									// NewGUI (18.9): a resize cursor (a BCursorID) over
									// the part of NewGUI's frame that resizes, before
									// the cursor of the view under the mouse
			std::vector<std::string> fDropPaths;
			std::string			fDropText;
			bool				fDropTextSeen = false;
			BMessage			fDropData;
									// MIME data of a drop from another application
			BView*				fDragView = nullptr;
			std::uint64_t		fViewsDetached = 0;
									// counts _ViewDetached(): a hook removed views
									// the view a drag is over (from outside or from a
									// window of the application)
			struct Drag;
			std::unique_ptr<Drag> fDrag;
									// a drag started in this window (DragMessage())
			std::optional<BMessage> fDragOver;
									// the message dragged over this window, for the
									// exit of its view
									// the view under the mouse whose cursor shows
			std::unique_ptr<ToolTipPopup> fToolTip;
									// the tooltip shown, once one was
			std::unique_ptr<BMessageRunner> fIdleRunner;
			Clock::Time			fLastMove{0};
			bool				fIdlePending = false;
			bool				fInViewTransaction = false;
			BWindowAlignmentInfo fAlignment;
			bool				fPrinting = false;
									// views are drawn for BPrintJob (BView::IsPrinting())
									// the mouse moved and has not rested yet
			bool				fMainUpdateWanted = true;
									// The content area needs a frame (not only popups).
			std::shared_ptr<const ControlLook> fDecoratorLook;
									// the look that made fDecorator, kept while it lives:
									// its code may be a plugin's (declared before it, so
									// that it goes after it)
			std::unique_ptr<WindowDecorator> fDecorator;
									// the frame NewGUI draws (BWindowFrames::Look),
									// nullptr for the window system's
			struct FrameTracking;
			std::unique_ptr<FrameTracking> fFrameTracking;
									// the mouse pressed on the frame
			bool				fFrameDirty = false;
									// the frame needs drawing
			std::optional<gfx::Rect> fPreviousFrame;
									// where Zoom() found the window
			gfx::Size			fMaxZoom = {kSizeUnlimited, kSizeUnlimited};
};


} // namespace ngui
