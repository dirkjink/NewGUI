/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Range: the smallest and the largest value of a control.

namespace ngui::widgets {

/// The smallest and the largest value of a control, both inclusive: what
/// range() of Slider, ChannelControl, Spinner, DecimalSpinner and ScrollBar
/// returns (NewGUI, ADR-141: one name and one result for every control with a
/// range; API consistency finding 78).
/// \tparam T The type of the control's value.
template <typename T>
struct Range {
  T min;  ///< The smallest value.
  T max;  ///< The largest value.

  /// Both ends equal.
  /// \param other The range to compare with.
  /// \return true if both ends are equal.
  constexpr bool operator==(const Range& other) const = default;
};

}  // namespace ngui::widgets
