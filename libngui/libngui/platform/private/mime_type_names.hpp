/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The names under which other programs offer data, as MIME types: XDND's
// types, the clipboard's of SDL and the registered formats of OLE.

#include <string>
#include <string_view>

namespace ngui::platform::details {

// The MIME type of data offered as \a name, without parameters; empty for a
// name that is none.
inline std::string mime_of(std::string_view name) {
  // with parameters or without; "text/plain-x" is another type
  if (name == "UTF8_STRING" || name == "text/plain" ||
      name.starts_with("text/plain;")) {
    return "text/plain";
  }
  if (name.find('/') != std::string_view::npos) {
    return std::string(name.substr(0, name.find(';')));
  }
  return {};
}

}  // namespace ngui::platform::details
