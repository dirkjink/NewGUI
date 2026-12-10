/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/headless_platform.hpp>

#include <algorithm>
#include <utility>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>

#include <libngui/private/platform_event.hpp>

namespace ngui::platform {

// What the platform and its windows share; the windows may outlive the
// platform's object only as long as nobody uses them.
struct HeadlessWindow::Shared {
  mutable std::mutex lock;
  std::condition_variable changed;
  std::deque<std::function<void()>> work;
  bool woken = false;
  bool processing = false;
  std::uint64_t activity = 0;
  std::vector<HeadlessWindow*> windows;
  HeadlessWindow* active = nullptr;
  std::vector<HeadlessWindow*> stacking;  // front to back
  ClipboardData clipboard;
  CursorShape cursor;
  bool cursorVisible = true;
  HeadlessPlatform::FileDialogAnswer answer;
  std::vector<FileDialogSpec> dialogs;
  std::vector<NotificationSpec> notifications;
  AppMetadata appMetadata;
  bool systemMenuBar = false;
  bool systemDrag = false;
};

namespace {

// The application became active or inactive, as a window system tells it.
void SendAppActivated(bool active) {
  BMessage message(kAppActivated);
  (void)message.AddBool("active", active);
  (void)AppMessenger().SendMessage(message);
}

}  // namespace

// #pragma mark - HeadlessWindow

HeadlessWindow::HeadlessWindow(std::shared_ptr<Shared> shared,
                               const WindowSpec& spec, float scale)
    : fShared(std::move(shared)),
      fTitle(spec.title),
      fFrame(spec.frame),
      fScale(scale),
      fTarget(spec.target),
      fParent(spec.parent),
      fPopup(spec.popup),
      fDecorated(spec.decorated),
      fTransparent(spec.transparent) {}

HeadlessWindow::~HeadlessWindow() {
  bool wasActive = false;
  {
    std::scoped_lock lock(fShared->lock);
    std::erase(fShared->windows, this);
    std::erase(fShared->stacking, this);
    wasActive = fShared->active == this;
    if (wasActive) {
      fShared->active = nullptr;
    }
  }
  if (wasActive) {
    SendAppActivated(false);
  }
}

void HeadlessWindow::SetTitle(std::string_view title) {
  std::scoped_lock lock(fLock);
  fTitle = title;
}

void HeadlessWindow::Show() {
  {
    std::scoped_lock lock(fLock);
    fShown = true;
  }
  _ToFront();
}

void HeadlessWindow::_ToFront() {
  std::scoped_lock lock(fShared->lock);
  std::erase(fShared->stacking, this);
  fShared->stacking.insert(fShared->stacking.begin(), this);
}

std::expected<void, Error> HeadlessWindow::SendBehind(PlatformWindow* other) {
  auto* behind = dynamic_cast<HeadlessWindow*>(other);
  if ((other != nullptr && behind == nullptr) || behind == this) {
    return Failure(ErrorCode::InvalidArgument,
                   "no other window of this platform");
  }
  std::scoped_lock lock(fShared->lock);
  std::erase(fShared->stacking, this);
  const auto place = behind != nullptr
                         ? std::ranges::find(fShared->stacking, behind)
                         : fShared->stacking.end();
  fShared->stacking.insert(place == fShared->stacking.end() ? place : place + 1,
                           this);
  return {};
}

void HeadlessWindow::Hide() {
  std::scoped_lock lock(fLock);
  fShown = false;
}

void HeadlessWindow::MoveTo(gfx::Point where) {
  std::scoped_lock lock(fLock);
  fFrame = {where.x, where.y, where.x + fFrame.Width(),
            where.y + fFrame.Height()};
}

void HeadlessWindow::ResizeTo(gfx::Size size) {
  std::scoped_lock lock(fLock);
  fFrame = {fFrame.x0, fFrame.y0, fFrame.x0 + size.w, fFrame.y0 + size.h};
}

void HeadlessWindow::SetSizeLimits(gfx::Size min, gfx::Size max) {
  std::scoped_lock lock(fLock);
  fMinSize = min;
  fMaxSize = max;
}

gfx::Rect HeadlessWindow::Frame() const {
  std::scoped_lock lock(fLock);
  return fFrame;
}

float HeadlessWindow::Scale() const { return fScale; }

gfx::NativeWindow HeadlessWindow::Native() const {
  std::scoped_lock lock(fLock);
  gfx::NativeWindow native;
  native.size = {fFrame.Width(), fFrame.Height()};
  native.scale = fScale;
  return native;
}

void HeadlessWindow::SetTarget(BMessenger target) {
  std::scoped_lock lock(fLock);
  fTarget = std::move(target);
}

void HeadlessWindow::Activate() {
  // as a window system tells both windows
  BMessage inactive(kWindowActivated);
  (void)inactive.AddBool("active", false);
  HeadlessWindow* previous = nullptr;
  {
    std::scoped_lock lock(fShared->lock);
    previous = fShared->active;
    std::erase(fShared->stacking, this);
    fShared->stacking.insert(fShared->stacking.begin(), this);
    if (previous == this) {
      return;
    }
    fShared->active = this;
    // sent under the lock: a window that goes away meanwhile waits for it
    if (previous != nullptr) {
      (void)previous->Send(inactive);
    }
  }
  BMessage active(kWindowActivated);
  (void)active.AddBool("active", true);
  (void)Send(active);
  if (previous == nullptr) {
    SendAppActivated(true);
  }
}

std::expected<void, Error> HeadlessWindow::Present(
    const gfx::CpuPixels& pixels, std::span<const gfx::IntRect>) {
  auto frame = std::make_shared<PresentedFrame>();
  frame->width = pixels.width;
  frame->height = pixels.height;
  frame->stride = pixels.stride;
  frame->format = pixels.format;
  frame->bytes.assign(pixels.bytes.begin(), pixels.bytes.end());
  std::scoped_lock lock(fLock);
  fLastFrame = std::move(frame);
  fFrames++;
  return {};
}

std::string HeadlessWindow::Title() const {
  std::scoped_lock lock(fLock);
  return fTitle;
}

bool HeadlessWindow::IsShown() const {
  std::scoped_lock lock(fLock);
  return fShown;
}

void HeadlessWindow::SetAlwaysOnTop(bool onTop) {
  std::scoped_lock lock(fLock);
  fOnTop = onTop;
}

bool HeadlessWindow::IsAlwaysOnTop() const {
  std::scoped_lock lock(fLock);
  return fOnTop;
}

void HeadlessWindow::SetDecorated(bool decorated) {
  std::scoped_lock lock(fLock);
  fDecorated = decorated;
}

bool HeadlessWindow::IsDecorated() const {
  std::scoped_lock lock(fLock);
  return fDecorated;
}

bool HeadlessWindow::IsTransparent() const {
  std::scoped_lock lock(fLock);
  return fTransparent;
}

bool HeadlessWindow::IsMinimized() const {
  std::scoped_lock lock(fLock);
  return fMinimized;
}

void HeadlessWindow::Minimize(bool minimize) {
  {
    std::scoped_lock lock(fLock);
    fMinimized = minimize;
  }
  BMessage message(kMinimize);
  (void)message.AddBool("minimize", minimize);
  (void)Send(message);
}

bool HeadlessWindow::IsPopup() const { return fPopup; }

PlatformWindow* HeadlessWindow::Parent() const { return fParent; }

std::pair<gfx::Size, gfx::Size> HeadlessWindow::SizeLimits() const {
  std::scoped_lock lock(fLock);
  return {fMinSize, fMaxSize};
}

BMessenger HeadlessWindow::Target() const {
  std::scoped_lock lock(fLock);
  return fTarget;
}

std::shared_ptr<const HeadlessWindow::PresentedFrame>
HeadlessWindow::LastFrame() const {
  std::scoped_lock lock(fLock);
  return fLastFrame;
}

std::size_t HeadlessWindow::CountFrames() const {
  std::scoped_lock lock(fLock);
  return fFrames;
}

bool HeadlessWindow::IsAccessibilityActive() const {
  std::scoped_lock lock(fLock);
  return fAccessibilityActive;
}

void HeadlessWindow::UpdateAccessibility(
    const accessibility::AccessibleTree& tree) {
  std::scoped_lock lock(fLock);
  fAccessibleTree = tree;
  fAccessibleUpdates++;
}

void HeadlessWindow::SetAccessibilityActive(bool active) {
  {
    std::scoped_lock lock(fLock);
    fAccessibilityActive = active;
  }
  // not an input event (Record & Replay leaves it out)
  if (active) {
    (void)Target().SendMessage(accessibility::accessibility_requested);
  }
}

std::optional<accessibility::AccessibleTree>
HeadlessWindow::LastAccessibleTree() const {
  std::scoped_lock lock(fLock);
  return fAccessibleTree;
}

std::size_t HeadlessWindow::CountAccessibleUpdates() const {
  std::scoped_lock lock(fLock);
  return fAccessibleUpdates;
}

bool HeadlessWindow::CanDragToSystem() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->systemDrag && !fPopup;
}

