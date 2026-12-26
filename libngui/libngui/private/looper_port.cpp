// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/private/looper_port.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/platform_event.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ngui::details {

namespace {

// The WaitingWork of this thread.
const std::function<void()>*& t_waiting_work() {
  thread_local const std::function<void()>* value = nullptr;
  return value;
}

// The ports of the process, for states(); expired ones are skipped there and
// dropped when the next port is made.
std::mutex& ports_lock() {
  static std::mutex value;
  return value;
}
std::vector<std::weak_ptr<LooperPort>>& port_registry() {
  static std::vector<std::weak_ptr<LooperPort>> ports;
  return ports;
}

}  // namespace

std::shared_ptr<LooperPort> LooperPort::create() {
  auto port = std::make_shared<LooperPort>();
  const std::scoped_lock lock(ports_lock());
  std::erase_if(port_registry(), [](const std::weak_ptr<LooperPort>& old) {
    return old.expired();
  });
  port_registry().push_back(port);
  return port;
}

std::vector<LooperPort::State> LooperPort::states() {
  std::vector<std::shared_ptr<LooperPort>> ports;
  {
    const std::scoped_lock lock(ports_lock());
    for (const std::weak_ptr<LooperPort>& weak : port_registry()) {
      if (auto port = weak.lock()) {
        ports.push_back(std::move(port));
      }
    }
  }
  std::vector<State> states;
  for (const std::shared_ptr<LooperPort>& port : ports) {
    const std::scoped_lock lock(port->lock_);
    // A looper that never runs takes no part (its owner destroys it); one
    // whose loop ended does until it is destroyed (finish()), a window with
    // it.
    if (!port->started_ || port->done_) {
      continue;
    }
    State state;
    state.ending = port->closed_;
    state.name = port->name_;
    state.queued = port->queue_.size();
    state.dispatching = port->dispatching_;
    state.handling = port->handling_;
    for (const std::unique_ptr<Message>& message : port->queue_) {
      state.waiting.push_back(message->what);
    }
    states.push_back(std::move(state));
  }
  return states;
}

std::uint64_t LooperPort::activity() { return activity_count.load(); }

bool LooperPort::has_queued() const {
  const std::scoped_lock lock(lock_);
  return !queue_.empty();
}

bool LooperPort::next_may_drop() const {
  const std::scoped_lock lock(lock_);
  return !queue_.empty() && PlatformEventMark::may_drop(*queue_.front());
}

void LooperPort::set_name(std::string name) {
  const std::scoped_lock lock(lock_);
  name_ = std::move(name);
}

void LooperPort::dispatched() {
  if (dispatching_) {
    dispatching_ = false;
    activity_count++;
  }
}

namespace {

// The work of run_on_looper() by number. A request that times out takes its
// work back if it has not started; if it has, it waits for the end, since
// the work refers to the caller's variables.
struct RequestedWork {
  std::function<void(Looper&)> work;
  bool running = false;
  bool done = false;
};

std::mutex& work_lock() {
  static std::mutex value;
  return value;
}
std::condition_variable& work_changed() {
  static std::condition_variable value;
  return value;
}
std::uint64_t& next_work() {
  static std::uint64_t value = 1;
  return value;
}

std::unordered_map<std::uint64_t, RequestedWork>& requested_work_table() {
  static std::unordered_map<std::uint64_t, RequestedWork> work;
  return work;
}

}  // namespace

std::expected<void, Error> run_on_looper(const Messenger& looper,
                                         std::function<void(Looper&)> work,
                                         std::chrono::microseconds timeout) {
  std::uint64_t number = 0;
  {
    const std::scoped_lock lock(work_lock());
    number = next_work()++;
    requested_work_table().emplace(number,
                                   RequestedWork{.work = std::move(work)});
  }
  Message request(msg_run_on_looper);
  (void)request.add_int64("work", static_cast<std::int64_t>(number));
  Message reply;
  const auto sent = looper.send_message(request, &reply, timeout);
  {
    std::unique_lock lock(work_lock());
    work_changed().wait(lock, [&] {
      const auto found = requested_work_table().find(number);
      return found == requested_work_table().end() || !found->second.running;
    });
    requested_work_table().erase(number);
  }
  if (!sent.has_value()) {
    return std::unexpected(sent.error());
  }
  if (reply.what != msg_run_on_looper) {
    return failure(ErrorCode::not_found, "the looper is gone");
  }
  return {};
}

