// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Erik Jaesler <erik@cgsoftware.com>
// SPDX-FileContributor: Ingo Weinhold <bonefish@users.sf.net>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/app/Looper.cpp (commit
// b1d497bb69), in parts, which the comments below name.

#include <libngui/looper.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/foundation/start_thread.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/property_info.hpp>
#include <libngui/sound/private/user_input.hpp>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// The extra_data of the entries of looper_properties: what the specifier
// names.
constexpr std::uint32_t handler_count = 1;
constexpr std::uint32_t handler_by_index = 2;

// How many targets in a row may hand a message on with their filters before
// it is dropped (filtered_target()): far more than a program chains on
// purpose.
constexpr int max_filter_rounds = 64;

// The properties of every looper (Haiku's sLooperPropInfo, without
// "Handlers": its messengers cannot be flattened for remote control).
const std::vector<PropertyInfoEntry> looper_properties = {
    {.name = "Handler",
     .commands = {},
     .specifiers = {index_specifier, reverse_index_specifier},
     .usage = "The handler at an index; leads on to its properties.",
     .extra_data = handler_by_index,
     .types = {}},
    {.name = "Handler",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many handlers it has.",
     .extra_data = handler_count,
     .types = {TypeCode::int32}},
};

// The looper whose loop runs on this thread (Haiku's
// BLooper::LooperForThread(find_thread(NULL))).
Looper*& t_looper_of_this_thread() {
  thread_local Looper* value = nullptr;
  return value;
}

// Makes a looper the one of this thread while its loop runs.
class LoopScope {
 public:
  explicit LoopScope(Looper* looper) : previous_(t_looper_of_this_thread()) {
    t_looper_of_this_thread() = looper;
  }

  ~LoopScope() { t_looper_of_this_thread() = previous_; }

  LoopScope(const LoopScope&) = delete;
  LoopScope& operator=(const LoopScope&) = delete;
  LoopScope(LoopScope&&) = delete;
  LoopScope& operator=(LoopScope&&) = delete;

 private:
  Looper* previous_;
};

}  // namespace

Looper* details::looper_of_this_thread() { return t_looper_of_this_thread(); }

Looper::Looper(std::string_view name)
    : Handler(name), port_(details::LooperPort::create()) {
  // The looper is its own first handler, as in Haiku.
  looper_ = this;
  handlers_.push_back(this);
}

Looper::~Looper() {
  port_->close();
  for (Handler* handler : handlers_) {
    handler->looper_ = nullptr;
    handler->next_handler_ = nullptr;
  }
  handlers_.clear();
  // A looper that ran on a thread of its own is finished by that thread
  // after this destructor; one that ran on its caller's thread
  // (Application) or never ran is finished here.
  if (!own_thread_) {
    port_->finish();
  }
}

std::expected<Messenger, Error> Looper::run(std::unique_ptr<Looper> looper) {
  if (looper == nullptr) {
    return failure(ErrorCode::invalid_argument, "no looper");
  }
  if (looper->running_) {
    return failure(ErrorCode::invalid_argument, "the looper runs already");
  }
  Messenger messenger(looper.get());
  looper->running_ = true;
  looper->own_thread_ = true;
  looper->port_->set_started(true);
  // The thread takes the looper over once it exists; if it cannot be
  // started, the looper is destroyed here as one that never ran.
  Looper* const hand_over = looper.get();
  // NewGUI: the application waits for the thread at its end, until its
  // thread_local objects are gone too (LooperThreads)
  const std::uint64_t serial = looper->port_->serial();
  details::LooperThreads::starting(serial, messenger, looper->name());
  try {
    details::start_thread([hand_over, serial] {
      details::LooperThreads::entered(serial);
      std::unique_ptr<Looper> owned(hand_over);
      owned->thread_ = std::this_thread::get_id();
      owned->port_->set_thread(std::this_thread::get_id());
      owned->port_->set_name(owned->name());
      owned->loop();
      // The looper dies on its own thread; afterwards anyone waiting in
      // wait_for_looper_quit() may go on.
      const std::shared_ptr<details::LooperPort> port = owned->port_;
      owned.reset();
      port->finish();
    }).detach();
  } catch (const std::exception& error) {
    details::LooperThreads::not_started(serial);
    looper->running_ = false;
    looper->own_thread_ = false;
    looper->port_->set_started(false);
    return failure(ErrorCode::out_of_memory,
                   std::string("no thread for the looper: ") + error.what());
  }
  (void)looper.release();
  return messenger;
}

