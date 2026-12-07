/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// The frame NewGUI draws around a window (specification 18.9): what a look
// supplies with ControlLook::CreateWindowDecorator(), and what BWindow asks
// of it.


#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/ControlLook.hpp>
#include <libngui/Export.hpp>
#include <libngui/TextSystem.hpp>
#include <libngui/Window.hpp>
#include <libngui/gfx/Point.hpp>
#include <libngui/gfx/RRect.hpp>
#include <libngui/gfx/Rect.hpp>
#include <libngui/gfx/Size.hpp>


namespace ngui {


/*!	The frame of a window that NewGUI draws instead of the window system
	(BWindowFrames::Look, specification 18.9, ADR-106): its title bar,
	buttons and borders.

	A look supplies it with ControlLook::CreateWindowDecorator(). The window
	tells it its state - window look, flags, title, focus, content size, the
	button pressed and the part under the mouse - through the setters of this
	class, which keep the state and call StateChanged(); the decorator lays
	itself out there. The window then asks it for its geometry and has it
	draw itself.

	Coordinates are the window's content coordinates: the content is
	{0, 0, width, height}, the frame lies around it at negative coordinates
	and beyond the size. Rectangles are half-open (specification 4.1).

	A decorator draws only through the DrawContext it is given (rule L1).
	It belongs to the window's thread: the window calls it from there only.
	It must not outlive the look that made it, whose code it may be
	(a plugin's, 18.6); the window keeps that look while it has the
	decorator.
*/
class NGUI_EXPORT WindowDecorator {
public:
	/*!	The parts of the frame (Haiku's Decorator::Region). */
	enum class Region : std::uint8_t {
		None,				/*!< Not the frame: the content, or beside the title bar. */
		TitleBar,			/*!< The title bar, Haiku's tab: it moves the window. */
		CloseButton,		/*!< Closes the window. */
		ZoomButton,			/*!< Zooms the window (BWindow::Zoom()). */
		MinimizeButton,		/*!< Minimizes the window (BWindow::Minimize()). */
		LeftBorder,			/*!< The left border. */
		RightBorder,		/*!< The right border. */
		TopBorder,			/*!< The top border. */
		BottomBorder,		/*!< The bottom border. */
		LeftTopCorner,		/*!< The left top corner. */
		LeftBottomCorner,	/*!< The left bottom corner. */
		RightTopCorner,		/*!< The right top corner. */
		RightBottomCorner	/*!< The right bottom corner, which resizes the window. */
	};

	/*!	NewGUI (18.9): a part of the frame where the primary mouse button
		resizes the window, with the border or corner it moves. */
	struct ResizeArea {
			gfx::Rect			rect;	/*!< Where, in content coordinates. */
			Region				region;	/*!< A border or corner (LeftBorder ...). */
	};

	/*!	What changed, for StateChanged(). */
	enum class Change : std::uint8_t {
		WindowLook,		/*!< SetWindowLook() */
		Flags,			/*!< SetFlags() */
		Title,			/*!< SetTitle() */
		Focus,			/*!< SetFocus() */
		ContentSize,	/*!< SetContentSize() */
		Pressed,		/*!< SetPressed() */
		Hover			/*!< SetHover() */
	};

	explicit					WindowDecorator(const TextSystem& text);
									/*!< A frame for a titled window, closable, zoomable,
										minimizable and resizable, without title or focus,
										around an empty content; it measures with \a text,
										which must outlive it. */
	virtual						~WindowDecorator();

								WindowDecorator(const WindowDecorator&) = delete;
									/*!< Not copyable. */
			WindowDecorator&	operator=(const WindowDecorator&) = delete;
									/*!< Not copyable. */

	// The window's state, set by the window. Each setter that changes it
	// calls StateChanged().

