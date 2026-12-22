/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Looper: a thread with a message queue and a chain of handlers.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/handler.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <thread>
#include <vector>

namespace ngui::details {
class LooperPort;
}  // namespace ngui::details

namespace ngui {

/// A thread with a message queue and a chain of handlers, as
/// Haiku's BLooper: it takes one message after the other and dispatches it
/// to its target handler, locked.
///
/// Differences to Haiku, from the rules on ownership and threads
/// (CONVENTION.md, sections N2.3 and N2.4):
/// - **The thread owns the looper.** run() takes it as std::unique_ptr and
///   returns a Messenger; the thread destroys the looper when its loop
///   ends. There is no `new` and no `delete this`.
/// - **Other threads use messages.** They quit a looper with
///   msg_quit_requested through its messenger. Every member belongs to the
///   looper's own thread, or to the time before run() (\ref threads);
///   is_message_waiting() is the one exception. The members that change the
///   looper check it: quit(), lock(), post_message(),
///   detach_current_message(), dispatch_nested() and the handler and filter
///   functions are programming errors elsewhere (an assertion in debug
///   builds) and are ignored (ADR-138): quit() and the handler and filter
///   functions change nothing, lock() returns false, post_message()
///   returns ErrorCode::invalid_argument, detach_current_message() returns
///   nullptr, dispatch_nested() destroys its message. unlock() is checked by
///   the lock, which only its holder releases. The same holds for a
///   handler's name, filters and next handler (Handler::set_name(),
///   add_filter(), remove_filter(), set_next_handler()), which the looper's
///   thread reads while it dispatches. The members that only read
///   (count_handlers(), handler_at(), current_message() ...) are not checked;
///   from another thread they are a data race.
/// - A looper left running when Application::run() ends is quit without
///   being asked (quit(), not quit_requested()), and no filter sees that
///   message, so that none can keep the looper running; in Haiku it ends with
///   the team. The application waits for its thread, but not without a limit:
///   \ref ngui::Application::run "Application::run()" says what holds when
///   it returns.
/// - The queue has no capacity limit and no priority.
///
/// \code
/// Messenger looper = *Looper::run(std::make_unique<MyLooper>());
/// (void)looper.send_message(msg_quit_requested);  // fails if it is gone
/// if (!looper.wait_for_looper_quit()) {
///   // called on the looper's own thread
/// }
/// \endcode
class LIBNGUI_EXPORT Looper : public Handler {
 public:
  /// A looper that does not run yet; it is its own first handler.
  /// \param name The name of the looper, its lock and its thread; may be empty.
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
  /// \param looper The looper to run, taken over by its new thread; must not be
  /// running yet.
  /// \return A messenger that targets the looper; ErrorCode::invalid_argument
  /// for nullptr or a looper that runs already, ErrorCode::out_of_memory if no
  /// thread can be started.
  [[nodiscard]] static std::expected<Messenger, Error> run(
      std::unique_ptr<Looper> looper);

