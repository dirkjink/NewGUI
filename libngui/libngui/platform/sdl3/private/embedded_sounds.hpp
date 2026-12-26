// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <span>

// The sounds of the cues, the WAV files of data/sounds/, embedded by
// cmake/NguiEmbedFile.cmake (the list in cmake/libngui-sdl3.cmake): each
// function returns a file's bytes.
namespace ngui::platform::details {

std::span<const unsigned char> sound_notice();
std::span<const unsigned char> sound_warning();
std::span<const unsigned char> sound_error();
std::span<const unsigned char> sound_done();
std::span<const unsigned char> sound_removed();
std::span<const unsigned char> sound_limit();

}  // namespace ngui::platform::details
