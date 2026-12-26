// SPDX-FileCopyrightText: 2001-2005 Haiku Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Gabe Yoder <gyoder@stny.rr.com>
//
// SPDX-License-Identifier: MIT

// After Haiku's src/kits/app/Clipboard.cpp (commit b1d497bb69): its
// interface, with the content kept in the process per name (Haiku: by the
// registrar) and, for the system clipboard, in the platform's clipboard
// (see the class Clipboard).

#include <libngui/clipboard.hpp>

#include <libngui/autolock.hpp>
#include <libngui/error.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

constexpr std::string_view system_name = "system";

}  // namespace

// What the clipboards of one name share.
struct Clipboard::Store {
  std::mutex lock;
  Message data;
  std::uint32_t count = 0;
  // One commit to the name at a time, from its check of the count to the
  // new content (ClipboardTest.OfTwoConditionalCommitsAtOnceOneSucceeds). A
  // Locker, not a std::mutex: the holder may be waiting for the main thread in
  // set_clipboard(), and only a Locker's wait serves that work there
  // (details::WaitingWork).
  Locker committing{"clipboard commit"};

  static std::shared_ptr<Store> named(std::string_view name) {
    static std::mutex lock;
    static std::map<std::string, std::weak_ptr<Store>, std::less<>> stores;
    const std::scoped_lock guard(lock);
    const auto found = stores.find(name);
    if (found != stores.end()) {
      if (std::shared_ptr<Store> store = found->second.lock()) {
        return store;
      }
    }
    auto store = std::make_shared<Store>();
    stores[std::string(name)] = store;
    return store;
  }
};

Clipboard::Clipboard(std::string_view name)
    : name_(name), store_(Store::named(name)) {}

Clipboard::~Clipboard() = default;

const std::string& Clipboard::name() const { return name_; }

std::uint32_t Clipboard::local_count() const {
  // NewGUI: count_ is written under the store's lock, by any thread.
  const std::scoped_lock guard(store_->lock);
  return count_;
}

std::uint32_t Clipboard::system_count() const {
  const std::scoped_lock guard(store_->lock);
  return store_->count;
}

bool Clipboard::lock() {
  // NewGUI: a nested lock keeps the content the outer holder may be filling;
  // Haiku fetches it again and drops what was not committed.
  const bool nested = lock_.is_locked();
  // NewGUI: the holder may be waiting for the main thread, in clipboard()
  // or set_clipboard() of a platform that runs them there; on the main
  // thread this wait serves that work (details::WaitingWork).
  if (!lock_.lock()) {
    return false;
  }

  if (!nested) {
    download_from_system();
  }
  return true;
}

void Clipboard::unlock() { lock_.unlock(); }

bool Clipboard::is_locked() const { return lock_.is_locked(); }

std::expected<void, Error> Clipboard::clear() {
  if (!is_locked()) {
    return failure(ErrorCode::invalid_argument, "the clipboard is not locked");
  }

  data_.make_empty();
  return {};
}

std::expected<void, Error> Clipboard::commit() { return commit(false); }

std::expected<void, Error> Clipboard::commit(bool fail_if_changed) {
  if (!is_locked()) {
    return failure(ErrorCode::invalid_argument, "the clipboard is not locked");
  }

  // NewGUI: the check and the publishing are one step among the clipboards
  // of the name; two commits that both saw the old count would otherwise
  // both pass, and the second would replace the first's content unnoticed.
  const Autolock commit(store_->committing);
  if (fail_if_changed && system_count() != count_) {
    // NewGUI: a code of its own, so that a caller can tell a conflict from
    // a misuse (ADR-138)
    return failure(ErrorCode::conflict, "the clipboard changed");
  }

  return upload_to_system();
}

std::expected<void, Error> Clipboard::revert() {
  if (!is_locked()) {
    return failure(ErrorCode::invalid_argument, "the clipboard is not locked");
  }

  download_from_system();
  return {};
}

Message* Clipboard::data() { return is_locked() ? &data_ : nullptr; }

const Message* Clipboard::data() const {
  return is_locked() ? &data_ : nullptr;
}

Clipboard& Clipboard::system() {
  static Clipboard system(system_name);
  return system;
}

void Clipboard::download_from_system() {
  // The system clipboard comes from the platform, if it has one.
  const details::PlatformUse use;
  const platform::extension::Platform* platform =
      name_ == system_name ? use.get() : nullptr;
  // NewGUI: the content and its count are taken as one state. The platform
  // is asked without the store's lock (it may answer on the main thread,
  // which another holder of that lock could be waiting for), so a commit of
  // another clipboard of the name may pass the fetch: what was fetched is
  // older than that commit then, and under its count it would let a
  // conditional commit replace the new content without a conflict. The
  // count tells; the fetch is made again until no commit passed it.
  for (;;) {
    std::uint32_t before = 0;
    {
      const std::scoped_lock guard(store_->lock);
      before = store_->count;
    }
    std::optional<Message> content;
    if (platform != nullptr) {
      if (auto data = platform->clipboard()) {
        content.emplace();
        for (const auto& [mime, bytes] : *data) {
          (void)content->add_data(mime, TypeCode::mime, bytes);
        }
      }
    }

    const std::scoped_lock guard(store_->lock);
    if (store_->count != before) {
      continue;
    }
    if (content.has_value()) {
      store_->data = std::move(*content);
    }
    data_ = store_->data;
    count_ = store_->count;
    return;
  }
}

std::expected<void, Error> Clipboard::upload_to_system() {
  // NewGUI: the window system first, then the process; a failure leaves
  // both as they were, instead of a commit within the process that reports
  // an error.
  const details::PlatformUse use;
  platform::extension::Platform* platform =
      name_ == system_name ? use.get() : nullptr;
  if (platform != nullptr) {
    platform::extension::ClipboardData data;
    for (const FieldInfo& field : data_.fields(TypeCode::mime)) {
      if (auto bytes = data_.find_data(field.name, TypeCode::mime)) {
        data.emplace_back(field.name,
                          std::vector<std::byte>(bytes->begin(), bytes->end()));
      }
    }
    if (auto result = platform->set_clipboard(data);
        !result.has_value() &&
        result.error().code != ErrorCode::not_supported) {
      return result;
    }
  }

  const std::scoped_lock guard(store_->lock);
  store_->data = data_;
  store_->count++;
  count_ = store_->count;
  return {};
}

}  // namespace ngui
