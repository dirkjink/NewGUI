/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief FilePanel: a window to choose files to open or a place to save to.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

/// What a file panel is for (Haiku's file_panel_mode).
enum class FilePanelMode : std::uint8_t {
  open,  ///< B_OPEN_PANEL: existing files (or folders).
  save   ///< B_SAVE_PANEL: a file to save to.
};

/// A button of a file panel (Haiku's file_panel_button).
enum class FilePanelButton : std::uint8_t {
  cancel,         ///< B_CANCEL_BUTTON
  default_button  ///< B_DEFAULT_BUTTON: Open or Save.
};

/// The kinds of nodes an open panel picks (Haiku's node_flavor); the values are
/// Haiku's.
enum class NodeFlavor : std::uint32_t {
  file = 0x01,      ///< B_FILE_NODE
  symlink = 0x02,   ///< B_SYMLINK_NODE
  directory = 0x04  ///< B_DIRECTORY_NODE
};
LIBNGUI_FLAG_ENUM(NodeFlavor)

/// A set of NodeFlavor.
using NodeFlavors = Flags<NodeFlavor>;

/// A panel to choose files to open or a file to save (Haiku's BFilePanel),
/// shown as the system's own file dialog (module P2). show() returns at once;
/// the choice arrives at the target as a message, as with Haiku:
///
/// - Open: the panel's message (msg_refs_received by default) with the chosen
///   paths in "paths" (UTF-8; Haiku: entry_refs in "refs").
/// - Save: the panel's message (msg_save_requested by default) with the folder
///   in "directory" and the file name in "name" (strings; Haiku: an
///   entry_ref and a string).
/// - Then, as the dialog closes, msg_cancel: a copy of the panel's message
///   with what msg_cancel, "old_what" (its what) and "source" (a pointer to
///   the panel), also after a choice, as Haiku's panel sends it whenever
///   it is hidden.
///
/// Differences to Haiku: the dialog is the system's (with SDL: Windows' and
/// macOS' own, under Linux the xdg-desktop-portal's, without a portal
/// zenity's), so there is no BRefFilter, Window() or SelectionChanged(), no
/// Rewind() or GetNextSelectedRef(); filters by file name pattern
/// (add_filter()) take the place of BRefFilter. A dialog cannot be closed by
/// the program: after hide() its result is dropped. The dialog always closes
/// when done (hide_when_done is kept for the API). An open panel whose only
/// flavor is NodeFlavor::directory picks folders. The panel may be destroyed
/// while its dialog shows; the result then still goes to the target. show()
/// returns not_supported without a platform that has file dialogs,
/// invalid_argument for a filter that is no list of extensions (add_filter());
/// a system without dialogs (Linux without portal and zenity) answers with
/// msg_cancel and "error". Thread-safe.
class LIBNGUI_EXPORT FilePanel {
 public:
  /// A panel that sends its choice to \a target (nothing without one), starting
  /// in \a directory (the platform's choice if empty). \a modal makes the
  /// dialog modal to the window whose thread calls show().
  /// \param mode Whether it opens or saves.
  /// \param target Where the choice goes; an invalid messenger for nowhere.
  /// \param directory The folder to start in, UTF-8; empty for the
  /// platform's choice.
  /// \param node_flavors What an open panel picks (set_node_flavors()).
  /// \param allow_multiple_selection Whether an open panel lets the user pick
  /// more than one.
  /// \param message The message the choice comes in, taken over; nullptr for
  /// the default.
  /// \param modal Whether the dialog is modal to the calling window.
  /// \param hide_when_done Kept for Haiku's API (set_hide_when_done()).
  explicit FilePanel(FilePanelMode mode = FilePanelMode::open,
                     Messenger target = {}, std::string_view directory = {},
                     NodeFlavors node_flavors = {},
                     bool allow_multiple_selection = true,
                     std::unique_ptr<Message> message = nullptr,
                     bool modal = false, bool hide_when_done = true);
  /// Destroys it; a dialog still showing still answers its target.
  ~FilePanel();

