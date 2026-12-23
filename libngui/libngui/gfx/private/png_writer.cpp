/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/private/png_writer.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::gfx::details {

namespace {

// CRC-32 of PNG chunks (ISO 3309, polynomial 0xedb88320).
std::uint32_t crc32(std::span<const std::uint8_t> bytes,
                    std::uint32_t crc = 0) {
  static constexpr std::array<std::uint32_t, 256> table = [] {
    std::array<std::uint32_t, 256> entries{};
    std::uint32_t n = 0;
    for (std::uint32_t& entry : entries) {
      std::uint32_t c = n++;
      for (int k = 0; k < 8; k++) {
        c = (c & 1) != 0 ? 0xedb88320U ^ (c >> 1) : c >> 1;
      }
      entry = c;
    }
    return entries;
  }();
  crc = ~crc;
  for (const std::uint8_t byte : bytes) {
    crc = table.at((crc ^ byte) & 0xff) ^ (crc >> 8);
  }
  return ~crc;
}

void put_big_endian(std::vector<std::uint8_t>& out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>(value >> 24));
  out.push_back(static_cast<std::uint8_t>(value >> 16));
  out.push_back(static_cast<std::uint8_t>(value >> 8));
  out.push_back(static_cast<std::uint8_t>(value));
}

void put_chunk(std::vector<std::uint8_t>& out, std::string_view type,
               std::span<const std::uint8_t> data) {
  put_big_endian(out, static_cast<std::uint32_t>(data.size()));
  const std::size_t type_at = out.size();
  for (const char c : type) {
    out.push_back(static_cast<std::uint8_t>(c));
  }
  out.insert(out.end(), data.begin(), data.end());
  put_big_endian(out, crc32(std::span(out).subspan(type_at)));
}

}  // namespace

std::vector<std::uint8_t> encode_stored_png(
    std::uint32_t width, std::uint32_t height,
    std::span<const std::uint8_t> rgba) {
  // the filtered rows: filter type 0 (none), then the pixels
  const std::size_t row_bytes = static_cast<std::size_t>(width) * 4;
  std::vector<std::uint8_t> raw;
  raw.reserve((row_bytes + 1) * height);
  for (std::uint32_t y = 0; y < height; y++) {
    raw.push_back(0);
    const auto row = rgba.subspan(y * row_bytes, row_bytes);
    raw.insert(raw.end(), row.begin(), row.end());
  }

  // zlib: header, stored blocks of at most 65535 bytes, Adler-32
  std::vector<std::uint8_t> zlib = {0x78, 0x01};
  std::size_t at = 0;
  // one block at least, also for no bytes
  bool last = false;
  while (!last) {
    const std::size_t length = std::min<std::size_t>(raw.size() - at, 65535);
    last = at + length == raw.size();
    zlib.push_back(static_cast<std::uint8_t>(last ? 1 : 0));
    zlib.push_back(static_cast<std::uint8_t>(length));
    zlib.push_back(static_cast<std::uint8_t>(length >> 8));
    zlib.push_back(static_cast<std::uint8_t>(~length));
    zlib.push_back(static_cast<std::uint8_t>(~length >> 8));
    zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(at),
                raw.begin() + static_cast<std::ptrdiff_t>(at + length));
    at += length;
  }
  std::uint32_t a = 1;
  std::uint32_t b = 0;
  for (const std::uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  put_big_endian(zlib, (b << 16) | a);

  std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  std::vector<std::uint8_t> header;
  put_big_endian(header, width);
  put_big_endian(header, height);
  // 8 bits per channel, RGBA, deflate, adaptive filtering, no interlace
  header.insert(header.end(), {8, 6, 0, 0, 0});
  put_chunk(png, "IHDR", header);
  put_chunk(png, "IDAT", zlib);
  put_chunk(png, "IEND", {});
  return png;
}

std::string base64(std::span<const std::uint8_t> bytes) {
  static constexpr std::string_view digits =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string text;
  text.reserve((bytes.size() + 2) / 3 * 4);
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const auto remaining = static_cast<std::uint32_t>(bytes.size() - i);
    std::uint32_t group = static_cast<std::uint32_t>(bytes[i]) << 16;
    if (remaining > 1) {
      group |= static_cast<std::uint32_t>(bytes[i + 1]) << 8;
    }
    if (remaining > 2) {
      group |= bytes[i + 2];
    }
    text += digits[(group >> 18) & 63];
    text += digits[(group >> 12) & 63];
    text += remaining > 1 ? digits[(group >> 6) & 63] : '=';
    text += remaining > 2 ? digits[group & 63] : '=';
  }
  return text;
}

}  // namespace ngui::gfx::details
