/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/ControlLook.h and
 * src/kits/interface/ControlLook.cpp (commit b1d497bb69). Internal to the
 * compatibility layer (specification 17): the constants of BControlLook and
 * ShouldDraw(), as base of the 1:1 ports. The virtual interface is the one of
 * ngui::look::ControlLook; a port's adapter converts at it.
 */
#pragma once

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/look/control_look.hpp>

namespace ngui::compat {

// The ported looks draw into a BView; here that is the CompatView.

class ControlLook {
 protected:
  // Haiku transforms the corners to view coordinates first; the
  // CompatView has no transformation of its own, the Canvas does that.
  static bool should_draw(CompatView* view, const Rect& rect,
                          const Rect& update_rect) {
    (void)view;
    return rect.is_valid() && rect.intersects(update_rect);
  }
};

}  // namespace ngui::compat