  FilePanel(const FilePanel&) = delete;
  FilePanel& operator=(const FilePanel&) = delete;
  FilePanel(FilePanel&&) = delete;
  FilePanel& operator=(FilePanel&&) = delete;

  /// Shows the dialog and returns at once; nothing if it shows already.
  /// not_supported without file dialogs.
  /// \return Nothing if the dialog shows (or already did);
  /// ErrorCode::not_supported without file dialogs,
  /// ErrorCode::invalid_argument for a bad filter pattern.
  [[nodiscard]] std::expected<void, Error> show();
  /// Drops the result of the dialog showing (it cannot be closed from here).
  void hide();
  /// A dialog of this panel shows.
  /// \return true while a dialog of this panel shows, false otherwise.
  [[nodiscard]] bool is_showing() const;

  /// Open or Save.
  /// \return The mode it was made with.
  [[nodiscard]] FilePanelMode panel_mode() const;
  /// Where the choice goes.
  /// \param target Where the choice goes; an invalid messenger for nowhere.
  void set_target(Messenger target);
  /// The message the choice comes in; nullptr for the default
  /// (msg_refs_received, msg_save_requested).
  /// \param message The message, taken over; nullptr for the default.
  void set_message(std::unique_ptr<Message> message);
  /// The file name a save panel suggests.
  /// \param text The file name, UTF-8.
  void set_save_text(std::string_view text);
  /// The label of a button; empty for the system's.
  /// \param button Which button.
  /// \param label The label, UTF-8; empty for the system's.
  void set_button_label(FilePanelButton button, std::string_view label);
  /// What an open panel picks: Directory alone picks folders, anything else
  /// files.
  /// \param flavors The kinds of nodes to pick.
  void set_node_flavors(NodeFlavors flavors);
  /// The folder the next dialog starts in.
  /// \param directory The folder, UTF-8; empty for the platform's choice.
  void set_panel_directory(std::string_view directory);
  /// The folder the next dialog starts in (Haiku's GetPanelDirectory()).
  /// \return The folder, UTF-8; empty if none was given.
  [[nodiscard]] std::string panel_directory() const;
  /// Kept for Haiku's API: system dialogs always close when done.
  /// \param hide_when_done The value hides_when_done() returns; it changes
  /// nothing else.
  void set_hide_when_done(bool hide_when_done);
  /// See set_hide_when_done().
  /// \return The value of the last set_hide_when_done() (or of the
  /// constructor).
  [[nodiscard]] bool hides_when_done() const;

  /// NewGUI: the dialog's title (Haiku: Window()->SetTitle()).
  /// \param title The title, UTF-8; empty for the system's.
  void set_title(std::string_view title);
  /// NewGUI: a choice of files by their extension: \a patterns like "png;jpg"
  /// or "tar.gz" (letters, digits, "-", "_" and ".", without "*."), "*" for
  /// all. show() refuses other patterns (invalid_argument), as the system's
  /// dialogs do. Instead of Haiku's BRefFilter.
  /// \param name The filter's name, shown in the dialog, e.g. "Images".
  /// \param patterns The extensions, separated by ";", or "*" for all.
  void add_filter(std::string_view name, std::string_view patterns);
  /// NewGUI: removes the filters.
  void clear_filters();

 private:
  struct Shared;

  mutable std::mutex lock_;
  FilePanelMode mode_;
  Messenger target_;
  std::string directory_;
  NodeFlavors flavors_;
  bool multiple_;
  std::unique_ptr<Message> message_;
  bool modal_;
  bool hide_when_done_;
  std::string save_text_;
  std::string title_;
  std::string accept_label_;
  std::string cancel_label_;
  std::vector<std::pair<std::string, std::string>> filters_;
  std::shared_ptr<Shared> showing_;
  // the dialog showing, shared with its callback
};

}  // namespace ngui::widgets