void Looper::run_on_this_thread(EventSource* source) {
  assert(!running_ && "the looper runs already");
  if (running_) {
    return;
  }
  running_ = true;
  thread_ = std::this_thread::get_id();
  port_->set_started(true);
  port_->set_thread(std::this_thread::get_id());
  port_->set_name(name());
  if (source == nullptr) {
    loop();
    return;
  }
  const LoopScope scope(this);

  // The messages and the events of the source, in turn. A message that
  // arrives while the source waits wakes it; one that arrived before
  // wait_for_events() makes it return at once, since wake() was called.
  port_->set_waker([source] { source->wake(); });
  while (!quitting_) {
    source->process_events();
    if (quitting_) {
      break;
    }
    std::unique_ptr<Message> message = port_->try_pop();
    if (message != nullptr) {
      dispatch(std::move(message));
      continue;
    }
    if (!port_->is_open()) {
      break;
    }
    source->wait_for_events();
  }
  port_->set_waker(nullptr);
  port_->close();
}

void Looper::loop() {
  const LoopScope scope(this);
  while (!quitting_) {
    std::unique_ptr<Message> message = port_->pop();
    if (message == nullptr) {
      break;
    }
    dispatch(std::move(message));
  }
  port_->close();
}

namespace {

// How long a mouse move may wait before a newer one replaces it, as Haiku's
// BView drops them.
constexpr std::chrono::milliseconds late_move{20};

// Whether the event \a message waited longer than late_move.
bool is_late(const Message& message) {
  const Clock::Time now = Clock::get_default().now();
  return now - Clock::Time(message.get_int64("when", now.count())) > late_move;
}

// Whether \a message is the user's mouse or keyboard at work, for the sounds
// (ADR-163): not the repeat of a held key, nor a message from another process.
bool is_user_input(const Message& message) {
  if (message.is_source_remote() || message.was_dropped()) {
    return false;
  }
  switch (message.what) {
    case msg_key_down:
      return message.get_int32("be:key_repeat", 0) == 0;
    case msg_key_up:
    case msg_mouse_down:
    case msg_mouse_moved:
    case msg_mouse_up:
    case msg_mouse_wheel_changed:
    case msg_input_method_event:
      return true;
    default:
      return false;
  }
}

// Who is behind \a message; \a of_user: it was sent because of the user.
sound::details::Origin origin_of(const Message& message, bool of_user) {
  if (is_user_input(message)) {
    return sound::details::Origin::user;
  }
  return of_user ? sound::details::Origin::message_of_user
                 : sound::details::Origin::program;
}

}  // namespace

void Looper::dispatch(std::unique_ptr<Message> message) {
  if (message->delivery_ == nullptr) {
    message->delivery_ = std::make_unique<details::MessageDelivery>();
  }
  message->delivery_->delivered = true;

  if (details::PlatformEventMark::may_drop(*message) &&
      port_->next_may_drop() && is_late(*message)) {
    return;
  }

  current_ = std::move(message);
  // the test kit's work on this thread (run_on_looper())
  if (details::run_requested_work(*this, *current_)) {
    current_.reset();
    return;
  }
  // an event of the platform, as the looper gets it (Record & Replay,
  // specification 20.8), before the filters
  if (details::PlatformEventMark::take(*current_)) {
    if (auto* const observer = details::platform_event_observer()) {
      observer->platform_event(*this, target(*current_), *current_);
    }
  }
  // with the filters: one may press a button for a key (Alert)
  const sound::details::UserInput input(
      origin_of(*current_, current_->delivery_->of_user));
  Handler* handler = target(*current_);
  // NewGUI: the quit at the application's end asks nobody (ADR-004), so no
  // filter sees it either: one that skips what it does not know would keep
  // the looper running.
  if (current_->what != details::quit_now || handler != this) {
    handler = filtered_target(current_.get(), handler);
    // a scripting message goes to the handler its specifiers name
    if (handler != nullptr && current_->has_specifiers()) {
      handler = resolve_specifier(handler, current_.get());
    }
  }
  // A message for a handler that left the looper is dropped; its waiting
  // sender gets msg_no_reply.
  if (handler != nullptr) {
    dispatch_message(current_.get(), handler);
  }
  current_.reset();
}

