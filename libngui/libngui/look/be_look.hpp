/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The BeOS look, id "be".

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>

#include <memory>

namespace ngui::look {

/// The BeOS look, id "be" (specification 18, 23.2: M13-Be): Haiku's
/// BeControlLook, ported 1:1. Conformance level C1, so it runs on every backend
/// and is the fallback look (L9).
///
/// Deviations from Haiku, all documented in the port:
/// - The pressed button is darkened with half transparency instead of
///   inverted (specification 16).
/// - Labels with look::ControlState::label_halo get the desktop halo (glow,
///   outline) whenever the caller sets it, without Haiku's cache of the
///   workspace settings (L4).
/// \return A new instance of the look, shared.
[[nodiscard]] LIBNGUI_EXPORT std::shared_ptr<const ControlLook>
create_be_look();

}  // namespace ngui::look
