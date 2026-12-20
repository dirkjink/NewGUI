/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The Haiku look, id "haiku".

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>

#include <memory>

namespace ngui::look {

/// The Haiku look, id "haiku" (specification 18, 23.2: M13-Haiku): Haiku's
/// HaikuControlLook, its default look, ported 1:1. Needs conformance level C2
/// for its linear gradients, which every backend of the core profile draws.
///
/// Deviations from Haiku, all documented in the port:
/// - Labels with look::ControlState::label_halo get the desktop halo (glow,
///   outline) whenever the caller sets it, without Haiku's cache of the
///   workspace settings (L4).
/// \return A new instance of the Haiku look.
[[nodiscard]] LIBNGUI_EXPORT std::shared_ptr<const ControlLook>
create_haiku_look();

}  // namespace ngui::look
