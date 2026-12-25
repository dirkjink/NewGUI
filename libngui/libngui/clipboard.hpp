// SPDX-FileCopyrightText: 2001-2005 Haiku Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Clipboard: data shared between applications, by MIME type.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ngui {

/// A clipboard (Haiku's BClipboard): a Message whose fields are named by MIME
/// type, with data of TypeCode::mime, e.g. "text/plain" with UTF-8 text. lock()
/// fetches its content, data() gives the message to read or, after clear(), to
/// fill, commit() publishes it; unlock() ends.
///
/// Clipboards of the same name share their content within the process. system()
/// is the system clipboard (Haiku's be_clipboard): with a platform
/// (Application::use_platform()) its content is the window system's, so it
/// reaches other applications; without one it stays in the process.
///
/// Differences to Haiku: no watching (StartWatching(), B_CLIPBOARD_CHANGED) and
/// no DataSource(); the counts count the commits of this process; a nested
/// lock() does not fetch the content again; a commit() the window system
/// refuses changes nothing in the process either.
class LIBNGUI_EXPORT Clipboard {
 public:
  /// The clipboard \a name ("system" is the system's).
  /// \param name The clipboard's name; clipboards of the same name share their
  /// content within the process, "system" is the system clipboard.
  explicit Clipboard(std::string_view name);
  /// Default.
  ~Clipboard();
  Clipboard(const Clipboard&) = delete;
  Clipboard& operator=(const Clipboard&) = delete;
  Clipboard(Clipboard&&) = delete;
  Clipboard& operator=(Clipboard&&) = delete;

  /// Its name.
  /// \return The name given to the constructor.
  [[nodiscard]] const std::string& name() const;
  /// The count of the content last fetched.
  /// \return The commit count of this name when lock() or revert() last fetched
  /// the content, or after this clipboard's own last commit(); 0 before any.
  [[nodiscard]] std::uint32_t local_count() const;
  /// The count of the content now: it grows with each commit() of a clipboard
  /// of this name.
  /// \return The number of commits to clipboards of this name in this process.
  [[nodiscard]] std::uint32_t system_count() const;

  /// Locks it and fetches the content; recursive. A nested lock keeps the
  /// content as it is, uncommitted changes included (Haiku fetches it
  /// again).
  /// \return true once the calling thread holds the lock, always: it waits as
  /// Locker::lock() does. The result is kept for Haiku's
  /// `if (clipboard->Lock())`.
  bool lock();
  /// Unlocks it.
  void unlock();
  /// Whether the calling thread holds the lock.
  /// \return true if the calling thread holds the lock, false otherwise.
  [[nodiscard]] bool is_locked() const;

  /// Empties data(); while locked.
  /// \return Nothing on success, or ErrorCode::invalid_argument if the
  /// clipboard is not locked.
  [[nodiscard]] std::expected<void, Error> clear();
  /// Publishes data(); while locked.
  /// \return Nothing on success; ErrorCode::invalid_argument if the clipboard
  /// is not locked, or the platform's error if setting the system clipboard
  /// failed; the clipboards of this name in the process then keep their
  /// content too.
  [[nodiscard]] std::expected<void, Error> commit();
  /// As commit(); with \a fail_if_changed it fails (conflict) if the content
  /// changed since it was fetched (NewGUI: Haiku gave B_BAD_VALUE, as for a
  /// clipboard that is not locked). Commits to one name are one after the
  /// other: of two that fetched the same content, the second sees the first.
  /// \param fail_if_changed Whether to fail if another commit to a clipboard of
  /// this name happened since the content was fetched; false is commit().
  /// \return Nothing on success; ErrorCode::invalid_argument if the clipboard
  /// is not locked, ErrorCode::conflict if, with \a fail_if_changed, the
  /// content changed; or the platform's error if setting the system clipboard
  /// failed.
  [[nodiscard]] std::expected<void, Error> commit(bool fail_if_changed);
  /// Fetches the content again, dropping changes.
  /// \return Nothing on success, or ErrorCode::invalid_argument if the
  /// clipboard is not locked.
  [[nodiscard]] std::expected<void, Error> revert();

  /// The content; nullptr unless locked.
  /// \return The clipboard's message, owned by the clipboard; nullptr unless
  /// the calling thread holds the lock.
  [[nodiscard]] Message* data();
  /// As above, for a clipboard that is only read (ADR-162).
  /// \return The clipboard's message, owned by the clipboard; nullptr unless
  /// the calling thread holds the lock.
  [[nodiscard]] const Message* data() const;

  /// The system clipboard (Haiku's be_clipboard).
  /// \return The process-wide clipboard named "system"; it lives until the
  /// process ends.
  [[nodiscard]] static Clipboard& system();

 private:
  struct Store;

  void download_from_system();
  [[nodiscard]] std::expected<void, Error> upload_to_system();

  std::string name_;
  std::shared_ptr<Store> store_;
  Message data_;
  Locker lock_;
  std::uint32_t count_ = 0;
};

}  // namespace ngui
