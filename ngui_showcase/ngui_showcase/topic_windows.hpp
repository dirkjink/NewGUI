/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The windows of the topics, one source file each; make_topic_window()
// chooses among them.

#include <ngui_showcase/showcase_window.hpp>

#include <libngui/gfx/rect.hpp>

#include <memory>

namespace ngui_showcase_app {

/// What NewGUI is; a button per topic; the current look and colors. Closing
/// it quits the showcase.
std::unique_ptr<ShowcaseWindow> make_overview_window(ngui::gfx::Rect frame);

/// Buttons, check boxes, switches, radio buttons, a slider with a status bar,
/// spinners, a menu field and an option pop-up; a switch disables them all.
std::unique_ptr<ShowcaseWindow> make_controls_window(ngui::gfx::Rect frame);

/// Text fields, a password field, a stylable text view with the menu "Edit"
/// for the clipboard, and numbers and dates in the user's formats.
std::unique_ptr<ShowcaseWindow> make_text_window(ngui::gfx::Rect frame);

/// A list whose items are dragged to another place, an outline list and a
/// column list view to sort, with items to add and remove.
std::unique_ptr<ShowcaseWindow> make_lists_window(ngui::gfx::Rect frame);

/// A tab view with a page each for groups, grids, split views and cards.
std::unique_ptr<ShowcaseWindow> make_layout_window(ngui::gfx::Rect frame);

/// The registered looks, a look for this window only, a look plugin loaded
/// from a file, light and dark, the accent color and the palette.
std::unique_ptr<ShowcaseWindow> make_looks_window(ngui::gfx::Rect frame);

/// Messages posted to this window, pings to every window with their replies,
/// a synchronous question to the application, a message runner, an alert
/// that answers with a message and a notification.
std::unique_ptr<ShowcaseWindow> make_messaging_window(ngui::gfx::Rect frame);

/// A view that draws itself with the canvas: shapes, gradients, paths, arcs,
/// lines and icons; clicks put marks on it.
std::unique_ptr<ShowcaseWindow> make_drawing_window(ngui::gfx::Rect frame);
/// Sources to drag (a color that stays in the application, a text and a file
/// that other applications take) and a place that shows what is dropped on
/// it, from this application or another, and answers the drag.
std::unique_ptr<ShowcaseWindow> make_drag_drop_window(ngui::gfx::Rect frame);

}  // namespace ngui_showcase_app
