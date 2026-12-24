// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// Rendering with the Skia backend for its tests and those of the looks.

#include "support/rendered_with.hpp"
#include <libngui/gfx/skia_backend.hpp>

namespace ngui::test {

using gfx::SkiaBackend;

using Rendered = RenderedWith<SkiaBackend>;

}  // namespace ngui::test