std::expected<void, Error> HeadlessWindow::StartSystemDrag(
    std::vector<DragItem> items) {
  if (!CanDragToSystem()) {
    return Failure(ErrorCode::NotSupported, "no drags to other applications");
  }
  std::scoped_lock lock(fLock);
  fSystemDrags.push_back(std::move(items));
  return {};
}

void HeadlessWindow::SetFrameLayout(const WindowFrameLayout& layout) {
  std::scoped_lock lock(fLock);
  fFrameLayout = layout;
}

WindowFrameLayout HeadlessWindow::FrameLayout() const {
  std::scoped_lock lock(fLock);
  return fFrameLayout;
}

void HeadlessWindow::SetMaterials(const std::vector<MaterialArea>& areas) {
  std::scoped_lock lock(fLock);
  fMaterials = areas;
}

std::vector<MaterialArea> HeadlessWindow::Materials() const {
  std::scoped_lock lock(fLock);
  return fMaterials;
}

std::vector<std::vector<DragItem>> HeadlessWindow::SystemDrags() const {
  std::scoped_lock lock(fLock);
  return fSystemDrags;
}

bool HeadlessWindow::HasSystemMenuBar() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->systemMenuBar && !fPopup;
}

void HeadlessWindow::SetSystemMenuBar(std::vector<SystemMenuItem> menus) {
  std::scoped_lock lock(fLock);
  fSystemMenus = std::move(menus);
  fSystemMenuUpdates++;
}