bool run_requested_work(Looper& looper, Message& message) {
  if (message.what != msg_run_on_looper) {
    return false;
  }
  const auto number = static_cast<std::uint64_t>(message.get_int64("work", 0));
  const std::function<void(Looper&)>* work = nullptr;
  {
    const std::scoped_lock lock(work_lock());
    const auto found = requested_work_table().find(number);
    if (found != requested_work_table().end() && !found->second.done) {
      found->second.running = true;
      work = &found->second.work;
    }
  }
  // the entry stays while it runs: its sender waits for that. Other threads
  // add and erase entries of their own meanwhile; this pointer stays valid
  // only because std::unordered_map keeps an element in place while others
  // are added (across a rehash too) or erased. A flat container would break
  // it.
  if (work != nullptr && *work) {
    (*work)(looper);
  }
  {
    const std::scoped_lock lock(work_lock());
    if (const auto found = requested_work_table().find(number);
        found != requested_work_table().end()) {
      found->second.running = false;
      found->second.done = true;
    }
  }
  work_changed().notify_all();
  (void)message.send_reply(Message(msg_run_on_looper));
  return true;
}

std::expected<void, Error> LooperPort::push(std::unique_ptr<Message> message) {
  bool queued = false;
  std::function<void()> waker;
  {
    const std::scoped_lock lock(lock_);
    if (!closed_) {
      activity_count++;
      queue_.push_back(std::move(message));
      available_.notify_one();
      waker = waker_;
      if (waker) {
        wakers_running_++;
      }
      queued = true;
    }
  }
  if (!queued) {
    // Refused: the message dies here, outside the lock, which may wake
    // its sender with msg_no_reply.
    return failure(ErrorCode::not_found, "the looper has quit");
  }
  if (waker) {
    waker();
    {
      const std::scoped_lock lock(lock_);
      wakers_running_--;
    }
    wakers_done_.notify_all();
  }
  return {};
}

std::unique_ptr<Message> LooperPort::pop() {
  std::unique_lock lock(lock_);
  dispatched();
  available_.wait(lock, [this] { return !queue_.empty() || closed_; });
  if (queue_.empty()) {
    return nullptr;
  }
  std::unique_ptr<Message> message = std::move(queue_.front());
  queue_.pop_front();
  dispatching_ = true;
  handling_ = message->what;
  return message;
}

std::unique_ptr<Message> LooperPort::try_pop() {
  const std::scoped_lock lock(lock_);
  dispatched();
  if (queue_.empty()) {
    return nullptr;
  }
  std::unique_ptr<Message> message = std::move(queue_.front());
  queue_.pop_front();
  dispatching_ = true;
  handling_ = message->what;
  return message;
}

void LooperPort::set_waker(std::function<void()> waker) {
  std::unique_lock lock(lock_);
  waker_ = std::move(waker);
  // A push() may still be calling the old waker outside the lock.
  wakers_done_.wait(lock, [this] { return wakers_running_ == 0; });
}

void LooperPort::close() {
  std::deque<std::unique_ptr<Message>> dropped;
  {
    const std::scoped_lock lock(lock_);
    dispatched();
    closed_ = true;
    dropped.swap(queue_);
  }
  available_.notify_all();
  // The dropped messages are destroyed here, outside the lock.
}

bool LooperPort::is_open() const {
  const std::scoped_lock lock(lock_);
  return !closed_;
}

void LooperPort::set_thread(std::thread::id thread) {
  const std::scoped_lock lock(lock_);
  thread_ = thread;
}

std::thread::id LooperPort::thread() const {
  const std::scoped_lock lock(lock_);
  return thread_;
}

void LooperPort::set_started(bool started) {
  const std::scoped_lock lock(lock_);
  started_ = started;
}

bool LooperPort::has_started() const {
  const std::scoped_lock lock(lock_);
  return started_;
}

void LooperPort::finish() {
  {
    const std::scoped_lock lock(lock_);
    done_ = true;
  }
  finished_.notify_all();
}

bool LooperPort::wait_finished(std::chrono::microseconds timeout) {
  std::unique_lock lock(lock_);
  return wait_serving_work(finished_, lock, timeout, [this] { return done_; });
}

void ReplyWaiter::deliver(Message reply) {
  {
    const std::scoped_lock lock(lock_);
    if (reply_.has_value()) {
      return;
    }
    reply_ = std::move(reply);
  }
  arrived_.notify_all();
}

std::optional<Message> ReplyWaiter::wait(std::chrono::microseconds timeout) {
  std::unique_lock lock(lock_);
  if (!wait_serving_work(arrived_, lock, timeout,
                         [this] { return reply_.has_value(); })) {
    return std::nullopt;
  }
  return std::move(reply_);
}

WaitingWork::WaitingWork(std::function<void()> work)
    : work_(std::move(work)), previous_(t_waiting_work()) {
  t_waiting_work() = &work_;
}

WaitingWork::~WaitingWork() { t_waiting_work() = previous_; }

const std::function<void()>* WaitingWork::current() { return t_waiting_work(); }

