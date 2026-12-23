/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's BFilePanel (headers/os/storage/FilePanel.h, the Tracker's
// TFilePanel, commit b1d497bb69) over the system's file dialog
// (Platform::show_file_dialog()). The messages are TFilePanel's: the choice,
// then B_CANCEL with "old_what" and "source" as the panel closes
// (TFilePanel::QuitRequested(), after a choice when it hides when done).

#include <libngui/widgets/file_panel.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/foundation/utf8_path.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/window.hpp>

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Whether \a patterns is a filter every platform's dialog takes: "*" alone,
// or extensions of letters, digits, "-", "_" and "." separated by ";", none
// empty. These are SDL's (validate_list() in SDL_dialog_utils.c); SDL shows
// no dialog for others and reports that only to the dialog's callback.
bool is_filter_pattern(std::string_view patterns) {
  if (patterns == "*") {
    return true;
  }
  if (patterns.empty() || patterns.front() == ';' || patterns.back() == ';') {
    return false;
  }
  char previous = '\0';
  for (const char c : patterns) {
    if (c == ';') {
      if (previous == ';') {
        return false;
      }
    } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
      return false;
    }
    previous = c;
  }
  return true;
}

}  // namespace

// Between the panel and its dialog's callback, which may outlive the panel.
struct FilePanel::Shared {
  std::atomic<bool> dropped{false};
  std::atomic<bool> done{false};
};

namespace {

// \a path as std::filesystem::path, read as UTF-8 on every system; empty
// if the system cannot take it (details::path_from_utf8()).
std::filesystem::path path_of(std::string_view path) {
  return ngui::details::path_from_utf8(path).value_or(std::filesystem::path());
}

std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

// Whether every filter of \a filters is one every platform's dialog takes
// (is_filter_pattern()).
std::expected<void, Error> check_filters(
    const std::vector<std::pair<std::string, std::string>>& filters) {
  for (const auto& [name, patterns] : filters) {
    if (!is_filter_pattern(patterns)) {
      return failure(
          ErrorCode::invalid_argument,
          "the filter \"" + name +
              "\" has \""
              // An error message.
              // NOLINTNEXTLINE(performance-inefficient-string-concatenation)
              + patterns + R"(", not extensions like "png;jpg" or "*")");
    }
  }
  return {};
}

// Where a save dialog starts: \a save_text in \a directory.
std::string save_location(const std::string& directory,
                          const std::string& save_text) {
  // a directory or name the system cannot take leaves the name out
  const std::filesystem::path directory_path = path_of(directory);
  const std::filesystem::path name = path_of(save_text);
  if (directory.empty()) {
    return save_text;
  }
  if (!directory_path.empty() && !name.empty()) {
    return utf8(directory_path / name);
  }
  return directory;
}

// Sends what the dialog chose to \a target, then B_CANCEL as the panel
// closes.
void send_dialog_result(const Messenger& target, const Message& message,
                        FilePanelMode mode, const void* source,
                        const platform::extension::FileDialogResult& result) {
  if (result.has_value() && !result->empty()) {
    Message chosen = message;
    if (mode == FilePanelMode::save) {
      const std::filesystem::path path = path_of(result->front());
      (void)chosen.add_string("directory", utf8(path.parent_path()));
      (void)chosen.add_string("name", utf8(path.filename()));
    } else {
      for (const std::string& path : *result) {
        (void)chosen.add_string("paths", path);
      }
    }
    (void)target.send_message(chosen);
  }

  // TFilePanel::quit_requested(): B_CANCEL as the panel closes
  Message cancel = message;
  cancel.what = msg_cancel;
  (void)cancel.add_int32("old_what", static_cast<std::int32_t>(message.what));
  (void)cancel.add_pointer("source", source);
  if (!result.has_value()) {
    (void)cancel.add_string("error", result.error().message);
  }
  (void)target.send_message(cancel);
}

}  // namespace

FilePanel::FilePanel(FilePanelMode mode, Messenger target,
                     std::string_view directory, NodeFlavors node_flavors,
                     bool allow_multiple_selection,
                     std::unique_ptr<Message> message, bool modal,
                     bool hide_when_done)
    : mode_(mode),
      target_(std::move(target)),
      directory_(directory),
      flavors_(node_flavors),
      multiple_(allow_multiple_selection),
      message_(std::move(message)),
      modal_(modal),
      hide_when_done_(hide_when_done) {}

