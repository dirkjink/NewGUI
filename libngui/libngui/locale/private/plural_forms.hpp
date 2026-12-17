/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>

namespace ngui::locale::details {

/// The plural rule of a gettext catalog (its header's "Plural-Forms:
/// nplurals=3; plural=...;"): which of the translations of a plural message a
/// count takes. The formula is a C expression over n with integers, ! * / % + -
/// < > <= >= == != && || ?: and parentheses; division by zero gives 0. Without
/// a rule (or for a broken one), the Germanic rule: n == 1 the first, else the
/// second.
class PluralForms {
 public:
  /// The most forms a rule may have.
  static constexpr std::size_t max_forms = 16;

  /// The Germanic rule: 2 forms, n != 1.
  PluralForms() = default;

  /// The rule of a "Plural-Forms" value ("nplurals=2; plural=(n != 1);");
  /// bad_data for a broken one: no or too many forms, a formula that is not
  /// one, nested more than 64 levels or longer than 512 parts.
  [[nodiscard]] static std::expected<PluralForms, Error> parse(
      std::string_view header);

  /// The number of forms.
  [[nodiscard]] std::size_t count() const;
  /// The form for \a n, below count().
  [[nodiscard]] std::size_t form_for(std::uint64_t n) const;

 private:
  struct Node {
    enum class Kind : std::uint8_t {
      number,
      variable,
      logical_not,
      multiply,
      divide,
      remainder,
      add,
      subtract,
      less,
      greater,
      less_equal,
      greater_equal,
      equal,
      not_equal,
      logical_and,
      logical_or,
      choice
    };
    Kind kind = Kind::number;
    std::uint64_t value = 0;
    std::array<std::uint32_t, 3> operands = {0, 0, 0};
  };
  class Parser;

  [[nodiscard]] std::uint64_t evaluate(std::uint32_t index,
                                       std::uint64_t n) const;

  std::size_t count_ = 2;
  std::vector<Node> nodes_;
  // empty: n != 1; else the root is the last
};

}  // namespace ngui::locale::details
