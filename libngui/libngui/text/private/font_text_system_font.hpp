/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#pragma once

// FontTextSystem::Font, one font of the text system, which the parts of
// FontTextSystem share: font_text_system.cpp and
// font_text_system_shaping.cpp.

#include <libngui/text/font_text_system.hpp>
#include <libngui/text/private/harfbuzz_holders.hpp>
#include <libngui/text/text_system.hpp>

#include <hb-ot.h>
#include <hb.h>

#include <utility>

namespace ngui::text {

namespace details {

// Characters a font need not have: control characters and Unicode's
// default ignorables (joiners, variation selectors, format characters),
// which HarfBuzz hides without a glyph.
inline bool ignorable(char32_t c) {
  return c < 0x20 || (c >= 0x7f && c <= 0x9f) || c == 0xad || c == 0x34f ||
         c == 0x61c || (c >= 0x115f && c <= 0x1160) ||
         (c >= 0x17b4 && c <= 0x17b5) || (c >= 0x180b && c <= 0x180f) ||
         (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) ||
         (c >= 0x2060 && c <= 0x206f) || c == 0x3164 ||
         (c >= 0xfe00 && c <= 0xfe0f) || c == 0xfeff || c == 0xffa0 ||
         (c >= 0xfff0 && c <= 0xfff8) || (c >= 0x1bca0 && c <= 0x1bca3) ||
         (c >= 0x1d173 && c <= 0x1d17a) || (c >= 0xe0000 && c <= 0xe0fff);
}

}  // namespace details

// One font: HarfBuzz's face and font over the embedded bytes or a mapped
// file, scaled to font units (the sizes are applied when measuring).
struct FontTextSystem::Font {
  FontFile file;
  FontFamilyStyle look;
  // Destroyed in reverse order: the font, the face, the blob.
  details::HbBlob blob;
  details::HbFace face;
  details::HbFont font;
  float units_per_em = 1000;

  // HarfBuzz's objects over face \a index of \a font_blob, which it takes
  // over; false if it is no font there. The upper 16 bits of \a index are the
  // named instance of a variable font, from 1; 0 for the default one.
  bool open(details::HbBlob font_blob, unsigned int index) {
    blob = std::move(font_blob);
    const unsigned int in_file = index & 0xffffU;
    const unsigned int instance = index >> 16U;
    if (blob == nullptr || in_file >= hb_face_count(blob.get())) {
      return false;
    }
    face.reset(hb_face_create(blob.get(), in_file));
    const unsigned int units = hb_face_get_upem(face.get());
    if (hb_face_get_glyph_count(face.get()) == 0 || units == 0 ||
        instance > hb_ot_var_get_named_instance_count(face.get())) {
      return false;
    }
    units_per_em = static_cast<float>(units);
    font.reset(hb_font_create(face.get()));
    hb_font_set_scale(font.get(), static_cast<int>(units),
                      static_cast<int>(units));
    if (instance > 0) {
      hb_font_set_var_named_instance(font.get(), instance - 1);
    }
    hb_font_make_immutable(font.get());
    return true;
  }

  [[nodiscard]] bool has(char32_t code_point) const {
    hb_codepoint_t glyph = 0;
    return details::ignorable(code_point) ||
           (hb_font_get_nominal_glyph(font.get(), code_point, &glyph) != 0);
  }
};

}  // namespace ngui::text