FilePanel::~FilePanel() = default;

std::expected<void, Error> FilePanel::show() {
  const std::scoped_lock lock(lock_);
  if (showing_ != nullptr && !showing_->done) {
    return {};
  }
  if (auto checked = check_filters(filters_); !checked.has_value()) {
    return checked;
  }

  const ngui::details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return failure(ErrorCode::not_supported, "no platform");
  }

  platform::extension::FileDialogSpec spec;
  if (mode_ == FilePanelMode::save) {
    spec.kind = platform::extension::FileDialogSpec::Kind::save;
  } else if (flavors_ == NodeFlavors(NodeFlavor::directory)) {
    spec.kind = platform::extension::FileDialogSpec::Kind::folder;
  }
  spec.title = title_;
  spec.accept_label = accept_label_;
  spec.cancel_label = cancel_label_;
  spec.location = directory_;
  if (mode_ == FilePanelMode::save && !save_text_.empty()) {
    spec.location = save_location(directory_, save_text_);
  }
  spec.filters = filters_;
  spec.many = mode_ == FilePanelMode::open && multiple_;
  // Haiku's modal panel: modal to the window whose thread shows it
  if (modal_) {
    if (Window* window =
            ngui::details::WidgetWindowAccess::dispatching_window()) {
      spec.parent = ngui::details::WidgetWindowAccess::platform_window(*window);
    }
  }

  const Message message =
      message_ != nullptr
          ? *message_
          : Message(mode_ == FilePanelMode::save ? msg_save_requested
                                                 : msg_refs_received);
  auto shared = std::make_shared<Shared>();
  const Messenger target = target_;
  const FilePanelMode mode = mode_;
  const void* source = this;
  auto done = [shared, target, message, mode,
               source](platform::extension::FileDialogResult result) {
    const bool dropped = shared->dropped;
    shared->done = true;
    if (dropped || !target.is_valid()) {
      return;
    }

    send_dialog_result(target, message, mode, source, result);
  };

  showing_ = shared;
  if (auto shown = platform->show_file_dialog(spec, std::move(done));
      !shown.has_value()) {
    showing_.reset();
    return shown;
  }
  return {};
}

void FilePanel::hide() {
  const std::scoped_lock lock(lock_);
  if (showing_ != nullptr) {
    showing_->dropped = true;
    showing_.reset();
  }
}

bool FilePanel::is_showing() const {
  const std::scoped_lock lock(lock_);
  return showing_ != nullptr && !showing_->done;
}

FilePanelMode FilePanel::panel_mode() const { return mode_; }

void FilePanel::set_target(Messenger target) {
  const std::scoped_lock lock(lock_);
  target_ = std::move(target);
}

void FilePanel::set_message(std::unique_ptr<Message> message) {
  const std::scoped_lock lock(lock_);
  message_ = std::move(message);
}

void FilePanel::set_save_text(std::string_view text) {
  const std::scoped_lock lock(lock_);
  save_text_ = text;
}

void FilePanel::set_button_label(FilePanelButton button,
                                 std::string_view label) {
  const std::scoped_lock lock(lock_);
  (button == FilePanelButton::default_button ? accept_label_ : cancel_label_) =
      label;
}

void FilePanel::set_node_flavors(NodeFlavors flavors) {
  const std::scoped_lock lock(lock_);
  flavors_ = flavors;
}

void FilePanel::set_panel_directory(std::string_view directory) {
  const std::scoped_lock lock(lock_);
  directory_ = directory;
}

std::string FilePanel::panel_directory() const {
  const std::scoped_lock lock(lock_);
  return directory_;
}

void FilePanel::set_hide_when_done(bool hide_when_done) {
  const std::scoped_lock lock(lock_);
  hide_when_done_ = hide_when_done;
}

bool FilePanel::hides_when_done() const {
  const std::scoped_lock lock(lock_);
  return hide_when_done_;
}

void FilePanel::set_title(std::string_view title) {
  const std::scoped_lock lock(lock_);
  title_ = title;
}

void FilePanel::add_filter(std::string_view name, std::string_view patterns) {
  const std::scoped_lock lock(lock_);
  filters_.emplace_back(name, patterns);
}

void FilePanel::clear_filters() {
  const std::scoped_lock lock(lock_);
  filters_.clear();
}

}  // namespace ngui::widgets