std::vector<SystemMenuItem> HeadlessWindow::SystemMenuBar() const {
  std::scoped_lock lock(fLock);
  return fSystemMenus;
}

std::size_t HeadlessWindow::CountSystemMenuBarUpdates() const {
  std::scoped_lock lock(fLock);
  return fSystemMenuUpdates;
}

std::expected<void, Error> HeadlessWindow::ChooseSystemMenuItem(
    std::uint64_t id) const {
  if (auto opened = Send(BMessage(kSystemMenusBeginning));
      !opened.has_value()) {
    return opened;
  }
  BMessage chosen(kSystemMenuInvoked);
  (void)chosen.AddInt64("id", static_cast<std::int64_t>(id));
  if (auto sent = Send(chosen); !sent.has_value()) {
    return sent;
  }
  return Send(BMessage(kSystemMenusEnded));
}

std::expected<void, Error> HeadlessWindow::Send(const BMessage& message) const {
  // an event of the platform, for Record & Replay
  BMessage event(message);
  PlatformEventMark::Set(event);
  return Target().SendMessage(event);
}

std::expected<void, Error> HeadlessWindow::RequestClose() const {
  return Send(BMessage(kQuitRequested));
}

// #pragma mark - HeadlessPlatform

HeadlessPlatform::HeadlessPlatform() : HeadlessPlatform(Options{}) {}

