/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69), the
 * part of TextView that handles the flattened form of a TextRunArray
 * (flatten_run_array(), unflatten_run_array()).
 *
 * The rest of the class is in text_view.cpp, whose header lists the changes to
 * the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Hiroshi Lockheimer (BTextView is based on his STEngine)
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Stephan Aßmus, superstippi@gmx.de
 *      Axel Dörfler, axeld@pinc-software.de
 *      Oliver Tappe, zooey@hirschkaefer.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Marc Flerackers, mflerackers@androme.be
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/utf8_text.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Haiku's flattened_text_run and flattened_text_run_array, big endian.
constexpr std::uint32_t flattened_text_run_array_magic = 0x416c6921;  // 'Ali!'

constexpr std::uint32_t flattened_text_run_array_version = 0;

constexpr std::size_t flattened_header_size = 12;

constexpr std::size_t font_name_length = 64;  // B_FONT_FAMILY_LENGTH + 1

constexpr std::size_t flattened_run_size =
    4 + (2 * font_name_length) + 4 + 4 + 2 + 4 + 2;

void put_uint32(std::vector<std::byte>& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<std::byte>((value >> shift) & 0xff));
  }
}

void put_uint16(std::vector<std::byte>& out, std::uint16_t value) {
  out.push_back(static_cast<std::byte>(value >> 8));
  out.push_back(static_cast<std::byte>(value & 0xff));
}

void put_float(std::vector<std::byte>& out, float value) {
  put_uint32(out, std::bit_cast<std::uint32_t>(value));
}

void put_name(std::vector<std::byte>& out, const std::string& name) {
  // a C string in a fixed field, cut to fit with its terminating 0
  for (std::size_t i = 0; i < font_name_length; i++) {
    out.push_back(i + 1 < font_name_length && i < name.size()
                      ? static_cast<std::byte>(name[i])
                      : std::byte{0});
  }
}

std::uint32_t get_uint32(std::span<const std::byte> data, std::size_t at) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; i++) {
    value = (value << 8) | static_cast<std::uint32_t>(data[at + i]);
  }
  return value;
}

std::uint16_t get_uint16(std::span<const std::byte> data, std::size_t at) {
  return static_cast<std::uint16_t>((static_cast<unsigned>(data[at]) << 8) |
                                    static_cast<unsigned>(data[at + 1]));
}

std::string get_name(std::span<const std::byte> data, std::size_t at) {
  std::string name;
  for (std::size_t i = 0; i < font_name_length && data[at + i] != std::byte{0};
       i++) {
    name.push_back(static_cast<char>(data[at + i]));
  }
  return name;
}

}  // namespace

std::vector<std::byte> TextView::flatten_run_array(const TextRunArray& runs) {
  std::vector<std::byte> out;
  out.reserve(flattened_header_size + (runs.size() * flattened_run_size));
  put_uint32(out, flattened_text_run_array_magic);
  put_uint32(out, flattened_text_run_array_version);
  put_uint32(out, static_cast<std::uint32_t>(runs.size()));

  for (const TextRun& run : runs) {
    put_uint32(out, static_cast<std::uint32_t>(run.offset));
    std::string family;
    std::string style;
    family = run.font.family();
    style = run.font.style();
    put_name(out, family);
    put_name(out, style);
    put_float(out, run.font.size());
    // NewGUI: no shear; Haiku's upright 90 degrees
    put_float(out, 90.0F);
    put_uint16(out, static_cast<std::uint16_t>(run.font.face().raw()));
    const compat::RgbColor color = compat::to_rgb_color(run.color);
    out.push_back(static_cast<std::byte>(color.red));
    out.push_back(static_cast<std::byte>(color.green));
    out.push_back(static_cast<std::byte>(color.blue));
    out.push_back(std::byte{255});
    put_uint16(out, 0);
  }

  return out;
}

std::expected<TextRunArray, Error> TextView::unflatten_run_array(
    std::span<const std::byte> data) {
  if (data.size() < flattened_header_size ||
      get_uint32(data, 0) != flattened_text_run_array_magic ||
      get_uint32(data, 4) != flattened_text_run_array_version) {
    return failure(ErrorCode::bad_data, "not a flattened text_run_array");
  }

  const std::uint32_t count = get_uint32(data, 8);
  if (count > (data.size() - flattened_header_size) / flattened_run_size) {
    return failure(ErrorCode::bad_data,
                   "the flattened text_run_array is cut off");
  }

  TextRunArray run_array;
  for (std::size_t i = 0; i < count; i++) {
    const std::size_t at = flattened_header_size + (i * flattened_run_size);
    TextRun run;
    run.offset = static_cast<std::int32_t>(get_uint32(data, at));

    // Set family and style independently from each other, so that
    // even if the family doesn't exist, we try to preserve the style
    (void)run.font.set_family_and_style(get_name(data, at + 4), "");
    (void)run.font.set_family_and_style(
        "", get_name(data, at + 4 + font_name_length));

    std::size_t field = at + 4 + (2 * font_name_length);
    // the bytes may be anything: an impossible size keeps the default
    if (const auto size = std::bit_cast<float>(get_uint32(data, field));
        size > 0 && std::isfinite(size)) {
      run.font.set_size(size);
    }
    field += 8;  // size and shear (NewGUI: no shear)

    const auto face = text::FontFaceFlags::from_raw(get_uint16(data, field));
    if (face != text::FontFaceFlags(text::FontFace::regular)) {
      // Haiku: a face of regular in the data is not applied, the run keeps
      // the face its family and style gave it ("Be's version doesn't seem
      // to set this correctly")
      (void)run.font.set_face(face);
    }
    field += 2;

    run.color =
        gfx::Color::from_rgba8(static_cast<std::uint8_t>(data[field]),
                               static_cast<std::uint8_t>(data[field + 1]),
                               static_cast<std::uint8_t>(data[field + 2]),
                               static_cast<std::uint8_t>(data[field + 3]));
    run_array.push_back(run);
  }

  return run_array;
}

}  // namespace ngui::widgets
