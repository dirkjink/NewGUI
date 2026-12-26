// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Handler: receives messages in a looper.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message_filter.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ngui {

class Handler;
class Looper;
class Message;

namespace details {
// Internal: the token of \a handler, which no other handler of the process
// gets; ADR-150 tells views apart by it.
[[nodiscard]] std::int64_t handler_token(const Handler& handler);
}  // namespace details

/// Something that receives messages in a looper, as Haiku's
/// BHandler: a looper calls message_received() on its thread. A handler that
/// does not handle a message passes it to its next handler.
///
/// A looper does not own its handlers; a handler that is destroyed leaves
/// its looper. Leaving changes the looper, which belongs to the looper's thread
/// once it runs (Looper): a handler is destroyed on the thread of its looper,
/// or after it was removed from the looper there. On another thread it is a
/// programming error that cannot be ignored, since the looper keeps the
/// handler and may be calling it; Looper::remove_handler() asserts it in a
/// debug build. It owns its filters. Differences to Haiku: no observers
/// (StartWatching(), SendNotices()); a handler tells others with messages.
///
/// Threads (\ref threads): a handler in a looper is on the looper's thread,
/// one in no looper belongs to the thread that uses it. The members that
/// change it (set_name(), add_filter(), remove_filter() and
/// set_next_handler()) check the thread, since the looper's thread reads the
/// name, the filters and the chain while it dispatches: from another thread
/// they assert in a debug build and change nothing (ADR-138), add_filter() and
/// remove_filter() return nullptr. The members that only read are not
/// checked; from another thread they are a data race.
///
/// **Scripting** (specification 20.7): a message with specifiers is
/// resolved by the looper before it is handled; each handler on the way
/// turns the current specifier into the handler that holds the property
/// (resolve_specifier()), the last one handles the message. Every handler
/// answers msg_get_property for "Suites" and "InternalName" and
/// msg_get_supported_suites, and replies msg_message_not_understood to a
/// scripting message nobody handles.
class LIBNGUI_EXPORT Handler {
 public:
  /// A handler outside any looper.
  /// \param name Its name (name()); may be empty.
  explicit Handler(std::string_view name = {});
  /// Leaves its looper; on the looper's thread once the looper runs (see the
  /// class description).
  virtual ~Handler();

  /// Not copyable.
  Handler(const Handler&) = delete;
  /// Not copyable.
  Handler& operator=(const Handler&) = delete;
  Handler(Handler&&) = delete;
  Handler& operator=(Handler&&) = delete;

  /// Handles \a message; the default answers the scripting messages of Handler
  /// and passes the rest to the next handler.
  /// \param message The message to handle; owned by the looper, not nullptr.
  virtual void message_received(Message* message);
  /// The handler for the current specifier of \a message (\a index,
  /// \a specifier with its \a form and \a property): this one if it has the
  /// property, another one after pop_specifier() if the specifier names it, or
  /// nullptr after replying an error. The default knows the properties of
  /// Handler.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return The handler that resolves the specifier, or nullptr after an error
  /// was replied to \a message.
  virtual Handler* resolve_specifier(Message* message, std::int32_t index,
                                     const Message& specifier,
                                     std::uint32_t form,
                                     std::string_view property);
  /// Adds the suites ("suite/vnd.Be-handler") and the property tables
  /// ("messages") it understands; a subclass adds its own and calls this.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] virtual std::expected<void, Error> get_supported_suites(
      Message* data);

  /// The looper it belongs to, nullptr if none.
  /// \return The looper; nullptr if the handler is in none.
  [[nodiscard]] Looper* looper() const;
  /// Its name.
  /// \return The name; empty if none was given.
  [[nodiscard]] const std::string& name() const;
  /// Renames it.
  /// \param name The new name; may be empty.
  void set_name(std::string_view name);
  /// Where unhandled messages go; add_handler() makes it the looper.
  /// \return The next handler; nullptr if there is none.
  [[nodiscard]] Handler* next_handler() const;
  /// Changes the next handler; it must be in the same looper. The looper keeps
  /// the link valid: a handler that leaves it or is destroyed is taken out of
  /// the chain, and those that passed on to it pass on to the looper (the
  /// looper itself to nobody). Between two handlers that are in no looper
  /// nothing does, and add_handler() replaces such a link by the looper.
  ///
  /// The chain must end: a handler that passes on to this one, directly or
  /// through others, cannot be its next handler, nor can the handler itself.
  /// Since add_handler() lets every handler pass on to the looper, give a
  /// handler another next handler (or none) before the looper passes on to
  /// it.
  /// \param handler The new next handler, or nullptr for none; not owned. A
  /// handler of another looper, and one that would close a circle, is
  /// ignored (and asserts in a debug build, ADR-138).
  void set_next_handler(Handler* handler);

  /// Adds a filter for the messages to this handler, after the others; returns
  /// it, nullptr for nullptr.
  /// \param filter The filter, taken over by the handler.
  /// \return The filter, owned by the handler; nullptr if \a filter was
  /// nullptr.
  MessageFilter* add_filter(std::unique_ptr<MessageFilter> filter);
  /// Takes \a filter back; nullptr if it is not here.
  /// \param filter The filter to remove.
  /// \return The filter, owned by the caller again; nullptr if it is not one of
  /// this handler's.
  [[nodiscard]] std::unique_ptr<MessageFilter> remove_filter(
      MessageFilter* filter);
  /// Its filters, in order.
  /// \return The filters in the order they run; owned by the handler. Empty if
  /// there are none.
  [[nodiscard]] std::vector<MessageFilter*> filter_list();
  /// As above, for a handler that is only read (ADR-162).
  /// \return The filters in the order they run; owned by the handler. Empty if
  /// there are none.
  [[nodiscard]] std::vector<const MessageFilter*> filter_list() const;

 private:
  friend class Looper;
  friend class Messenger;
  friend class Window;
  friend std::int64_t details::handler_token(const Handler& handler);

  // Whether the call comes from the thread of the handler's looper, or the
  // handler is in none.
  [[nodiscard]] bool on_looper_thread() const;

  std::string name_;
  Looper* looper_ = nullptr;
  Handler* next_handler_ = nullptr;
  std::int64_t token_;
  std::vector<std::unique_ptr<MessageFilter>> filters_;
};

inline std::int64_t details::handler_token(const Handler& handler) {
  return handler.token_;
}

}  // namespace ngui
