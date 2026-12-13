/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Haiku's integer type names for the compatibility layer (specification 17),
 * whose code keeps Haiku's names. The rest of NewGUI uses the <cstdint>
 * types.
 */
#pragma once

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

#include <cstdint>

namespace ngui::compat {

using int8 = std::int8_t;     /*!< Haiku's int8. */
using uint8 = std::uint8_t;   /*!< Haiku's uint8. */
using int16 = std::int16_t;   /*!< Haiku's int16. */
using uint16 = std::uint16_t; /*!< Haiku's uint16. */
using int32 = std::int32_t;   /*!< Haiku's int32. */
using uint32 = std::uint32_t; /*!< Haiku's uint32. */
using int64 = std::int64_t;   /*!< Haiku's int64. */
using uint64 = std::uint64_t; /*!< Haiku's uint64. */

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
