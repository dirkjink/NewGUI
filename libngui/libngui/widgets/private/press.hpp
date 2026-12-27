// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// What the controls that are pressed and released share: the check box, the
// radio button, the switch and the buttons; and how those that are not a button
// follow the mouse over them, as the slider does.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/control.hpp>

namespace ngui::widgets::details {

// Whether a press of \a control holds with the mouse at \a where, in its
// coordinates: released there it is a click. Not outside, and not on a
// control that was disabled during the press.
inline bool press_holds(const Control& control, gfx::Point where) {
  return control.is_enabled() && control.bounds().contains(where);
}

// The mouse of a press of \a control moved to \a where: \a pressed, which the
// control draws, says whether the press holds there.
inline void follow_press(Control& control, gfx::Point where, bool& pressed) {
  const bool holds = press_holds(control, where);
  if (pressed != holds) {
    pressed = holds;
    control.invalidate();
  }
}

// The mouse moved to \a where: \a hover, which \a control draws as
// ControlState::hover, says whether it is over \a area of the control.
inline void follow_hover(Control& control, const gfx::Rect& area,
                         gfx::Point where, MouseTransit transit, bool& hover) {
  const bool over = transit != MouseTransit::exited && area.contains(where);
  if (hover != over) {
    hover = over;
    control.invalidate();
  }
}

}  // namespace ngui::widgets::details
