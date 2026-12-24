// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Caz <turok2@currantbun.com>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Michael Lotz <mmlr@mlotz.ch>
// SPDX-FileContributor: Wim van der Meer <WPJvanderMeer@gmail.com>
// SPDX-FileContributor: Joseph Groover <looncraz@looncraz.net>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/InterfaceDefs.cpp (commit
// b1d497bb69), truncate_string(). The algorithm is Haiku's, line by line;
// BString's character functions became operations on the code points of a
// std::string.

#include <libngui/text/private/truncate_string.hpp>

#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::text {

namespace {

const char* const utf8_ellipsis = "\xE2\x80\xA6";

// The code points of a string, as BString counts its "chars".
class Chars {
 public:
  explicit Chars(std::string_view string) : string_(string) {
    for (std::size_t i = 0; i < string.size(); i++) {
      if (!ngui::details::is_utf8_continuation(string[i])) {
        starts_.push_back(i);
      }
    }
  }

  [[nodiscard]] std::int32_t count() const {
    return static_cast<std::int32_t>(starts_.size());
  }

  // The code points [first, first + count).
  [[nodiscard]] std::string_view range(std::int32_t first,
                                       std::int32_t count) const {
    const auto begin = static_cast<std::size_t>(first);
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    const auto end = static_cast<std::size_t>(first + count);
    const std::size_t from =
        begin < starts_.size() ? starts_[begin] : string_.size();
    const std::size_t to = end < starts_.size() ? starts_[end] : string_.size();
    return string_.substr(from, to - from);
  }

 private:
  std::string_view string_;
  std::vector<std::size_t> starts_;
};

// truncate_string() at the beginning: "…ong text"; nullopt if the text
// fits.
std::optional<std::string> truncate_beginning(
    const Chars& chars, std::span<const float> escapement_array, float width,
    float font_size, float ellipsis_width) {
  const std::int32_t char_count = chars.count();
  const auto escapement = [&](std::int32_t i) {
    return escapement_array[static_cast<std::size_t>(i)];
  };

  float total_width = 0;
  for (std::int32_t i = char_count - 1; i >= 0; i--) {
    const float char_width = escapement(i) * font_size;
    if (total_width + char_width > width) {
      // we need to truncate
      while (total_width + ellipsis_width > width) {
        // remove chars until there's enough space for the
        // ellipsis
        if (++i == char_count) {
          // we've reached the end of the string and still
          // no space, so return an empty string
          return std::string();
        }

        total_width -= escapement(i) * font_size;
      }

      return utf8_ellipsis +
             std::string(chars.range(i + 1, char_count - (i + 1)));
    }

    total_width += char_width;
  }

  return std::nullopt;
}

// truncate_string() at the end: "Long te…"; nullopt if the text fits.
std::optional<std::string> truncate_end(const Chars& chars,
                                        std::span<const float> escapement_array,
                                        float width, float font_size,
                                        float ellipsis_width) {
  const std::int32_t char_count = chars.count();
  const auto escapement = [&](std::int32_t i) {
    return escapement_array[static_cast<std::size_t>(i)];
  };

  float total_width = 0;
  for (std::int32_t i = 0; i < char_count; i++) {
    const float char_width = escapement(i) * font_size;
    if (total_width + char_width > width) {
      // we need to truncate
      while (total_width + ellipsis_width > width) {
        // remove chars until there's enough space for the
        // ellipsis
        if (i-- == 0) {
          // we've reached the start of the string and still
          // no space, so return an empty string
          return std::string();
        }

        total_width -= escapement(i) * font_size;
      }

      return std::string(chars.range(0, i)) + utf8_ellipsis;
    }

    total_width += char_width;
  }

  return std::nullopt;
}

// truncate_string() in the middle: "Lon…ext"; nullopt if the text fits.
std::optional<std::string> truncate_middle(
    const Chars& chars, std::span<const float> escapement_array, float width,
    float font_size, float ellipsis_width) {
  const std::int32_t char_count = chars.count();
  const auto escapement = [&](std::int32_t i) {
    return escapement_array[static_cast<std::size_t>(i)];
  };

  float left_width = 0;
  float right_width = 0;
  std::int32_t left_index = 0;
  std::int32_t right_index = char_count - 1;
  bool left = true;

  for (std::int32_t i = 0; i < char_count; i++) {
    const float char_width =
        escapement(left ? left_index : right_index) * font_size;

    if (left_width + right_width + char_width > width) {
      // we need to truncate
      while (left_width + right_width + ellipsis_width > width) {
        // remove chars until there's enough space for the
        // ellipsis
        if (left_index == 0 && right_index == char_count - 1) {
          // we've reached both ends of the string and still
          // no space, so return an empty string
          return std::string();
        }

        if (left_index > 0 &&
            (right_index == char_count - 1 || left_width > right_width)) {
          // remove char on the left
          left_width -= escapement(--left_index) * font_size;
        } else {
          // remove char on the right
          right_width -= escapement(++right_index) * font_size;
        }
      }

      return std::string(chars.range(0, left_index)) + utf8_ellipsis +
             std::string(
                 chars.range(right_index + 1, char_count - (right_index + 1)));
    }

    if (left) {
      left_index++;
      left_width += char_width;
    } else {
      right_index--;
      right_width += char_width;
    }

    left = right_width > left_width;
  }

  return std::nullopt;
}

}  // namespace

std::string details::truncate_string(std::string_view text, TruncationMode mode,
                                     float width,
                                     std::span<const float> escapement_array,
                                     float font_size, float ellipsis_width) {
  const Chars chars(text);
  const std::int32_t char_count = chars.count();
  if (static_cast<std::size_t>(char_count) > escapement_array.size()) {
    return std::string(text);
  }

  // add a tiny amount to the width to make floating point inaccuracy
  // not drop chars that would actually fit exactly
  width += 1.F / 128;

  std::optional<std::string> truncated;
  switch (mode) {
    case TruncationMode::beginning:
      truncated = truncate_beginning(chars, escapement_array, width, font_size,
                                     ellipsis_width);
      break;

    case TruncationMode::end:
      truncated = truncate_end(chars, escapement_array, width, font_size,
                               ellipsis_width);
      break;

    case TruncationMode::middle:
      truncated = truncate_middle(chars, escapement_array, width, font_size,
                                  ellipsis_width);
      break;
  }
  if (truncated.has_value()) {
    return std::move(*truncated);
  }

  // we've run through without the need to truncate, leave the string as it is
  return std::string(text);
}

}  // namespace ngui::text
