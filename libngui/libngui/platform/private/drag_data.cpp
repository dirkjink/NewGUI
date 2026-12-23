/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/private/drag_data.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::platform::details {

namespace {

// The characters a URI keeps as they are (RFC 3986, unreserved, and "/").
bool is_uri_character(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' ||
         c == '~' || c == '/';
}

// Whether \a c can name a drive ("C:").
bool is_drive_letter(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// The value of the hex digit \a c, or -1.
int hex_value(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

// \a line with its %XX escapes decoded.
std::string percent_decoded(std::string_view line) {
  std::string path;
  for (std::size_t i = 0; i < line.size(); i++) {
    if (line[i] == '%' && i + 2 < line.size() && hex_value(line[i + 1]) >= 0 &&
        hex_value(line[i + 2]) >= 0) {
      path += static_cast<char>((hex_value(line[i + 1]) * 16) +
                                hex_value(line[i + 2]));
      i += 2;
    } else {
      path += line[i];
    }
  }
  return path;
}

}  // namespace

std::string file_uri(std::string_view path, bool drives) {
  static constexpr std::string_view hex = "0123456789ABCDEF";
  std::string uri = "file://";
  // Windows paths ("C:\\x") become file:///C:/x
  const bool drive =
      drives && path.size() >= 2 && is_drive_letter(path[0]) && path[1] == ':';
  if (drive) {
    uri += '/';
  }
  for (std::size_t i = 0; i < path.size(); i++) {
    const auto c =
        static_cast<unsigned char>(drives && path[i] == '\\' ? '/' : path[i]);
    // the drive's colon stays as it is
    if (is_uri_character(c) || (drive && i == 1)) {
      uri += static_cast<char>(c);
      continue;
    }
    uri += '%';
    uri += hex[c >> 4];
    uri += hex[c & 15];
  }
  return uri;
}

// The paths of the file:// URIs of a text/uri-list, decoded.
std::vector<std::string> paths_of(std::string_view list, bool drives) {
  std::vector<std::string> paths;
  while (!list.empty()) {
    const std::size_t end = list.find('\n');
    std::string_view line = list.substr(0, end);
    list = end == std::string_view::npos ? std::string_view()
                                         : list.substr(end + 1);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (!line.starts_with("file://")) {
      continue;
    }
    line.remove_prefix(7);
    // "file://host/path": the path from the first slash
    if (const std::size_t slash = line.find('/');
        slash != std::string_view::npos) {
      line.remove_prefix(slash);
    }
    // "/C:/x" is a Windows path where paths have drives
    if (drives && line.size() >= 3 && line[0] == '/' &&
        is_drive_letter(line[1]) && line[2] == ':') {
      line.remove_prefix(1);
    }
    paths.push_back(percent_decoded(line));
  }
  return paths;
}

}  // namespace ngui::platform::details
