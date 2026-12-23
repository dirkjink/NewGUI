/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/handler.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace ngui {
namespace widgets {
class Button;
class CheckBox;
class Label;
class TextView;
}  // namespace widgets
}  // namespace ngui

namespace ngui_showcase_app {

class MessageLog;

/// The messages the looper of its window dispatches, as they come: their
/// command, the handler they go to and their fields, the selected one in
/// full below. As Haiku's message filters do, it looks at every message
/// before its handler: a common filter of the window (Looper::
/// add_common_filter()), installed while the monitor is in the window, which
/// lets every message pass.
///
/// Mouse movements and the window's internal messages are left out unless
/// their check boxes are on; the window's update messages are always left
/// out, since showing one draws the log and so asks for the next. The log
/// keeps the latest max_rows messages.
class MessageMonitor : public ngui::layout::GroupView {
 public:
  /// The most messages the log keeps.
  static constexpr std::int32_t max_rows = 400;

  /// A monitor named \a name, as the frame names it (showcase_window.ngui).
  /// \param name Its name.
  explicit MessageMonitor(std::string_view name);
  ~MessageMonitor() override;
  MessageMonitor(const MessageMonitor&) = delete;
  MessageMonitor& operator=(const MessageMonitor&) = delete;
  MessageMonitor(MessageMonitor&&) = delete;
  MessageMonitor& operator=(MessageMonitor&&) = delete;

  /// Installs the filter on the window and aims its controls at itself.
  void attached_to_window() override;
  /// Takes the filter back from the window.
  void detached_from_window() override;
  /// The messages of its own controls: the check boxes and "Clear".
  /// \param message The message.
  void message_received(ngui::Message* message) override;

  /// The selected message in full, below the log; nothing selected clears it.
  /// \param detail The text to show.
  void show_detail(const std::string& detail);

 private:
  // The filter's hook: logs \a message, which goes to \a *target.
  void record(const ngui::Message& message, const ngui::Handler* target);
  // Whether \a what is left out with the current settings (the window's
  // update message never reaches it).
  [[nodiscard]] bool is_hidden(std::uint32_t what) const;
  // "Seen 12, shown 8" in the count label.
  void update_count();

  MessageLog* log_ = nullptr;
  ngui::widgets::TextView* detail_ = nullptr;
  ngui::widgets::Label* count_ = nullptr;
  ngui::widgets::CheckBox* mouse_moves_ = nullptr;
  ngui::widgets::CheckBox* internal_ = nullptr;
  ngui::widgets::CheckBox* pause_ = nullptr;
  ngui::widgets::Button* clear_ = nullptr;
  ngui::MessageFilter* filter_ = nullptr;
  std::int32_t seen_ = 0;
  std::int32_t shown_ = 0;
};

}  // namespace ngui_showcase_app
