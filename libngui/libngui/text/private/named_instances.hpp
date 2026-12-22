/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The named instances of a variable font ("Bold", "Condensed Light"), found by
// the values of its axes: DirectWrite and CoreText tell those of a font, but
// not which instance of the file it is, as FontLocation::face_index needs it.

#include <libngui/export_text.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ngui::text::details {

// The value of an axis; the tag as OpenType writes it, 'wght' = 0x77676874.
struct AxisValue {
  std::uint32_t tag = 0;
  float value = 0;
};

struct NamedInstances {
  // The axes with their default values; empty for a font that is not variable.
  std::vector<AxisValue> axes;
  // A value for each axis, in the order of the file.
  std::vector<std::vector<float>> instances;
};

// Those of face \a index of the file \a path (UTF-8); none if it cannot be
// read.
[[nodiscard]] LIBNGUI_TEXT_EXPORT NamedInstances
read_named_instances(const std::string& path, std::uint32_t index);

// The instance with \a values: 0 for the default one, else from 1 in the order
// of the file; nullopt if there is none. An axis missing in \a values has its
// default. The optical size is not compared if no instance has the same:
// CoreText sets it by the size a font is asked for.
[[nodiscard]] LIBNGUI_TEXT_EXPORT std::optional<std::uint32_t>
find_named_instance(const NamedInstances& font,
                    std::span<const AxisValue> values);

}  // namespace ngui::text::details