HeadlessPlatform::HeadlessPlatform(const Options& options)
    : fOptions(options), fShared(std::make_shared<HeadlessWindow::Shared>()) {
  fShared->systemMenuBar = options.systemMenuBar;
  fShared->systemDrag = options.systemDrag;
}

HeadlessPlatform::~HeadlessPlatform() = default;

std::string_view HeadlessPlatform::Name() const { return "headless"; }

std::expected<std::unique_ptr<PlatformWindow>, Error>
HeadlessPlatform::CreatePlatformWindow(const WindowSpec& spec) {
  if (spec.popup && spec.parent == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "a popup needs a parent window");
  }
  std::scoped_lock lock(fShared->lock);
  std::unique_ptr<HeadlessWindow> window(
      new HeadlessWindow(fShared, spec, fOptions.scale));
  fShared->windows.push_back(window.get());
  return window;
}

std::vector<DisplayInfo> HeadlessPlatform::Displays() const {
  std::scoped_lock lock(fShared->lock);
  return {{{0, 0, fOptions.screen.w, fOptions.screen.h},
           fOptions.scale,
           true,
           fOptions.usable}};
}

void HeadlessPlatform::SetScreen(gfx::Size size, float scale) {
  BMessage changed(kScreenChanged);
  (void)changed.AddRect("frame", {0, 0, size.w, size.h});
  (void)changed.AddFloat("scale", scale);
  // sent under the lock: a window that goes away meanwhile waits for it
  std::scoped_lock lock(fShared->lock);
  fOptions.screen = size;
  fOptions.scale = scale;
  for (HeadlessWindow* window : fShared->windows) {
    if (!window->IsPopup()) {
      (void)window->Send(changed);
    }
  }
}

void HeadlessPlatform::ProcessEvents() {
  std::deque<std::function<void()>> work;
  {
    std::scoped_lock lock(fShared->lock);
    if (fShared->work.empty()) {
      return;
    }
    work.swap(fShared->work);
    fShared->processing = true;
  }
  for (std::function<void()>& item : work) {
    item();
  }
  std::scoped_lock lock(fShared->lock);
  fShared->processing = false;
  fShared->activity++;
}

void HeadlessPlatform::WaitForEvents() {
  std::unique_lock lock(fShared->lock);
  fShared->changed.wait(
      lock, [&] { return fShared->woken || !fShared->work.empty(); });
  fShared->woken = false;
}

void HeadlessPlatform::Wake() {
  {
    std::scoped_lock lock(fShared->lock);
    fShared->woken = true;
  }
  fShared->changed.notify_all();
}

std::expected<void, Error> HeadlessPlatform::SetClipboard(
    const ClipboardData& data) {
  std::scoped_lock lock(fShared->lock);
  fShared->clipboard = data;
  return {};
}

std::expected<ClipboardData, Error> HeadlessPlatform::Clipboard() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->clipboard;
}

void HeadlessPlatform::SetCursor(const CursorShape& cursor) {
  std::scoped_lock lock(fShared->lock);
  fShared->cursor = cursor;
}

void HeadlessPlatform::SetCursorVisible(bool visible) {
  std::scoped_lock lock(fShared->lock);
  fShared->cursorVisible = visible;
}

std::expected<void, Error> HeadlessPlatform::ShowFileDialog(
    const FileDialogSpec& spec, std::function<void(FileDialogResult)> done) {
  if (!done) {
    return Failure(ErrorCode::InvalidArgument, "no callback");
  }
  FileDialogAnswer answer;
  {
    std::scoped_lock lock(fShared->lock);
    fShared->dialogs.push_back(spec);
    answer = fShared->answer;
  }
  // later, as a real dialog answers
  Post([spec, answer = std::move(answer), done = std::move(done)] {
    done(answer ? answer(spec) : FileDialogResult(std::vector<std::string>()));
  });
  return {};
}

bool HeadlessPlatform::HasTransparentWindows() const { return true; }

bool HeadlessPlatform::HasMaterials() const { return fOptions.materials; }

SystemColorScheme HeadlessPlatform::ColorScheme() const {
  std::scoped_lock lock(fShared->lock);
  return fOptions.colorScheme;
}