bool Looper::on_own_thread() const {
  if (!running_) {
    return std::this_thread::get_id() == maker_;
  }
  return std::this_thread::get_id() == thread_;
}

void Looper::take_over_for_this_thread() {
  if (!running_) {
    maker_ = std::this_thread::get_id();
  }
}

Handler* Looper::target(const Message& message) {
  const std::int64_t token =
      message.delivery_ != nullptr ? message.delivery_->handler_token : 0;
  if (token == 0) {
    return preferred_ != nullptr ? preferred_ : this;
  }
  const auto handler = std::ranges::find_if(
      handlers_,
      [&](const Handler* candidate) { return candidate->token_ == token; });
  return handler != handlers_.end() ? *handler : nullptr;
}

bool Looper::has_handler(const Handler* handler) const {
  return std::ranges::find(handlers_, handler) != handlers_.end();
}

Handler* Looper::apply_filters(
    const std::vector<std::unique_ptr<MessageFilter>>& filters,
    Message* message, Handler* target, const Handler* owner) const {
  // By index, with the size read again each time, as Haiku: a filter may
  // add or remove filters of this list, itself included, while it runs.
  // NOLINTNEXTLINE(modernize-loop-convert): a filter may add filters
  for (std::size_t i = 0; i < filters.size(); i++) {
    if (target == nullptr) {
      return nullptr;
    }
    MessageFilter* filter = filters[i].get();
    if (!filter->applies(*message)) {
      continue;
    }
    if (filter->filter(message, &target) == FilterResult::skip) {
      return nullptr;
    }
    // NewGUI: the filter may have removed the handler whose filters these
    // are, or destroyed it and the list with it: the rest of them does not
    // run, and the message is dropped unless the filter chose another
    // target.
    if (owner != nullptr && !has_handler(owner)) {
      return target != owner ? target : nullptr;
    }
  }
  return target;
}

Handler* Looper::filtered_target(Message* message, Handler* target) {
  // As Haiku's _TopLevelFilter(): the common filters, then the filters of
  // the target, again for each new target a filter chooses. A target in
  // another looper drops the message. NewGUI: so does one that a filter
  // removed from this looper or destroyed, which is why a target is looked
  // up among the handlers by its address and not asked for its looper.
  // NewGUI: at most max_filter_rounds, which Haiku does not bound: the
  // filters of two handlers that hand a message to each other would go round
  // without end. After the last round the message is dropped: no handler
  // gets a message that its own filters have not seen.
  target = apply_filters(common_filters_, message, target, nullptr);
  for (int round = 0; round < max_filter_rounds; round++) {
    if (target == nullptr || !has_handler(target)) {
      return nullptr;
    }
    Handler* next = apply_filters(target->filters_, message, target, target);
    if (next == target) {
      return target;
    }
    target = next;
  }
  return nullptr;
}

void Looper::dispatch_nested(std::unique_ptr<Message> message,
                             Handler* target) {
  assert(on_own_thread() && "Looper::dispatch_nested() from another thread");
  // NewGUI: from another thread a programming error, ignored (ADR-138): the
  // message is destroyed undelivered instead of racing with the dispatch.
  if (message == nullptr || target == nullptr || !on_own_thread()) {
    return;
  }
  if (message->delivery_ == nullptr) {
    message->delivery_ = std::make_unique<details::MessageDelivery>();
  }
  message->delivery_->delivered = true;

  // the message being dispatched comes back afterwards; a handler may
  // detach the nested one meanwhile
  std::unique_ptr<Message> outer = std::exchange(current_, std::move(message));
  Message* current = current_.get();
  if (Handler* handler = filtered_target(current, target); handler != nullptr) {
    dispatch_message(current, handler);
  }
  current_ = std::move(outer);
}

MessageFilter* Looper::add_common_filter(
    std::unique_ptr<MessageFilter> filter) {
  assert(on_own_thread() && "Looper::add_common_filter() from another thread");
  assert(filter != nullptr && "Looper::add_common_filter(nullptr)");
  // NewGUI: from another thread or nullptr a programming error, ignored
  // (ADR-138)
  if (filter == nullptr || !on_own_thread()) {
    return nullptr;
  }
  filter->owner_ = this;
  common_filters_.push_back(std::move(filter));
  return common_filters_.back().get();
}

