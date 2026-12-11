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
// See FilePanel.h for the differences.

#include <libngui/widgets/file_panel.hpp>

#include <filesystem>
#include <string>
#include <string_view>

#include <libngui/app_defs.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/window.hpp>

#include <libngui/private/application_private.hpp>
#include <libngui/private/utf8_path.hpp>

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
// if the system cannot take it (detail::PathFromUtf8()).
std::filesystem::path path_of(std::string_view path) {
  return detail::PathFromUtf8(path).value_or(std::filesystem::path());
}

std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

}  // namespace

FilePanel::FilePanel(FilePanelMode mode, BMessenger target,
                     std::string_view directory, NodeFlavors node_flavors,
                     bool allow_multiple_selection,
                     std::unique_ptr<BMessage> message, bool modal,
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
  std::scoped_lock lock(lock_);
  if (showing_ != nullptr && !showing_->done) {
    return {};
  }
  for (const auto& [name, patterns] : filters_) {
    if (!is_filter_pattern(patterns)) {
      return Failure(
          ErrorCode::InvalidArgument,
          "the filter \"" + name +
              "\" has \""
              // An error message.
              // NOLINTNEXTLINE(performance-inefficient-string-concatenation)
              + patterns + "\", not extensions like \"png;jpg\" or \"*\"");
    }
  }

  const detail::PlatformUse use;
  platform::extension::Platform* platform = use.Get();
  if (platform == nullptr) {
    return Failure(ErrorCode::NotSupported, "no platform");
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
    // a directory or name the system cannot take leaves the name out
    const std::filesystem::path directory = path_of(directory_);
    const std::filesystem::path name = path_of(save_text_);
    if (directory_.empty()) {
      spec.location = save_text_;
    } else if (!directory.empty() && !name.empty()) {
      spec.location = utf8(directory / name);
    }
  }
  spec.filters = filters_;
  spec.many = mode_ == FilePanelMode::open && multiple_;
  // Haiku's modal panel: modal to the window whose thread shows it
  if (modal_) {
    if (BWindow* window = BWindow::_DispatchingWindow()) {
      spec.parent = window->fPlatformWindow.get();
    }
  }

  BMessage message = message_ != nullptr ? *message_
                                         : BMessage(mode_ == FilePanelMode::save
                                                        ? kSaveRequested
                                                        : kRefsReceived);
  auto shared = std::make_shared<Shared>();
  const BMessenger target = target_;
  const FilePanelMode mode = mode_;
  const void* source = this;
  auto done = [shared, target, message, mode,
               source](platform::extension::FileDialogResult result) {
    const bool dropped = shared->dropped;
    shared->done = true;
    if (dropped || !target.IsValid()) {
      return;
    }

    if (result.has_value() && !result->empty()) {
      BMessage chosen = message;
      if (mode == FilePanelMode::save) {
        const std::filesystem::path path = path_of(result->front());
        (void)chosen.AddString("directory", utf8(path.parent_path()));
        (void)chosen.AddString("name", utf8(path.filename()));
      } else {
        for (const std::string& path : *result) {
          (void)chosen.AddString("paths", path);
        }
      }
      (void)target.SendMessage(chosen);
    }

    // TFilePanel::QuitRequested(): B_CANCEL as the panel closes
    BMessage cancel = message;
    cancel.what = kCancel;
    (void)cancel.AddInt32("old_what", static_cast<std::int32_t>(message.what));
    (void)cancel.AddPointer("source", source);
    if (!result.has_value()) {
      (void)cancel.AddString("error", result.error().message);
    }
    (void)target.SendMessage(cancel);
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
  std::scoped_lock lock(lock_);
  if (showing_ != nullptr) {
    showing_->dropped = true;
    showing_.reset();
  }
}

bool FilePanel::is_showing() const {
  std::scoped_lock lock(lock_);
  return showing_ != nullptr && !showing_->done;
}

FilePanelMode FilePanel::panel_mode() const { return mode_; }

void FilePanel::set_target(BMessenger target) {
  std::scoped_lock lock(lock_);
  target_ = std::move(target);
}

void FilePanel::set_message(std::unique_ptr<BMessage> message) {
  std::scoped_lock lock(lock_);
  message_ = std::move(message);
}

void FilePanel::set_save_text(std::string_view text) {
  std::scoped_lock lock(lock_);
  save_text_ = text;
}

void FilePanel::set_button_label(FilePanelButton button,
                                 std::string_view label) {
  std::scoped_lock lock(lock_);
  (button == FilePanelButton::default_button ? accept_label_ : cancel_label_) =
      label;
}

void FilePanel::set_node_flavors(NodeFlavors flavors) {
  std::scoped_lock lock(lock_);
  flavors_ = flavors;
}

void FilePanel::set_panel_directory(std::string_view directory) {
  std::scoped_lock lock(lock_);
  directory_ = directory;
}

std::string FilePanel::panel_directory() const {
  std::scoped_lock lock(lock_);
  return directory_;
}

void FilePanel::set_hide_when_done(bool hide_when_done) {
  std::scoped_lock lock(lock_);
  hide_when_done_ = hide_when_done;
}

bool FilePanel::hides_when_done() const {
  std::scoped_lock lock(lock_);
  return hide_when_done_;
}

void FilePanel::set_title(std::string_view title) {
  std::scoped_lock lock(lock_);
  title_ = title;
}

void FilePanel::add_filter(std::string_view name, std::string_view patterns) {
  std::scoped_lock lock(lock_);
  filters_.emplace_back(name, patterns);
}

void FilePanel::clear_filters() {
  std::scoped_lock lock(lock_);
  filters_.clear();
}

}  // namespace ngui::widgets
