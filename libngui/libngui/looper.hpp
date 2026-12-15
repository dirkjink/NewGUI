/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Looper: a thread with a message queue and a chain of handlers.

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <thread>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/handler.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

namespace ngui::details {
class LooperPort;
}  // namespace ngui::details

namespace ngui {

/// A thread with a message queue and a chain of handlers (module G3), as
/// Haiku's BLooper: it takes one message after the other and dispatches it
/// to its target handler, locked.
///
/// Differences to Haiku, from the rules on ownership and threads
/// (CONVENTION.md, sections N2.3 and N2.4):
/// - **The thread owns the looper.** run() takes it as std::unique_ptr and
///   returns a Messenger; the thread destroys the looper when its loop
///   ends. There is no `new` and no `delete this`.
/// - **Other threads use messages.** They quit a looper with
///   msg_quit_requested through its messenger. quit(), lock(), add_handler()
///   and post_message() belong to the looper's own thread, or to the time
///   before run(); elsewhere they are programming errors (an assertion in
///   debug builds).
/// - A looper left running when Application::run() ends is quit without
///   being asked (quit(), not quit_requested()), and run() waits until its
///   thread has ended: in Haiku it ends with the team.
/// - The queue has no capacity limit and no priority.
///
/// \code
/// Messenger looper = *Looper::run(std::make_unique<MyLooper>());
/// looper.SendMessage(msg_quit_requested);
/// looper.wait_for_looper_quit();
/// \endcode
class LIBNGUI_EXPORT Looper : public Handler {
 public:
  /// A looper that does not run yet; it is its own first handler.
  explicit Looper(std::string_view name = {});
  /// Detaches its handlers; on its own thread once it ran.
  ~Looper() override;
  Looper(const Looper&) = delete;
  Looper& operator=(const Looper&) = delete;
  Looper(Looper&&) = delete;
  Looper& operator=(Looper&&) = delete;

  /// Starts the thread of \a looper, which owns it from now on; the messenger
  /// targets the looper itself, as Haiku's BMessenger(looper), so
  /// msg_quit_requested through it quits. invalid_argument for nullptr;
  /// out_of_memory if the system starts no thread, and \a looper is then
  /// destroyed as one that never ran.
  static std::expected<Messenger, Error> run(std::unique_ptr<Looper> looper);

  /// Ends the loop after the current message; queued messages are dropped. On
  /// the looper's thread. An override calls this one.
  virtual void quit();
  /// Asked by msg_quit_requested; true lets it quit.
  virtual bool quit_requested();
  /// Calls \a handler; msg_quit_requested to the looper itself asks
  /// quit_requested(), replying with the bool "result" to a waiting sender.
  virtual void dispatch_message(Message* message, Handler* handler);
  /// Counts its handlers (msg_count_properties of "Handler"), otherwise as
  /// Handler's.
  void message_received(Message* message) override;
  /// "Handler" by index or reverse index leads to that handler; otherwise as
  /// Handler's.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-looper" and Handler's.
  std::expected<void, Error> get_supported_suites(Message* data) override;

  /// Queues a message for the preferred handler.
  std::expected<void, Error> post_message(std::uint32_t command);
  /// Queues a copy for \a handler (nullptr: the preferred one);
  /// invalid_argument if \a handler is in another looper.
  std::expected<void, Error> post_message(const Message& message,
                                          Handler* handler = nullptr,
                                          Handler* reply_to = nullptr);

  /// Adds \a handler, not owned; its next handler becomes this looper.
  void add_handler(Handler* handler);
  /// Removes \a handler; false if it is not here. The looper itself cannot be
  /// removed.
  bool remove_handler(Handler* handler);
  /// Its handlers, itself included.
  std::int32_t count_handlers() const;
  /// Handler \a index, nullptr outside.
  Handler* handler_at(std::int32_t index) const;
  /// The index of \a handler, -1 if it is not here.
  std::int32_t index_of(const Handler* handler) const;
  /// Where messages without a handler go; nullptr means the looper itself.
  Handler* preferred_handler() const;
  /// Sets it; \a handler must be in this looper.
  void set_preferred_handler(Handler* handler);

  /// Adds a filter for every message of this looper; it runs before the filters
  /// of the target handler.
  MessageFilter* add_common_filter(std::unique_ptr<MessageFilter> filter);
  /// Takes \a filter back; nullptr if it is not here.
  std::unique_ptr<MessageFilter> remove_common_filter(MessageFilter* filter);
  /// The common filters, in order.
  std::vector<MessageFilter*> common_filter_list() const;

  /// The message being dispatched, nullptr between them.
  Message* current_message() const;
  /// Takes the current message, e.g. to reply later.
  std::unique_ptr<Message> detach_current_message();

  /// Locks it recursively; on its own thread.
  bool lock();
  /// Unlocks one level.
  void unlock();
  /// Whether the calling thread holds the lock.
  bool is_locked() const;
  /// A message waits in its queue, besides the one being dispatched (Haiku's
  /// IsMessageWaiting()). From any thread; the answer may be old at once.
  bool is_message_waiting() const;
  /// Its thread; std::thread::id() before run().
  std::thread::id thread() const;

 protected:
  /// Other events a loop on the calling thread waits for besides its messages,
  /// e.g. those of the platform on the main thread.
  class LIBNGUI_EXPORT EventSource {
   public:
    /// Default.
    EventSource() = default;
    virtual ~EventSource() = default;
    EventSource(const EventSource&) = delete;
    EventSource& operator=(const EventSource&) = delete;
    EventSource(EventSource&&) = delete;
    EventSource& operator=(EventSource&&) = delete;
    /// Handles the pending events without waiting.
    virtual void process_events() = 0;
    /// Blocks until an event arrives or wake() is called.
    virtual void wait_for_events() = 0;
    /// Ends wait_for_events(); from any thread.
    virtual void wake() = 0;
  };

  /// Runs the loop on the calling thread until it quits; for Application, whose
  /// loop belongs to the main thread. With \a source it alternates between its
  /// events and the messages; a new message wakes it. The caller keeps the
  /// object.
  void run_on_this_thread(EventSource* source = nullptr);
  /// Delivers \a message, made while another message is dispatched (Window's
  /// drops), at once as if it came from the queue: through the common filters
  /// and those of \a target, then dispatch_message(). Meanwhile it is
  /// current_message(); on the looper's thread.
  void dispatch_nested(std::unique_ptr<Message> message, Handler* target);

 private:
  friend class Handler;
  friend class Messenger;

  bool on_own_thread() const;
  Handler* target(const Message& message);
  static Handler* apply_filters(
      const std::vector<std::unique_ptr<MessageFilter>>& filters,
      Message* message, Handler* target);
  Handler* filtered_target(Message* message, Handler* target);
  void loop();
  void dispatch(std::unique_ptr<Message> message);
  Handler* resolve_specifier(Handler* target, Message* message) const;

  std::shared_ptr<details::LooperPort> port_;
  Locker lock_;
  std::vector<Handler*> handlers_;
  std::vector<std::unique_ptr<MessageFilter>> common_filters_;
  Handler* preferred_ = nullptr;
  std::unique_ptr<Message> current_;
  std::thread::id thread_;
  bool running_ = false;
  bool own_thread_ = false;
  bool quitting_ = false;
};

}  // namespace ngui
