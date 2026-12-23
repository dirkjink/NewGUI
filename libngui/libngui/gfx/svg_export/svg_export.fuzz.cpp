/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_options.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/svg_export_backend.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// The position after the entity at \a at, or nothing when it is not one of
// the allowed entities: the characters XML reserves, and the white space the
// export writes as references.
std::optional<std::size_t> skip_entity(std::string_view xml, std::size_t at) {
  const std::size_t end = xml.find(';', at);
  if (end == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view entity = xml.substr(at, end - at + 1);
  if (entity != "&amp;" && entity != "&lt;" && entity != "&gt;" &&
      entity != "&quot;" && entity != "&#9;" && entity != "&#10;" &&
      entity != "&#13;") {
    return std::nullopt;
  }
  return end + 1;
}

// The position of the '>' that ends the attributes from \a i on, or nothing
// when an attribute is malformed or the tag does not end; sets
// \a self_closing when a '/' comes last before the '>'.
std::optional<std::size_t> skip_attributes(std::string_view xml, std::size_t i,
                                           bool& self_closing) {
  // the attributes: name="value", values without '<' or a raw quote
  while (i < xml.size() && xml[i] != '>') {
    if (xml[i] == '"') {
      const std::size_t end = xml.find('"', i + 1);
      if (end == std::string_view::npos ||
          xml.substr(i + 1, end - i - 1).find('<') != std::string_view::npos) {
        return std::nullopt;
      }
      i = end + 1;
      continue;
    }
    if (xml[i] == '<') {
      return std::nullopt;
    }
    self_closing = xml[i] == '/';
    i++;
  }
  if (i >= xml.size()) {
    return std::nullopt;
  }
  return i;
}

// Reads the tag that starts with the '<' at \a at and opens or closes it in
// \a open; returns the position after it, or nothing when the tag is
// malformed or closes another than the last open one.
std::optional<std::size_t> read_tag(std::string_view xml, std::size_t at,
                                    std::vector<std::string_view>& open) {
  const bool closing = at + 1 < xml.size() && xml[at + 1] == '/';
  std::size_t i = at + (closing ? 2 : 1);
  const std::size_t name_start = i;
  while (i < xml.size() && xml[i] != ' ' && xml[i] != '>' && xml[i] != '/' &&
         xml[i] != '\n') {
    i++;
  }
  const std::string_view name = xml.substr(name_start, i - name_start);
  if (name.empty()) {
    return std::nullopt;
  }
  bool self_closing = false;
  const std::optional<std::size_t> end = skip_attributes(xml, i, self_closing);
  if (!end.has_value()) {
    return std::nullopt;
  }
  if (closing) {
    if (open.empty() || open.back() != name) {
      return std::nullopt;
    }
    open.pop_back();
  } else if (!self_closing) {
    open.push_back(name);
  }
  return *end + 1;
}

// Whether \a xml is well-formed as far as the SVG export writes it: tags
// nested and closed in order, attributes quoted, no stray '<' or '&'
// outside markup and entities, text only from the allowed entities.
bool is_well_formed(std::string_view xml) {
  std::vector<std::string_view> open;
  std::size_t at = 0;
  while (at < xml.size()) {
    if (xml[at] == '&') {
      const std::optional<std::size_t> next = skip_entity(xml, at);
      if (!next.has_value()) {
        return false;
      }
      at = *next;
      continue;
    }
    if (xml[at] != '<') {
      if (xml[at] == '>') {
        return false;
      }
      at++;
      continue;
    }
    const std::optional<std::size_t> next = read_tag(xml, at, open);
    if (!next.has_value()) {
      return false;
    }
    at = *next;
  }
  return open.empty();
}

}  // namespace

LIBNGUI_FUZZ_TARGET(SvgExport) {
  // What is tested: The SVG export of every list deserialize() accepts
  // from arbitrary bytes, compact and pretty, with glyphs as text and as
  // paths (the placeholder text system has no outlines, so they fall
  // back to text), over the list's bounds.
  // Success criteria: Nothing crashes (checked by the sanitizers); each
  // export is well-formed XML with <svg> around everything, and the same
  // list gives the same bytes twice (E1).
  // Why it matters: Lists come from outside (a remote-rendering stream,
  // a saved document); an export must neither crash on them nor write a
  // file other programs cannot read, whatever text or numbers it holds.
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
  const bool pretty = !data.empty() && (data[0] & 1) != 0;
  const ngui::gfx::ExportOptions options{
      .text = !data.empty() && (data[0] & 2) != 0
                  ? ngui::gfx::ExportOptions::TextMode::text
                  : ngui::gfx::ExportOptions::TextMode::paths,
      .pretty = pretty};

  // When
  const auto first = ngui::gfx::export_svg(**list, bounds, options);
  const auto second = ngui::gfx::export_svg(**list, bounds, options);

  // Then
  if (!first.has_value()) {
    // only for bounds that are not finite
    LIBNGUI_FUZZ_CHECK(!bounds.is_finite());
    return;
  }
  LIBNGUI_FUZZ_CHECK(second.has_value() && *first == *second);
  LIBNGUI_FUZZ_CHECK(first->starts_with("<svg "));
  LIBNGUI_FUZZ_CHECK(first->find("</svg>") != std::string::npos);
  LIBNGUI_FUZZ_CHECK(is_well_formed(*first));
}
