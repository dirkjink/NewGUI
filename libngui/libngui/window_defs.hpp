/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The looks, feels, types and flags of windows.

#include <libngui/flags.hpp>

#include <cstdint>

namespace ngui {

/// How a window looks (Haiku's window_look, as far as the platform can show
/// it).
enum class WindowLook : std::uint8_t {
  titled,     ///< B_TITLED_WINDOW_LOOK
  bordered,   ///< B_BORDERED_WINDOW_LOOK: a frame without a title bar.
  no_border,  ///< B_NO_BORDER_WINDOW_LOOK
  /// B_DOCUMENT_WINDOW_LOOK: titled, with the resize knob in the content's
  /// corner (where scroll bars meet).
  document,
  /// B_MODAL_WINDOW_LOOK: the border of a titled window without a title bar,
  /// for dialogs.
  modal,
  /// B_FLOATING_WINDOW_LOOK: a thinner border and a smaller title bar, for
  /// palettes; with the window system's frame its utility window
  /// (SDL_WINDOW_UTILITY: not in the task bar).
  floating
};

/// How a window behaves towards the other windows (Haiku's window_feel).
enum class WindowFeel : std::uint8_t {
  normal,  ///< B_NORMAL_WINDOW_FEEL
  /// B_MODAL_APP_WINDOW_FEEL: while it is shown, the other windows of the
  /// application take no mouse and keyboard input, their popups neither; a
  /// click on one of them brings it to the front. Of several, the one shown
  /// last has the input.
  modal_app,
  /// B_FLOATING_APP_WINDOW_FEEL: above the application's other windows (a
  /// palette) while the application is active; hidden while it is not, without
  /// is_hidden() changing (Haiku's app_server does so).
  floating_app,
  /// B_FLOATING_ALL_WINDOW_FEEL: above all windows, of all applications.
  floating_all,
  /// B_MODAL_SUBSET_WINDOW_FEEL: as modal_app, but it takes the input only of
  /// the windows of its subset (add_to_subset()).
  modal_subset,
  /// B_MODAL_ALL_WINDOW_FEEL: as modal_app, and above all windows (Haiku blocks
  /// all applications; here the others go on).
  modal_all,
  /// B_FLOATING_SUBSET_WINDOW_FEEL: floats while the front window of the
  /// application is one of its subset (add_to_subset()), hidden otherwise,
  /// is_hidden() unchanged.
  floating_subset
};

/// A look and a feel together (Haiku's window_type), for set_type().
enum class WindowType : std::uint8_t {
  titled,  ///< B_TITLED_WINDOW: WindowLook::titled, WindowFeel::normal.
  /// B_DOCUMENT_WINDOW: WindowLook::document, WindowFeel::normal.
  document,
  modal,  ///< B_MODAL_WINDOW: WindowLook::modal, WindowFeel::modal_app.
  /// B_BORDERED_WINDOW: WindowLook::bordered, WindowFeel::normal.
  bordered,
  /// B_UNTYPED_WINDOW: any other pair; set_type() leaves the window as it is.
  untyped
};

/// Window options (Haiku's B_NOT_RESIZABLE ...).
enum class WindowFlag : std::uint32_t {
  not_resizable = 1U << 0,  ///< B_NOT_RESIZABLE
  /// B_NOT_CLOSABLE: the user cannot close the window. The frame NewGUI draws
  /// (WindowFrames::look) has no close button, the window has no Command+W, and
  /// it ignores the user's close request, a msg_quit_requested with
  /// user_close_field: the close event of the window system (the close button
  /// of its frame) and the close button of NewGUI's frame. A msg_quit_requested
  /// the program sends (a control, a menu item, a shortcut,
  /// Looper::post_message()) still closes it, whatever else it carries.
  not_closable = 1U << 1,
  /// B_QUIT_ON_WINDOW_CLOSE: the application quits with it.
  quit_on_window_close = 1U << 2,
  /// B_AUTO_UPDATE_SIZE_LIMITS: the size limits follow the root view's minimum
  /// and maximum size.
  auto_update_size_limits = 1U << 3,
  /// B_NOT_ZOOMABLE: no zoom button in the frame NewGUI draws
  /// (WindowFrames::look); zoom() still works.
  not_zoomable = 1U << 4,
  /// B_NOT_MINIMIZABLE: no minimize button in the frame NewGUI draws
  /// (WindowFrames::look), where its look has one; minimize() still works.
  not_minimizable = 1U << 5
};
LIBNGUI_FLAG_ENUM(WindowFlag)

/// A set of WindowFlag.
using WindowFlags = Flags<WindowFlag>;

}  // namespace ngui
