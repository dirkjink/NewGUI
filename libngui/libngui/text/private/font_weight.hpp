/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// How a font looks by its weight and slant: the one rule for the fonts a
// program loads and for those of fontconfig, DirectWrite and Core Text, which
// count weights on scales of their own.

#include <libngui/text/font.hpp>

namespace ngui::text::details {

// The weights of a scale at which Haiku's faces begin: light up to one, bold
// and heavy from the others.
struct WeightLimits {
  double light;
  double bold;
  double heavy;
};

// The OS/2 table's weights, which CSS and DirectWrite have too.
inline constexpr WeightLimits os2_weights{
    .light = 300, .bold = 700, .heavy = 900};

// The face of a font with \a weight on the scale of \a limits; regular if it
// is neither light, bold, heavy nor italic.
inline FontFaceFlags face_of_weight(double weight, const WeightLimits& limits,
                                    bool italic) {
  FontFaceFlags face;
  if (weight >= limits.heavy) {
    face |= FontFace::heavy;
  } else if (weight >= limits.bold) {
    face |= FontFace::bold;
  } else if (weight <= limits.light) {
    face |= FontFace::light;
  }
  if (italic) {
    face |= FontFace::italic;
  }
  return face.is_empty() ? FontFaceFlags(FontFace::regular) : face;
}

}  // namespace ngui::text::details
