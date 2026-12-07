/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <expected>

#include <libngui/Error.hpp>
#include <libngui/ExportTestkit.hpp>
#include <libngui/gfx/Backend.hpp>
#include <libngui/gfx/Color.hpp>
#include <libngui/gfx/DisplayList.hpp>
#include <libngui/test/Image.hpp>


namespace ngui::test {


/*!	Renders \a list with \a backend into a fresh offscreen CPU surface and
	returns its pixels (specification 19.1, level a). The surface covers the
	bounds of the list at \a scale, rounded to device pixels, and is cleared
	to \a clear first; the left top corner of the bounds lands on pixel
	(0, 0). Fails with NotSupported if the backend has no CPU pixels.
*/
NGUI_TESTKIT_EXPORT
std::expected<Image, Error>		RenderToImage(gfx::Backend& backend,
									const gfx::DisplayList& list, float scale = 1,
									const gfx::Color& clear = {1, 1, 1, 1});


} // namespace ngui::test
