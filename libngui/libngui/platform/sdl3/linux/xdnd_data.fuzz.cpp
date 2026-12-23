/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl3/linux/private/xdnd_data.hpp>

#include "fuzz_target.hpp"
#include <libngui/private/foundation/byte_view.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace ngui::platform::details;

// The size of an item in memory, as Xlib gives it: 32 bits as a long.
std::size_t item_size(int format) {
  if (format == 8) {
    return 1;
  }
  return format == 16 ? sizeof(short) : sizeof(long);
}

}  // namespace

LIBNGUI_FUZZ_TARGET(XdndData) {
  // What is tested: Arbitrary properties of another program, each read as a
  // type list, as data and as the next piece of data (INCR), and arbitrary
  // names as the types it offers. Each property lies in memory of exactly the
  // size Xlib allocates for its format.
  // Success criteria: No crash, hang or sanitizer report, so nothing is read
  // past the end of a property. Only format 32 gives longs and only format 8
  // bytes. The pieces come back joined, or not at all when they are more than
  // the limit or one was cut short. Each MIME type is wanted once, for an
  // offered type.
  // Why it matters: Any program on the display can send these, and a list of
  // bytes read as one of longs is read eight times too far.
  //
  constexpr std::size_t limit = 64;
  constexpr std::array<int, 4> formats = {8, 16, 32, 0};
  IncomingPieces pieces(limit);
  std::vector<std::byte> expected;
  bool refused = false;
  WantedTypes wanted;
  unsigned long offered = 0;
  std::span<const std::uint8_t> rest = data;
  while (rest.size() >= 2) {
    const int format = formats.at(rest[0] % formats.size());
    const bool more = (rest[0] & 4) != 0;
    const std::size_t size = std::min<std::size_t>(rest[1], rest.size() - 2);
    const std::span<const std::uint8_t> payload = rest.subspan(2, size);
    rest = rest.subspan(2 + size);

    const std::size_t count = size / item_size(format);
    const std::size_t bytes = count * item_size(format);
    // only as many bytes as the items have
    const std::vector<unsigned char> memory(
        payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(bytes));
    const PropertyValue value{.type = 4,
                              .format = format,
                              .count = static_cast<unsigned long>(count),
                              .data = memory.data(),
                              .more = more};

    unsigned long sum = 0;
    for (const unsigned long item : longs_of(value)) {
      sum ^= item;
    }
    LIBNGUI_FUZZ_CHECK(sum == 0 || format == 32);
    LIBNGUI_FUZZ_CHECK(longs_of(value).size() == (format == 32 ? count : 0));
    const std::span<const std::byte> read = bytes_of(value);
    LIBNGUI_FUZZ_CHECK(read.size() == (format == 8 ? count : 0));

    if (!read.empty()) {
      refused = refused || more || expected.size() + read.size() > limit;
      expected.insert(expected.end(), read.begin(), read.end());
    }
    const bool ended = pieces.take(value);
    LIBNGUI_FUZZ_CHECK(ended == (count == 0 && !more));
    if (ended) {
      const std::optional<std::vector<std::byte>> all = pieces.release();
      LIBNGUI_FUZZ_CHECK(all.has_value() == !refused);
      LIBNGUI_FUZZ_CHECK(!all.has_value() || *all == expected);
      expected.clear();
      refused = false;
    }

    want_type(wanted, ++offered, ngui::details::as_chars(payload));
  }
  std::set<std::string> known;
  for (const auto& [type, mime] : wanted) {
    LIBNGUI_FUZZ_CHECK(type >= 1 && type <= offered);
    LIBNGUI_FUZZ_CHECK(!mime.empty() && known.insert(mime).second);
  }
}
