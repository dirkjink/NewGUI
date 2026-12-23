/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A drop from another application while the platform reports it, outside
// window.hpp, which most of the library includes; window_drag.cpp defines
// it. On the window's thread.

#include <libngui/message.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::details {

// The files, text and MIME data of a drop from another application, which
// the platform reports one by one (WindowDrag::external_event()).
class ExternalDrop {
 public:
  // The MIME fields of \a message (platform::extension::drop_data), and the
  // paths of its "text/uri-list".
  void add_data(const Message& message);
  void add_path(std::string_view path);
  void add_text(std::string_view text);
  // What the drop gives the view under the drop point: files as
  // msg_simple_data with "paths", other data as msg_mime_data, the MIME
  // fields in both; nothing if the drop brought nothing. The drop point is
  // the caller's to set.
  [[nodiscard]] std::optional<Message> dropped() const;

 private:
  std::vector<std::string> paths_;
  std::string text_;
  bool text_seen_ = false;
  Message data_;
};

}  // namespace ngui::details
