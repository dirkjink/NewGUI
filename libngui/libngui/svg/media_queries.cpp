/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/svg/media_queries.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::svg {

namespace {

constexpr std::string_view media = "@media";
constexpr std::size_t none = std::string_view::npos;

char lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equals_ignoring_case(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); i++) {
    if (lower(a[i]) != lower(b[i])) {
      return false;
    }
  }
  return true;
}

bool is_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

std::string_view trimmed(std::string_view text) {
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// The next word or parenthesized feature of \a text, removed from it.
std::string_view next_term(std::string_view& text) {
  text = trimmed(text);
  std::size_t end = 0;
  if (!text.empty() && text.front() == '(') {
    end = text.find(')');
    end = end == none ? text.size() : end + 1;
  } else {
    while (end < text.size() && !is_space(text[end]) && text[end] != '(') {
      end++;
    }
  }
  const std::string_view term = text.substr(0, end);
  text.remove_prefix(end);
  return term;
}

// A CSS number without sign or exponent ("21.07", ".5"); std::nullopt for
// anything else.
// Workaround (libc++ before LLVM 20, Xcode's): parsed by hand; it has no
// from_chars() for floats.
std::optional<float> number(std::string_view text) {
  double value = 0;
  double fraction = 1;
  bool point = false;
  bool digits = false;
  for (const char c : text) {
    if (c == '.' && !point) {
      point = true;
    } else if (c >= '0' && c <= '9') {
      digits = true;
      if (point) {
        fraction /= 10;
        value += (c - '0') * fraction;
      } else {
        value = value * 10 + (c - '0');
      }
    } else {
      return std::nullopt;
    }
  }
  if (!digits) {
    return std::nullopt;
  }
  return static_cast<float>(value);
}

// Whether the feature "(name:value)" holds for \a width.
bool feature_holds(std::string_view feature, float width) {
  feature =
      trimmed(feature.substr(1, feature.size() >= 2 ? feature.size() - 2 : 0));
  const std::size_t colon = feature.find(':');
  if (colon == none) {
    return false;
  }
  const std::string_view name = trimmed(feature.substr(0, colon));
  std::string_view value = trimmed(feature.substr(colon + 1));
  if (value.size() < 2 ||
      !equals_ignoring_case(value.substr(value.size() - 2), "px")) {
    return false;
  }
  value.remove_suffix(2);
  const std::optional<float> limit = number(value);
  if (!limit.has_value()) {
    return false;
  }
  if (equals_ignoring_case(name, "min-width")) {
    return width >= *limit;
  }
  if (equals_ignoring_case(name, "max-width")) {
    return width <= *limit;
  }
  return false;
}

// Whether one query of the list ("only screen and (max-width:20px)") holds.
bool query_holds(std::string_view query, float width) {
  bool expect_term = true;
  bool any = false;
  bool first = true;
  while (!(query = trimmed(query)).empty()) {
    const std::string_view term = next_term(query);
    if (term.empty()) {
      return false;
    }
    if (!expect_term) {
      if (!equals_ignoring_case(term, "and")) {
        return false;
      }
      expect_term = true;
      continue;
    }
    if (term.front() == '(') {
      if (!feature_holds(term, width)) {
        return false;
      }
    } else if (first && equals_ignoring_case(term, "only")) {
      first = false;
      continue;
    } else if (!equals_ignoring_case(term, "all") &&
               !equals_ignoring_case(term, "screen")) {
      return false;
    }
    first = false;
    any = true;
    expect_term = false;
  }
  return any && !expect_term;
}

bool condition_holds(std::string_view condition, float width) {
  std::size_t start = 0;
  while (start <= condition.size()) {
    std::size_t comma = condition.find(',', start);
    if (comma == none) {
      comma = condition.size();
    }
    if (query_holds(condition.substr(start, comma - start), width)) {
      return true;
    }
    start = comma + 1;
  }
  return false;
}

bool starts_media(std::string_view text, std::size_t at) {
  return at + media.size() <= text.size() &&
         equals_ignoring_case(text.substr(at, media.size()), media);
}

}  // namespace

std::string resolve_media_queries(std::string_view svg, float width) {
  // the closing brace of each opening one, in one pass (none for one
  // left open)
  std::vector<std::size_t> closing(svg.size(), none);
  {
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < svg.size(); i++) {
      if (svg[i] == '{') {
        open.push_back(i);
      } else if (svg[i] == '}' && !open.empty()) {
        closing[open.back()] = i;
        open.pop_back();
      }
    }
  }

  std::string result;
  result.reserve(svg.size());
  // the closing braces of the rules kept, innermost last
  std::vector<std::size_t> drop_brace;
  std::size_t i = 0;
  while (i < svg.size()) {
    // a brace passed over (by a rule whose block began past it) stays
    while (!drop_brace.empty() && drop_brace.back() < i) {
      drop_brace.pop_back();
    }
    if (!drop_brace.empty() && i == drop_brace.back()) {
      drop_brace.pop_back();
      i++;
      continue;
    }
    if (!starts_media(svg, i)) {
      result += svg[i];
      i++;
      continue;
    }
    const std::size_t brace = svg.find('{', i + media.size());
    // a rule without a block or its end takes the rest of the text
    if (brace == none) {
      break;
    }
    const std::size_t end = closing[brace];
    const bool holds = condition_holds(
        svg.substr(i + media.size(), brace - i - media.size()), width);
    if (end == none) {
      if (holds) {
        i = brace + 1;
        continue;
      }
      break;
    }
    if (holds) {
      drop_brace.push_back(end);
      i = brace + 1;
    } else {
      i = end + 1;
    }
  }
  return result;
}

}  // namespace ngui::svg