std::optional<gfx::Color> HeadlessPlatform::AccentColor() const {
  std::scoped_lock lock(fShared->lock);
  return fOptions.accentColor;
}

void HeadlessPlatform::SetAccentColor(std::optional<gfx::Color> accent) {
  {
    std::scoped_lock lock(fShared->lock);
    if (fOptions.accentColor == accent) {
      return;
    }
    fOptions.accentColor = accent;
  }
  (void)AppMessenger().SendMessage(kSystemColorsChanged);
}

void HeadlessPlatform::SetColorScheme(SystemColorScheme scheme) {
  {
    std::scoped_lock lock(fShared->lock);
    if (fOptions.colorScheme == scheme) {
      return;
    }
    fOptions.colorScheme = scheme;
  }
  (void)AppMessenger().SendMessage(kSystemColorsChanged);
}

std::expected<void, Error> HeadlessPlatform::ShowNotification(
    const NotificationSpec& spec) {
  std::scoped_lock lock(fShared->lock);
  if (!spec.id.empty()) {
    for (NotificationSpec& shown : fShared->notifications) {
      if (shown.id == spec.id) {
        shown = spec;
        return {};
      }
    }
  }
  fShared->notifications.push_back(spec);
  return {};
}

void HeadlessPlatform::Post(std::function<void()> work) {
  {
    std::scoped_lock lock(fShared->lock);
    fShared->work.push_back(std::move(work));
    fShared->activity++;
  }
  fShared->changed.notify_all();
}

std::vector<HeadlessWindow*> HeadlessPlatform::Windows() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->windows;
}

void HeadlessPlatform::DeactivateAll() {
  BMessage inactive(kWindowActivated);
  (void)inactive.AddBool("active", false);
  {
    // sent under the lock: a window that goes away meanwhile waits for it
    std::scoped_lock lock(fShared->lock);
    HeadlessWindow* previous = std::exchange(fShared->active, nullptr);
    if (previous == nullptr) {
      return;
    }
    (void)previous->Send(inactive);
  }
  SendAppActivated(false);
}

std::vector<HeadlessWindow*> HeadlessPlatform::StackingOrder() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->stacking;
}

HeadlessWindow* HeadlessPlatform::ActiveWindow() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->active;
}

CursorShape HeadlessPlatform::Cursor() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->cursor;
}

bool HeadlessPlatform::CursorVisible() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->cursorVisible;
}

void HeadlessPlatform::SetFileDialogAnswer(FileDialogAnswer answer) {
  std::scoped_lock lock(fShared->lock);
  fShared->answer = std::move(answer);
}

std::vector<FileDialogSpec> HeadlessPlatform::FileDialogs() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->dialogs;
}

std::vector<NotificationSpec> HeadlessPlatform::Notifications() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->notifications;
}

void HeadlessPlatform::SetAppMetadata(const platform::AppMetadata& metadata) {
  std::scoped_lock lock(fShared->lock);
  fShared->appMetadata = metadata;
}

platform::AppMetadata HeadlessPlatform::AppMetadata() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->appMetadata;
}

std::expected<void, Error> HeadlessPlatform::ClickNotification(
    std::size_t index) const {
  BMessenger target;
  BMessage click;
  {
    std::scoped_lock lock(fShared->lock);
    if (index >= fShared->notifications.size()) {
      return Failure(ErrorCode::InvalidArgument, "no such notification");
    }
    const NotificationSpec& shown = fShared->notifications[index];
    if (!shown.onClick.has_value()) {
      return Failure(ErrorCode::InvalidArgument,
                     "the notification takes no click");
    }
    target = shown.target;
    click = *shown.onClick;
  }
  return target.SendMessage(click);
}

bool HeadlessPlatform::IsIdle() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->work.empty() && !fShared->processing;
}

std::uint64_t HeadlessPlatform::Activity() const {
  std::scoped_lock lock(fShared->lock);
  return fShared->activity;
}

}  // namespace ngui::platform