std::unique_ptr<MessageFilter> Looper::remove_common_filter(
    MessageFilter* filter) {
  assert(on_own_thread() &&
         "Looper::remove_common_filter() from another thread");
  if (!on_own_thread()) {
    return nullptr;
  }
  const auto found = std::ranges::find_if(
      common_filters_, [filter](const std::unique_ptr<MessageFilter>& owned) {
        return owned.get() == filter;
      });
  if (found == common_filters_.end()) {
    return nullptr;
  }
  std::unique_ptr<MessageFilter> removed = std::move(*found);
  common_filters_.erase(found);
  removed->owner_ = nullptr;
  return removed;
}

std::vector<MessageFilter*> Looper::common_filter_list() {
  std::vector<MessageFilter*> filters;
  filters.reserve(common_filters_.size());
  for (const std::unique_ptr<MessageFilter>& filter : common_filters_) {
    filters.push_back(filter.get());
  }
  return filters;
}

std::vector<const MessageFilter*> Looper::common_filter_list() const {
  std::vector<const MessageFilter*> filters;
  filters.reserve(common_filters_.size());
  for (const std::unique_ptr<MessageFilter>& filter : common_filters_) {
    filters.push_back(filter.get());
  }
  return filters;
}

void Looper::quit() {
  assert(on_own_thread() &&
         "Looper::quit() from another thread; send msg_quit_requested");
  if (!on_own_thread()) {
    return;
  }
  quitting_ = true;
}

bool Looper::quit_requested() { return true; }

void Looper::dispatch_message(Message* message, Handler* handler) {
  if (message->what == details::quit_now && handler == this) {
    quit();
    return;
  }
  if (message->what == msg_quit_requested && handler == this) {
    const bool quit = quit_requested();
    // NewGUI: the hook may have taken the message
    // (detach_current_message()), to answer it later or not at all; then it
    // is no longer the looper's to read, and who took it answers.
    if (current_.get() == message && message->is_source_waiting()) {
      Message reply(msg_reply);
      (void)reply.add_bool("result", quit);
      (void)message->send_reply(reply);
    }
    if (quit) {
      this->quit();
    }
    return;
  }
  handler->message_received(message);
}

void Looper::message_received(Message* message) {
  // Ported from Haiku: src/kits/app/Looper.cpp (commit b1d497bb69).
  if (message->what == msg_count_properties && message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value() &&
        details::asked_property(looper_properties, *message, *specifier) ==
            handler_count) {
      Message reply(msg_reply);
      (void)reply.add_int32("result", count_handlers());
      (void)reply.add_int32("error", 0);
      (void)message->send_reply(reply);
      return;
    }
  }
  Handler::message_received(message);
}

Handler* Looper::resolve_specifier(Message* message, std::int32_t index,
                                   const Message& specifier, std::uint32_t form,
                                   std::string_view property) {
  const PropertyInfo properties(looper_properties);
  std::uint32_t data = 0;
  if (properties.find_match(*message, index, form, property, &data) < 0) {
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }
  if (data == handler_count) {
    return this;
  }
  // handler_by_index
  Handler* target =
      handler_at(details::specified_index(specifier, form, count_handlers()));
  if (target == nullptr) {
    reply_scripting_error(*message, {.code = ErrorCode::out_of_range,
                                     .message = "handler index out of range"});
    return nullptr;
  }
  (void)message->pop_specifier();
  return target;
}

std::expected<void, Error> Looper::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-looper"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(looper_properties).to_message());
      !added) {
    return added;
  }
  return Handler::get_supported_suites(data);
}

// Haiku's BLooper::resolve_specifier(): each handler turns the current
// specifier into the next one, until one keeps the message or none is
// left; nullptr if a handler replied an error or left the looper.
Handler* Looper::resolve_specifier(Handler* target, Message* message) const {
  Handler* next = target;
  while (true) {
    const auto specifier = message->get_current_specifier();
    if (!specifier.has_value()) {
      Message reply(msg_reply);
      (void)reply.add_int32(
          "error", scripting_status(std::unexpected(specifier.error())));
      (void)reply.add_string("message", specifier.error().message);
      (void)message->send_reply(reply);
      return nullptr;
    }
    target = next;
    next = target->resolve_specifier(message, specifier->index,
                                     specifier->specifier, specifier->form,
                                     specifier->property);
    if (next == nullptr || index_of(next) < 0) {
      return nullptr;
    }
    if (next == target || message->current_specifier_index() < 0) {
      break;
    }
  }
  return next;
}

