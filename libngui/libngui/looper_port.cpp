/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/private/looper_port.hpp>

#include <algorithm>
#include <unordered_map>
#include <utility>

#include <libngui/app_defs.hpp>

namespace ngui {

namespace {

// The WaitingWork of this thread.
thread_local const std::function<void()>* tWaitingWork = nullptr;

// The ports of the process, for States(); expired ones are dropped as
// they are found.
std::mutex sPortsLock;
std::vector<std::weak_ptr<LooperPort>>& Ports() {
  static std::vector<std::weak_ptr<LooperPort>> ports;
  return ports;
}

}  // namespace

std::shared_ptr<LooperPort> LooperPort::Create() {
  auto port = std::make_shared<LooperPort>();
  std::scoped_lock lock(sPortsLock);
  std::erase_if(Ports(), [](const std::weak_ptr<LooperPort>& old) {
    return old.expired();
  });
  Ports().push_back(port);
  return port;
}

std::vector<LooperPort::State> LooperPort::States() {
  std::vector<std::shared_ptr<LooperPort>> ports;
  {
    std::scoped_lock lock(sPortsLock);
    for (const std::weak_ptr<LooperPort>& weak : Ports()) {
      if (auto port = weak.lock()) {
        ports.push_back(std::move(port));
      }
    }
  }
  std::vector<State> states;
  for (const std::shared_ptr<LooperPort>& port : ports) {
    std::scoped_lock lock(port->fLock);
    // a closed looper takes no part; one that has not started yet does,
    // with the messages it will handle
    if (port->fClosed) {
      continue;
    }
    State state;
    state.name = port->fName;
    state.queued = port->fQueue.size();
    state.dispatching = port->fDispatching;
    state.handling = port->fHandling;
    for (const std::unique_ptr<BMessage>& message : port->fQueue) {
      state.waiting.push_back(message->what);
    }
    states.push_back(std::move(state));
  }
  return states;
}

std::uint64_t LooperPort::Activity() { return sActivity.load(); }

bool LooperPort::HasQueued() const {
  std::scoped_lock lock(fLock);
  return !fQueue.empty();
}

void LooperPort::SetName(std::string name) {
  std::scoped_lock lock(fLock);
  fName = std::move(name);
}

void LooperPort::_Dispatched() {
  if (fDispatching) {
    fDispatching = false;
    sActivity++;
  }
}

namespace {

// The work of RunOnLooper() by number. A request that times out takes its
// work back if it has not started; if it has, it waits for the end, since
// the work refers to the caller's variables.
struct RequestedWork {
  std::function<void(BLooper&)> work;
  bool running = false;
  bool done = false;
};

std::mutex sWorkLock;
std::condition_variable sWorkChanged;
std::uint64_t sNextWork = 1;

std::unordered_map<std::uint64_t, RequestedWork>& Work() {
  static std::unordered_map<std::uint64_t, RequestedWork> work;
  return work;
}

}  // namespace

std::expected<void, Error> RunOnLooper(const BMessenger& looper,
                                       std::function<void(BLooper&)> work,
                                       std::chrono::microseconds timeout) {
  std::uint64_t number = 0;
  {
    std::scoped_lock lock(sWorkLock);
    number = sNextWork++;
    Work().emplace(number, RequestedWork{std::move(work)});
  }
  BMessage request(kRunOnLooper);
  (void)request.AddInt64("work", static_cast<std::int64_t>(number));
  BMessage reply;
  const auto sent = looper.SendMessage(request, &reply, timeout);
  {
    std::unique_lock lock(sWorkLock);
    sWorkChanged.wait(lock, [&] {
      const auto found = Work().find(number);
      return found == Work().end() || !found->second.running;
    });
    Work().erase(number);
  }
  if (!sent.has_value()) {
    return std::unexpected(sent.error());
  }
  if (reply.what != kRunOnLooper) {
    return Failure(ErrorCode::NotFound, "the looper is gone");
  }
  return {};
}

bool RunRequestedWork(BLooper& looper, BMessage& message) {
  if (message.what != kRunOnLooper) {
    return false;
  }
  const auto number = static_cast<std::uint64_t>(message.GetInt64("work", 0));
  std::function<void(BLooper&)>* work = nullptr;
  {
    std::scoped_lock lock(sWorkLock);
    const auto found = Work().find(number);
    if (found != Work().end() && !found->second.done) {
      found->second.running = true;
      work = &found->second.work;
    }
  }
  // the entry stays while it runs: its sender waits for that
  if (work != nullptr && *work) {
    (*work)(looper);
  }
  {
    std::scoped_lock lock(sWorkLock);
    if (const auto found = Work().find(number); found != Work().end()) {
      found->second.running = false;
      found->second.done = true;
    }
  }
  sWorkChanged.notify_all();
  (void)message.SendReply(BMessage(kRunOnLooper));
  return true;
}

std::expected<void, Error> LooperPort::Push(std::unique_ptr<BMessage> message) {
  bool queued = false;
  std::function<void()> waker;
  {
    std::scoped_lock lock(fLock);
    if (!fClosed) {
      sActivity++;
      fQueue.push_back(std::move(message));
      fAvailable.notify_one();
      waker = fWaker;
      if (waker) {
        fWakersRunning++;
      }
      queued = true;
    }
  }
  if (!queued) {
    // Refused: the message dies here, outside the lock, which may wake
    // its sender with kNoReply.
    return Failure(ErrorCode::NotFound, "the looper has quit");
  }
  if (waker) {
    waker();
    {
      std::scoped_lock lock(fLock);
      fWakersRunning--;
    }
    fWakersDone.notify_all();
  }
  return {};
}

std::unique_ptr<BMessage> LooperPort::Pop() {
  std::unique_lock lock(fLock);
  _Dispatched();
  fAvailable.wait(lock, [this] { return !fQueue.empty() || fClosed; });
  if (fQueue.empty()) {
    return nullptr;
  }
  std::unique_ptr<BMessage> message = std::move(fQueue.front());
  fQueue.pop_front();
  fDispatching = true;
  fHandling = message->what;
  return message;
}

std::unique_ptr<BMessage> LooperPort::TryPop() {
  std::scoped_lock lock(fLock);
  _Dispatched();
  if (fQueue.empty()) {
    return nullptr;
  }
  std::unique_ptr<BMessage> message = std::move(fQueue.front());
  fQueue.pop_front();
  fDispatching = true;
  fHandling = message->what;
  return message;
}

void LooperPort::SetWaker(std::function<void()> waker) {
  std::unique_lock lock(fLock);
  fWaker = std::move(waker);
  // A Push() may still be calling the old waker outside the lock.
  fWakersDone.wait(lock, [this] { return fWakersRunning == 0; });
}

void LooperPort::Close() {
  std::deque<std::unique_ptr<BMessage>> dropped;
  {
    std::scoped_lock lock(fLock);
    _Dispatched();
    fClosed = true;
    dropped.swap(fQueue);
  }
  fAvailable.notify_all();
  // The dropped messages are destroyed here, outside the lock.
}

bool LooperPort::IsOpen() const {
  std::scoped_lock lock(fLock);
  return !fClosed;
}

void LooperPort::SetThread(std::thread::id thread) {
  std::scoped_lock lock(fLock);
  fThread = thread;
}

std::thread::id LooperPort::Thread() const {
  std::scoped_lock lock(fLock);
  return fThread;
}

void LooperPort::SetStarted(bool started) {
  std::scoped_lock lock(fLock);
  fStarted = started;
}

bool LooperPort::HasStarted() const {
  std::scoped_lock lock(fLock);
  return fStarted;
}

void LooperPort::Finish() {
  {
    std::scoped_lock lock(fLock);
    fDone = true;
  }
  fFinished.notify_all();
}

bool LooperPort::WaitFinished(std::chrono::microseconds timeout) {
  std::unique_lock lock(fLock);
  return WaitServingWork(fFinished, lock, timeout, [this] { return fDone; });
}

void ReplyWaiter::Deliver(BMessage reply) {
  {
    std::scoped_lock lock(fLock);
    if (fReply.has_value()) {
      return;
    }
    fReply = std::move(reply);
  }
  fArrived.notify_all();
}

std::optional<BMessage> ReplyWaiter::Wait(std::chrono::microseconds timeout) {
  std::unique_lock lock(fLock);
  if (!WaitServingWork(fArrived, lock, timeout,
                       [this] { return fReply.has_value(); })) {
    return std::nullopt;
  }
  return std::move(fReply);
}

WaitingWork::WaitingWork(std::function<void()> work)
    : fWork(std::move(work)), fPrevious(tWaitingWork) {
  tWaitingWork = &fWork;
}

WaitingWork::~WaitingWork() { tWaitingWork = fPrevious; }

const std::function<void()>* WaitingWork::Current() { return tWaitingWork; }

namespace {

// A thread of LooperThreads.
struct LooperThread {
  std::uint64_t serial = 0;
  BMessenger looper;
  std::string name;
  bool asked = false;  // sent kQuitNow by QuitAll()
};

// The threads of LooperThreads. Never destroyed: a thread that was not
// waited for may still end while the process's statics are destroyed.
struct LooperThreadList {
  std::mutex lock;
  std::condition_variable changed;
  std::vector<LooperThread> threads;
};

LooperThreadList& ThreadList() {
  static LooperThreadList* const list = new LooperThreadList;
  return *list;
}

// The thread of \a serial has ended, or could not be started.
void EndLooperThread(std::uint64_t serial) {
  LooperThreadList& list = ThreadList();
  // signaled under the lock: the waiter cannot go on, nor the process
  // end, before the lock is released
  std::scoped_lock lock(list.lock);
  std::erase_if(list.threads, [serial](const LooperThread& thread) {
    return thread.serial == serial;
  });
  list.changed.notify_all();
}

// Ends the count of its thread as the thread's thread_local objects are
// destroyed: LooperThreads::Entered() makes it first, so it goes last.
class LooperThreadExit {
 public:
  explicit LooperThreadExit(std::uint64_t serial) : fSerial(serial) {}

