/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Renders a DisplayList with a backend into pixels, for tests.

#include <libngui/error.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/test/image.hpp>

#include <expected>

namespace ngui::test {

/// Renders \a list with \a backend into a fresh offscreen CPU surface and
/// returns its pixels (specification 19.1, level a). The surface covers the
/// bounds of the list at \a scale, rounded to device pixels, and is cleared to
/// \a clear first; the left top corner of the bounds lands on pixel (0, 0).
/// Fails with not_supported if the backend has no CPU pixels.
/// \param backend The backend to render with.
/// \param list The list to render; its bounds give the image's size.
/// \param scale Device pixels per logical pixel; must be greater than 0.
/// \param clear The background color; opaque white by default.
/// \return The rendered pixels; ErrorCode::invalid_argument for empty bounds or
/// an invalid scale, ErrorCode::not_supported if the backend has no CPU
/// surface, ErrorCode::out_of_range if the surface is too large for an
/// Image.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::expected<Image, Error>
render_to_image(gfx::extension::Backend& backend, const gfx::DisplayList& list,
                float scale = 1, const gfx::Color& clear = {1, 1, 1, 1});

}  // namespace ngui::test
