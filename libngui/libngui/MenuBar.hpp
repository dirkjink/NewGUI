/*
 * Copyright 2003-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <memory>
#include <vector>
#include <string_view>

#include <libngui/ControlLook.hpp>
#include <libngui/Export.hpp>
#include <libngui/Menu.hpp>


namespace ngui {


class MenuTracker;


/*!	Which border a menu bar has (Haiku's menu_bar_border); kept for ported
	code, it does not change the drawing (as in Haiku). */
enum class BMenuBarBorder : std::uint8_t {
	Frame,		/*!< B_BORDER_FRAME */
	Contents,	/*!< B_BORDER_CONTENTS */
	EachItem	/*!< B_BORDER_EACH_ITEM */
};


/*!	The menus of a window in a row (Haiku's BMenuBar). Pressing an item
	opens its menu in a popup of the window; the menus follow the mouse:
	release on an item to choose it, or click and release on the bar to keep
	the menus open and click again (sticky mode). A click outside, Escape or
	the window becoming inactive closes them.

	Keyboard: Command+Escape opens the first menu of the window's key menu
	bar (the last one attached, see BWindow::SetKeyMenuBar()). The arrow
	keys move through the items and menus, Enter or Space chooses, a
	trigger chooses its item if triggers are enabled. In sticky mode the
	bar takes the focus and gives it back when the menus close. The
	shortcuts of the items work while the menus are closed (see
	BWindow::AddShortcut()).

	On a platform with a menu bar of the system (macOS, module P3) the
	window's key menu bar is shown there while the window is in front, and
	hides in the window; SetUsesSystemMenuBar(false) keeps it in the
	window.

	A bar in a row that is too narrow for its items shows an item "»" at
	the right end instead of those that do not fit; it opens a menu of
	them, with their submenus (NewGUI; Haiku cut them off). The bar's items
	stay as they are (CountItems(), ItemAt()); while an item is in that
	menu, its submenu's Superitem() is the item standing in for it there.
	That menu is the bar's own: read it, but change the bar's items instead
	(see OverflowItem()). Removing an item of the bar while that menu is in
	use closes the open menus first; MenusEnded() may then change or destroy
	the bar, and RemoveItem() gives back nullptr if the item is gone. In a
	layout the bar may be as narrow as its first item and "»".

	Differences to Haiku: tracking runs on the window's thread, driven by
	events (Haiku: a thread of its own that polls the mouse); the window
	hands it all mouse events and the keys while it runs. Enter, Space and
	triggers open an item's submenu instead of closing the menus.
*/
class NGUI_EXPORT BMenuBar : public BMenu {
public:
								BMenuBar(gfx::Rect frame, std::string_view name,
									BResizingMode resizingMode = {
										BHorizontalFollow::LeftRight, BVerticalFollow::Top},
									BMenuLayout layout = BMenuLayout::InRow,
									bool resizeToFit = true);
									/*!< A menu bar at \a frame. */
								BMenuBar(std::string_view name,
									BMenuLayout layout = BMenuLayout::InRow,
									BViewFlags flags = {});
									/*!< A menu bar for a layout. */
								~BMenuBar() override;
									/*!< Closes its menus and destroys it. */

			void				AttachedToWindow() override;
									/*!< Becomes the window's key menu bar. */
			void				DetachedFromWindow() override;
									/*!< Closes its menus; is no longer the key menu bar.
										The window's MenusEnded() then comes with the next
										message (it may remove the bar, which is being
										detached). */
			void				Draw(DrawContext& context) override;
									/*!< Border, background and items. */
			void				MouseDown(gfx::Point where) override;
									/*!< Starts tracking the menus. */

			void				FrameResized(float width, float height) override;
									/*!< Lays the items out anew (which fit). */
			gfx::Size			MinSize() override;
									/*!< NewGUI: a row as narrow as its first item and
										"»". */
			gfx::Size			MaxSize() override;
									/*!< Unlimited width. */

	virtual	void				SetBorder(BMenuBarBorder border);
									/*!< Kept for ported code. */
			BMenuBarBorder		Border() const;
									/*!< Kept for ported code. */
			void				SetBorders(BorderFlags borders);
									/*!< The sides of the bar's background frame. */
			BorderFlags			Borders() const;
									/*!< The sides of the bar's background frame. */

			bool				IsTracking() const;
									/*!< Whether its menus are open. */
			BMenuItem*			OverflowItem() const;
									/*!< NewGUI: the item "»" while not all items fit, its
										submenu holding the others; nullptr while all fit.
										Read-only: the bar fills the submenu with stand-ins
										for its items, lends them their submenus and takes
										them back; adding, removing or moving its items is
										not supported. */

			void				SetUsesSystemMenuBar(bool uses);
									/*!< Whether, as the key menu bar, it goes into the
										system's menu bar where there is one (macOS) and
										hides in the window; true by default. */
			bool				UsesSystemMenuBar() const;
									/*!< Whether it goes into the system's menu bar. */

	// Accessibility

			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role MenuBar; its items as BMenu's. */
			std::expected<void, Error> PerformAccessibleItemAction(int32 index,
									AccessibleAction action, const BMessage& data) override;
									/*!< Click opens the item's menu, as the keyboard does; while
										its menus are open, as BMenu's. */


private:
	friend class BMenu;
	friend class MenuTracker;
	friend class BWindow;
	friend class BMenuField;

			void				_InitData();
			int32				_VisibleCount() const;
			bool				_HasOverflow() const;
			void				_UpdateOverflow();
			void				_RestoreOverflow();
			bool				_RestoreOverflowForChange();
			void				_SyncOverflow();
			void				StartMenuBar(int32 menuIndex, bool sticky = true,
									bool showMenu = false, gfx::Rect* specialRect = nullptr);

			BMenuBarBorder		fBorder = BMenuBarBorder::Frame;
			BorderFlags			fBorders = kAllBorders;
			std::unique_ptr<MenuTracker> fTracker;
			bool				fUsesSystemMenuBar = true;
			bool				fHiddenForSystemMenuBar = false;
									// hidden by the window for the system's menu bar
			std::unique_ptr<BMenuItem> fOverflowItem;
									// "»", made the first time items do not fit
			int32				fFirstHidden = -1;
									// the first item in the overflow menu, -1 for none
			std::vector<BMenuItem*> fProxied;
									// the items in the overflow menu, in order
};


} // namespace ngui