std::expected<void, Error> Looper::post_message(std::uint32_t command) {
  return post_message(Message(command));
}

std::expected<void, Error> Looper::post_message(const Message& message,
                                                Handler* handler,
                                                Handler* reply_to) {
  return post_message(message, handler,
                      reply_to != nullptr ? Messenger(reply_to) : Messenger());
}

std::expected<void, Error> Looper::post_message(const Message& message,
                                                Handler* handler,
                                                const Messenger& reply_to) {
  assert(on_own_thread() &&
         "Looper::post_message() from another thread; use a Messenger");
  if (!on_own_thread()) {
    return failure(ErrorCode::invalid_argument,
                   "post_message() from another thread; use a Messenger");
  }
  if (handler != nullptr && handler->looper_ != this) {
    return failure(ErrorCode::invalid_argument,
                   "the handler is in another looper");
  }
  const Messenger target(handler, this);
  return target.send_message(message, reply_to);
}

void Looper::add_handler(Handler* handler) {
  assert(on_own_thread() && "Looper::add_handler() from another thread");
  assert((handler != nullptr && handler->looper_ == nullptr) &&
         "Looper::add_handler() with a handler that is in a looper");
  if (handler == nullptr || handler->looper_ != nullptr || !on_own_thread()) {
    return;
  }
  handler->looper_ = this;
  // NewGUI: whatever it passed on to before: outside a looper nothing keeps
  // that link valid, and the handler it names may be gone (Haiku allowed no
  // link outside a looper).
  handler->next_handler_ = this;
  handlers_.push_back(handler);
}

std::expected<void, Error> Looper::remove_handler(Handler* handler) {
  assert(on_own_thread() && "Looper::remove_handler() from another thread");
  if (!on_own_thread() || handler == this || handler == nullptr) {
    return failure(ErrorCode::invalid_argument,
                   "nullptr, the looper itself or another thread");
  }
  if (handler->looper_ != this) {
    return failure(ErrorCode::not_found, "the handler is not in this looper");
  }
  std::erase(handlers_, handler);
  handler->looper_ = nullptr;
  handler->next_handler_ = nullptr;
  if (preferred_ == handler) {
    preferred_ = nullptr;
  }
  // Handlers that passed on to the removed one now pass on to the looper.
  // NewGUI: the looper is among its handlers, and it is the end of the
  // chain then: as its own next handler it would pass an unhandled message
  // on to itself without end.
  for (Handler* other : handlers_) {
    if (other->next_handler_ == handler) {
      other->next_handler_ = other == this ? nullptr : this;
    }
  }
  return {};
}

std::int32_t Looper::count_handlers() const {
  return static_cast<std::int32_t>(handlers_.size());
}

Handler* Looper::handler_at(std::int32_t index) const {
  if (index < 0 || static_cast<std::size_t>(index) >= handlers_.size()) {
    return nullptr;
  }
  return handlers_[static_cast<std::size_t>(index)];
}

std::int32_t Looper::index_of(const Handler* handler) const {
  const auto found = std::ranges::find(handlers_, handler);
  return found != handlers_.end()
             ? static_cast<std::int32_t>(found - handlers_.begin())
             : -1;
}

Handler* Looper::preferred_handler() const { return preferred_; }

void Looper::set_preferred_handler(Handler* handler) {
  assert(on_own_thread() &&
         "Looper::set_preferred_handler() from another thread");
  assert((handler == nullptr || handler->looper_ == this) &&
         "Looper::set_preferred_handler() with a handler of another looper");
  if (!on_own_thread() || (handler != nullptr && handler->looper_ != this)) {
    return;
  }
  preferred_ = handler;
}

Message* Looper::current_message() { return current_.get(); }

const Message* Looper::current_message() const { return current_.get(); }

std::unique_ptr<Message> Looper::detach_current_message() {
  assert(on_own_thread() &&
         "Looper::detach_current_message() from another thread");
  // NewGUI: from another thread a programming error, ignored (ADR-138); the
  // looper's thread keeps the message it is dispatching.
  if (!on_own_thread()) {
    return nullptr;
  }
  return std::move(current_);
}

bool Looper::is_message_waiting() const { return port_->has_queued(); }

std::thread::id Looper::thread() const { return thread_; }

}  // namespace ngui