namespace {

// A thread of LooperThreads.
struct LooperThread {
  std::uint64_t serial = 0;
  Messenger looper;
  std::string name;
  bool asked = false;  // sent quit_now by quit_all()
};

// The threads of LooperThreads. Never destroyed: a thread that was not
// waited for may still end while the process's statics are destroyed.
struct LooperThreadList {
  std::mutex lock;
  std::condition_variable changed;
  std::vector<LooperThread> threads;
};

LooperThreadList& thread_list() {
  // never destroyed: looper threads may still end after static destruction
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  static auto* const list = new LooperThreadList;
  return *list;
}

// The thread of \a serial has ended, or could not be started.
void end_looper_thread(std::uint64_t serial) {
  LooperThreadList& list = thread_list();
  // signaled under the lock: the waiter cannot go on, nor the process
  // end, before the lock is released
  const std::scoped_lock lock(list.lock);
  std::erase_if(list.threads, [serial](const LooperThread& thread) {
    return thread.serial == serial;
  });
  list.changed.notify_all();
}

// Ends the count of its thread as the thread's thread_local objects are
// destroyed: LooperThreads::entered() makes it first, so it goes last.
// "Last" reaches as far as one order of destruction does: over all modules
// where the thread has one list of destructors (Linux, macOS), within this
// library where each module runs its own (MSVC); ADR-004 names that limit.
class LooperThreadExit {
 public:
  explicit LooperThreadExit(std::uint64_t serial) : serial_(serial) {}

  ~LooperThreadExit() { end_looper_thread(serial_); }

  LooperThreadExit(const LooperThreadExit&) = delete;
  LooperThreadExit& operator=(const LooperThreadExit&) = delete;
  LooperThreadExit(LooperThreadExit&&) = delete;
  LooperThreadExit& operator=(LooperThreadExit&&) = delete;

 private:
  std::uint64_t serial_;
};

}  // namespace

void LooperThreads::starting(std::uint64_t serial, Messenger looper,
                             std::string name) {
  LooperThreadList& list = thread_list();
  const std::scoped_lock lock(list.lock);
  list.threads.push_back({.serial = serial,
                          .looper = std::move(looper),
                          .name = std::move(name),
                          .asked = false});
  // a quit_all() under way quits it as well
  list.changed.notify_all();
}

void LooperThreads::not_started(std::uint64_t serial) {
  end_looper_thread(serial);
}

void LooperThreads::entered(std::uint64_t serial) {
  thread_local const LooperThreadExit ending(serial);
  (void)ending;
}

std::vector<std::string> LooperThreads::quit_all(
    std::chrono::microseconds timeout) {
  LooperThreadList& list = thread_list();
  // beyond the clock's range the wait is infinite, as in wait_serving_work()
  const auto now = std::chrono::steady_clock::now();
  const auto longest = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::time_point::max() - now);
  const auto deadline = timeout >= longest
                            ? std::chrono::steady_clock::time_point::max()
                            : now + timeout;
  const auto settled = [&list] {
    return std::ranges::all_of(
        list.threads, [](const LooperThread& thread) { return thread.asked; });
  };
  std::unique_lock lock(list.lock);
  for (;;) {
    std::vector<Messenger> ask;
    for (LooperThread& thread : list.threads) {
      if (!thread.asked) {
        thread.asked = true;
        ask.push_back(thread.looper);
      }
    }
    if (!ask.empty()) {
      // outside the lock: a looper may start another as it quits
      lock.unlock();
      for (const Messenger& looper : ask) {
        (void)looper.send_message(quit_now);
      }
      lock.lock();
      continue;
    }
    if (list.threads.empty()) {
      return {};
    }
    const auto left = std::chrono::duration_cast<std::chrono::microseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left <= std::chrono::microseconds::zero()) {
      break;
    }
    // until one ends or a new one starts; with the waiting work of
    // this thread (the main thread's platform work), which a looper
    // may need as it quits
    const std::size_t count = list.threads.size();
    (void)wait_serving_work(list.changed, lock, left, [&] {
      return list.threads.size() != count || !settled();
    });
  }
  std::vector<std::string> names;
  names.reserve(list.threads.size());
  for (const LooperThread& thread : list.threads) {
    names.push_back(thread.name);
  }
  return names;
}

ReplyToken::ReplyToken(std::weak_ptr<ReplyWaiter> waiter_of_sender,
                       Messenger reply_address)
    : waiter(std::move(waiter_of_sender)), reply_to(std::move(reply_address)) {}

ReplyToken::~ReplyToken() {
  // B_NO_REPLY: a waiting sender must not wait for ever.
  if (answered_) {
    return;
  }
  if (const std::shared_ptr<ReplyWaiter> sender = waiter.lock()) {
    sender->deliver(Message(msg_no_reply));
  }
}

bool ReplyToken::is_waiting() const { return !answered_ && !waiter.expired(); }

bool ReplyToken::is_answered() const { return answered_; }

bool ReplyToken::answer() {
  if (answered_) {
    return false;
  }
  answered_ = true;
  return true;
}

}  // namespace ngui::details
