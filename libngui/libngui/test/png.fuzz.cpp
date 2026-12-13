/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/test/image.hpp>

LIBNGUI_FUZZ_TARGET(Png) {
  // What is tested: decode_png() of arbitrary bytes, and for every image it
  // accepts, encode_png() and decode_png() again.
  // Success criteria: No crash or sanitizer report; an accepted image lies
  // within max_image_dimension and max_image_pixels and has exactly
  // width × height × 4 bytes; the round trip reproduces it.
  // Why it matters: Reference images are files from outside (screenshots
  // from Haiku, specification 21.3); the size limits guard the allocation
  // that a forged header would make huge.
  //
  // When
  const std::expected<ngui::test::Image, ngui::Error> image =
      ngui::test::decode_png(std::as_bytes(data));
  if (!image.has_value()) {
    return;
  }

  // Then
  LIBNGUI_FUZZ_CHECK(image->width() > 0 && image->height() > 0);
  LIBNGUI_FUZZ_CHECK(image->width() <= ngui::test::max_image_dimension);
  LIBNGUI_FUZZ_CHECK(image->height() <= ngui::test::max_image_dimension);
  LIBNGUI_FUZZ_CHECK(std::int64_t{image->width()} * image->height() <=
                     ngui::test::max_image_pixels);
  LIBNGUI_FUZZ_CHECK(image->bytes().size() ==
                     static_cast<std::size_t>(image->width()) *
                         static_cast<std::size_t>(image->height()) * 4);
  const std::expected<std::vector<std::byte>, ngui::Error> encoded =
      ngui::test::encode_png(*image);
  LIBNGUI_FUZZ_CHECK(encoded.has_value());
  const std::expected<ngui::test::Image, ngui::Error> again =
      ngui::test::decode_png(*encoded);
  LIBNGUI_FUZZ_CHECK(again.has_value() && *again == *image);
}
