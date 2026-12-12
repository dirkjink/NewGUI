/*
 * Copyright 2001-2005, Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>
#include <libngui/support_defs.hpp>

namespace ngui {

/*! A clipboard (Haiku's BClipboard): a Message whose fields are named by
    MIME type, with data of TypeCode::mime, e.g. "text/plain" with UTF-8
    text. lock() fetches its content, data() gives the message to read or,
    after clear(), to fill, commit() publishes it; unlock() ends.

    Clipboards of the same name share their content within the process.
    system() is the system clipboard (Haiku's be_clipboard): with a
    platform (Application::use_platform()) its content is the window
    system's, so it reaches other applications; without one it stays in
    the process.

    Differences to Haiku: no watching (StartWatching(), B_CLIPBOARD_CHANGED)
    and no DataSource(); the counts count the commits of this process.
*/
class NGUI_EXPORT Clipboard {
 public:
  explicit Clipboard(std::string_view name);
  /*!< The clipboard \a name ("system" is the system's). */
  ~Clipboard();
  /*!< Default. */
  Clipboard(const Clipboard&) = delete;
  Clipboard& operator=(const Clipboard&) = delete;

  const std::string& name() const;
  /*!< Its name. */
  std::uint32_t local_count() const;
  /*!< The count of the content last fetched. */
  std::uint32_t system_count() const;
  /*!< The count of the content now: it grows with each
       commit() of a clipboard of this name. */

  bool lock();
  /*!< Locks it and fetches the content; recursive. */
  void unlock();
  /*!< Unlocks it. */
  bool is_locked() const;
  /*!< Whether the calling thread holds the lock. */

  std::expected<void, Error> clear();
  /*!< Empties data(); while locked. */
  std::expected<void, Error> commit();
  /*!< Publishes data(); while locked. */
  std::expected<void, Error> commit(bool fail_if_changed);
  /*!< As commit(); with \a failIfChanged it fails
       (invalid_argument) if the content changed since it was
       fetched. */
  std::expected<void, Error> revert();
  /*!< Fetches the content again, dropping changes. */

  Message* data() const;
  /*!< The content; nullptr unless locked. */

  static Clipboard& system();
  /*!< The system clipboard (Haiku's be_clipboard). */

 private:
  struct Store;

  void download_from_system();
  std::expected<void, Error> upload_to_system();

  std::string name_;
  std::shared_ptr<Store> store_;
  mutable Message data_;
  Locker lock_;
  std::uint32_t count_ = 0;
};

}  // namespace ngui