			void				SetWindowLook(BWindowLook look);
									/*!< The window's look: titled, bordered, without
										border, document, modal or floating. */
			BWindowLook			WindowLook() const;
									/*!< As set; BWindowLook::Titled at first. */
			void				SetFlags(BWindowFlags flags);
									/*!< The window's flags: those that take buttons or
										the resizing away (BWindowFlag::NotClosable,
										NotZoomable, NotMinimizable, NotResizable). */
			BWindowFlags		WindowFlags() const;
									/*!< As set; none at first. */
			bool				IsClosable() const;
									/*!< Without BWindowFlag::NotClosable. */
			bool				IsZoomable() const;
									/*!< Without BWindowFlag::NotZoomable. */
			bool				IsMinimizable() const;
									/*!< Without BWindowFlag::NotMinimizable. */
			bool				IsResizable() const;
									/*!< Without BWindowFlag::NotResizable. */
			void				SetTitle(std::string_view title);
									/*!< The window's title. */
			const std::string&	Title() const;
									/*!< As set; empty at first. */
			void				SetFocus(bool focused);
									/*!< Whether the window is the active one. */
			bool				IsFocus() const;
									/*!< As set; false at first. */
			void				SetContentSize(gfx::Size size);
									/*!< The content's size; a negative width or height
										counts as 0. */
			gfx::Size			ContentSize() const;
									/*!< As set; {0, 0} at first. */
			void				SetPressed(Region button, bool pressed);
									/*!< Whether the mouse holds \a button down (a
										release on it counts as a click). */
			bool				IsPressed(Region button) const;
									/*!< Whether \a button is held down. */
			void				SetHover(Region region);
									/*!< The part of the frame under the mouse,
										Region::None if the mouse is elsewhere. */
			Region				Hover() const;
									/*!< As set; Region::None at first. */

	// The frame, as the decorator lays it out

	virtual	gfx::Rect			Bounds() const = 0;
									/*!< The frame and the content together. The window
										is as large as this; its left top corner is where
										the content's (0, 0) lies in the window, negated. */
	virtual	std::vector<gfx::Rect> Footprint() const = 0;
									/*!< The areas the frame covers; beside them the window
										is transparent and lets the mouse through, where the
										window system can (Haiku's footprint). */
	virtual	gfx::Rect			ContentCutout() const;
									/*!< The part of the content the frame covers, which
										the content does not draw (a document window's
										resize knob); empty by default. */
	virtual	gfx::RRect			ContentShape() const;
									/*!< NewGUI (18.16): the rounded rectangle the content is
										cut to, in content coordinates (a frame with round
										corners); an empty rectangle by default: the content
										as it is. */
	virtual	Region				RegionAt(gfx::Point where) const = 0;
									/*!< The part of the frame at \a where. */
	virtual	gfx::Rect			ButtonRect(Region button) const = 0;
									/*!< Where \a button is (CloseButton, ZoomButton,
										MinimizeButton); empty if the frame has none. */
	virtual	gfx::Rect			TitleBarRect() const = 0;
									/*!< Where the title bar is; empty without one. */
	virtual	gfx::Rect			ResizeRect() const;
									/*!< Where the frame resizes the window at its right
										bottom corner; empty if it does not (the default). */
	virtual	std::vector<ResizeArea> ResizeAreas() const;
									/*!< NewGUI (18.9, interface version 16): where else
										the primary button resizes the window, by a border
										or corner, as macOS's windows do at every edge.
										None by default: Haiku moves a window by its
										borders and resizes it there with the secondary
										button. The areas belong to the Footprint(), so
										that the window gets the mouse there. */

	virtual	void				Draw(DrawContext& context) = 0;
									/*!< Draws the whole frame, in content coordinates. */

	// The title bar along the top, as Haiku's tab slides (optional)

	virtual	bool				SetTabLocation(float offset);
									/*!< Slides the title bar \a offset pixels from the
										frame's left; true if it moved. The default does
										not slide and gives false. The frames of the
										ported looks keep the bar within the frame and
										ignore NaN. */
	virtual	float				TabOffset() const;
									/*!< Pixels from the frame's left; 0 by default. */

protected:
	virtual	void				StateChanged(Change change) = 0;
									/*!< The window's state changed as \a change says: the
										decorator lays itself out anew. */

			const TextSystem&	Text() const;
									/*!< The text system to measure the title with. */

private:
			const TextSystem&	fText;
			BWindowLook			fWindowLook = BWindowLook::Titled;
			BWindowFlags		fFlags;
			std::string			fTitle;
			bool				fFocus = false;
			gfx::Size			fContentSize{0, 0};
			Region				fPressed = Region::None;
			Region				fHover = Region::None;
};


} // namespace ngui
