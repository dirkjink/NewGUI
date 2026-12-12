/*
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
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message_filter.hpp>

namespace ngui {

class Looper;
class Message;

/*! Something that receives messages in a looper (module G3), as Haiku's
    Handler: a looper calls message_received() on its thread. A handler that
    does not handle a message passes it to its next handler.

    A looper does not own its handlers; a handler that is destroyed leaves
    its looper. It owns its filters. Observers come later.

    **Scripting** (specification 20.7): a message with specifiers is
    resolved by the looper before it is handled; each handler on the way
    turns the current specifier into the handler that holds the property
    (resolve_specifier()), the last one handles the message. Every handler
    answers msg_get_property for "Suites" and "InternalName" and
    msg_get_supported_suites, and replies msg_message_not_understood to a
   scripting message nobody handles.
*/
class LIBNGUI_EXPORT Handler {
 public:
  explicit Handler(std::string_view name = {});
  /*!< A handler outside any looper. */
  virtual ~Handler();
  /*!< Leaves its looper. */

  Handler(const Handler&) = delete;
  /*!< Not copyable. */
  Handler& operator=(const Handler&) = delete;
  /*!< Not copyable. */

  virtual void message_received(Message* message);
  /*!< Handles \a message; the default answers the
       scripting messages of Handler and passes the rest to
       the next handler. */
  virtual Handler* resolve_specifier(Message* message, std::int32_t index,
                                     const Message& specifier,
                                     std::uint32_t form,
                                     std::string_view property);
  /*!< The handler for the current specifier of
       \a message (\a index, \a specifier with its \a form
       and \a property): this one if it has the property,
       another one after pop_specifier() if the specifier
       names it, or nullptr after replying an error. The
       default knows the properties of Handler. */
  virtual std::expected<void, Error> get_supported_suites(Message* data);
  /*!< Adds the suites ("suite/vnd.Be-handler") and the
       property tables ("messages") it understands; a
       subclass adds its own and calls this. */

  Looper* looper() const;
  /*!< The looper it belongs to, nullptr if none. */
  const std::string& name() const;
  /*!< Its name. */
  void set_name(std::string_view name);
  /*!< Renames it. */
  Handler* next_handler() const;
  /*!< Where unhandled messages go; add_handler() makes it
       the looper. */
  void set_next_handler(Handler* handler);
  /*!< Changes the next handler; it must be in the same
       looper. */

  MessageFilter* add_filter(std::unique_ptr<MessageFilter> filter);
  /*!< Adds a filter for the messages to this handler, after
       the others; returns it, nullptr for nullptr. */
  std::unique_ptr<MessageFilter> remove_filter(MessageFilter* filter);
  /*!< Takes \a filter back; nullptr if it is not here. */
  std::vector<MessageFilter*> filter_list() const;
  /*!< Its filters, in order. */

 private:
  friend class Looper;
  friend class Messenger;
  friend class Window;

  std::string name_;
  Looper* looper_ = nullptr;
  Handler* next_handler_ = nullptr;
  std::int32_t token_;
  std::vector<std::unique_ptr<MessageFilter>> filters_;
};

}  // namespace ngui
