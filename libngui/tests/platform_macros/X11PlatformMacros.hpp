/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Xlib as a program includes it before NewGUI: None, Bool, Status, True,
// Success, CursorShape ... are macros then.
#include <X11/Xlib.h>

#include <X11/Xatom.h>
#include <X11/Xutil.h>

// Names of NewGUI that are X11 macros. They get other names when the naming
// convention is switched over (ADR-129); each one leaves this list with its
// rename, and no name is added to it.
#undef Bool         // BTypeCode::Bool
#undef CursorShape  // platform::CursorShape
#undef None         // BBorderStyle::None and nine more enumerations
#undef Success      // BColorWhich::Success
