// SPDX-FileCopyrightText: 2001-2014 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Erik Jaesler <erik@cgsoftware.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/app/Handler.cpp (commit
// b1d497bb69), in parts, which the comments below name.

#include <libngui/handler.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/property_info.hpp>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// Handler tokens start at 1; 0 means "the preferred handler". 64 bits, so
// that none comes twice in a process. The lower 31 bits are the id of a view
// for assistive technology (window_accessibility.cpp), which is never 0.
std::int64_t new_token() {
  static std::atomic<std::int64_t> next = 1;
  std::int64_t token = next.fetch_add(1);
  while ((token & 0x7fffffff) == 0) {
    token = next.fetch_add(1);
  }
  return token;
}

}  // namespace

Handler::Handler(std::string_view name) : name_(name), token_(new_token()) {}

Handler::~Handler() {
  if (looper_ != nullptr && looper_ != this) {
    (void)looper_->remove_handler(this);
  }
}

namespace {

// The properties of every handler (Haiku's sHandlerPropInfo, without
// "Messenger": a Messenger cannot be flattened, and remote control
// (specification 20.7) gets nothing from it).
const std::vector<PropertyInfoEntry> handler_properties = {
    {.name = "Suites",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "The suites and properties it understands.",
     .extra_data = 0,
     .types = {}},
    {.name = "InternalName",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Its name.",
     .extra_data = 0,
     .types = {TypeCode::string}},
};

// A command of scripting: without specifiers Haiku answers it with the
// handler's messenger, which NewGUI leaves out, so it is not understood.
bool is_scripting_command(std::uint32_t what) {
  return what == msg_get_property || what == msg_set_property ||
         what == msg_create_property || what == msg_delete_property ||
         what == msg_count_properties || what == msg_execute_property;
}

}  // namespace

void Handler::message_received(Message* message) {
  // Ported from Haiku: src/kits/app/Handler.cpp (commit b1d497bb69).
  switch (message->what) {
    case msg_get_property: {
      const auto specifier = message->get_current_specifier();
      if (!specifier.has_value()) {
        break;
      }
      Message reply(msg_reply);
      std::expected<void, Error> result;
      if (specifier->property == "Suites") {
        result = get_supported_suites(&reply);
      } else if (specifier->property == "InternalName") {
        result = reply.add_string("result", name());
      } else {
        break;
      }
      (void)reply.add_int32("error", scripting_status(result));
      (void)message->send_reply(reply);
      return;
    }
    case msg_get_supported_suites: {
      Message reply(msg_reply);
      (void)reply.add_int32("error",
                            scripting_status(get_supported_suites(&reply)));
      (void)message->send_reply(reply);
      return;
    }
    default:
      break;
  }

  // Unhandled: on to the next handler; at the end of the chain a
  // scripting message is answered (B_MESSAGE_NOT_UNDERSTOOD).
  if (next_handler_ != nullptr) {
    next_handler_->message_received(message);
  } else if (message->has_specifiers() || is_scripting_command(message->what)) {
    reply_scripting_error(
        *message,
        {.code = ErrorCode::bad_script_syntax,
         .message = "\"" + name() + "\" does not understand the message"});
  }
}

Handler* Handler::resolve_specifier(Message* message, std::int32_t index,
                                    const Message& /* specifier*/,
                                    std::uint32_t form,
                                    std::string_view property) {
  // Straight from the BeBook, as Haiku says.
  const PropertyInfo properties(handler_properties);
  if (properties.find_match(*message, index, form, property) >= 0) {
    return this;
  }
  reply_scripting_error(*message,
                        {.code = ErrorCode::bad_script_syntax,
                         .message = "\"" + name() + "\" has no property \"" +
                                    std::string(property) + "\""});
  return nullptr;
}

std::expected<void, Error> Handler::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-handler"); !added) {
    return added;
  }
  return data->add_message("messages",
                           PropertyInfo(handler_properties).to_message());
}

Looper* Handler::looper() const { return looper_; }

const std::string& Handler::name() const { return name_; }

void Handler::set_name(std::string_view name) {
  assert(on_looper_thread() && "Handler::set_name() from another thread");
  if (!on_looper_thread()) {
    return;
  }
  name_ = name;
}

// NewGUI: the looper's thread walks the filters and the chain while it
// dispatches; from another thread a change is a programming error, ignored
// (ADR-138), as for the looper's common filters.
bool Handler::on_looper_thread() const {
  return looper_ == nullptr || looper_->on_own_thread();
}

MessageFilter* Handler::add_filter(std::unique_ptr<MessageFilter> filter) {
  assert(on_looper_thread() && "Handler::add_filter() from another thread");
  if (filter == nullptr || !on_looper_thread()) {
    return nullptr;
  }
  filter->owner_ = this;
  filters_.push_back(std::move(filter));
  return filters_.back().get();
}

std::unique_ptr<MessageFilter> Handler::remove_filter(MessageFilter* filter) {
  assert(on_looper_thread() && "Handler::remove_filter() from another thread");
  if (!on_looper_thread()) {
    return nullptr;
  }
  const auto found = std::ranges::find_if(
      filters_, [filter](const std::unique_ptr<MessageFilter>& owned) {
        return owned.get() == filter;
      });
  if (found == filters_.end()) {
    return nullptr;
  }
  std::unique_ptr<MessageFilter> removed = std::move(*found);
  filters_.erase(found);
  removed->owner_ = nullptr;
  return removed;
}

std::vector<MessageFilter*> Handler::filter_list() {
  std::vector<MessageFilter*> filters;
  filters.reserve(filters_.size());
  for (const std::unique_ptr<MessageFilter>& filter : filters_) {
    filters.push_back(filter.get());
  }
  return filters;
}

std::vector<const MessageFilter*> Handler::filter_list() const {
  std::vector<const MessageFilter*> filters;
  filters.reserve(filters_.size());
  for (const std::unique_ptr<MessageFilter>& filter : filters_) {
    filters.push_back(filter.get());
  }
  return filters;
}

Handler* Handler::next_handler() const { return next_handler_; }

void Handler::set_next_handler(Handler* handler) {
  assert(on_looper_thread() &&
         "Handler::set_next_handler() from another thread");
  assert((handler == nullptr || handler->looper_ == looper_) &&
         "Handler::set_next_handler() with a handler of another looper");
  if (!on_looper_thread() ||
      (handler != nullptr && handler->looper_ != looper_)) {
    return;
  }
  // NewGUI: a link that leads back to this handler would send an unhandled
  // message round without end. In a looper the links are kept valid, so
  // the chain from \a handler on can be followed; it has an end, since this
  // check has kept every link before. Outside a looper nothing keeps the
  // links, which may name handlers that are gone: only the handler itself
  // is told there.
  bool circle = handler == this;
  if (looper_ != nullptr) {
    for (const Handler* next = handler; next != nullptr && !circle;
         next = next->next_handler_) {
      circle = next == this;
    }
  }
  assert(!circle && "Handler::set_next_handler() closes a circle");
  if (circle) {
    return;
  }
  next_handler_ = handler;
}

}  // namespace ngui
