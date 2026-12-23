/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locale/private/languages.hpp>

#include <libngui/details/platform_config.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/private/foundation/process_info.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if LIBNGUI_IS(OS_WINDOWS)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <libngui/private/foundation/wide_text.hpp>

#  include <windows.h>
#endif

namespace ngui::locale {

namespace {

// The items of a list separated by ":".
std::vector<std::string> split(std::string_view list) {
  std::vector<std::string> items;
  while (!list.empty()) {
    const std::size_t end = std::min(list.find(':'), list.size());
    if (end > 0) {
      items.emplace_back(list.substr(0, end));
    }
    list.remove_prefix(std::min(end + 1, list.size()));
  }
  return items;
}

// A variable of the environment, empty if it is not set.
std::string environment(const char* name) {
  return ngui::details::environment_variable(name).value_or(std::string());
}

}  // namespace

std::string details::normalize_language(std::string_view tag) {
  tag = tag.substr(0, std::min(tag.find_first_of(".@"), tag.size()));
  if (tag == "C" || tag == "POSIX") {
    return {};
  }
  // a private tag (pseudo-localization) as it is
  if (tag.starts_with("x-")) {
    return std::string(tag);
  }
  std::string language(tag);
  std::ranges::replace(language, '-', '_');
  return language;
}

std::vector<std::string> details::with_fallbacks(
    const std::vector<std::string>& languages) {
  std::vector<std::string> result;
  const auto add = [&](std::string language) {
    if (!language.empty() &&
        std::ranges::find(result, language) == result.end()) {
      result.push_back(std::move(language));
    }
  };
  for (const std::string& tag : languages) {
    const std::string language = details::normalize_language(tag);
    add(language);
    if (!language.starts_with("x-")) {
      add(language.substr(0, std::min(language.find('_'), language.size())));
    }
  }
  return result;
}

std::vector<std::string> details::languages_from_environment(
    std::string_view ngui, std::string_view language, std::string_view lc_all,
    std::string_view lc_messages, std::string_view lang) {
  if (!ngui.empty()) {
    return details::with_fallbacks(split(ngui));
  }
  std::string_view locale = lang;
  if (!lc_all.empty()) {
    locale = lc_all;
  } else if (!lc_messages.empty()) {
    locale = lc_messages;
  }
  if (details::normalize_language(locale).empty() && !locale.empty()) {
    return {};
  }
  if (!language.empty()) {
    return details::with_fallbacks(split(language));
  }
  if (!locale.empty()) {
    return details::with_fallbacks({std::string(locale)});
  }
  return {};
}

std::vector<std::string> details::system_languages() {
  std::vector<std::string> languages = details::languages_from_environment(
      environment("NGUI_LANGUAGE"), environment("LANGUAGE"),
      environment("LC_ALL"), environment("LC_MESSAGES"), environment("LANG"));
#if LIBNGUI_IS(OS_WINDOWS)
  if (languages.empty()) {
    ULONG count = 0;
    ULONG size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr,
                                    &size) &&
        size > 0) {
      std::wstring buffer(size, L'\0');
      if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(),
                                      &size)) {
        // a list of names, each ending with \0
        std::vector<std::string> names;
        for (std::size_t at = 0; at < buffer.size() && buffer[at] != L'\0';) {
          const std::size_t end = buffer.find(L'\0', at);
          names.push_back(ngui::details::to_utf8(
              std::wstring_view(buffer).substr(at, end - at)));
          at = end + 1;
        }
        languages = details::with_fallbacks(names);
      }
    }
  }
#endif
  return languages;
}

std::string details::executable_directory() {
  const std::filesystem::path path = ngui::details::executable_path();
  if (path.empty()) {
    return {};
  }
  const std::u8string directory = path.parent_path().u8string();
  return {directory.begin(), directory.end()};
}

}  // namespace ngui::locale