  /// Ends the loop after the current message; queued messages are dropped. On
  /// the looper's thread. An override calls this one.
  virtual void quit();
  /// Asked by msg_quit_requested; true lets it quit.
  /// \return true to let the looper quit (the default), false to keep it
  /// running.
  virtual bool quit_requested();
  /// Calls \a handler; msg_quit_requested to the looper itself asks
  /// quit_requested(), replying with the bool "result" to a waiting sender,
  /// unless quit_requested() took the message (detach_current_message()): who
  /// takes it answers it.
  /// \param message The message to dispatch; owned by the looper, not nullptr.
  /// \param handler The target handler, after the filters; in this looper, not
  /// nullptr.
  virtual void dispatch_message(Message* message, Handler* handler);
  /// Counts its handlers (msg_count_properties of "Handler"), otherwise as
  /// Handler's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// "Handler" by index or reverse index leads to that handler; otherwise as
  /// Handler's.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return The handler that resolves the specifier: this looper, the handler
  /// at the index, or Handler's answer; nullptr after an error was replied to
  /// \a message (ErrorCode::out_of_range for a handler index outside).
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-looper" and Handler's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  /// Queues a message for the preferred handler.
  /// \param command The `what` of the message to queue.
  /// \return Nothing on success, or the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> post_message(std::uint32_t command);
  /// Queues a copy for \a handler (nullptr: the preferred one);
  /// invalid_argument if \a handler is in another looper.
  /// \param message The message to queue; a copy is queued.
  /// \param handler The handler to deliver it to, in this looper; nullptr for
  /// the preferred handler at the time of dispatch.
  /// \param reply_to The handler that gets replies, not owned; nullptr for
  /// none. A handler of this looper, or of one that does not run yet: the
  /// call makes a messenger from it, under the thread rule of the constructor
  /// Messenger(const Handler*, const Looper*). For a handler of another
  /// running looper, which is a programming error (asserted, the message
  /// then goes without a reply target), pass a Messenger instead.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a handler is
  /// in another looper, otherwise the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> post_message(
      const Message& message, Handler* handler = nullptr,
      Handler* reply_to = nullptr);
  /// As above; replies go to \a reply_to, a handler of any looper (NewGUI).
  /// \param message The message to queue; a copy is queued.
  /// \param handler The handler to deliver it to, in this looper; nullptr for
  /// the preferred handler at the time of dispatch.
  /// \param reply_to Where replies go; an invalid messenger for none.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a handler is
  /// in another looper, otherwise the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> post_message(
      const Message& message, Handler* handler, const Messenger& reply_to);

  /// Adds \a handler, not owned; its next handler becomes this looper.
  /// \param handler The handler to add; not owned, must stay alive while it is
  /// added. nullptr or a handler that is in a looper already is ignored (an
  /// assertion in debug builds).
  void add_handler(Handler* handler);
  /// Removes \a handler. The looper itself cannot be removed.
  /// \param handler The handler to remove; it is no longer the preferred
  /// handler, and handlers that passed messages on to it pass them to the
  /// looper.
  /// \return Nothing if it was removed; ErrorCode::invalid_argument for
  /// nullptr, for the looper itself and for a call from another thread than
  /// the looper's (a programming error, asserted first);
  /// ErrorCode::not_found for a handler that is not in this looper (Haiku's
  /// RemoveHandler() returns false for all of them).
  [[nodiscard]] std::expected<void, Error> remove_handler(Handler* handler);
  /// Its handlers, itself included.
  /// \return The number of handlers, at least 1 (the looper itself).
  [[nodiscard]] std::int32_t count_handlers() const;
  /// Handler \a index, nullptr outside.
  /// \param index The index, 0 for the looper itself.
  /// \return The handler, not owned; nullptr for an index below 0 or at least
  /// count_handlers().
  [[nodiscard]] Handler* handler_at(std::int32_t index) const;
  /// The index of \a handler, -1 if it is not here.
  /// \param handler The handler to look for.
  /// \return Its index, 0 for the looper itself; -1 if \a handler is not in
  /// this looper.
  [[nodiscard]] std::int32_t index_of(const Handler* handler) const;
  /// Where messages without a handler go; nullptr means the looper itself.
  /// \return The preferred handler, not owned; nullptr if none is set, which
  /// means the looper itself.
  [[nodiscard]] Handler* preferred_handler() const;
  /// Sets it; \a handler must be in this looper.
  /// \param handler The new preferred handler, in this looper; nullptr for the
  /// looper itself. A handler of another looper is ignored (an assertion in
  /// debug builds).
  void set_preferred_handler(Handler* handler);

  /// Adds a filter for every message of this looper; it runs before the filters
  /// of the target handler.
  /// \param filter The filter, taken over by the looper; not nullptr, which is
  /// a programming error: asserted, then nothing is added (ADR-138).
  /// \return The filter, owned by the looper; nullptr if \a filter was nullptr.
  MessageFilter* add_common_filter(std::unique_ptr<MessageFilter> filter);
  /// Takes \a filter back; nullptr if it is not here.
  /// \param filter The common filter to remove.
  /// \return The filter, owned by the caller now; nullptr if it is not a common
  /// filter of this looper.
  [[nodiscard]] std::unique_ptr<MessageFilter> remove_common_filter(
      MessageFilter* filter);
  /// The common filters, in order.
  /// \return The common filters in the order they run, owned by the looper;
  /// empty for none.
  [[nodiscard]] std::vector<MessageFilter*> common_filter_list() const;

  /// The message being dispatched, nullptr between them.
  /// \return The message being dispatched, owned by the looper and valid during
  /// its dispatch; nullptr between messages or after detach_current_message().
  [[nodiscard]] Message* current_message() const;
  /// Takes the current message, e.g. to reply later. On the looper's thread;
  /// from another thread a programming error: asserted, then ignored
  /// (ADR-138).
  /// \return The message being dispatched, owned by the caller now; nullptr
  /// between messages, if it was detached already, or for a call from
  /// another thread.
  [[nodiscard]] std::unique_ptr<Message> detach_current_message();

  /// Locks it recursively; on its own thread.
  /// \return true once the calling thread holds the lock. false, at once and
  /// without the lock, for a call from another thread than the looper's once
  /// it runs: a programming error, asserted first (ADR-138). A caller tests
  /// the result, or it goes on unlocked.
  bool lock();
  /// Unlocks one level. From a thread that does not hold the lock a
  /// programming error: asserted, then ignored (Locker::unlock()).
  void unlock();
  /// Whether the calling thread holds the lock.
  /// \return true if the calling thread holds the lock, false otherwise.
  [[nodiscard]] bool is_locked() const;
  /// A message waits in its queue, besides the one being dispatched (Haiku's
  /// IsMessageWaiting()). From any thread, as far as the call goes: it only
  /// asks the queue, under the queue's lock, and the answer may be old at
  /// once. The caller still has to know that the looper lives during the
  /// call (\ref threads). Once a looper runs on a thread of its own, only
  /// that thread knows, since it destroys the looper when its loop ends;
  /// another thread may ask a looper that does not run yet, an Application
  /// (its object outlives its loop), or a looper it keeps from ending
  /// meanwhile, as a test does. Everybody else holds a Messenger, which
  /// cannot ask.
  /// \return true if a message is queued, false if the queue is empty.
  [[nodiscard]] bool is_message_waiting() const;
  /// Its thread; std::thread::id() before run().
  /// \return The id of the looper's thread; std::thread::id() before run()
  /// (Application: until its loop runs).
  [[nodiscard]] std::thread::id thread() const;

 protected:
  /// Other events a loop on the calling thread waits for besides its messages,
  /// e.g. those of the platform on the main thread.
  ///
  /// The loop calls process_events() and wait_for_events() on its thread;
  /// wake() comes from any thread, at any time. **wake() is latched:** a
  /// wake() that comes after process_events() returned and finds no
  /// wait_for_events() in progress is not lost, it makes the next
  /// wait_for_events() return at once. The loop depends on that. It looks at
  /// its queue and then calls wait_for_events(); a message queued in between
  /// calls wake() before the wait has begun, and with a wake() that only ends
  /// a wait in progress that message would stay in the queue until the
  /// source's next event. One wait may use up any number of wake() calls made
  /// before it. A wake() while process_events() runs may be used up by it
  /// (platform::SdlPlatform does so); that loses nothing, since the loop looks
  /// at its queue after process_events(). This is the bound of
  /// platform::extension::Platform::wake(), to which Application forwards it.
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
    /// Blocks until an event arrives or wake() is called; returns at once if
    /// wake() was called since process_events() last returned (the latch of
    /// the class description).
    virtual void wait_for_events() = 0;
    /// Ends the wait_for_events() in progress, or else the next one, at once;
    /// from any thread.
    virtual void wake() = 0;
  };

  /// Runs the loop on the calling thread until it quits; for Application, whose
  /// loop belongs to the main thread. With \a source it alternates between its
  /// events and the messages; a new message wakes it. The caller keeps the
  /// object.
  /// \param source The events to handle besides the messages, not owned; must
  /// outlive the loop. nullptr to handle messages only.
  void run_on_this_thread(EventSource* source = nullptr);
  /// Delivers \a message, made while another message is dispatched (Window's
  /// drops), at once as if it came from the queue: through the common filters
  /// and those of \a target, then dispatch_message(). Meanwhile it is
  /// current_message(); on the looper's thread. From another thread a
  /// programming error: asserted, then ignored, \a message destroyed
  /// (ADR-138).
  /// \param message The message to deliver, taken over; nullptr delivers
  /// nothing.
  /// \param target The handler to deliver it to; nullptr delivers nothing.
  void dispatch_nested(std::unique_ptr<Message> message, Handler* target);

 private:
  friend class Application;
  friend class Handler;
  friend class Messenger;

  // Whether the calling thread owns the looper: its own thread once run()
  // started it, the thread that made it before (\ref threads), no thread
  // while run() hands it over.
  [[nodiscard]] bool on_own_thread() const;
  // Application::run(): the thread that calls it takes the looper over
  // before its loop starts, since that thread is the main thread (\ref
  // threads).
  void take_over_for_this_thread();
  Handler* target(const Message& message);
  // Whether \a handler is one of this looper's, without reading it: a filter
  // may have destroyed it.
  [[nodiscard]] bool has_handler(const Handler* handler) const;
  // The target after \a filters; \a owner is the handler whose filters they
  // are, nullptr for the common filters.
  [[nodiscard]] Handler* apply_filters(
      const std::vector<std::unique_ptr<MessageFilter>>& filters,
      Message* message, Handler* target, const Handler* owner) const;
  Handler* filtered_target(Message* message, Handler* target);
  void loop();
  void dispatch(std::unique_ptr<Message> message);
  [[nodiscard]] Handler* resolve_specifier(Handler* target,
                                           Message* message) const;

  std::shared_ptr<details::LooperPort> port_;
  Locker lock_;
  std::vector<Handler*> handlers_;
  std::vector<std::unique_ptr<MessageFilter>> common_filters_;
  Handler* preferred_ = nullptr;
  std::unique_ptr<Message> current_;
  // Invariant: the thread in maker_ owns the looper until run() or
  // run_on_this_thread() sets running_; then the one in thread_, which is
  // std::thread::id() until the looper's thread wrote it. maker_ is the
  // thread that made the looper, or the one that called Application::run().
  // Atomic, since a member form of Window asks from any thread.
  std::atomic<std::thread::id> maker_ = std::this_thread::get_id();
  std::atomic<std::thread::id> thread_;
  std::atomic<bool> running_ = false;
  bool own_thread_ = false;
  bool quitting_ = false;
};

}  // namespace ngui