  ~LooperThreadExit() { EndLooperThread(fSerial); }

  LooperThreadExit(const LooperThreadExit&) = delete;
  LooperThreadExit& operator=(const LooperThreadExit&) = delete;

 private:
  std::uint64_t fSerial;
};

}  // namespace

void LooperThreads::Starting(std::uint64_t serial, BMessenger looper,
                             std::string name) {
  LooperThreadList& list = ThreadList();
  std::scoped_lock lock(list.lock);
  list.threads.push_back({serial, std::move(looper), std::move(name), false});
  // a QuitAll() under way quits it as well
  list.changed.notify_all();
}

void LooperThreads::NotStarted(std::uint64_t serial) {
  EndLooperThread(serial);
}

void LooperThreads::Entered(std::uint64_t serial) {
  thread_local const LooperThreadExit ending(serial);
  (void)ending;
}

std::vector<std::string> LooperThreads::QuitAll(
    std::chrono::microseconds timeout) {
  LooperThreadList& list = ThreadList();
  // beyond the clock's range the wait is infinite, as in WaitServingWork()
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
    std::vector<BMessenger> ask;
    for (LooperThread& thread : list.threads) {
      if (!thread.asked) {
        thread.asked = true;
        ask.push_back(thread.looper);
      }
    }
    if (!ask.empty()) {
      // outside the lock: a looper may start another as it quits
      lock.unlock();
      for (const BMessenger& looper : ask) {
        (void)looper.SendMessage(kQuitNow);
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
    (void)WaitServingWork(list.changed, lock, left, [&] {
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

ReplyToken::ReplyToken(std::weak_ptr<ReplyWaiter> waiterOfSender,
                       BMessenger replyAddress)
    : waiter(std::move(waiterOfSender)), replyTo(std::move(replyAddress)) {}

ReplyToken::~ReplyToken() {
  // B_NO_REPLY: a waiting sender must not wait for ever.
  if (fAnswered) {
    return;
  }
  if (const std::shared_ptr<ReplyWaiter> sender = waiter.lock()) {
    sender->Deliver(BMessage(kNoReply));
  }
}

bool ReplyToken::IsWaiting() const { return !fAnswered && !waiter.expired(); }

bool ReplyToken::Answer() {
  if (fAnswered) {
    return false;
  }
  fAnswered = true;
  return true;
}

}  // namespace ngui
