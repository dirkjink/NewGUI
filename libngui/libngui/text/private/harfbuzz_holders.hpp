/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Holders of HarfBuzz objects for the text system and the font sources:
// each releases its object with HarfBuzz's destroy function.

#include <hb.h>

#include <memory>

namespace ngui::text::details {

// Releases a HarfBuzz object with \a Destroy.
template <auto Destroy>
struct HbRelease {
  template <typename T>
  void operator()(T* object) const {
    Destroy(object);
  }
};

using HbBlob = std::unique_ptr<hb_blob_t, HbRelease<&hb_blob_destroy>>;
using HbBuffer = std::unique_ptr<hb_buffer_t, HbRelease<&hb_buffer_destroy>>;
using HbFace = std::unique_ptr<hb_face_t, HbRelease<&hb_face_destroy>>;
using HbFont = std::unique_ptr<hb_font_t, HbRelease<&hb_font_destroy>>;
using HbSet = std::unique_ptr<hb_set_t, HbRelease<&hb_set_destroy>>;

}  // namespace ngui::text::details
