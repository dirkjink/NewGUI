/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <span>

// The bundled fonts, embedded by cmake/NguiEmbedFile.cmake (the list in
// CMakeLists.txt): each function returns a file's bytes.
namespace ngui::text::embedded {

std::span<const unsigned char> noto_sans_regular();
std::span<const unsigned char> noto_sans_bold();
std::span<const unsigned char> noto_sans_mono_regular();
std::span<const unsigned char> liberation_sans_regular();
std::span<const unsigned char> liberation_sans_bold();
std::span<const unsigned char> liberation_mono_regular();

}  // namespace ngui::text::embedded
