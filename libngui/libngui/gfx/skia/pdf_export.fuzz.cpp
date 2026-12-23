/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/pdf_document.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/private/foundation/byte_view.hpp>

#include <span>
#include <string_view>

LIBNGUI_FUZZ_TARGET(PdfExport) {
  // What is tested: The PDF export (through Skia) of every list
  // deserialize() accepts from arbitrary bytes, over the list's bounds, at
  // scale 1 or at a scale from the first byte.
  // Success criteria: Nothing crashes (checked by the sanitizers); the
  // export fails only for bounds whose page PDF cannot hold; it is a PDF
  // from "%PDF-" to "%%EOF", and the same list gives the same bytes twice.
  // Why it matters: Lists come from outside (a remote-rendering stream, a
  // saved document); exporting or printing them must neither crash nor
  // write a file other programs cannot read, whatever numbers they hold.
  //
  // Given
  const auto list = ngui::gfx::DisplayList::deserialize(std::as_bytes(data));
  if (!list.has_value()) {
    return;
  }
  ngui::gfx::Rect bounds = (*list)->bounds();
  if (bounds.is_empty()) {
    bounds = {0, 0, 1, 1};
  }
  const float scale =
      data.empty() ? 1 : 0.25F + (static_cast<float>(data[0] % 8) / 2);

  // When
  const auto first = ngui::gfx::export_pdf(**list, bounds, {.scale = scale});
  const auto second = ngui::gfx::export_pdf(**list, bounds, {.scale = scale});

  // Then
  if (!first.has_value()) {
    const float points = ngui::gfx::pdf_points_per_pixel * scale;
    LIBNGUI_FUZZ_CHECK(!bounds.is_finite() ||
                       bounds.width() * points > ngui::gfx::pdf_max_page_size ||
                       bounds.height() * points > ngui::gfx::pdf_max_page_size);
    return;
  }
  LIBNGUI_FUZZ_CHECK(second.has_value() && *first == *second);
  const std::string_view pdf(ngui::details::byte_pointer<char>(first->data()),
                             first->size());
  LIBNGUI_FUZZ_CHECK(pdf.starts_with("%PDF-"));
  LIBNGUI_FUZZ_CHECK(pdf.find("%%EOF", pdf.size() > 16 ? pdf.size() - 16 : 0) !=
                     std::string_view::npos);
}
