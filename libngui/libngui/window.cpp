/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <map>
#include <mutex>
#include <utility>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>

#include <libngui/private/application_private.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>

namespace ngui {

namespace {

// Draw a frame: the window posts it to itself once per batch of changes
// (Haiku's _UPDATE_).
constexpr std::uint32_t kUpdate = four_char_code("_UPD");

// Asks a window to activate itself (from a window a modal one blocks).
constexpr std::uint32_t kActivateRequest = four_char_code("_ACQ");

// The windows of the process, in the order they were made, for the
// application (Haiku's looper list).
std::mutex sWindowsLock;
std::vector<Messenger> sWindows;
// their titles, in the same order (WindowEntries())
std::vector<std::string> sWindowTitles;
// their serials, in the same order, and the next one
std::vector<std::uint64_t> sWindowSerials;
std::uint64_t sNextWindowSerial = 0;

// Where they are on the screen, in the same order: for a drag from one of
// them, which must find the window under the mouse (module P4).
struct WindowPlace {
  gfx::Rect frame = {0, 0, 0, 0};
  bool shown = false;
  std::uint64_t front = 0;  // larger: activated or shown later
  BWindowFeel feel = BWindowFeel::Normal;
  // its platform window, while the window lives (SendBehind())
  platform::extension::PlatformWindow* platformWindow = nullptr;
};
std::vector<WindowPlace> sWindowPlaces;
std::uint64_t sNextFront = 1;

// A drag of the application over a window (DragMessage()): to the window
// under the mouse, with "where" (screen), "message", "offset", "reply"
// (Messenger) and "phase": 0 over it, 1 dropped on it, 2 gone from it.
constexpr std::uint32_t kDragTrack = four_char_code("_DTK");
constexpr std::int32_t kDragOver = 0;
constexpr std::int32_t kDragDropped = 1;
constexpr std::int32_t kDragGone = 2;

// Where the replies to a running drag go, by the drag's number ("drag" of
// kDragTrack): a Message carries no messenger.
std::mutex sDragRepliesLock;
std::map<std::int64_t, Messenger> sDragReplies;
std::int64_t sNextDrag = 1;

// The window of the application in front at \a screen, if any.
Messenger WindowAt(gfx::Point screen) {
  std::scoped_lock lock(sWindowsLock);
  Messenger found;
  std::uint64_t front = 0;
  for (std::size_t i = 0; i < sWindows.size(); i++) {
    const WindowPlace& place = sWindowPlaces[i];
    if (place.shown && place.frame.contains(screen) && place.front >= front) {
      found = sWindows[i];
      front = place.front;
    }
  }
  return found;
}

// What of \a message goes to other applications (module P4): its MIME
// fields, and its "paths" as a text/uri-list.
std::vector<platform::extension::DragItem> DragItemsOf(const Message& message) {
  std::vector<platform::extension::DragItem> items;
  for (const FieldInfo& field : message.fields(TypeCode::mime)) {
    if (auto data = message.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      items.push_back(
          {field.name, std::vector<std::byte>(data->begin(), data->end())});
    }
  }
  std::string uris;
  for (std::int32_t i = 0; auto path = message.find_string("paths", i); i++) {
    uris += details::file_uri(*path) + "\r\n";
  }
  if (!uris.empty() && !message.has_data("text/uri-list", TypeCode::mime)) {
    const auto* bytes = reinterpret_cast<const std::byte*>(uris.data());
    items.push_back(
        {"text/uri-list", std::vector<std::byte>(bytes, bytes + uris.size())});
  }
  return items;
}

// The shown windows with BWindowFeel::ModalApp, under sWindowsLock.
struct ModalWindow {
  const BWindow* window;
  Messenger messenger;
  BWindowFeel feel;
  std::vector<Messenger> subset;  // ModalSubset: the windows it blocks
};
std::vector<ModalWindow> sModalWindows;

// Mouse and keyboard input, which a modal window takes from the others.
bool IsInput(std::uint32_t what) {
  return what == msg_mouse_down || what == msg_mouse_up ||
         what == msg_mouse_moved || what == msg_mouse_wheel_changed ||
         what == msg_key_down || what == msg_key_up ||
         what == msg_input_method_event;
}

// The deepest visible view at \a point, given in \a view's coordinates.
BView* ViewAt(BView* view, gfx::Point point) {
  if (!view->Bounds().contains(point)) {
    return nullptr;
  }
  for (std::int32_t i = view->CountChildren() - 1; i >= 0; i--) {
    BView* child = view->ChildAt(i);
    if (child->IsHidden()) {
      continue;
    }
    if (BView* found = ViewAt(child, child->ConvertFromParent(point))) {
      return found;
    }
  }
  return view;
}

// Shows the \a dirty areas of \a surface in \a window, in device pixels
// rounded outwards.
void Present(platform::extension::PlatformWindow& window,
             gfx::extension::Surface& surface,
             const std::vector<gfx::Rect>& dirty, float scale) {
  const std::optional<gfx::extension::CpuPixels> pixels = surface.pixels();
  if (!pixels.has_value()) {
    return;
  }
  // a huge content size stays in the range of the device pixels
  const auto device = [](double value) {
    return static_cast<std::int32_t>(std::clamp(
        value, static_cast<double>(std::numeric_limits<std::int32_t>::min()),
        static_cast<double>(std::numeric_limits<std::int32_t>::max())));
  };
  std::vector<gfx::IntRect> areas;
  for (const gfx::Rect& rect : dirty) {
    if (!rect.is_finite()) {
      continue;
    }
    areas.push_back({device(std::floor(static_cast<double>(rect.x0) * scale)),
                     device(std::floor(static_cast<double>(rect.y0) * scale)),
                     device(std::ceil(static_cast<double>(rect.x1) * scale)),
                     device(std::ceil(static_cast<double>(rect.y1) * scale))});
  }
  (void)window.present(*pixels, areas);
}

// The views of a subtree, depth first.
template <typename Visit>
void ForEachView(BView* view, Visit visit) {
  visit(view);
  for (std::int32_t i = 0; i < view->CountChildren(); i++) {
    ForEachView(view->ChildAt(i), visit);
  }
}

// NewGUI (18.9): the cursor over a frame's \a region that resizes; the
// arrow for a region that is no border or corner.
StandardCursor ResizeCursor(look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  switch (region) {
    case Region::left_border:
    case Region::right_border:
      return StandardCursor::resize_east_west;
    case Region::top_border:
    case Region::bottom_border:
      return StandardCursor::resize_north_south;
    case Region::left_top_corner:
    case Region::right_bottom_corner:
      return StandardCursor::resize_north_west_south_east;
    case Region::right_top_corner:
    case Region::left_bottom_corner:
      return StandardCursor::resize_north_east_south_west;
    default:
      return StandardCursor::system_default;
  }
}

// NewGUI (18.9): what a press on a frame's \a region that resizes does in
// the window system; nullopt for a region that is no border or corner.
std::optional<platform::extension::WindowFrameHit> ResizeHit(
    look::WindowDecorator::Region region) {
  using Region = look::WindowDecorator::Region;
  using Hit = platform::extension::WindowFrameHit;
  switch (region) {
    case Region::left_border:
      return Hit::resize_left;
    case Region::right_border:
      return Hit::resize_right;
    case Region::top_border:
      return Hit::resize_top;
    case Region::bottom_border:
      return Hit::resize_bottom;
    case Region::left_top_corner:
      return Hit::resize_top_left;
    case Region::right_top_corner:
      return Hit::resize_top_right;
    case Region::left_bottom_corner:
      return Hit::resize_bottom_left;
    case Region::right_bottom_corner:
      return Hit::resize_bottom_right;
    default:
      return std::nullopt;
  }
}

}  // namespace

// A popup of the window (NewGUI): a root view whose frame is on the
// screen, the platform popup it is shown in and what is drawn there. It is
// a handler of the window, so that the popup's events arrive in the
// window's thread.
class BWindow::PopupSurface : public Handler {
 public:
  explicit PopupSurface(BWindow* window) : Handler("popup"), fWindow(window) {}

  void message_received(Message* message) override {
    fWindow->_PopupEvent(this, message);
  }

  BWindow* fWindow;
  std::unique_ptr<BView> root;
  std::unique_ptr<platform::extension::PlatformWindow> platformWindow;
  gfx::extension::SurfaceRef surface;
  float scale = 1;
  std::vector<gfx::Rect> dirty;
  gfx::DisplayListRef lastFrame;
  // NewGUI: a menu's rounded corners (18.16), 0 for square
  float cornerRadius = 0;
  // NewGUI: how far a menu's shadow reaches beyond it (18.16); the
  // platform window is that much larger, the root at (left, top) in it
  look::Insets shadow{0, 0, 0, 0};
  // NewGUI: the window system draws the look's material behind the menu
  // (18.20); the look's shadow stays outside it
  bool material = false;

  bool HasShadow() const { return shadow != look::Insets{0, 0, 0, 0}; }

  // The platform window's frame on the screen around the root's \a frame.
  gfx::Rect Outer(const gfx::Rect& frame) const {
    return {frame.x0 - shadow.left, frame.y0 - shadow.top,
            frame.x1 + shadow.right, frame.y1 + shadow.bottom};
  }

  // The root's \a frame in the platform window: where the menu takes the
  // mouse.
  gfx::Rect Inner(const gfx::Rect& frame) const {
    return {shadow.left, shadow.top, shadow.left + frame.width(),
            shadow.top + frame.height()};
  }

  // Tells the platform window to take the mouse only on the menu, not on
  // its shadow, for the root's \a frame.
  void SetInputShape(const gfx::Rect& frame) {
    if (platformWindow == nullptr || !HasShadow()) {
      return;
    }
    platform::extension::WindowFrameLayout layout;
    layout.input = {Inner(frame)};
    platformWindow->set_frame_layout(layout);
  }

  // Tells the platform window where the menu's material lies, for the
  // root's \a frame (18.20), dark for a \a dark palette.
  void SetMaterial(const gfx::Rect& frame, bool dark) {
    if (platformWindow == nullptr || !material) {
      return;
    }
    platformWindow->set_materials(
        {{Inner(frame), cornerRadius, look::Material::menu, dark}});
  }
};

namespace {

// NewGUI (18.16): the farthest a menu's shadow may reach beyond it on a
// side, so that a look cannot make its window huge
constexpr float kMaxMenuShadow = 64;

// \a root's list in a popup of \a size, cut to corners of \a radius (a
// menu's, 18.16) if it has them.
gfx::DisplayListRef PopupList(const gfx::DisplayListRef& root, gfx::Size size,
                              float radius) {
  if (radius <= 0) {
    return root;
  }
  gfx::Canvas canvas({0, 0, size.w, size.h});
  canvas.clip_rrect({{0, 0, size.w, size.h}, gfx::Radii::uniform(radius)});
  canvas.draw_list(root, {0, 0});
  return canvas.finish();
}

}  // namespace

// The window whose message this thread dispatches (Haiku's
// BLooper::LooperForThread(find_thread(NULL))).
thread_local BWindow* sDispatchingWindow = nullptr;

// A keyboard shortcut (Haiku's BWindow::Shortcut): a key with prepared
// modifiers and either a menu item or a message for a target.
struct BWindow::Shortcut {
  std::uint32_t fKey = 0;
  BModifierFlags fModifiers;
  widgets::MenuItem* fMenuItem = nullptr;
  std::unique_ptr<Message> fMessage;
  Handler* fTarget = nullptr;

  static BModifierFlags AllowedModifiers() {
    // NewGUI: no Menu key
    return BModifier::Command | BModifier::Option | BModifier::Shift |
           BModifier::Control;
  }

  static std::uint32_t PrepareKey(std::uint32_t key) {
    // NewGUI: ASCII only (Haiku: BUnicodeChar::ToUpper())
    if (key >= 'a' && key <= 'z') {
      return key - 'a' + 'A';
    }
    return key;
  }

  static BModifierFlags PrepareModifiers(BModifierFlags modifiers) {
    const BModifierFlags allowed =
        BModifierFlags::from_raw(modifiers.raw() & AllowedModifiers().raw());
    if (modifiers.has(BModifier::NoCommand)) {
      return BModifierFlags::from_raw(
          allowed.raw() & ~BModifierFlags(BModifier::Command).raw());
    }
    return allowed | BModifier::Command;
  }
};

// What a drag started in this window keeps (DragMessage(), module P4).
struct BWindow::Drag {
  Message message;
  Messenger replyTo;
  gfx::Point offset;        // the mouse in the image
  std::int64_t number = 0;  // its replyTo in sDragReplies
  BView* image = nullptr;   // its popup, if it has one
  Messenger over;           // the window the mouse is over
};

// The mouse pressed on the frame NewGUI draws (Haiku's DefaultWindowBehaviour
// and its states).
struct BWindow::FrameTracking {
  enum class Action : std::uint8_t {
    Drag,          // DragState: the window moves
    Resize,        // ResizeState: the right bottom corner
    ResizeBorder,  // ResizeBorderState: the borders by the secondary button
    SlideTab,      // SlideTabState: the tab along the top
    Button         // DecoratorButtonState: close, zoom or minimize
  };

  Action action = Action::Drag;
  look::WindowDecorator::Region region = look::WindowDecorator::Region::none;
  gfx::Point start;  // the mouse on the screen
  gfx::Rect frame;   // the content area then
  float tabOffset = 0;
};

BWindow::BWindow(gfx::Rect frame, std::string_view title, BWindowLook look,
                 BWindowFlags flags)
    : Looper(title),
      fTitle(title),
      fFlags(flags),
      fFrame(frame),
      fWindowLook(look) {
  {
    std::scoped_lock lock(sWindowsLock);
    sWindows.push_back(Messenger(this));
    sWindowTitles.push_back(fTitle);
    fSerial = sNextWindowSerial++;
    sWindowSerials.push_back(fSerial);
    sWindowPlaces.push_back({frame, false, 0});
  }
  fLook = look::LookRegistry::default_look();
  fPalette = look::Palette::current();
  fRoot = std::make_unique<BView>(Bounds(), "root", kFollowAll, BViewFlags());
  fRoot->SetViewUIColor(look::ColorRole::panel_background);
  fRoot->_Attach(this);

  const details::PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    // NewGUI draws the frame where it is asked to and can (the look has
    // a decorator, the window may be transparent)
    if (Application::window_frames() == WindowFrames::look &&
        look != BWindowLook::NoBorder && platform->has_transparent_windows()) {
      const std::shared_ptr<const look::ControlLook> frameLook = _FrameLook();
      fDecorator =
          frameLook->create_window_decorator(text::TextSystem::get_default());
      if (fDecorator != nullptr) {
        fDecoratorLook = frameLook;
      }
    }
    if (fDecorator != nullptr) {
      fDecorator->set_window_look(look);
      fDecorator->set_flags(flags);
      fDecorator->set_title(fTitle);
      fDecorator->set_content_size({frame.width(), frame.height()});
    }
    platform::extension::WindowSpec spec;
    spec.title = fTitle;
    spec.frame = _PlatformFrame(frame);
    spec.decorated = look != BWindowLook::NoBorder && fDecorator == nullptr;
    spec.utility = look == BWindowLook::Floating;
    spec.transparent = fDecorator != nullptr;
    fLookFrames = spec.transparent;
    spec.resizable = !flags.has(BWindowFlag::NotResizable);
    spec.target = Messenger(this);
    auto window = platform->create_platform_window(spec);
    if (window.has_value()) {
      fPlatformWindow = std::move(*window);
      fScale = fPlatformWindow->scale();
      std::scoped_lock lock(sWindowsLock);
      const auto own = std::ranges::find(sWindows, Messenger(this));
      if (own != sWindows.end()) {
        sWindowPlaces[static_cast<std::size_t>(own - sWindows.begin())]
            .platformWindow = fPlatformWindow.get();
      }
    }
    if (fDecorator != nullptr) {
      _FrameChanged();
    }
  }
  _AddDirty(Bounds());

  // Haiku's shortcuts of every window (Command+Q is handled directly, its
  // message goes to the application). NewGUI: not the ones of window
  // management (minimize, zoom, hide, front, back).
  if (!fFlags.has(BWindowFlag::NotClosable)) {
    AddShortcut('W', BModifier::Command,
                std::make_unique<Message>(msg_quit_requested));
  }
  AddShortcut('X', BModifier::Command, std::make_unique<Message>(msg_cut),
              nullptr);
  AddShortcut('C', BModifier::Command, std::make_unique<Message>(msg_copy),
              nullptr);
  AddShortcut('V', BModifier::Command, std::make_unique<Message>(msg_paste),
              nullptr);
  AddShortcut('A', BModifier::Command,
              std::make_unique<Message>(msg_select_all), nullptr);
}

BWindow::BWindow(gfx::Rect frame, std::string_view title, BWindowLook look,
                 BWindowFeel feel, BWindowFlags flags)
    : BWindow(frame, title, look, flags) {
  fFeel = feel;
  _ApplyFeel();
}

BWindow::~BWindow() {
  {
    const Messenger self(this);
    std::scoped_lock lock(sWindowsLock);
    const auto found = std::ranges::find(sWindows, self);
    if (found != sWindows.end()) {
      sWindowTitles.erase(sWindowTitles.begin() + (found - sWindows.begin()));
      sWindowSerials.erase(sWindowSerials.begin() + (found - sWindows.begin()));
      sWindowPlaces.erase(sWindowPlaces.begin() + (found - sWindows.begin()));
      sWindows.erase(found);
    }
    std::erase_if(sModalWindows, [this](const ModalWindow& modal) {
      return modal.window == this;
    });
  }
  // another window may be in front now
  _TellFloatingSubsets();
  // done already when the window quit on its thread
  _ClosePopups();
  fRoot->_Detach();
  fRoot.reset();
  fDisposals.clear();
  fSurface.reset();
  fPlatformWindow.reset();
  if (fFlags.has(BWindowFlag::QuitOnWindowClose)) {
    (void)app_messenger().send_message(msg_quit_requested);
  }
}

void BWindow::quit() {
  // Looper's first: it checks the thread
  Looper::quit();
  _ClosePopups();
}

// Ends the menus, the tooltip and a drag and closes the popups. Before the
// window quits, while it is whole: the menus' done callbacks and
// MenusEnded() may use the subclass (NewGUI; Haiku closes the menu windows
// with their own loopers).
void BWindow::_ClosePopups() {
  // Open menus give their popups back before the popups close; so does
  // the tooltip. Also a menu that a done callback opened meanwhile: its
  // popup must not destroy it while it is open.
  while (fMenuTracking != nullptr) {
    fMenuTracking->cancel_tracking();
  }
  fToolTip.reset();
  fIdleRunner.reset();
  // a drag from here ends; its image is one of the popups
  _EndDrag();
  while (!fPopups.empty()) {
    (void)_ClosePopup(fPopups.back()->root.get());
  }
}

std::expected<void, Error> BWindow::UseBackend(
    std::unique_ptr<gfx::extension::Backend> backend) {
  if (backend == nullptr) {
    return failure(ErrorCode::invalid_argument, "no backend");
  }
  if (fFrameCount > 0) {
    return failure(ErrorCode::invalid_argument, "the window has drawn already");
  }
  fSurface.reset();
  fBackend = std::move(backend);
  fFontsOf = nullptr;
  return {};
}

BView* BWindow::AddChild(std::unique_ptr<BView> child, BView* before) {
  return fRoot->AddChild(std::move(child), before);
}

std::unique_ptr<BView> BWindow::RemoveChild(BView* child) {
  return fRoot->RemoveChild(child);
}

std::int32_t BWindow::CountChildren() const { return fRoot->CountChildren(); }

BView* BWindow::ChildAt(std::int32_t index) const {
  return fRoot->ChildAt(index);
}

BView* BWindow::FindView(std::string_view name) const {
  return fRoot->FindView(name);
}

BView* BWindow::FindView(gfx::Point where) const {
  return ViewAt(fRoot.get(), where);
}

BView* BWindow::CurrentFocus() const { return fFocus; }

BView* BWindow::RootView() const { return fRoot.get(); }

// #pragma mark - Look and default button

const look::ControlLook& BWindow::Look() const { return *fLook; }

void BWindow::_TakeLook() {
  fLook = fOwnLook != nullptr ? fOwnLook : look::LookRegistry::default_look();
  // the colors too: one palette for the whole frame
  fPalette = look::Palette::current();
}

// The look whose frame the window gets: the application's choice
// (Application::set_window_frames() with a look), if it is registered, fits
// the backend and has a frame; otherwise the window's own look.
std::shared_ptr<const look::ControlLook> BWindow::_FrameLook() const {
  const std::string id = Application::window_frames_look();
  if (id.empty()) {
    return fLook;
  }
  const gfx::extension::Caps caps =
      fBackend != nullptr ? fBackend->capabilities()
                          : look::LookRegistry::get_default().backend_caps();
  auto found = look::LookRegistry::get_default().find(id, caps);
  if (!found.has_value() || *found == nullptr ||
      (*found)->create_window_decorator(text::TextSystem::get_default()) ==
          nullptr) {
    return fLook;
  }
  return *found;
}

const look::Palette& BWindow::_FramePalette() const { return fPalette; }

std::expected<void, Error> BWindow::SetControlLook(std::string_view id) {
  std::shared_ptr<const look::ControlLook> look;
  if (!id.empty()) {
    const gfx::extension::Caps caps =
        fBackend != nullptr ? fBackend->capabilities()
                            : look::LookRegistry::get_default().backend_caps();
    auto found = look::LookRegistry::get_default().find(id, caps);
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    look = std::move(*found);
  }
  if (look == fOwnLook) {
    return {};
  }
  fOwnLook = std::move(look);
  _LookChanged();
  return {};
}

// Rule L11: the metrics may have changed, so the layout is redone, and every
// view records its DisplayList anew with the new look, popups included.
void BWindow::_LookChanged() {
  _TakeLook();
  // NewGUI's frame follows the look, if the new one has a decorator; a
  // frame of the application's chosen look stays (set_window_frames())
  const std::shared_ptr<const look::ControlLook> frameLook = _FrameLook();
  if (fDecorator != nullptr && frameLook != fDecoratorLook) {
    std::unique_ptr<look::WindowDecorator> next =
        frameLook->create_window_decorator(text::TextSystem::get_default());
    if (next != nullptr) {
      next->set_window_look(fDecorator->window_look());
      next->set_flags(fDecorator->window_flags());
      next->set_title(fDecorator->title());
      next->set_focus(fDecorator->is_focus());
      next->set_content_size({fFrame.width(), fFrame.height()});
      // the old frame goes before the look that made it
      fDecorator = std::move(next);
      fDecoratorLook = frameLook;
      // the content stays where it is; the window around it changes
      if (fPlatformWindow != nullptr) {
        const gfx::Rect outer = _PlatformFrame(fFrame);
        fPlatformWindow->move_to({outer.x0, outer.y0});
        fPlatformWindow->resize_to({outer.width(), outer.height()});
        SetSizeLimits(fMinSize.w, fMaxSize.w, fMinSize.h, fMaxSize.h);
      }
      fSurface.reset();
      _FrameChanged();
    }
  }
  fRoot->InvalidateLayout(true);
  ForEachView(fRoot.get(), [](BView* view) { view->Invalidate(); });
  // by index: the hooks may open or close popups
  for (std::size_t i = 0; i < fPopups.size(); i++) {
    BView* const root = fPopups[i]->root.get();
    root->InvalidateLayout(true);
    ForEachView(root, [](BView* view) { view->Invalidate(); });
  }
}

widgets::Button* BWindow::DefaultButton() const { return fDefaultButton; }

void BWindow::SetDefaultButton(widgets::Button* button) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  if (fDefaultButton == button) {
    return;
  }

  if (fDefaultButton != nullptr) {
    // tell old button it's no longer the default one
    widgets::Button* oldDefault = fDefaultButton;
    oldDefault->make_default(false);
    oldDefault->Invalidate();
  }

  fDefaultButton = button;

  if (button != nullptr) {
    // notify new default button
    fDefaultButton->make_default(true);
    fDefaultButton->Invalidate();
  }
}

// #pragma mark - Layout
//
// Ported from Haiku: src/kits/app/Window.cpp (commit b1d497bb69), the layout
// part. NewGUI: there is no app_server, so SetSizeLimits() keeps the limits
// itself, passes them to the platform window and resizes into them; layout
// runs before a frame instead of on B_LAYOUT_WINDOW.

layout::Layout* BWindow::SetLayout(std::unique_ptr<layout::Layout> layout) {
  return fRoot->SetLayout(std::move(layout));
}

layout::Layout* BWindow::GetLayout() const { return fRoot->GetLayout(); }

layout::LayoutItem* BWindow::AddChild(
    std::unique_ptr<layout::LayoutItem> child) {
  return fRoot->AddChild(std::move(child));
}

void BWindow::InvalidateLayout(bool descendants) {
  fRoot->InvalidateLayout(descendants);
}

void BWindow::Layout(bool force) {
  UpdateSizeLimits();

  // Do the actual layout
  fRoot->Layout(force);
}

void BWindow::ResizeToPreferred() {
  Layout(false);

  float width = fRoot->PreferredSize().w;
  width = std::min(width, fRoot->MaxSize().w);
  width = std::max(width, fRoot->MinSize().w);

  float height = fRoot->PreferredSize().h;
  height = std::min(height, fRoot->MaxSize().h);
  height = std::max(height, fRoot->MinSize().h);

  if (GetLayout() != nullptr && GetLayout()->has_height_for_width()) {
    GetLayout()->get_height_for_width(width, nullptr, nullptr, &height);
  }

  ResizeTo(width, height);
}

void BWindow::SetSizeLimits(float minWidth, float maxWidth, float minHeight,
                            float maxHeight) {
  if (minWidth > maxWidth || minHeight > maxHeight) {
    return;
  }

  // what the app_server does: no size below 0, the maximum at least the
  // minimum
  minWidth = std::max(minWidth, 0.0f);
  minHeight = std::max(minHeight, 0.0f);
  maxWidth = std::max(maxWidth, minWidth);
  maxHeight = std::max(maxHeight, minHeight);
  fMinSize = {minWidth, minHeight};
  fMaxSize = {maxWidth, maxHeight};
  if (fPlatformWindow != nullptr) {
    // with NewGUI's frame, the limits of the whole window
    const gfx::Rect outer = _PlatformFrame(fFrame);
    const float extraWidth = outer.width() - fFrame.width();
    const float extraHeight = outer.height() - fFrame.height();
    fPlatformWindow->set_size_limits(
        {fMinSize.w + extraWidth, fMinSize.h + extraHeight},
        {fMaxSize.w + extraWidth, fMaxSize.h + extraHeight});
  }

  // what the app_server does: the window is resized into the limits
  const float width = std::clamp(fFrame.width(), minWidth, maxWidth);
  const float height = std::clamp(fFrame.height(), minHeight, maxHeight);
  if (width != fFrame.width() || height != fFrame.height()) {
    ResizeTo(width, height);
  }
}

void BWindow::GetSizeLimits(float* minWidth, float* maxWidth, float* minHeight,
                            float* maxHeight) const {
  if (minHeight != nullptr) {
    *minHeight = fMinSize.h;
  }
  if (minWidth != nullptr) {
    *minWidth = fMinSize.w;
  }
  if (maxHeight != nullptr) {
    *maxHeight = fMaxSize.h;
  }
  if (maxWidth != nullptr) {
    *maxWidth = fMaxSize.w;
  }
}

void BWindow::UpdateSizeLimits() {
  if (fFlags.has(BWindowFlag::AutoUpdateSizeLimits)) {
    // Get min/max constraints of the top view and enforce window
    // size limits respectively.
    gfx::Size minSize = fRoot->MinSize();
    gfx::Size maxSize = fRoot->MaxSize();
    SetSizeLimits(minSize.w, maxSize.w, minSize.h, maxSize.h);
  }
}

void BWindow::_LayoutInvalidated() {
  // Haiku posts B_LAYOUT_WINDOW; NewGUI lays out before the next frame.
  fMainUpdateWanted = true;
  _ScheduleUpdate();
}

void BWindow::Show() {
  if (fHideLevel == 0) {
    return;
  }
  if (--fHideLevel == 0) {
    // a FloatingApp window of an inactive application waits, a
    // FloatingSubset one also for a window of its subset in front
    fHiddenByFeel =
        (fFeel == BWindowFeel::FloatingApp && !details::app_is_active()) ||
        (fFeel == BWindowFeel::FloatingSubset &&
         (!details::app_is_active() || !_FrontInSubset()));
    if (fPlatformWindow != nullptr && !fHiddenByFeel) {
      fPlatformWindow->show();
    }
    _AddDirty(Bounds());
    _UpdateModal();
    _PublishPlace(true);
    _TellFloatingSubsets();
  }
}

void BWindow::Hide() {
  if (fHideLevel++ == 0) {
    if (fToolTip != nullptr) {
      fToolTip->close();
    }
    if (fPlatformWindow != nullptr && !fHiddenByFeel) {
      fPlatformWindow->hide();
    }
    fHiddenByFeel = false;
    _UpdateModal();
    _PublishPlace(false);
    _TellFloatingSubsets();
  }
}

bool BWindow::IsHidden() const { return fHideLevel > 0; }

gfx::Rect BWindow::Frame() const { return fFrame; }

gfx::Rect BWindow::Bounds() const {
  return {0, 0, fFrame.width(), fFrame.height()};
}

void BWindow::MoveTo(gfx::Point where) {
  if (fPlatformWindow != nullptr) {
    const gfx::Point offset = _ContentOffset();
    fPlatformWindow->move_to({where.x - offset.x, where.y - offset.y});
  }
  const gfx::Point old = {fFrame.x0, fFrame.y0};
  fFrame = {where.x, where.y, where.x + fFrame.width(),
            where.y + fFrame.height()};
  _PublishPlace(false);
  if (old.x != where.x || old.y != where.y) {
    FrameMoved(where);
  }
}

void BWindow::ResizeTo(float width, float height) {
  // what the app_server does: the size stays within the limits
  width = std::clamp(width, fMinSize.w, fMaxSize.w);
  height = std::clamp(height, fMinSize.h, fMaxSize.h);
  if (fDecorator != nullptr) {
    const gfx::Point before = _ContentOffset();
    fDecorator->set_content_size({width, height});
    // a narrow window's tab may change where the content lies
    const gfx::Point after = _ContentOffset();
    if (fPlatformWindow != nullptr &&
        (before.x != after.x || before.y != after.y)) {
      fPlatformWindow->move_to({fFrame.x0 - after.x, fFrame.y0 - after.y});
    }
  }
  if (fPlatformWindow != nullptr) {
    const gfx::Rect outer = _PlatformFrame({0, 0, width, height});
    fPlatformWindow->resize_to({outer.width(), outer.height()});
  }
  _Resized(width, height, fScale);
  // the frame of the new size
  _FrameChanged();
}

void BWindow::MoveBy(float dx, float dy) {
  if (dx != 0 || dy != 0) {
    MoveTo({fFrame.x0 + dx, fFrame.y0 + dy});
  }
}

void BWindow::ResizeBy(float dw, float dh) {
  if (dw != 0 || dh != 0) {
    ResizeTo(fFrame.width() + dw, fFrame.height() + dh);
  }
}

void BWindow::CenterIn(const gfx::Rect& rect) {
  // Haiku's BLayoutUtils::AlignInFrame() with both centered, on whole
  // pixels
  const float x = std::round(rect.x0 + (rect.width() - fFrame.width()) / 2);
  const float y = std::round(rect.y0 + (rect.height() - fFrame.height()) / 2);
  MoveTo({x, y});
}

void BWindow::CenterOnScreen() {
  if (const std::optional<gfx::Rect> area = _ScreenArea()) {
    CenterIn(*area);
  }
}

void BWindow::MoveOnScreen(BMoveOnScreenFlags flags) {
  const std::optional<gfx::Rect> area = _ScreenArea();
  if (!area) {
    return;
  }
  const gfx::Rect screen = *area;
  gfx::Rect frame = DecoratorFrame();
  // the frame around the content
  const float left = fFrame.x0 - frame.x0;
  const float top = fFrame.y0 - frame.y0;
  const float right = frame.x1 - fFrame.x1;
  const float bottom = frame.y1 - fFrame.y1;

  if (!flags.has(BMoveOnScreenFlag::DoNotResizeToFit)) {
    // fits onto the screen
    if (frame.width() > screen.width()) {
      frame.x1 = frame.x0 + screen.width();
    }
    if (frame.height() > screen.height()) {
      frame.y1 = frame.y0 + screen.height();
    }
    ResizeTo(frame.width() - left - right, frame.height() - top - bottom);
  }

  const bool contained = screen.x0 <= frame.x0 && screen.y0 <= frame.y0 &&
                         frame.x1 <= screen.x1 && frame.y1 <= screen.y1;
  const bool intersects = frame.x0 < screen.x1 && screen.x0 < frame.x1 &&
                          frame.y0 < screen.y1 && screen.y0 < frame.y1;
  if ((!flags.has(BMoveOnScreenFlag::MoveIfPartiallyOffscreen) && !contained) ||
      !intersects) {
    // off and away
    CenterOnScreen();
    return;
  }

  // so that the left top corner and most of the window are visible (Haiku
  // limits at 0, NewGUI at the screen's edge)
  float x = frame.x0;
  if (x < screen.x0) {
    x = screen.x0;
  } else if (frame.x1 > screen.x1) {
    x = std::max(screen.x0, screen.x1 - frame.width());
  }
  float y = frame.y0;
  if (y < screen.y0) {
    y = screen.y0;
  } else if (frame.y1 > screen.y1) {
    y = std::max(screen.y0, screen.y1 - frame.height());
  }
  if (x != frame.x0 || y != frame.y0) {
    MoveTo({x + left, y + top});
  }
}

gfx::Rect BWindow::DecoratorFrame() const {
  if (fDecorator != nullptr) {
    return _PlatformFrame(fFrame);
  }
  if (fPlatformWindow != nullptr) {
    if (const std::optional<gfx::Rect> outer = fPlatformWindow->outer_frame()) {
      return *outer;
    }
  }
  // Haiku's values without decorator settings: a border, no tab
  const float border = fWindowLook == BWindowLook::NoBorder   ? 0.0f
                       : fWindowLook == BWindowLook::Bordered ? 1.0f
                                                              : 5.0f;
  return {fFrame.x0 - border, fFrame.y0 - border, fFrame.x1 + border,
          fFrame.y1 + border};
}

bool BWindow::IsOffscreenWindow() const { return false; }

bool BWindow::NeedsUpdate() const { return fUpdatePending || fUpdateDeferred; }

void BWindow::BeginViewTransaction() { fInViewTransaction = true; }

void BWindow::EndViewTransaction() {
  if (!std::exchange(fInViewTransaction, false)) {
    return;
  }
  if (!fUpdatesDisabled && std::exchange(fUpdateDeferred, false)) {
    _ScheduleUpdate();
  }
}

bool BWindow::InViewTransaction() const { return fInViewTransaction; }

void BWindow::Flush() const {}

void BWindow::Sync() const {}

std::expected<void, Error> BWindow::SetDecoratorSettings(
    const Message& settings) {
  if (fDecorator == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (const std::expected<float, Error> location =
          settings.find_float("tab location")) {
    if (fDecorator->set_tab_location(*location)) {
      _FrameChanged();
    }
  }
  return {};
}

std::expected<void, Error> BWindow::GetDecoratorSettings(
    Message* settings) const {
  if (fDecorator == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the window system draws the frame");
  }
  if (settings == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message");
  }
  // the tab on the desktop, as Haiku's decorators give it
  const gfx::Rect tab = fDecorator->title_bar_rect();
  (void)settings->add_rect(
      "tab frame", {fFrame.x0 + tab.x0, fFrame.y0 + tab.y0, fFrame.x0 + tab.x1,
                    fFrame.y0 + tab.y1});
  // the frame's left side, which is the border's width in Haiku's frames
  (void)settings->add_float("border width", -fDecorator->bounds().x0);
  (void)settings->add_float("tab location", fDecorator->tab_offset());
  return {};
}

std::expected<void, Error> BWindow::SetWindowAlignment(
    BWindowAlignment mode, std::int32_t h, std::int32_t hOffset,
    std::int32_t width, std::int32_t widthOffset, std::int32_t v,
    std::int32_t vOffset, std::int32_t height, std::int32_t heightOffset) {
  // each step 0 (none) or more, each offset from 0 to below its step
  const auto valid = [](std::int32_t step, std::int32_t offset) {
    return step >= 0 && offset >= 0 &&
           (step == 0 ? offset == 0 : offset < step);
  };
  if (!valid(h, hOffset) || !valid(width, widthOffset) || !valid(v, vOffset) ||
      !valid(height, heightOffset)) {
    return failure(ErrorCode::invalid_argument,
                   "an alignment step or offset is out of range");
  }
  fAlignment = {mode, h,       hOffset, width,       widthOffset,
                v,    vOffset, height,  heightOffset};
  return {};
}

BWindowAlignmentInfo BWindow::GetWindowAlignment() const { return fAlignment; }

std::optional<gfx::Rect> BWindow::_ScreenArea() const {
  // the screen with the window's middle, else the first; without the
  // system's panels
  const details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return std::nullopt;
  }
  const std::vector<platform::extension::DisplayInfo> displays =
      platform->displays();
  if (displays.empty()) {
    return std::nullopt;
  }
  const gfx::Point center = {(fFrame.x0 + fFrame.x1) / 2,
                             (fFrame.y0 + fFrame.y1) / 2};
  const platform::extension::DisplayInfo* screen = &displays.front();
  for (const platform::extension::DisplayInfo& display : displays) {
    if (display.frame.contains(center)) {
      screen = &display;
    }
  }
  return screen->usable.width() > 0 && screen->usable.height() > 0
             ? screen->usable
             : screen->frame;
}

gfx::Point BWindow::ConvertToScreen(gfx::Point point) const {
  return {point.x + fFrame.x0, point.y + fFrame.y0};
}

gfx::Rect BWindow::ConvertToScreen(const gfx::Rect& rect) const {
  return {rect.x0 + fFrame.x0, rect.y0 + fFrame.y0, rect.x1 + fFrame.x0,
          rect.y1 + fFrame.y0};
}

gfx::Point BWindow::ConvertFromScreen(gfx::Point point) const {
  return {point.x - fFrame.x0, point.y - fFrame.y0};
}

gfx::Rect BWindow::ConvertFromScreen(const gfx::Rect& rect) const {
  return {rect.x0 - fFrame.x0, rect.y0 - fFrame.y0, rect.x1 - fFrame.x0,
          rect.y1 - fFrame.y0};
}

void BWindow::Zoom() {
  // Haiku's BWindow::Zoom(): the smallest of the zoom limits, the size
  // limits and the screen (NewGUI: the screen the window is on, without
  // the system's panels in place of Deskbar)
  float maxZoomWidth = std::min(fMaxZoom.w, fMaxSize.w);
  float maxZoomHeight = std::min(fMaxZoom.h, fMaxSize.h);

  // NewGUI: the part free of the system's panels, as Haiku removes the
  // area taken up by Deskbar
  const std::optional<gfx::Rect> screenArea = _ScreenArea();
  if (!screenArea.has_value()) {
    return;
  }
  const gfx::Rect screenFrame = *screenArea;
  maxZoomWidth = std::min(maxZoomWidth, screenFrame.width());
  maxZoomHeight = std::min(maxZoomHeight, screenFrame.height());

  gfx::Rect zoomArea = screenFrame;

  // remove the area taken up by the tab and border (NewGUI: the frame
  // around the content, whatever its look draws)
  if (fDecorator != nullptr) {
    const gfx::Rect bounds = fDecorator->bounds();
    zoomArea.x0 -= bounds.x0;
    zoomArea.y0 -= bounds.y0;
    zoomArea.x1 -= bounds.x1 - fFrame.width();
    zoomArea.y1 -= bounds.y1 - fFrame.height();
  }
  // NewGUI: a screen smaller than the frame leaves the content empty, not
  // negative
  zoomArea.x1 = std::max(zoomArea.x1, zoomArea.x0);
  zoomArea.y1 = std::max(zoomArea.y1, zoomArea.y0);

  // inset towards center (NewGUI: to the limit exactly, so that a second
  // Zoom() finds the size it gave and puts the window back)
  if (zoomArea.height() > maxZoomHeight) {
    zoomArea.y0 += std::floor((zoomArea.height() - maxZoomHeight) / 2);
    zoomArea.y1 = zoomArea.y0 + maxZoomHeight;
  }
  if (zoomArea.width() > maxZoomWidth) {
    zoomArea.x0 += std::floor((zoomArea.width() - maxZoomWidth) / 2);
    zoomArea.x1 = zoomArea.x0 + maxZoomWidth;
  }

  // Un-Zoom
  if (fPreviousFrame.has_value() && fFrame.width() == zoomArea.width() &&
      fFrame.height() == zoomArea.height()) {
    // already zoomed!
    const gfx::Rect previous = *fPreviousFrame;
    Zoom({previous.x0, previous.y0}, previous.width(), previous.height());
    return;
  }

  // Zoom: remember fFrame for later "unzooming"
  fPreviousFrame = fFrame;
  Zoom({zoomArea.x0, zoomArea.y0}, zoomArea.width(), zoomArea.height());
}

void BWindow::Zoom(gfx::Point origin, float width, float height) {
  // the default implementation of this hook function
  // just does the obvious:
  MoveTo(origin);
  ResizeTo(width, height);
}

void BWindow::SetZoomLimits(float maxWidth, float maxHeight) {
  fMaxZoom = {maxWidth, maxHeight};
}

const std::string& BWindow::Title() const { return fTitle; }

void BWindow::SetTitle(std::string_view title) {
  fTitle = title;
  {
    const Messenger self(this);
    std::scoped_lock lock(sWindowsLock);
    const auto found = std::ranges::find(sWindows, self);
    if (found != sWindows.end()) {
      sWindowTitles[static_cast<std::size_t>(found - sWindows.begin())] =
          fTitle;
    }
  }
  if (fPlatformWindow != nullptr) {
    fPlatformWindow->set_title(title);
  }
  if (fDecorator != nullptr) {
    fDecorator->set_title(fTitle);
    _FrameChanged();
  }
}

BWindowFlags BWindow::Flags() const { return fFlags; }

bool BWindow::IsActive() const { return fActive; }

void BWindow::Activate(bool active) {
  // Haiku's app_server brings a minimized window back first
  if (active && fMinimized) {
    Minimize(false);
  }
  if (active && fPlatformWindow != nullptr) {
    fPlatformWindow->activate();
  }
}

void BWindow::SetLook(BWindowLook look) {
  if (look == fWindowLook) {
    return;
  }
  fWindowLook = look;
  if (!fLookFrames) {
    // the window system's frame
    if (fPlatformWindow != nullptr) {
      fPlatformWindow->set_decorated(look != BWindowLook::NoBorder);
    }
    return;
  }
  // NewGUI's frame, made, changed or taken away (the window is
  // transparent, so it can go without)
  if (look == BWindowLook::NoBorder) {
    fDecorator.reset();
    fDecoratorLook.reset();
    // its drag and its cursor go with it (finding 30 of the defect
    // analysis of 2026-12-06): the views' cursor at once
    fFrameTracking.reset();
    if (fFrameCursor.has_value()) {
      fFrameCursor.reset();
      _UpdateCursor(fCursorView);
    }
  } else {
    if (fDecorator == nullptr) {
      const std::shared_ptr<const look::ControlLook> frameLook = _FrameLook();
      fDecorator =
          frameLook->create_window_decorator(text::TextSystem::get_default());
      if (fDecorator == nullptr) {
        return;
      }
      fDecoratorLook = frameLook;
      fDecorator->set_flags(fFlags);
      fDecorator->set_title(fTitle);
      fDecorator->set_focus(fActive);
      fDecorator->set_content_size({fFrame.width(), fFrame.height()});
    }
    fDecorator->set_window_look(look);
  }
  // the content stays where it is; the window around it changes
  if (fPlatformWindow != nullptr) {
    const gfx::Rect outer = _PlatformFrame(fFrame);
    fPlatformWindow->move_to({outer.x0, outer.y0});
    fPlatformWindow->resize_to({outer.width(), outer.height()});
    SetSizeLimits(fMinSize.w, fMaxSize.w, fMinSize.h, fMaxSize.h);
    if (fDecorator == nullptr) {
      fPlatformWindow->set_frame_layout({});
    }
  }
  fSurface.reset();
  fMainUpdateWanted = true;
  _FrameChanged();
  _ScheduleUpdate();
}

BWindowLook BWindow::WindowLook() const { return fWindowLook; }

void BWindow::SetType(BWindowType type) {
  switch (type) {
    case BWindowType::Titled:
      SetLook(BWindowLook::Titled);
      SetFeel(BWindowFeel::Normal);
      break;
    case BWindowType::Document:
      SetLook(BWindowLook::Document);
      SetFeel(BWindowFeel::Normal);
      break;
    case BWindowType::Modal:
      SetLook(BWindowLook::Modal);
      SetFeel(BWindowFeel::ModalApp);
      break;
    case BWindowType::Bordered:
      SetLook(BWindowLook::Bordered);
      SetFeel(BWindowFeel::Normal);
      break;
    case BWindowType::Untyped:
      break;
  }
}

BWindowType BWindow::Type() const {
  if (fFeel == BWindowFeel::Normal && fWindowLook == BWindowLook::Titled) {
    return BWindowType::Titled;
  }
  if (fFeel == BWindowFeel::Normal && fWindowLook == BWindowLook::Document) {
    return BWindowType::Document;
  }
  if (fFeel == BWindowFeel::ModalApp && fWindowLook == BWindowLook::Modal) {
    return BWindowType::Modal;
  }
  if (fFeel == BWindowFeel::Normal && fWindowLook == BWindowLook::Bordered) {
    return BWindowType::Bordered;
  }
  return BWindowType::Untyped;
}

void BWindow::SetFeel(BWindowFeel feel) {
  fFeel = feel;
  _UpdateModal();
  _ApplyFeel();
}

void BWindow::_ApplyFeel() {
  // floating windows lie above the others; FloatingApp hides while the
  // application is inactive (Haiku's app_server), IsHidden() unchanged
  const bool onTop =
      fFeel == BWindowFeel::FloatingApp || fFeel == BWindowFeel::FloatingAll ||
      fFeel == BWindowFeel::FloatingSubset || fFeel == BWindowFeel::ModalAll;
  if (onTop != fOnTop && fPlatformWindow != nullptr) {
    fPlatformWindow->set_always_on_top(onTop);
  }
  fOnTop = onTop;
  _PublishPlace(false);
  const bool away =
      (fFeel == BWindowFeel::FloatingApp && !details::app_is_active()) ||
      (fFeel == BWindowFeel::FloatingSubset &&
       (!details::app_is_active() || !_FrontInSubset()));
  if (IsHidden() || away == fHiddenByFeel) {
    return;
  }
  fHiddenByFeel = away;
  if (fPlatformWindow != nullptr) {
    if (away) {
      fPlatformWindow->hide();
    } else {
      fPlatformWindow->show();
    }
  }
  _PublishPlace(!away);
}

BWindowFeel BWindow::Feel() const { return fFeel; }

bool BWindow::IsFront() const {
  const Messenger self(this);
  std::scoped_lock lock(sWindowsLock);
  const auto found = std::ranges::find(sWindows, self);
  if (found == sWindows.end()) {
    return false;
  }
  const WindowPlace& own =
      sWindowPlaces[static_cast<std::size_t>(found - sWindows.begin())];
  if (!own.shown) {
    return false;
  }
  return std::ranges::none_of(sWindowPlaces, [&own](const WindowPlace& place) {
    return place.shown && place.front > own.front;
  });
}

std::expected<void, Error> BWindow::SendBehind(const Messenger& window) {
  const Messenger self(this);
  std::unique_lock lock(sWindowsLock);
  const auto own = std::ranges::find(sWindows, self);
  if (own == sWindows.end()) {
    return failure(ErrorCode::invalid_argument, "the window is not registered");
  }
  const auto other =
      window.is_valid() ? std::ranges::find(sWindows, window) : sWindows.end();
  if (window.is_valid() && (other == sWindows.end() || other == own)) {
    return failure(ErrorCode::invalid_argument,
                   "no other window of the application");
  }
  WindowPlace& place =
      sWindowPlaces[static_cast<std::size_t>(own - sWindows.begin())];
  WindowPlace* behind =
      other != sWindows.end()
          ? &sWindowPlaces[static_cast<std::size_t>(other - sWindows.begin())]
          : nullptr;
  // under the lock: the other window's platform window lives meanwhile
  if (fPlatformWindow != nullptr) {
    const std::expected<void, Error> sent = fPlatformWindow->send_behind(
        behind != nullptr ? behind->platformWindow : nullptr);
    if (!sent.has_value()) {
      return sent;
    }
  }
  // the order of the application's windows: right behind, or behind all
  if (behind == nullptr) {
    std::uint64_t lowest = place.front;
    for (const WindowPlace& each : sWindowPlaces) {
      lowest = std::min(lowest, each.front);
    }
    for (WindowPlace& each : sWindowPlaces) {
      if (&each != &place) {
        each.front++;
      }
    }
    place.front = lowest;
    sNextFront++;
    lock.unlock();
    _TellFloatingSubsets();
    return {};
  }
  const std::uint64_t target = behind->front;
  for (WindowPlace& each : sWindowPlaces) {
    if (&each != &place && each.front >= target) {
      each.front++;
    }
  }
  place.front = target;
  sNextFront++;
  lock.unlock();
  _TellFloatingSubsets();
  return {};
}

void BWindow::Minimize(bool minimize) {
  // as Haiku's
  if (IsModal() || IsFloating() || IsHidden() || fMinimized == minimize) {
    return;
  }
  fMinimized = minimize;
  if (fPlatformWindow != nullptr) {
    fPlatformWindow->minimize(minimize);
  }
  // brought back, it comes to the front
  _PublishPlace(!minimize);
  _TellFloatingSubsets();
}

bool BWindow::IsMinimized() const { return fMinimized; }

void BWindow::ScreenChanged(gfx::Rect, float) {}

bool BWindow::IsModal() const {
  return fFeel == BWindowFeel::ModalApp || fFeel == BWindowFeel::ModalSubset ||
         fFeel == BWindowFeel::ModalAll;
}

std::expected<void, Error> BWindow::AddToSubset(const Messenger& window) {
  // as Haiku's: a subset feel takes windows of the normal feel
  if (fFeel != BWindowFeel::ModalSubset &&
      fFeel != BWindowFeel::FloatingSubset) {
    return failure(ErrorCode::invalid_argument,
                   "the window has no subset feel");
  }
  {
    std::scoped_lock lock(sWindowsLock);
    const auto found = std::ranges::find(sWindows, window);
    if (found == sWindows.end() || window == Messenger(this)) {
      return failure(ErrorCode::invalid_argument,
                     "no other window of the application");
    }
    if (sWindowPlaces[static_cast<std::size_t>(found - sWindows.begin())]
            .feel != BWindowFeel::Normal) {
      return failure(ErrorCode::invalid_argument,
                     "the window has not the normal feel");
    }
  }
  if (std::ranges::find(fSubset, window) == fSubset.end()) {
    fSubset.push_back(window);
  }
  _UpdateModal();
  _ApplyFeel();
  return {};
}

std::expected<void, Error> BWindow::RemoveFromSubset(const Messenger& window) {
  if (std::erase(fSubset, window) == 0) {
    return failure(ErrorCode::invalid_argument,
                   "the window is not in the subset");
  }
  _UpdateModal();
  _ApplyFeel();
  return {};
}

bool BWindow::_FrontInSubset() const {
  // the application's front window of the normal feel is in the subset
  std::scoped_lock lock(sWindowsLock);
  std::uint64_t front = 0;
  Messenger frontWindow;
  for (std::size_t i = 0; i < sWindows.size(); i++) {
    const WindowPlace& place = sWindowPlaces[i];
    if (place.shown && place.feel == BWindowFeel::Normal &&
        place.front >= front) {
      front = place.front;
      frontWindow = sWindows[i];
    }
  }
  return frontWindow.is_valid() &&
         std::ranges::find(fSubset, frontWindow) != fSubset.end();
}

void BWindow::_TellFloatingSubsets() const {
  // the front window may have changed: the FloatingSubset windows look
  if (fFeel != BWindowFeel::Normal) {
    return;
  }
  std::vector<Messenger> floating;
  {
    std::scoped_lock lock(sWindowsLock);
    for (std::size_t i = 0; i < sWindows.size(); i++) {
      if (sWindowPlaces[i].feel == BWindowFeel::FloatingSubset) {
        floating.push_back(sWindows[i]);
      }
    }
  }
  for (const Messenger& window : floating) {
    (void)window.send_message(details::app_active_changed);
  }
}

bool BWindow::IsFloating() const {
  return fFeel == BWindowFeel::FloatingApp ||
         fFeel == BWindowFeel::FloatingAll ||
         fFeel == BWindowFeel::FloatingSubset;
}

BView* BWindow::LastMouseMovedView() const { return fMouseView; }

void BWindow::_UpdateModal() {
  // registered while shown with the modal feel
  std::scoped_lock lock(sWindowsLock);
  std::erase_if(sModalWindows, [this](const ModalWindow& modal) {
    return modal.window == this;
  });
  if (IsModal() && !IsHidden()) {
    sModalWindows.push_back({this, Messenger(this), fFeel, fSubset});
  }
}

bool BWindow::_BlockedByModal(Messenger* modal) const {
  // The modal window shown last takes the input; the others, earlier
  // modal ones too, are blocked. A ModalSubset window only those of its
  // subset.
  const Messenger self(this);
  std::scoped_lock lock(sWindowsLock);
  for (auto it = sModalWindows.rbegin(); it != sModalWindows.rend(); ++it) {
    if (it->window == this) {
      return false;
    }
    if (it->feel == BWindowFeel::ModalSubset &&
        std::ranges::find(it->subset, self) == it->subset.end()) {
      continue;
    }
    if (modal != nullptr) {
      *modal = it->messenger;
    }
    return true;
  }
  return false;
}

gfx::DisplayListRef BWindow::DisplayList() const { return fLastFrame; }

std::uint64_t BWindow::FrameCount() const { return fFrameCount; }

void BWindow::UpdateIfNeeded() {
  if (fUpdatePending) {
    _Update();
  }
}

void BWindow::DisableUpdates() { fUpdatesDisabled = true; }

void BWindow::EnableUpdates() {
  if (!fUpdatesDisabled) {
    return;
  }
  fUpdatesDisabled = false;
  if (!fInViewTransaction && std::exchange(fUpdateDeferred, false)) {
    _ScheduleUpdate();
  }
}

void BWindow::SetPulseRate(Clock::Time rate) {
  // Haiku's: a negative rate is refused
  if (rate < Clock::Time::zero()) {
    return;
  }
  fPulseRate = rate;
  if (rate == Clock::Time::zero()) {
    fPulseRunner.reset();
    return;
  }
  if (fPulseRunner != nullptr) {
    (void)fPulseRunner->set_interval(rate);
    return;
  }
  if (_Pulse(nullptr)) {
    fPulseRunner = std::make_unique<MessageRunner>(Messenger(this),
                                                   Message(msg_pulse), rate);
  }
}

Clock::Time BWindow::PulseRate() const { return fPulseRate; }

void BWindow::_NeedPulse() {
  // a view with BViewFlag::PulseNeeded came (Haiku's BView::_Attach())
  if (fPulseRunner == nullptr && fPulseRate > Clock::Time::zero()) {
    fPulseRunner = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_pulse), fPulseRate);
  }
}

bool BWindow::_Pulse(BView* view) {
  // Haiku's BView::_Pulse() for \a view and its children, or with nullptr
  // only whether a view needs it; true if one has BViewFlag::PulseNeeded.
  const auto walk = [](const auto& self, BView* node, bool call) -> bool {
    bool needed = node->Flags().has(BViewFlag::PulseNeeded);
    if (needed && call) {
      node->Pulse();
    }
    for (std::int32_t i = 0; i < node->CountChildren(); i++) {
      needed = self(self, node->ChildAt(i), call) || needed;
    }
    return needed;
  };
  if (view != nullptr) {
    return walk(walk, view, true);
  }
  bool needed = walk(walk, fRoot.get(), false);
  for (const std::unique_ptr<PopupSurface>& popup : fPopups) {
    needed = walk(walk, popup->root.get(), false) || needed;
  }
  return needed;
}

void BWindow::FrameMoved(gfx::Point) {}

void BWindow::FrameResized(float, float) {}

void BWindow::WindowActivated(bool) {}

void BWindow::MenusBeginning() {}

void BWindow::MenusEnded() {}

void BWindow::dispatch_message(Message* message, Handler* handler) {
  // The window dispatching on this thread; what was disposed of while
  // dispatching goes when the outermost dispatch is done.
  struct Scope {
    BWindow* window;
    BWindow* previous = sDispatchingWindow;
    explicit Scope(BWindow* self) : window(self) { sDispatchingWindow = self; }
    ~Scope() {
      sDispatchingWindow = previous;
      if (previous != window) {
        window->fDisposals.clear();
      }
    }
  } scope(this);

  // BView::DelayedInvalidate(): before the view's own message_received()
  if (message->what == detail::kDelayedInvalidate) {
    if (auto* view = dynamic_cast<BView*>(handler);
        view != nullptr && view->Window() == this) {
      view->Invalidate();
    }
    return;
  }
  // NewGUI: a shown modal window of the application takes the input of
  // the others, that of their popups too (Haiku's app_server does that;
  // open question Q5 of the defect analysis of 2026-12-06); a click
  // brings it to the front.
  if (IsInput(message->what) && !message->was_dropped() &&
      (handler == this ||
       std::ranges::any_of(
           fPopups, [handler](const std::unique_ptr<PopupSurface>& popup) {
             return static_cast<Handler*>(popup.get()) == handler;
           }))) {
    Messenger modal;
    if (_BlockedByModal(&modal)) {
      if (message->what == msg_mouse_down) {
        (void)modal.send_message(kActivateRequest);
      }
      return;
    }
  }
  // a dropped message is data whatever its what, also for the window
  if (handler != this || message->was_dropped()) {
    Looper::dispatch_message(message, handler);
    return;
  }

  switch (message->what) {
    case kUpdate:
      if (fUpdatePending) {
        _Update();
      }
      return;
    case details::app_active_changed:
      _ApplyFeel();
      return;
    case msg_minimize: {
      // from the window system; the hook only for a change
      const bool minimize = message->get_bool("minimize", !fMinimized);
      if (minimize != fMinimized) {
        Minimize(minimize);
      }
      return;
    }
    case msg_screen_changed:
      ScreenChanged(message->get_rect("frame", {}),
                    message->get_float("scale", fScale));
      return;
    case msg_pulse: {
      // Haiku's B_PULSE: the views that need it; the pulse ends once
      // none does
      bool needed = _Pulse(fRoot.get());
      for (std::size_t i = 0; i < fPopups.size(); i++) {
        needed = _Pulse(fPopups[i]->root.get()) || needed;
      }
      if (!needed) {
        fPulseRunner.reset();
      }
      return;
    }
    case kActivateRequest:
      Activate();
      return;
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      // with NewGUI's frame: the content's coordinates, and the frame
      // takes what is meant for it
      _ToContent(message);
      if (fDecorator != nullptr && _FrameMouse(message)) {
        return;
      }
      _MouseEvent(message, fRoot.get());
      return;
    case msg_key_down:
    case msg_key_up:
      _KeyEvent(message);
      return;
    case msg_input_method_event:
      // To the focus view, as Haiku's _DetermineTarget(); not while
      // menus are open.
      if (fFocus != nullptr && fMenuTracking == nullptr) {
        fFocus->message_received(message);
      }
      return;
    case widgets::details::menu_tracker_tick:
      if (fMenuTracking != nullptr) {
        fMenuTracking->tick();
      }
      return;
    case widgets::details::menu_tracker_hook_tick:
      if (fMenuTracking != nullptr) {
        fMenuTracking->poll_hook();
      }
      return;
    case widgets::details::mouse_idle_check:
      _MouseIdleCheck();
      return;
    case msg_drop_begin:
    case msg_drop_position:
    case msg_drop_file:
    case msg_drop_text:
    case msg_drop_complete:
    case platform::extension::drop_data:
      _ToContent(message);
      _DropEvent(message);
      return;
    case kDragTrack:
      _DragTrack(message);
      return;
    case widgets::details::tool_tip_close:
      if (fToolTip != nullptr) {
        fToolTip->close_if_hidden();
      }
      return;
    case msg_mouse_wheel_changed:
      // While menus are open, to their tracking (Haiku: to the menu
      // window's view under the mouse).
      if (fMenuTracking != nullptr) {
        _WheelToMenus(message);
        return;
      }
      // To the view under the mouse, as Haiku's _DetermineTarget();
      // it passes the wheel on to its parents if it cannot scroll.
      if (fMouseView != nullptr) {
        fMouseView->message_received(message);
      }
      return;
    case msg_window_resized: {
      // the whole window with NewGUI's frame; a window system may report
      // less than the frame (GNOME for a transparent window), the
      // content is then empty, never negative
      const gfx::Rect outer = _PlatformFrame(fFrame);
      const float width =
          std::max(0.0f, message->get_float("width", outer.width()) -
                             (outer.width() - fFrame.width()));
      const float height =
          std::max(0.0f, message->get_float("height", outer.height()) -
                             (outer.height() - fFrame.height()));
      if (fDecorator != nullptr) {
        fDecorator->set_content_size({width, height});
      }
      _Resized(width, height, message->get_float("be:scale", fScale));
      _FrameChanged();
      return;
    }
    case msg_window_moved: {
      const gfx::Point offset = _ContentOffset();
      const gfx::Point outer = message->get_point(
          "where", {fFrame.x0 - offset.x, fFrame.y0 - offset.y});
      const gfx::Point where = {outer.x + offset.x, outer.y + offset.y};
      fFrame = {where.x, where.y, where.x + fFrame.width(),
                where.y + fFrame.height()};
      _PublishPlace(false);
      FrameMoved(where);
      return;
    }
    case msg_colors_updated: {
      // the application's colors changed (B_COLORS_UPDATED): the views
      // hear it and draw anew, the frame NewGUI draws too
      _TakeLook();
      ForEachView(fRoot.get(),
                  [message](BView* view) { view->message_received(message); });
      // by index: the views may open or close popups
      for (std::size_t i = 0; i < fPopups.size(); i++) {
        ForEachView(fPopups[i]->root.get(), [message](BView* view) {
          view->message_received(message);
        });
      }
      if (fDecorator != nullptr) {
        _FrameChanged();
      }
      return;
    }
    case msg_blending_changed:
      // the application blends otherwise (specification 24.1): every
      // surface anew, all of it drawn
      fSurface.reset();
      for (const std::unique_ptr<PopupSurface>& popup : fPopups) {
        popup->surface.reset();
      }
      fMainUpdateWanted = true;
      _ScheduleUpdate();
      return;
    case msg_look_changed:
      // a window with a look of its own keeps it (18.5)
      if (fOwnLook == nullptr) {
        _LookChanged();
      } else {
        // NewGUI: the role fonts follow the application's look
        // (LookInfo::fonts), so laid out and drawn anew
        fRoot->InvalidateLayout(true);
        ForEachView(fRoot.get(), [](BView* view) { view->Invalidate(); });
      }
      // the views hear it: a text view takes the new role fonts
      ForEachView(fRoot.get(),
                  [message](BView* view) { view->message_received(message); });
      // by index: the views may open or close popups
      for (std::size_t i = 0; i < fPopups.size(); i++) {
        ForEachView(fPopups[i]->root.get(), [message](BView* view) {
          view->message_received(message);
        });
      }
      return;
    case accessibility::accessible_action:
      _AccessibleAction(message);
      return;
    case accessibility::announce:
      fAnnouncement = message->get_string("text", "");
      fAnnouncementLive =
          static_cast<accessibility::AccessibleLive>(message->get_int32(
              "live", static_cast<std::int32_t>(
                          accessibility::AccessibleLive::polite)));
      fAnnouncements++;
      _ScheduleUpdate();
      return;
    case accessibility::accessibility_requested:
      // assistive technology listens: the whole tree at the next update
      fAccessibleTree.reset();
      _ScheduleUpdate();
      return;
    case platform::extension::system_menu_invoked:
      // an item chosen in the system's menu bar, if it still is there
      if (widgets::MenuItem* item = _SystemMenuItem(
              static_cast<std::uint64_t>(message->get_int64("id", 0)));
          item != nullptr && item->is_enabled()) {
        (void)item->invoke();
      }
      return;
    case platform::extension::system_menus_beginning:
      // the items as the program makes them up for the opening menu
      MenusBeginning();
      _UpdateSystemMenuBar();
      return;
    case platform::extension::system_menus_ended:
      MenusEnded();
      return;
    case remote::details::window_state_request:
      // a recording begins: its frame and scale as it has them
      remote::details::record_window_state(*this, fFrame, fScale);
      return;
    case msg_window_activated: {
      fActive = message->get_bool("active", false);
      if (fActive) {
        _PublishPlace(true);
        _TellFloatingSubsets();
      }
      if (!fActive && fMenuTracking != nullptr) {
        fMenuTracking->cancel_tracking();
      }
      if (fActive) {
        // activated by the window system, but a modal window has the
        // input: it comes to the front
        Messenger modal;
        if (_BlockedByModal(&modal)) {
          (void)modal.send_message(kActivateRequest);
        }
      }
      if (fDecorator != nullptr) {
        fDecorator->set_focus(fActive);
        _FrameChanged();
      }
      WindowActivated(fActive);
      ForEachView(fRoot.get(),
                  [this](BView* view) { view->WindowActivated(fActive); });
      return;
    }
    case msg_quit_requested: {
      // The close button of a window that may not be closed; a
      // request of the program (without "when") still counts.
      if (fFlags.has(BWindowFlag::NotClosable) && message->has_int64("when")) {
        return;
      }
      // otherwise as Looper's; quit() closes the menus and popups
      break;
    }
    default:
      break;
  }
  Looper::dispatch_message(message, handler);
}

void BWindow::_AddDirty(const gfx::Rect& rect) {
  const gfx::Rect bounds = Bounds();
  const gfx::Rect clipped = {
      std::max(rect.x0, bounds.x0), std::max(rect.y0, bounds.y0),
      std::min(rect.x1, bounds.x1), std::min(rect.y1, bounds.y1)};
  if (clipped.x1 <= clipped.x0 || clipped.y1 <= clipped.y0) {
    return;
  }
  // An area inside one already noted adds nothing; noted areas inside
  // the new one are dropped, so that the presenter copies each pixel
  // once.
  const auto contains = [](const gfx::Rect& outer, const gfx::Rect& inner) {
    return outer.x0 <= inner.x0 && outer.y0 <= inner.y0 &&
           outer.x1 >= inner.x1 && outer.y1 >= inner.y1;
  };
  const bool covered = std::any_of(
      fDirty.begin(), fDirty.end(),
      [&](const gfx::Rect& noted) { return contains(noted, clipped); });
  if (!covered) {
    std::erase_if(fDirty, [&](const gfx::Rect& noted) {
      return contains(clipped, noted);
    });
    fDirty.push_back(clipped);
  }
  fMainUpdateWanted = true;
  _ScheduleUpdate();
}

void BWindow::_AddDirty(const BView* root, const gfx::Rect& rect) {
  if (root == fRoot.get()) {
    _AddDirty(rect);
    return;
  }
  PopupSurface* popup = _PopupOf(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect bounds = {0, 0, root->Frame().width(),
                            root->Frame().height()};
  const gfx::Rect clipped = {
      std::max(rect.x0, bounds.x0), std::max(rect.y0, bounds.y0),
      std::min(rect.x1, bounds.x1), std::min(rect.y1, bounds.y1)};
  if (clipped.x1 <= clipped.x0 || clipped.y1 <= clipped.y0) {
    return;
  }
  // in the platform window, beside the shadow
  popup->dirty.push_back(
      {clipped.x0 + popup->shadow.left, clipped.y0 + popup->shadow.top,
       clipped.x1 + popup->shadow.left, clipped.y1 + popup->shadow.top});
  _ScheduleUpdate();
}

void BWindow::_ScheduleUpdate() {
  if (fUpdatePending) {
    return;
  }
  fUpdatePending = true;
  (void)post_message(Message(kUpdate), this);
}

gfx::Point BWindow::_SurfaceOrigin(const BView* root) const {
  // The content area's origin on the screen, or the popup's.
  if (root == fRoot.get() || root == nullptr) {
    return {fFrame.x0, fFrame.y0};
  }
  const gfx::Rect frame = root->Frame();
  return {frame.x0, frame.y0};
}

BWindow::PopupSurface* BWindow::_PopupOf(const BView* root) const {
  for (const std::unique_ptr<PopupSurface>& popup : fPopups) {
    if (popup->root.get() == root) {
      return popup.get();
    }
  }
  return nullptr;
}

bool BWindow::_InPopup(const BView* view) const {
  if (view == nullptr) {
    return false;
  }
  while (view->Parent() != nullptr) {
    view = view->Parent();
  }
  return _PopupOf(view) != nullptr;
}

void BWindow::_RootFrameChanged(BView* root) {
  PopupSurface* popup = _PopupOf(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect frame = root->Frame();
  const gfx::Rect outer = popup->Outer(frame);
  if (popup->platformWindow != nullptr) {
    const gfx::Rect current = popup->platformWindow->frame();
    if (current.x0 != outer.x0 || current.y0 != outer.y0) {
      popup->platformWindow->move_to({outer.x0, outer.y0});
    }
    if (current.width() != outer.width() ||
        current.height() != outer.height()) {
      popup->platformWindow->resize_to({outer.width(), outer.height()});
      popup->SetInputShape(frame);
      popup->SetMaterial(frame, fPalette.is_dark());
    }
  }
  // A new size needs a new surface.
  popup->surface.reset();
  popup->dirty.clear();
  popup->dirty.push_back({0, 0, outer.width(), outer.height()});
  _ScheduleUpdate();
}

BView* BWindow::OpenPopup(std::unique_ptr<BView> view) {
  return _OpenPopup(std::move(view), false);
}

BView* BWindow::_OpenPopup(std::unique_ptr<BView> view, bool tooltip) {
  if (view == nullptr || view->Parent() != nullptr ||
      view->Window() != nullptr) {
    return nullptr;
  }

  auto popup = std::make_unique<PopupSurface>(this);
  add_handler(popup.get());
  const gfx::Rect frame = view->Frame();
  // NewGUI: a menu with the look's rounded corners (18.16), where the
  // platform's windows can be transparent there
  const bool menu =
      dynamic_cast<const widgets::details::MenuFrame*>(view.get()) != nullptr;
  popup->cornerRadius = menu ? Look().menu_corner_radius() : 0.0f;
  if (menu) {
    // and its shadow around it, none where the look gives no sensible
    // one
    const look::Insets insets = Look().menu_shadow_insets();
    const auto reach = [](float value) {
      return std::isfinite(value) && value > 0 ? std::min(value, kMaxMenuShadow)
                                               : 0.0f;
    };
    popup->shadow = {reach(insets.left), reach(insets.top), reach(insets.right),
                     reach(insets.bottom)};
  }
  if (fPlatformWindow != nullptr) {
    const details::PlatformUse use;
    platform::extension::Platform* platform = use.get();
    if (platform == nullptr || !platform->has_transparent_windows()) {
      popup->cornerRadius = 0;
      popup->shadow = {0, 0, 0, 0};
    } else if (menu && platform->has_materials() &&
               Look()
                   .material_tint(look::Material::menu, fPalette)
                   .has_value()) {
      // NewGUI (18.20): the window system's material behind the menu;
      // the look draws its shadow beside it, not over the material
      popup->material = true;
    }
    if (platform != nullptr) {
      platform::extension::WindowSpec spec;
      spec.transparent =
          popup->cornerRadius > 0 || popup->HasShadow() || popup->material;
      spec.title = fTitle;
      spec.frame = popup->Outer(frame);
      spec.decorated = false;
      spec.resizable = false;
      spec.target = Messenger(popup.get(), this);
      spec.parent = fPlatformWindow.get();
      spec.popup = true;
      spec.tooltip = tooltip;
      auto window = platform->create_platform_window(spec);
      if (window.has_value()) {
        popup->platformWindow = std::move(*window);
        popup->scale = popup->platformWindow->scale();
        popup->SetInputShape(frame);
        popup->SetMaterial(frame, fPalette.is_dark());
        popup->platformWindow->show();
      }
    }
  }
  popup->root = std::move(view);
  BView* root = popup->root.get();
  const gfx::Rect outer = popup->Outer(frame);
  popup->dirty.push_back({0, 0, outer.width(), outer.height()});
  fPopups.push_back(std::move(popup));
  root->_Attach(this);
  _ScheduleUpdate();
  return root;
}

std::unique_ptr<BView> BWindow::ClosePopup(BView* view) {
  // The window's own popups close with their owners, which keep their
  // views: the tooltip, the drag image and a menu still in its frame (a
  // menu takes itself out before it closes its frame).
  if (view == nullptr || (fToolTip != nullptr && view == fToolTip->popup()) ||
      (fDrag != nullptr && view == fDrag->image)) {
    return nullptr;
  }
  if (dynamic_cast<widgets::details::MenuFrame*>(view) != nullptr) {
    for (std::int32_t i = 0; i < view->CountChildren(); i++) {
      if (dynamic_cast<widgets::Menu*>(view->ChildAt(i)) != nullptr) {
        return nullptr;
      }
    }
  }
  return _ClosePopup(view);
}

std::unique_ptr<BView> BWindow::_ClosePopup(BView* view) {
  const auto found =
      std::find_if(fPopups.begin(), fPopups.end(),
                   [view](const std::unique_ptr<PopupSurface>& popup) {
                     return popup->root.get() == view;
                   });
  if (found == fPopups.end()) {
    return nullptr;
  }
  std::unique_ptr<PopupSurface> popup = std::move(*found);
  fPopups.erase(found);
  popup->root->_Detach();
  (void)remove_handler(popup.get());
  popup->surface.reset();
  popup->platformWindow.reset();
  return std::move(popup->root);
}

std::int32_t BWindow::CountPopups() const {
  return static_cast<std::int32_t>(fPopups.size());
}

BView* BWindow::PopupAt(std::int32_t index) const {
  if (index < 0 || index >= CountPopups()) {
    return nullptr;
  }
  return fPopups[static_cast<std::size_t>(index)]->root.get();
}

void BWindow::_PopupEvent(PopupSurface* popup, Message* message) {
  // The tooltip takes no input; should the mouse reach it anyway, it
  // follows or closes (Haiku's ToolTipView::MouseMoved()).
  if (fToolTip != nullptr && popup->root.get() == fToolTip->popup()) {
    if (message->what == msg_mouse_moved && message->has_point("where")) {
      const gfx::Point where = message->get_point("where", {0, 0});
      const gfx::Point origin = _SurfaceOrigin(popup->root.get());
      fToolTip->mouse_moved_over({where.x + origin.x, where.y + origin.y});
    }
    return;
  }

  switch (message->what) {
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      // in the root's coordinates, beside a menu's shadow
      if (popup->HasShadow() && message->has_point("where")) {
        const gfx::Point where = message->get_point("where", {0, 0});
        (void)message->replace_point("where", {where.x - popup->shadow.left,
                                               where.y - popup->shadow.top});
      }
      _MouseEvent(message, popup->root.get());
      return;
    case msg_mouse_wheel_changed:
      if (fMenuTracking != nullptr) {
        _WheelToMenus(message);
        return;
      }
      if (fMouseView != nullptr) {
        fMouseView->message_received(message);
      }
      return;
    case msg_key_down:
    case msg_key_up:
      // Popups get no keyboard focus; should a key arrive, it goes
      // where the window's keys go.
      _KeyEvent(message);
      return;
    case msg_window_resized: {
      const float scale = message->get_float("be:scale", popup->scale);
      if (scale != popup->scale) {
        popup->scale = scale > 0 ? scale : 1;
        popup->surface.reset();
        ForEachView(popup->root.get(), [](BView* view) { view->Invalidate(); });
      }
      return;
    }
    case msg_quit_requested:
      // The window system closed the popup (Wayland does on a click
      // elsewhere): the menus end.
      if (fMenuTracking != nullptr) {
        fMenuTracking->cancel_tracking();
      }
      return;
    default:
      // The opener decides when a popup closes.
      return;
  }
}

void BWindow::_ViewDetached(BView* view) {
  if (fFocus == view) {
    fFocus = nullptr;
  }
  if (fMouseView == view) {
    fMouseView = nullptr;
  }
  if (fCapture == view) {
    fCapture = nullptr;
  }
  if (fKeyCapture == view) {
    fKeyCapture = nullptr;
  }
  std::erase(fPointerListeners, view);
  std::erase(fKeyListeners, view);
  if (fDefaultButton == view) {
    fDefaultButton = nullptr;
  }
  if (fKeyMenuBar == view) {
    fKeyMenuBar = nullptr;
  }
  if (fMenuTracking != nullptr) {
    fMenuTracking->view_detached(view);
  }
  if (fToolTip != nullptr) {
    fToolTip->view_detached(view);
  }
  if (fCursorView == view) {
    fCursorView = nullptr;
  }
  if (fDragView == view) {
    fDragView = nullptr;
  }
  // NewGUI: a shortcut for the view goes with it (Haiku keeps the
  // pointer)
  std::erase_if(fShortcuts, [view](const std::unique_ptr<Shortcut>& shortcut) {
    return shortcut->fTarget == view;
  });
  fViewsDetached++;
}

void BWindow::_SetFocus(BView* view) {
  if (view == fFocus) {
    return;
  }
  BView* old = fFocus;
  fFocus = view;
  // Focused views usually draw a mark.
  if (old != nullptr) {
    old->Invalidate();
  }
  if (view != nullptr) {
    view->Invalidate();
  }
}

void BWindow::_SetMouseCapture(BView* view) {
  // Only while a button is down, as Haiku's SetMouseEventMask() in
  // MouseDown().
  if (fButtons != 0) {
    fCapture = view;
  }
}

void BWindow::_SetKeyCapture(BView* view) {
  // the keys until the buttons are up (SetMouseEventMask(Keyboard))
  if (fButtons != 0) {
    fKeyCapture = view;
  }
}

void BWindow::_SetEventMask(BView* view, BEventMaskFlags mask) {
  std::erase(fPointerListeners, view);
  std::erase(fKeyListeners, view);
  if (mask.has(BEventMask::Pointer)) {
    fPointerListeners.push_back(view);
  }
  if (mask.has(BEventMask::Keyboard)) {
    fKeyListeners.push_back(view);
  }
}

void BWindow::_ToListeners(const std::vector<BView*>& listeners,
                           const BView* skip,
                           const std::function<void(BView&)>& send) {
  // a copy: a hook may change the views; each still listening hears it
  // once
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): see above
  const std::vector<BView*> copy = listeners;
  for (BView* view : copy) {
    if (view != skip && std::ranges::find(listeners, view) != listeners.end()) {
      send(*view);
    }
  }
}

// \a rect with its edges in order (a rubber band drawn up or left), one
// pixel at least.
static gfx::Rect Ordered(const gfx::Rect& rect) {
  const float x0 = std::min(rect.x0, rect.x1);
  const float y0 = std::min(rect.y0, rect.y1);
  return {x0, y0, std::max(std::max(rect.x0, rect.x1), x0 + 1),
          std::max(std::max(rect.y0, rect.y1), y0 + 1)};
}

void BWindow::_BeginRectTracking(gfx::Rect rect, BRectTracking style) {
  if (fRectTracking.has_value()) {
    _AddDirty(Ordered(fRectTracking->rect));
  }
  fRectTracking = RectTracking{rect, style};
  _AddDirty(Ordered(rect));
}

void BWindow::_EndRectTracking() {
  if (!fRectTracking.has_value()) {
    return;
  }
  _AddDirty(Ordered(fRectTracking->rect));
  fRectTracking.reset();
}

void BWindow::_TrackRect(gfx::Point screen) {
  // the rectangle follows the mouse: moved by its motion, or its corner
  // to it (Haiku's app_server)
  if (!fRectTracking.has_value() || !fLastMouse.has_value()) {
    return;
  }
  const gfx::Point before = {fLastMouse->x - fFrame.x0,
                             fLastMouse->y - fFrame.y0};
  const gfx::Point now = {screen.x - fFrame.x0, screen.y - fFrame.y0};
  gfx::Rect& rect = fRectTracking->rect;
  const gfx::Rect old = rect;
  if (fRectTracking->style == BRectTracking::WholeRect) {
    const float dx = now.x - before.x;
    const float dy = now.y - before.y;
    rect = {rect.x0 + dx, rect.y0 + dy, rect.x1 + dx, rect.y1 + dy};
  } else {
    rect.x1 = now.x;
    rect.y1 = now.y;
  }
  _AddDirty(Ordered(old));
  _AddDirty(Ordered(rect));
}

gfx::DisplayListRef BWindow::_WithTracking(gfx::DisplayListRef content) const {
  if (!fRectTracking.has_value() || content == nullptr) {
    return content;
  }
  // a dotted frame of one pixel: dark dashes on light (Haiku inverts a
  // dotted pattern; a list cannot invert)
  const gfx::Rect bounds = Bounds();
  const gfx::Rect rect = Ordered(fRectTracking->rect);
  if (!rect.is_finite()) {
    return content;
  }
  gfx::Canvas canvas(bounds);
  canvas.draw_list(content, {0, 0});
  const gfx::Paint light{.color = gfx::Color{1, 1, 1, 1}};
  const gfx::Paint dark{.color = gfx::Color{0, 0, 0, 1}};
  const float width = std::max(rect.width(), 1.0f);
  const float height = std::max(rect.height(), 1.0f);
  const std::array<gfx::Rect, 4> edges = {
      gfx::Rect{rect.x0, rect.y0, rect.x0 + width, rect.y0 + 1},
      gfx::Rect{rect.x0, rect.y0 + height - 1, rect.x0 + width,
                rect.y0 + height},
      gfx::Rect{rect.x0, rect.y0, rect.x0 + 1, rect.y0 + height},
      gfx::Rect{rect.x0 + width - 1, rect.y0, rect.x0 + width,
                rect.y0 + height}};
  constexpr float kDash = 2;
  for (const gfx::Rect& edge : edges) {
    // NewGUI: only the part in the window, with a counted number of
    // dashes in step with the edge's start, so that a huge rectangle
    // ends
    const gfx::Rect shown = edge & bounds;
    const bool across = edge.width() >= edge.height();
    const double start = across ? edge.x0 : edge.y0;
    if (shown.is_empty() || !std::isfinite(start)) {
      continue;
    }
    canvas.fill_rect(shown, light);
    const double from = across ? shown.x0 : shown.y0;
    const double to = across ? shown.x1 : shown.y1;
    constexpr double kPeriod = 2 * kDash;
    const double first = from - std::fmod(from - start, kPeriod);
    const auto count =
        static_cast<std::int64_t>(std::ceil((to - first) / kPeriod));
    for (std::int64_t i = 0; i < count; i++) {
      const double at =
          std::max(first + static_cast<double>(i) * kPeriod, from);
      const double end =
          std::min(first + static_cast<double>(i) * kPeriod + kDash, to);
      if (end <= at) {
        continue;
      }
      const auto dashStart = static_cast<float>(at);
      const auto dashEnd = static_cast<float>(end);
      canvas.fill_rect(across ? gfx::Rect{dashStart, edge.y0, dashEnd, edge.y1}
                              : gfx::Rect{edge.x0, dashStart, edge.x1, dashEnd},
                       dark);
    }
  }
  return canvas.finish();
}

void BWindow::_WheelToMenus(const Message* message) {
  const auto modifiers = BModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  fMenuTracking->track_wheel(message->get_float("be:wheel_delta_y", 0),
                             modifiers.has(BModifier::Shift));
}

void BWindow::_MouseMovedForToolTip(gfx::Point screen) {
  // Haiku's ToolTipView gets every mouse move: a sticky tip follows, another
  // one hides.
  if (fToolTip != nullptr) {
    fToolTip->mouse_moved(screen);
  }

  // Haiku's app_server sends B_MOUSE_IDLE once the mouse has rested for the
  // show delay; one runner checks, and runs again for the time left.
  fLastMove = Clock::get_default().now();
  fIdlePending = true;
  if (fIdleRunner == nullptr) {
    fIdleRunner = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        widgets::ToolTipManager::manager()->show_delay(), 1);
  }
}

void BWindow::_MouseIdleCheck() {
  fIdleRunner.reset();
  if (!fIdlePending) {
    return;
  }
  const Clock::Time delay = widgets::ToolTipManager::manager()->show_delay();
  const Clock::Time rested = Clock::get_default().now() - fLastMove;
  if (rested < delay) {
    fIdleRunner = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        delay - rested, 1);
    return;
  }
  fIdlePending = false;

  // To the view the mouse events go to; not while menus are open.
  BView* target = fCapture != nullptr ? fCapture : fMouseView;
  if (fMenuTracking != nullptr || target == nullptr ||
      !fLastMouse.has_value()) {
    return;
  }
  Message idle(msg_mouse_idle);
  (void)idle.add_point("where", target->ConvertFromScreen(*fLastMouse));
  target->message_received(&idle);
}

void BWindow::_CheckToolTipOwner(const BView* under) {
  // The mouse left the view whose tip is shown (Haiku's HideToolTip() on
  // B_EXITED_VIEW and B_OUTSIDE_VIEW); a view's tip also stays over its
  // children.
  if (fToolTip == nullptr || fToolTip->popup() == nullptr) {
    return;
  }
  for (const BView* view = under; view != nullptr; view = view->Parent()) {
    if (view == fToolTip->owner()) {
      return;
    }
  }
  fToolTip->hide();
}

void BWindow::_DropEvent(Message* message) {
  // NewGUI: files and text dragged from other applications (module P2).
  // The platform reports them one by one; the drop goes, as Haiku's
  // app_server delivers it, to the view under the drop point as
  // msg_simple_data with the paths, or msg_mime_data with "text/plain".
  const gfx::Point where = message->get_point("where", {0, 0});
  switch (message->what) {
    case msg_drop_begin:
      fDropPaths.clear();
      fDropText.clear();
      fDropTextSeen = false;
      fDropData.make_empty();
      return;
    case platform::extension::drop_data:
      // everything at once, by MIME type (module P4)
      for (const FieldInfo& field : message->fields(TypeCode::mime)) {
        const auto data = message->find_data(field.name, TypeCode::mime);
        if (!data.has_value()) {
          continue;
        }
        if (field.name == "text/uri-list") {
          const std::string_view list(
              reinterpret_cast<const char*>(data->data()), data->size());
          for (std::string& path : details::paths_of(list)) {
            fDropPaths.push_back(std::move(path));
          }
        }
        (void)fDropData.add_data(field.name, TypeCode::mime, *data);
      }
      return;
    case msg_drop_position:
      _DragMoved(where, Message(msg_simple_data));
      return;
    case msg_drop_file:
      if (auto path = message->find_string("path")) {
        fDropPaths.emplace_back(*path);
      }
      return;
    case msg_drop_text:
      if (auto text = message->find_string("text")) {
        fDropText += *text;
        fDropTextSeen = true;
      }
      return;
    default:
      break;
  }

  // msg_drop_complete: the drag ends over the window
  Message drag(msg_simple_data);
  if (fDragView != nullptr) {
    fDragView->MouseMoved(fDragView->ConvertFromWindow(where),
                          BMouseTransit::Exited, &drag);
    fDragView = nullptr;
  }
  if (fDropPaths.empty() && !fDropTextSeen && fDropData.is_empty()) {
    return;
  }

  // files as msg_simple_data with "paths", other data as msg_mime_data; the
  // MIME fields of the drop are kept in both
  Message dropped(fDropPaths.empty() ? msg_mime_data : msg_simple_data);
  for (const std::string& path : fDropPaths) {
    (void)dropped.add_string("paths", path);
  }
  if (fDropTextSeen && !fDropData.has_data("text/plain", TypeCode::mime)) {
    (void)dropped.add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(fDropText.data(), fDropText.size())));
  }
  for (const FieldInfo& field : fDropData.fields(TypeCode::mime)) {
    if (auto data = fDropData.find_data(field.name, TypeCode::mime);
        data.has_value()) {
      (void)dropped.add_data(field.name, TypeCode::mime, *data);
    }
  }
  fDropData.make_empty();
  dropped.drop_point_ = gfx::Point{where.x + fFrame.x0, where.y + fFrame.y0};
  fDropPaths.clear();
  fDropText.clear();
  fDropTextSeen = false;

  // to the view under the drop point, through the filters as a message
  // of the queue; its parents and the window get it if it does not handle
  // it (Handler's next handler)
  BView* target = ViewAt(fRoot.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(dropped)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void BWindow::_DragMoved(gfx::Point where, const Message& drag) {
  // Haiku: the views get MouseMoved() with the drag message. NewGUI: from
  // another application the platform tells the content only at the drop,
  // so that message has no fields while dragging.
  BView* under = ViewAt(fRoot.get(), where);
  if (under != fDragView) {
    // noted before the hook: should it remove the view, _ViewDetached()
    // clears it
    BView* previous = fDragView;
    fDragView = under;
    if (previous != nullptr) {
      previous->MouseMoved(previous->ConvertFromWindow(where),
                           BMouseTransit::Exited, &drag);
    }
    if (under != nullptr && fDragView == under) {
      under->MouseMoved(under->ConvertFromWindow(where), BMouseTransit::Entered,
                        &drag);
    }
  } else if (under != nullptr) {
    under->MouseMoved(under->ConvertFromWindow(where), BMouseTransit::Inside,
                      &drag);
  }
}

namespace {

// The image of a drag, in a popup under the mouse.
class DragImageView final : public BView {
 public:
  DragImageView(gfx::Rect frame, std::unique_ptr<gfx::Bitmap> image)
      : BView(frame, "drag image", kFollowLeftTop, BViewFlag::WillDraw),
        fImage(std::move(image)) {}

  void Draw(look::DrawContext& context) override {
    const gfx::Rect bounds = fImage->bounds();
    context.canvas.draw_image(fImage->image(), bounds, bounds);
  }

 private:
  std::unique_ptr<gfx::Bitmap> fImage;
};

}  // namespace

void BWindow::_StartDrag(const Message& message,
                         std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                         Messenger replyTo) {
  // a drag that is running ends first, without a drop
  _EndDrag();
  fDrag = std::make_unique<Drag>();
  fDrag->message = message;
  fDrag->replyTo = std::move(replyTo);
  fDrag->offset = offset;
  {
    std::scoped_lock lock(sDragRepliesLock);
    fDrag->number = sNextDrag++;
    sDragReplies[fDrag->number] = fDrag->replyTo;
  }
  const gfx::Point mouse =
      fLastMouse.value_or(gfx::Point{fFrame.x0, fFrame.y0});
  if (image != nullptr && image->is_valid()) {
    const gfx::Rect bounds = image->bounds();
    const gfx::Rect frame{mouse.x - offset.x, mouse.y - offset.y,
                          mouse.x - offset.x + bounds.width(),
                          mouse.y - offset.y + bounds.height()};
    // a tooltip's popup: it takes no input, the mouse stays the window's
    fDrag->image = _OpenPopup(
        std::make_unique<DragImageView>(frame, std::move(image)), true);
  }
  _DragTo(mouse, false);
}

// The mouse of a drag at \a screen: the image follows, the window under it
// hears of the drag; \a drop ends it there.
void BWindow::_DragTo(gfx::Point screen, bool drop) {
  if (fDrag == nullptr) {
    return;
  }
  // NewGUI: what this window's views hear of the drag may end it (quit()
  // does) or start another; then this one is not touched again
  const std::int64_t number = fDrag->number;
  const auto ended = [this, number] {
    return fDrag == nullptr || fDrag->number != number;
  };
  if (fDrag->image != nullptr) {
    fDrag->image->MoveTo(
        {screen.x - fDrag->offset.x, screen.y - fDrag->offset.y});
  }
  const Messenger self(this);
  const Messenger over = WindowAt(screen);
  const auto send = [this, &self](const Messenger& window, Message& track) {
    // this window at once, in order with its own events
    if (window == self) {
      _DragTrack(&track);
    } else {
      (void)window.send_message(track);
    }
  };
  Message track(kDragTrack);
  (void)track.add_point("where", screen);
  (void)track.add_message("message", fDrag->message);
  (void)track.add_point("offset", fDrag->offset);
  (void)track.add_int64("drag", fDrag->number);
  if (fDrag->over.is_valid() && !(fDrag->over == over)) {
    Message gone(track);
    (void)gone.add_int32("phase", kDragGone);
    send(fDrag->over, gone);
    if (ended()) {
      return;
    }
  }
  fDrag->over = over;
  // out of the application's windows: to the system, if it takes the data
  if (!over.is_valid() && !drop && fPlatformWindow != nullptr &&
      fPlatformWindow->can_drag_to_system()) {
    std::vector<platform::extension::DragItem> items =
        DragItemsOf(fDrag->message);
    if (!items.empty() &&
        fPlatformWindow->start_system_drag(std::move(items)).has_value()) {
      _EndDrag();
      return;
    }
  }
  (void)track.add_int32("phase", drop ? kDragDropped : kDragOver);
  if (over.is_valid()) {
    send(over, track);
    if (ended()) {
      return;
    }
  }
  if (drop) {
    // the drop's window takes its replyTo when it gets the drop, which
    // may be after this
    if (over.is_valid()) {
      fDrag->number = 0;
    }
    fDrag->over = Messenger();
    _EndDrag();
  }
}

// Ends the drag without a drop: the window it is over hears it is gone.
void BWindow::_EndDrag() {
  // NewGUI: taken over first, its image closed, before the views hear it
  // is gone: a hook that ends it once more (quit() does) finds no drag
  std::unique_ptr<Drag> drag = std::move(fDrag);
  if (drag == nullptr) {
    return;
  }
  if (drag->number != 0) {
    std::scoped_lock lock(sDragRepliesLock);
    sDragReplies.erase(drag->number);
  }
  if (drag->image != nullptr) {
    (void)_ClosePopup(drag->image);
  }
  if (drag->over.is_valid()) {
    Message gone(kDragTrack);
    (void)gone.add_int32("phase", kDragGone);
    (void)gone.add_point("where", fLastMouse.value_or(gfx::Point{0, 0}));
    (void)gone.add_message("message", drag->message);
    if (drag->over == Messenger(this)) {
      _DragTrack(&gone);
    } else {
      (void)drag->over.send_message(gone);
    }
  }
}

// A drag of the application over this window (kDragTrack).
void BWindow::_DragTrack(Message* track) {
  const gfx::Point screen = track->get_point("where", {0, 0});
  const gfx::Point where{screen.x - fFrame.x0, screen.y - fFrame.y0};
  const std::int32_t phase = track->get_int32("phase", kDragOver);
  Message drag;
  if (auto found = track->find_message("message"); found.has_value()) {
    drag = std::move(*found);
  }
  if (phase == kDragOver) {
    _DragMoved(where, drag);
    fDragOver = std::move(drag);
    return;
  }
  if (fDragView != nullptr) {
    // NewGUI: taken before the hook, which may end the drag once more
    // (quit()): the view hears once that it is gone
    BView* const view = std::exchange(fDragView, nullptr);
    std::optional<Message> over = std::move(fDragOver);
    fDragOver.reset();
    view->MouseMoved(view->ConvertFromWindow(where), BMouseTransit::Exited,
                     over.has_value() ? &*over : &drag);
  }
  fDragOver.reset();
  if (phase != kDragDropped) {
    return;
  }

  // Haiku's drop: to the view under the mouse, its parents and the window
  // if it does not handle it; replies to the drag's replyTo.
  drag.drop_point_ = screen;
  drag.drop_offset_ = track->get_point("offset", {0, 0});
  Messenger replyTo;
  {
    std::scoped_lock lock(sDragRepliesLock);
    const auto found = sDragReplies.find(track->get_int64("drag", 0));
    if (found != sDragReplies.end()) {
      replyTo = found->second;
      sDragReplies.erase(found);
    }
  }
  if (replyTo.is_valid()) {
    drag.delivery_ = std::make_unique<details::MessageDelivery>();
    drag.delivery_->reply = std::make_unique<details::ReplyToken>(
        std::weak_ptr<details::ReplyWaiter>(), replyTo);
  }
  BView* target = ViewAt(fRoot.get(), where);
  dispatch_nested(std::make_unique<Message>(std::move(drag)),
                  target != nullptr ? static_cast<Handler*>(target) : this);
}

void BWindow::_PublishPlace(bool toFront) {
  const Messenger self(this);
  std::scoped_lock lock(sWindowsLock);
  const auto found = std::ranges::find(sWindows, self);
  if (found == sWindows.end()) {
    return;
  }
  WindowPlace& place =
      sWindowPlaces[static_cast<std::size_t>(found - sWindows.begin())];
  place.frame = fFrame;
  // on the screen: neither hidden nor minimized nor away with the
  // application
  place.shown = !IsHidden() && !fMinimized && !fHiddenByFeel;
  place.feel = fFeel;
  if (toFront) {
    place.front = sNextFront++;
  }
}

void BWindow::_UpdateCursor(const BView* under) {
  fCursorView = under;
  std::optional<platform::extension::CursorSpec> cursor;
  if (fFrameCursor.has_value()) {
    cursor = platform::extension::CursorSpec{.system = *fFrameCursor,
                                             .image = nullptr};
  } else if (under != nullptr && under->fCursor != nullptr) {
    cursor = under->fCursor->shape();
  }
  details::CursorState::get_default().set_view_cursor(cursor);
}

void BWindow::_ViewCursorChanged(const BView* view) {
  // Haiku's AS_SET_VIEW_CURSOR: shown at once under the mouse
  if (view == fCursorView) {
    _UpdateCursor(view);
  }
}

void BWindow::_MouseEvent(Message* message, BView* root) {
  // NewGUI: the position on the screen, so that a view of another surface
  // (the window, a popup) gets it in its own coordinates.
  const gfx::Point where = message->get_point("where", {-1, -1});
  const gfx::Point origin = _SurfaceOrigin(root);
  const gfx::Point screen = {where.x + origin.x, where.y + origin.y};
  const bool exited = message->get_bool("be:exited", false);
  if (message->what == msg_mouse_moved && message->has_point("where") &&
      root == fRoot.get()) {
    _TrackRect(screen);
  }
  if (message->has_point("where")) {
    fLastMouse = screen;
  }
  if (message->what == msg_mouse_moved) {
    details::CursorState::get_default().mouse_moved();
  }

  // While menus are open, their tracking gets every mouse event.
  if (fMenuTracking != nullptr) {
    // but a leave: it says where the mouse is not. The window system
    // sends it as the mouse goes on from a surface (a menu's popup to its
    // submenu's, to the window), and the next surface tells where the
    // mouse is. Taken for a place, its -1, -1 lies just above and left of
    // the surface: for a menu below the bar on the title before its own,
    // which the bar then opened instead (Haiku's menus ask for the mouse
    // themselves and see no leave).
    if (exited) {
      return;
    }
    // the application's cursor over menus (their views have none)
    if (message->what == msg_mouse_moved) {
      _UpdateCursor(nullptr);
    }
    const auto buttons = static_cast<std::uint32_t>(message->get_int32(
        "buttons", message->what == msg_mouse_up
                       ? 0
                       : static_cast<std::int32_t>(fButtons)));
    fButtons = buttons;
    fMenuTracking->track_mouse(message->what, screen, buttons);
    return;
  }

  const auto rootThere = [&] {
    return root == fRoot.get() ||
           std::ranges::any_of(
               fPopups, [root](const std::unique_ptr<PopupSurface>& popup) {
                 return popup->root.get() == root;
               });
  };
  // in root's surface
  gfx::Point at = where;

  // While something is dragged (DragMessage()), the drag gets the moves;
  // the release drops it, then goes on to the views as usual.
  if (fDrag != nullptr && message->has_point("where")) {
    if (message->what == msg_mouse_moved) {
      _DragTo(screen, false);
      return;
    }
    if (message->what == msg_mouse_up) {
      _DragTo(screen, true);
      // NewGUI: the release may have come to the drag image, whose
      // popup closed with the drag (open question Q18 of the defect
      // analysis); it goes on in the window's own views
      if (!rootThere()) {
        root = fRoot.get();
        const gfx::Point rootOrigin = _SurfaceOrigin(root);
        at = {screen.x - rootOrigin.x, screen.y - rootOrigin.y};
      }
    }
  }

  BView* under = exited ? nullptr : ViewAt(root, root->ConvertFromWindow(at));
  // The hooks may remove views (NewGUI): then the view under the mouse is
  // looked up anew, in a root that is still there.
  const std::uint64_t detached = fViewsDetached;
  const auto findUnderAgain = [&] {
    under = exited || !rootThere() ? nullptr
                                   : ViewAt(root, root->ConvertFromWindow(at));
  };
  if (message->what == msg_mouse_moved) {
    _MouseMovedForToolTip(screen);
    // the cursor of the view under the mouse, also while another one
    // gets the events (Haiku's Window::MouseMoved())
    _UpdateCursor(under);
  }

  switch (message->what) {
    case msg_mouse_down: {
      fButtons = static_cast<std::uint32_t>(message->get_int32("buttons", 1));
      BView* target = fCapture != nullptr ? fCapture : under;
      if (target != nullptr) {
        target->MouseDown(target->ConvertFromScreen(screen));
      }
      // SetEventMask(Pointer): the listeners hear it too
      _ToListeners(fPointerListeners, target, [&screen](BView& view) {
        view.MouseDown(view.ConvertFromScreen(screen));
      });
      break;
    }
    case msg_mouse_up: {
      fButtons = static_cast<std::uint32_t>(message->get_int32("buttons", 0));
      BView* target = fCapture != nullptr ? fCapture : under;
      if (fButtons == 0) {
        fCapture = nullptr;
        fKeyCapture = nullptr;
      }
      if (target != nullptr) {
        target->MouseUp(target->ConvertFromScreen(screen));
      }
      _ToListeners(fPointerListeners, target, [&screen](BView& view) {
        view.MouseUp(view.ConvertFromScreen(screen));
      });
      break;
    }
    case msg_mouse_moved: {
      _CheckToolTipOwner(under);
      // SetEventMask(Pointer): the listeners hear it, inside or
      // outside them (not the view under the mouse, which hears it
      // anyway)
      _ToListeners(fPointerListeners, fCapture != nullptr ? fCapture : under,
                   [&screen, exited](BView& view) {
                     const gfx::Point local = view.ConvertFromScreen(screen);
                     view.MouseMoved(local,
                                     view.Bounds().contains(local) && !exited
                                         ? BMouseTransit::Inside
                                         : BMouseTransit::Outside,
                                     nullptr);
                   });
      if (fCapture != nullptr) {
        const gfx::Point local = fCapture->ConvertFromScreen(screen);
        fCapture->MouseMoved(local,
                             fCapture->Bounds().contains(local) && !exited
                                 ? BMouseTransit::Inside
                                 : BMouseTransit::Outside,
                             nullptr);
        break;
      }
      if (fViewsDetached != detached) {
        findUnderAgain();
      }
      if (under != fMouseView) {
        // noted before the hook: should it remove the view,
        // _ViewDetached() clears it
        BView* previous = fMouseView;
        fMouseView = under;
        if (previous != nullptr) {
          previous->MouseMoved(previous->ConvertFromScreen(screen),
                               BMouseTransit::Exited, nullptr);
        }
        if (under != nullptr && fMouseView == under) {
          under->MouseMoved(under->ConvertFromScreen(screen),
                            BMouseTransit::Entered, nullptr);
        }
      } else if (under != nullptr) {
        under->MouseMoved(under->ConvertFromScreen(screen),
                          BMouseTransit::Inside, nullptr);
      }
      break;
    }
    default:
      break;
  }
}

void BWindow::_KeyEvent(Message* message) {
  const std::string_view bytes = message->get_string("bytes", "");
  // A key hides a tooltip that is not sticky (Haiku's ToolTipView::KeyDown()).
  if (message->what == msg_key_down && fToolTip != nullptr) {
    fToolTip->key_down();
  }
  // While menus are open, their tracking gets the keys first.
  if (fMenuTracking != nullptr &&
      fMenuTracking->track_key(message->what, bytes)) {
    return;
  }
  // Then the window's own keys (Haiku's _HandleKeyDown()).
  if (message->what == msg_key_down && _HandleKeyDown(message)) {
    return;
  }
  const auto modifiers = BModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  // NewGUI: the Menu key, or Shift+F10, opens the context menu of the
  // focus view or of a parent (Windows and the Linux desktops do so)
  const std::int32_t keyCode = message->get_int32("key", 0);
  if (message->what == msg_key_down && fFocus != nullptr &&
      (keyCode == keys::kMenuKeyCode ||
       (keyCode == keys::kF10KeyCode && modifiers.has(BModifier::Shift) &&
        !modifiers.has_any(BModifier::Command | BModifier::Control |
                           BModifier::Option)))) {
    for (BView* view = fFocus; view != nullptr; view = view->Parent()) {
      const gfx::Rect bounds = view->Bounds();
      if (view->ContextMenuRequested(
              {(bounds.x0 + bounds.x1) / 2, (bounds.y0 + bounds.y1) / 2})) {
        return;
      }
    }
  }
  if (message->what == msg_key_down && bytes == "\t" &&
      modifiers.has(BModifier::Option)) {
    // Option+Tab navigates even out of views that use Tab themselves.
    _KeyboardNavigation();
    return;
  }
  // The default button hears Enter without modifiers, as in Haiku's
  // _DetermineTarget(); not while the focus is in a popup, which in Haiku
  // would be a window of its own, without the default button.
  if (fDefaultButton != nullptr && !_InPopup(fFocus) && bytes.size() == 1 &&
      bytes[0] == keys::kEnter &&
      !modifiers.has_any(BModifier::Shift | BModifier::Command |
                         BModifier::Control | BModifier::Option)) {
    if (message->what == msg_key_down) {
      fDefaultButton->KeyDown(bytes);
    } else {
      fDefaultButton->KeyUp(bytes);
    }
    return;
  }
  // SetMouseEventMask(Keyboard) while the buttons are down, and
  // SetEventMask(Keyboard): they hear the key besides the focus
  const auto toListener = [&](BView& view) {
    if (message->what == msg_key_down) {
      view.KeyDown(bytes);
    } else {
      view.KeyUp(bytes);
    }
  };
  if (fFocus == nullptr) {
    // Without a focus the window navigates, as Haiku's MessageReceived().
    if (message->what == msg_key_down) {
      _KeyboardNavigation();
    }
  } else if (message->what == msg_key_down) {
    fFocus->KeyDown(bytes);
  } else {
    fFocus->KeyUp(bytes);
  }
  // after the focus; the hook may have removed them
  if (fKeyCapture != nullptr && fKeyCapture != fFocus &&
      std::ranges::find(fKeyListeners, fKeyCapture) == fKeyListeners.end()) {
    toListener(*fKeyCapture);
  }
  _ToListeners(fKeyListeners, fFocus, toListener);
}

void BWindow::_KeyboardNavigation() {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  const Message* message = current_message();
  if (message == nullptr || message->get_string("bytes", "") != "\t") {
    return;
  }
  const auto modifiers = BModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  const BViewFlags jumpGroups = modifiers.has(BModifier::Option)
                                    ? BViewFlags(BViewFlag::NavigableJump)
                                    : BViewFlags(BViewFlag::Navigable);
  BView* nextFocus = modifiers.has(BModifier::Shift)
                         ? _FindPreviousNavigable(fFocus, jumpGroups)
                         : _FindNextNavigable(fFocus, jumpGroups);
  if (nextFocus != nullptr && nextFocus != fFocus) {
    nextFocus->MakeFocus(true);
  }
}

// NewGUI: the root of the surface of \a focus, where the navigation goes
// round: the window's root view \a root, or a popup's when the focus is in
// one (in Haiku a popup is a window of its own); \a root without a focus.
static BView* NavigationTop(BView* focus, BView* root) {
  if (focus == nullptr) {
    return root;
  }
  BView* top = focus;
  while (top->Parent() != nullptr) {
    top = top->Parent();
  }
  return top;
}

BView* BWindow::_FindNextNavigable(BView* focus, BViewFlags flags) const {
  // Ported from Haiku: the next view in depth-first order, wrapping
  // around at the root view.
  BView* const top = NavigationTop(focus, fRoot.get());
  if (focus == nullptr) {
    focus = top;
  }
  BView* nextFocus = focus;
  while (true) {
    if (nextFocus->ChildAt(0) != nullptr) {
      nextFocus = nextFocus->ChildAt(0);
    } else if (nextFocus->NextSibling() != nullptr) {
      nextFocus = nextFocus->NextSibling();
    } else {
      // go to the nearest parent with a next sibling
      while (nextFocus->NextSibling() == nullptr &&
             nextFocus->Parent() != nullptr) {
        nextFocus = nextFocus->Parent();
      }
      if (nextFocus == top) {
        // if we started with the top view, we traversed the whole
        // tree already
        if (nextFocus == focus) {
          return nullptr;
        }
        nextFocus = nextFocus->ChildAt(0);
      } else {
        nextFocus = nextFocus->NextSibling();
      }
    }
    if (nextFocus == focus || nextFocus == nullptr) {
      return nullptr;
    }
    if (!nextFocus->IsHidden() && nextFocus->Flags().has_any(flags)) {
      return nextFocus;
    }
  }
}

BView* BWindow::_FindPreviousNavigable(BView* focus, BViewFlags flags) const {
  BView* const top = NavigationTop(focus, fRoot.get());
  if (focus == nullptr) {
    focus = top;
  }
  BView* previousFocus = focus;
  while (true) {
    if (previousFocus->PreviousSibling() != nullptr) {
      // find the last child in the previous sibling
      previousFocus = _LastViewChild(previousFocus->PreviousSibling());
    } else {
      previousFocus = previousFocus->Parent();
      // NewGUI: without a focus the walk starts at the last view (Haiku
      // returns NULL); back at the top view, it went through the whole
      // tree then, as in _FindNextNavigable()
      if (previousFocus == top && focus == top) {
        return nullptr;
      }
      if (previousFocus == top || previousFocus == nullptr) {
        previousFocus = _LastViewChild(top);
      }
    }
    if (previousFocus == focus || previousFocus == nullptr) {
      return nullptr;
    }
    if (!previousFocus->IsHidden() && previousFocus->Flags().has_any(flags)) {
      return previousFocus;
    }
  }
}

BView* BWindow::_LastViewChild(BView* parent) const {
  while (true) {
    const std::int32_t count = parent->CountChildren();
    if (count == 0) {
      return parent;
    }
    parent = parent->ChildAt(count - 1);
  }
}

void BWindow::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  if (info == nullptr) {
    return;
  }
  const bool modal = fFeel == BWindowFeel::ModalApp;
  info->role = modal ? accessibility::AccessibleRole::dialog
                     : accessibility::AccessibleRole::window;
  info->name = fTitle;
  if (modal) {
    info->states |= accessibility::AccessibleState::modal;
  }
}

void BWindow::Announce(std::string_view text,
                       accessibility::AccessibleLive live) {
  Message message(accessibility::announce);
  (void)message.add_string("text", text);
  (void)message.add_int32("live", static_cast<std::int32_t>(live));
  (void)post_message(message);
}

accessibility::AccessibleTree BWindow::GetAccessibleTree() const {
  accessibility::AccessibleTree tree;
  accessibility::AccessibleNode window;
  window.id =
      static_cast<std::uint64_t>(static_cast<const Handler*>(this)->token_);
  GetAccessibleInfo(&window.info);
  window.bounds = {0, 0, fFrame.width(), fFrame.height()};
  tree.nodes.push_back(std::move(window));
  tree.focus = tree.nodes.front().id;

  // the shown views, a node for each whose role is not none, its items
  // first; \a offset moves a popup's views into window coordinates
  std::function<void(const BView*, std::size_t, gfx::Point)> visit;
  const auto addChildren = [&](const BView* view, std::size_t parent,
                               gfx::Point offset) {
    for (std::int32_t i = 0; i < view->CountChildren(); i++) {
      visit(view->ChildAt(i), parent, offset);
    }
  };
  visit = [&](const BView* view, std::size_t parent, gfx::Point offset) {
    if (view == nullptr || view->IsHidden()) {
      return;
    }
    accessibility::AccessibleNode node;
    view->GetAccessibleInfo(&node.info);
    if (node.info.role == accessibility::AccessibleRole::none) {
      addChildren(view, parent, offset);
      return;
    }
    const auto token =
        static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
    node.id = token;
    node.bounds = view->ConvertToWindow(view->Bounds())
                      .offset_by_copy(offset.x, offset.y);
    tree.nodes[parent].children.push_back(node.id);
    const std::size_t index = tree.nodes.size();
    tree.nodes.push_back(std::move(node));
    std::vector<accessibility::AccessibleItem> items;
    view->GetAccessibleItems(&items);
    // where each item's node is, for the items that lie in it
    std::vector<std::size_t> itemNodes;
    itemNodes.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); i++) {
      accessibility::AccessibleNode item;
      item.id = (token << 32) | (static_cast<std::uint64_t>(i) + 1);
      item.info = std::move(items[i].info);
      item.bounds = view->ConvertToWindow(items[i].frame)
                        .offset_by_copy(offset.x, offset.y);
      const std::int32_t in = items[i].parent;
      const std::size_t parentNode =
          in >= 0 && static_cast<std::size_t>(in) < i
              ? itemNodes[static_cast<std::size_t>(in)]
              : index;
      tree.nodes[parentNode].children.push_back(item.id);
      itemNodes.push_back(tree.nodes.size());
      tree.nodes.push_back(std::move(item));
    }
    addChildren(view, index, offset);
  };
  if (fRoot != nullptr) {
    addChildren(fRoot.get(), 0, {0, 0});
  }
  // open menus (not tooltips), where they are on the screen
  const gfx::Point origin = _SurfaceOrigin(nullptr);
  for (const std::unique_ptr<PopupSurface>& popup : fPopups) {
    // a menu in its frame (MenuFrame), not a tooltip
    bool menu = false;
    ForEachView(popup->root.get(), [&](BView* view) {
      menu = menu || dynamic_cast<const widgets::Menu*>(view) != nullptr;
    });
    if (!menu) {
      continue;
    }
    const gfx::Point at = _SurfaceOrigin(popup->root.get());
    visit(popup->root.get(), 0, {at.x - origin.x, at.y - origin.y});
  }

  for (const BView* view = fFocus; view != nullptr; view = view->Parent()) {
    const auto id =
        static_cast<std::uint64_t>(static_cast<const Handler*>(view)->token_);
    if (tree.find(id) != nullptr) {
      tree.focus = id;
      break;
    }
  }
  // an item of the focused view that has the focus itself (a table's
  // focus row)
  if (tree.focus != tree.nodes.front().id) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.id >> 32 == tree.focus &&
          node.info.states.has(accessibility::AccessibleState::focused)) {
        tree.focus = node.id;
        break;
      }
    }
  }
  // the last announcement: a node of its own, new for each one
  if (!fAnnouncement.empty()) {
    accessibility::AccessibleNode announcement;
    announcement.id = (tree.nodes.front().id << 32) | fAnnouncements;
    announcement.info.role = accessibility::AccessibleRole::label;
    announcement.info.name = fAnnouncement;
    announcement.info.live = fAnnouncementLive;
    announcement.bounds = {0, 0, 0, 0};
    tree.nodes.front().children.push_back(announcement.id);
    tree.nodes.push_back(std::move(announcement));
  }

  // while menus are tracked, the selected item of the innermost menu
  if (fMenuTracking != nullptr) {
    for (const accessibility::AccessibleNode& node : tree.nodes) {
      if (node.info.role == accessibility::AccessibleRole::menu_item &&
          node.info.states.has(accessibility::AccessibleState::selected)) {
        tree.focus = node.id;
      }
    }
  }
  // only the focus is focused, while the window is active
  for (accessibility::AccessibleNode& node : tree.nodes) {
    if (IsActive() && node.id == tree.focus && &node != &tree.nodes.front()) {
      node.info.states |= accessibility::AccessibleState::focused;
    } else {
      node.info.states.clear(accessibility::AccessibleState::focused);
    }
  }
  return tree;
}

BView* BWindow::_ViewWithToken(std::int32_t token) const {
  BView* found = nullptr;
  const auto match = [&](BView* view) {
    if (static_cast<const Handler*>(view)->token_ == token) {
      found = view;
    }
  };
  ForEachView(fRoot.get(), match);
  // and the views of open popups (menus)
  for (const std::unique_ptr<PopupSurface>& popup : fPopups) {
    ForEachView(popup->root.get(), match);
  }
  return found;
}

// accessible_action: an action of assistive technology for a view.
void BWindow::_AccessibleAction(Message* message) {
  const std::int64_t node = message->get_int64("node", 0);
  const auto action = static_cast<accessibility::AccessibleAction>(
      message->get_int32("action", 0));
  std::expected<void, Error> result;
  // a view's token, or its token times 2^32 plus one of its items' index + 1
  const auto id = static_cast<std::uint64_t>(node);
  const std::uint64_t token = id >> 32 != 0 ? id >> 32 : id;
  const auto item =
      static_cast<std::int64_t>(id >> 32 != 0 ? (id & 0xffffffffu) : 0) - 1;
  BView* view =
      node > 0 && token <= static_cast<std::uint64_t>(
                               std::numeric_limits<std::int32_t>::max())
          ? _ViewWithToken(static_cast<std::int32_t>(token))
          : nullptr;
  if (view == nullptr) {
    result = failure(ErrorCode::not_found, "no view is that node");
  } else if (item >= 0) {
    result = view->PerformAccessibleItemAction(static_cast<std::int32_t>(item),
                                               action, *message);
  } else {
    result = view->PerformAccessibleAction(action, *message);
  }
  // what changed reaches assistive technology at the next update, also
  // when nothing is drawn anew (a selection without the focus)
  _ScheduleUpdate();
  if (message->is_source_waiting()) {
    details::send_scripting_reply(*message, Message(msg_reply), result);
  }
}

std::vector<Messenger> BWindow::_Windows() {
  std::scoped_lock lock(sWindowsLock);
  return sWindows;
}

std::vector<detail::WindowEntry> detail::WindowEntries() {
  std::scoped_lock lock(sWindowsLock);
  std::vector<WindowEntry> entries;
  entries.reserve(sWindows.size());
  for (std::size_t i = 0; i < sWindows.size(); i++) {
    entries.push_back({sWindows[i], sWindowTitles[i], sWindowSerials[i]});
  }
  return entries;
}

std::uint64_t detail::NextWindowSerial() {
  std::scoped_lock lock(sWindowsLock);
  return sNextWindowSerial;
}

std::uint64_t WindowAccess::Serial(const BWindow& window) {
  return window.fSerial;
}

std::int32_t WindowAccess::PopupIndex(const BWindow& window,
                                      const Handler* handler) {
  for (std::size_t i = 0; i < window.fPopups.size(); i++) {
    if (window.fPopups[i].get() == handler) {
      return static_cast<std::int32_t>(i);
    }
  }
  return -1;
}

bool WindowAccess::MasksInput(const BWindow& window) {
  for (const BView* view = window.CurrentFocus(); view != nullptr;
       view = view->Parent()) {
    if (view->IsInputPrivate()) {
      return true;
    }
    if (const auto* text = dynamic_cast<const widgets::TextView*>(view);
        text != nullptr && text->is_typing_hidden()) {
      return true;
    }
  }
  return false;
}

void detail::PostToWindows(std::uint32_t what) {
  std::vector<Messenger> windows;
  {
    std::scoped_lock lock(sWindowsLock);
    windows = sWindows;
  }
  for (const Messenger& window : windows) {
    (void)window.send_message(what);
  }
}

void BWindow::_Resized(float width, float height, float scale) {
  const bool sized = width != fFrame.width() || height != fFrame.height();
  const bool scaled = scale != fScale;
  if (!sized && !scaled) {
    return;
  }
  fFrame = {fFrame.x0, fFrame.y0, fFrame.x0 + width, fFrame.y0 + height};
  _PublishPlace(false);
  fScale = scale > 0 ? scale : 1;
  fSurface.reset();
  if (sized) {
    fRoot->ResizeTo(width, height);
    FrameResized(width, height);
  }
  if (scaled) {
    ForEachView(fRoot.get(), [](BView* view) { view->Invalidate(); });
  }
  _AddDirty(Bounds());
}

// The window with NewGUI's frame: \a content inside it.
gfx::Rect BWindow::_PlatformFrame(gfx::Rect content) const {
  if (fDecorator == nullptr) {
    return content;
  }
  const gfx::Rect bounds = fDecorator->bounds();
  return {content.x0 + bounds.x0, content.y0 + bounds.y0,
          content.x0 + bounds.x1, content.y0 + bounds.y1};
}

// The content's left top corner in the window, (0, 0) without NewGUI's frame.
gfx::Point BWindow::_ContentOffset() const {
  if (fDecorator == nullptr) {
    return {0, 0};
  }
  const gfx::Rect bounds = fDecorator->bounds();
  return {-bounds.x0, -bounds.y0};
}

// A position of the window system (in the window) in the content's
// coordinates.
void BWindow::_ToContent(Message* message) const {
  if (fDecorator == nullptr || !message->has_point("where")) {
    return;
  }
  const gfx::Point offset = _ContentOffset();
  const gfx::Point where = message->get_point("where", {0, 0});
  (void)message->replace_point("where",
                               {where.x - offset.x, where.y - offset.y});
}

// The frame changed (its size, title, focus or a button): it is drawn
// anew, and the window system hears where the content lies.
void BWindow::_FrameChanged() {
  if (fDecorator == nullptr) {
    return;
  }
  fFrameDirty = true;
  fMainUpdateWanted = true;
  if (fPlatformWindow != nullptr) {
    platform::extension::WindowFrameLayout layout;
    layout.content_offset = _ContentOffset();
    layout.content_size = {fFrame.width(), fFrame.height()};
    const gfx::Point offset = layout.content_offset;
    const auto moved = [offset](const gfx::Rect& area) {
      return gfx::Rect{area.x0 + offset.x, area.y0 + offset.y,
                       area.x1 + offset.x, area.y1 + offset.y};
    };
    for (const gfx::Rect& area : fDecorator->footprint()) {
      layout.shape.push_back(moved(area));
    }
    // the mouse only on the frame and the content, not on a shadow
    // around them (18.16)
    layout.input = layout.shape;
    layout.input.push_back(moved({0, 0, fFrame.width(), fFrame.height()}));
    // for a window system that moves and resizes by itself (Wayland):
    // the buttons for the window, the corner resizes, the rest moves
    using Region = look::WindowDecorator::Region;
    for (const Region region :
         {Region::close_button, Region::zoom_button, Region::minimize_button}) {
      const gfx::Rect button = fDecorator->button_rect(region);
      if (button.x1 > button.x0 && button.y1 > button.y0) {
        layout.areas.push_back(
            {moved(button), platform::extension::WindowFrameHit::normal});
      }
    }
    if (const gfx::Rect corner = fDecorator->resize_rect();
        corner.x1 > corner.x0 && corner.y1 > corner.y0) {
      layout.areas.push_back(
          {moved(corner),
           platform::extension::WindowFrameHit::resize_bottom_right});
    }
    // NewGUI (18.9): the borders and corners that resize, before the
    // frame's parts that move
    if (fDecorator->is_resizable()) {
      for (const look::WindowDecorator::ResizeArea& area :
           fDecorator->resize_areas()) {
        if (const std::optional<platform::extension::WindowFrameHit> hit =
                ResizeHit(area.region)) {
          layout.areas.push_back({moved(area.rect), *hit});
        }
      }
    }
    for (const gfx::Rect& area : layout.shape) {
      layout.areas.push_back({area, platform::extension::WindowFrameHit::move});
    }
    fPlatformWindow->set_frame_layout(layout);
  }
  _ScheduleUpdate();
}

// \a content inside NewGUI's frame, as the window shows them.
gfx::DisplayListRef BWindow::_WithFrame(const gfx::DisplayListRef& content,
                                        const DrawEnvironment& environment) {
  const gfx::Rect outer =
      _PlatformFrame({0, 0, fFrame.width(), fFrame.height()});
  const gfx::Point offset = _ContentOffset();
  gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
  look::DrawContext context{canvas, environment.caps, environment.palette,
                            environment.text, environment.scale};
  canvas.save();
  canvas.translate(offset.x, offset.y);
  fDecorator->draw(context);
  canvas.restore();
  if (content != nullptr) {
    // the content leaves out what the frame covers (a document window's
    // resize knob), as Haiku's footprint does
    canvas.save();
    if (const gfx::Rect cutout = fDecorator->content_cutout();
        cutout.x1 > cutout.x0) {
      canvas.clip_out_rect({cutout.x0 + offset.x, cutout.y0 + offset.y,
                            cutout.x1 + offset.x, cutout.y1 + offset.y});
    }
    // NewGUI: cut to the frame's rounded corners (18.16)
    if (const gfx::RRect shape = fDecorator->content_shape();
        !shape.rect.is_empty()) {
      canvas.clip_rrect({{shape.rect.x0 + offset.x, shape.rect.y0 + offset.y,
                          shape.rect.x1 + offset.x, shape.rect.y1 + offset.y},
                         shape.radii});
    }
    canvas.draw_list(content, offset);
    canvas.restore();
  }
  return canvas.finish();
}

// The mouse on NewGUI's frame (Haiku's DefaultWindowBehaviour): true if the
// frame takes \a message, false if it is for the views.
bool BWindow::_FrameMouse(Message* message) {
  using Region = look::WindowDecorator::Region;
  using Action = FrameTracking::Action;
  // NGUI_TRACE_FRAME: the parts by name (WindowDecorator::Region)
  static constexpr const char* kRegions[] = {"none",
                                             "title bar",
                                             "close button",
                                             "zoom button",
                                             "minimize button",
                                             "left border",
                                             "right border",
                                             "top border",
                                             "bottom border",
                                             "left top corner",
                                             "left bottom corner",
                                             "right top corner",
                                             "right bottom corner"};
  if (!message->has_point("where")) {
    return false;
  }
  const gfx::Point where = message->get_point("where", {0, 0});
  const gfx::Point screen = {where.x + fFrame.x0, where.y + fFrame.y0};

  if (fFrameTracking != nullptr) {
    FrameTracking& tracking = *fFrameTracking;
    const float dx = screen.x - tracking.start.x;
    const float dy = screen.y - tracking.start.y;
    if (message->what == msg_mouse_moved) {
      switch (tracking.action) {
        case Action::Drag:
          MoveTo({tracking.frame.x0 + dx, tracking.frame.y0 + dy});
          break;
        case Action::Resize:
          ResizeTo(tracking.frame.width() + dx, tracking.frame.height() + dy);
          break;
        case Action::ResizeBorder: {
          // the borders nearest to where it was pressed
          const Region region = tracking.region;
          const bool left = region == Region::left_border ||
                            region == Region::left_top_corner ||
                            region == Region::left_bottom_corner;
          const bool right = region == Region::right_border ||
                             region == Region::right_top_corner ||
                             region == Region::right_bottom_corner;
          const bool top =
              region == Region::top_border || region == Region::title_bar ||
              region == Region::close_button || region == Region::zoom_button ||
              region == Region::minimize_button ||
              region == Region::left_top_corner ||
              region == Region::right_top_corner;
          const bool bottom = region == Region::bottom_border ||
                              region == Region::left_bottom_corner ||
                              region == Region::right_bottom_corner;
          float width = tracking.frame.width();
          float height = tracking.frame.height();
          if (left) {
            width -= dx;
          } else if (right) {
            width += dx;
          }
          if (top) {
            height -= dy;
          } else if (bottom) {
            height += dy;
          }
          width = std::clamp(width, fMinSize.w, fMaxSize.w);
          height = std::clamp(height, fMinSize.h, fMaxSize.h);
          const float x = left ? tracking.frame.x1 - width : tracking.frame.x0;
          const float y = top ? tracking.frame.y1 - height : tracking.frame.y0;
          if (x != fFrame.x0 || y != fFrame.y0) {
            MoveTo({x, y});
          }
          ResizeTo(width, height);
          break;
        }
        case Action::SlideTab:
          if (fDecorator->set_tab_location(tracking.tabOffset + dx)) {
            _FrameChanged();
          }
          break;
        case Action::Button: {
          const bool inside = fDecorator->region_at(where) == tracking.region;
          if (inside != fDecorator->is_pressed(tracking.region)) {
            fDecorator->set_pressed(tracking.region, inside);
            _FrameChanged();
          }
          break;
        }
      }
      return true;
    }
    if (message->what == msg_mouse_up) {
      if (message->get_int32("buttons", 0) != 0) {
        return true;
      }
      std::unique_ptr<FrameTracking> ended = std::move(fFrameTracking);
      details::frame_trace(std::format("release: content {} x {} at ({}, {})",
                                       fFrame.width(), fFrame.height(),
                                       fFrame.x0, fFrame.y0));
      if (ended->action == Action::Button &&
          fDecorator->is_pressed(ended->region)) {
        fDecorator->set_pressed(ended->region, false);
        _FrameChanged();
        if (ended->region == Region::close_button) {
          Message quit(msg_quit_requested);
          (void)quit.add_int64("when", Clock::get_default().now().count());
          (void)post_message(quit, this);
        } else if (ended->region == Region::zoom_button) {
          Zoom();
        } else if (ended->region == Region::minimize_button) {
          Minimize(true);
        }
      }
      return true;
    }
    return true;
  }

  if (message->what == msg_mouse_moved) {
    // NewGUI: the part of the frame under the mouse, for frames that
    // show their buttons then (macOS); the views hear the move as well
    const bool exited = message->get_bool("be:exited", false);
    const Region hover = exited ? Region::none : fDecorator->region_at(where);
    if (hover != fDecorator->hover()) {
      details::frame_trace(std::format("hover ({}, {}): {}", where.x, where.y,
                                       kRegions[static_cast<int>(hover)]));
      fDecorator->set_hover(hover);
      _FrameChanged();
    }
    // NewGUI (18.9): the resize cursor where the frame resizes, also where
    // the window system does not show its own (SDL under macOS); the
    // cursor of the views elsewhere (_UpdateCursor())
    std::optional<std::uint8_t> cursor;
    if (!exited && fDecorator->is_resizable()) {
      for (const look::WindowDecorator::ResizeArea& area :
           fDecorator->resize_areas()) {
        if (area.rect.contains(where)) {
          cursor = static_cast<std::uint8_t>(ResizeCursor(area.region));
          break;
        }
      }
      if (!cursor.has_value() && fDecorator->resize_rect().contains(where)) {
        cursor = static_cast<std::uint8_t>(
            ResizeCursor(Region::right_bottom_corner));
      }
    }
    fFrameCursor = cursor;
    return false;
  }
  if (message->what != msg_mouse_down) {
    return false;
  }
  const Region region = fDecorator->region_at(where);
  const auto buttons = message->get_int32("buttons", 1);

  // NewGUI (18.9): where the frame resizes by a border or corner with the
  // primary button, also beyond the parts region_at() names
  const look::WindowDecorator::ResizeArea* resizing = nullptr;
  std::vector<look::WindowDecorator::ResizeArea> resizeAreas;
  if ((buttons & 1) != 0 && fDecorator->is_resizable()) {
    resizeAreas = fDecorator->resize_areas();
    for (const look::WindowDecorator::ResizeArea& area : resizeAreas) {
      if (area.rect.contains(where)) {
        resizing = &area;
        break;
      }
    }
  }
  if (region == Region::none && resizing == nullptr) {
    // beside the tab, where the window is transparent
    details::frame_trace(
        std::format("press ({}, {}) buttons {}: no part of the frame", where.x,
                    where.y, buttons));
    return !Bounds().contains(where);
  }

  // DefaultWindowBehaviour::MouseDown(): the region's action
  const auto modifiers =
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0));
  Action action = Action::Drag;
  Region trackedRegion = region;
  if (resizing != nullptr) {
    action = Action::ResizeBorder;
    trackedRegion = resizing->region;
  } else if ((buttons & 1) != 0) {
    switch (region) {
      case Region::title_bar:
        // tab sliding in any case if either shift key is held down
        if ((modifiers & static_cast<std::uint32_t>(BModifier::Shift)) != 0) {
          action = Action::SlideTab;
        }
        break;
      case Region::close_button:
        if (fDecorator->is_closable()) {
          action = Action::Button;
        }
        break;
      case Region::zoom_button:
        if (fDecorator->is_zoomable()) {
          action = Action::Button;
        }
        break;
      case Region::minimize_button:
        if (fDecorator->is_minimizable()) {
          action = Action::Button;
        }
        break;
      case Region::right_bottom_corner:
        if (fDecorator->is_resizable()) {
          action = Action::Resize;
        }
        break;
      default:
        break;
    }
  } else if ((buttons & 2) != 0) {
    if (!fDecorator->is_resizable()) {
      return true;
    }
    action = Action::ResizeBorder;
  } else {
    return true;
  }

  // activate the window, except for resizing by the borders
  if (action != Action::ResizeBorder && !fActive) {
    Activate();
  }

  if (details::frame_trace_on()) {
    static constexpr const char* kActions[] = {"move", "resize at the corner",
                                               "resize at a border",
                                               "slide the tab", "button"};
    details::frame_trace(std::format(
        "press ({}, {}) buttons {}: {}, {}{}", where.x, where.y, buttons,
        kRegions[static_cast<int>(region)], kActions[static_cast<int>(action)],
        resizing != nullptr
            ? std::format(" (resize area: {})",
                          kRegions[static_cast<int>(trackedRegion)])
            : ""));
  }

  auto tracking = std::make_unique<FrameTracking>();
  tracking->action = action;
  tracking->region = trackedRegion;
  tracking->start = screen;
  tracking->frame = fFrame;
  tracking->tabOffset = fDecorator->tab_offset();
  if (action == Action::Button) {
    fDecorator->set_pressed(region, true);
    _FrameChanged();
  }
  fFrameTracking = std::move(tracking);
  return true;
}

void BWindow::_Update() {
  // A new cycle takes the look anew (L10).
  _TakeLook();
  // Layout first, while the update is still pending: views it moves add
  // their areas to this frame instead of asking for another one.
  if (!fRoot->IsLayoutValid()) {
    Layout(false);
  }
  // by index: the layout hooks may open or close popups
  for (std::size_t i = 0; i < fPopups.size(); i++) {
    BView* const root = fPopups[i]->root.get();
    if (!root->IsLayoutValid()) {
      root->Layout(false);
    }
  }
  fUpdatePending = false;
  // DisableUpdates() or a view transaction: the frame waits, with its
  // areas, for EnableUpdates() or EndViewTransaction()
  if (fUpdatesDisabled || fInViewTransaction) {
    fUpdateDeferred = true;
    return;
  }
  // The platform renders the frames itself (phase G, on the GPU): the
  // window hands over its list.
  const bool platformDraws =
      fPlatformWindow != nullptr && fPlatformWindow->draws_lists();
  // NewGUI: a frame of the content area only if it needs one (not when
  // only a popup changed).
  const bool drawMain = fMainUpdateWanted || fFrameCount == 0 ||
                        (!platformDraws && fSurface == nullptr);
  fMainUpdateWanted = false;
  if (fPlatformWindow != nullptr && IsHidden()) {
    return;
  }
  if (fBackend == nullptr) {
    auto backend = gfx::BackendRegistry::get_default().create_preferred({});
    if (!backend.has_value()) {
      return;
    }
    fBackend = std::move(*backend);
  }
  // the application's way of blending (specification 24.1)
  fBackend->set_blending(Application::blending());
  const text::TextSystem& text = text::TextSystem::get_default();
  const gfx::extension::Caps caps = fBackend->capabilities();

  if (drawMain && platformDraws) {
    const DrawEnvironment environment{caps, fPalette, text, fScale};
    fLastFrame = _WithTracking(fRoot->RecordTree(environment));
    fFrameCount++;
    if (fDecorator != nullptr) {
      // NewGUI's frame around the content, on a transparent window
      (void)fPlatformWindow->present_list(_WithFrame(fLastFrame, environment),
                                          gfx::Color{0, 0, 0, 0});
    } else {
      (void)fPlatformWindow->present_list(
          fLastFrame, fPalette.get(look::ColorRole::panel_background));
    }
    fDirty.clear();
    fFrameDirty = false;
  } else if (drawMain) {
    if (fSurface == nullptr) {
      gfx::extension::NativeWindow native;
      if (fPlatformWindow != nullptr) {
        native = fPlatformWindow->native();
      }
      // the whole window, with NewGUI's frame
      const gfx::Rect outer = _PlatformFrame(fFrame);
      native.size = {outer.width(), outer.height()};
      native.scale = fScale;
      fSurface = fBackend->create_window_surface(
          native, gfx::extension::SurfaceKind::cpu_raster);
      if (fSurface == nullptr) {
        return;
      }
      fFrameDirty = fDecorator != nullptr;
      // Not `fDirty = {Bounds()}`: GCC warns wrongly about the bounds
      // of the initializer list (-Warray-bounds) in optimized builds.
      fDirty.clear();
      fDirty.push_back(Bounds());
    }

    const DrawEnvironment environment{caps, fPalette, text, fScale};
    fLastFrame = _WithTracking(fRoot->RecordTree(environment));
    _AddFonts(text);
    fFrameCount++;
    // the surface's changed areas: with NewGUI's frame the content's
    // moved by its offset, all of it when the frame changed
    std::vector<gfx::Rect> areas;
    if (fDecorator != nullptr) {
      const gfx::Rect outer = _PlatformFrame(fFrame);
      const gfx::Point offset = _ContentOffset();
      if (fFrameDirty) {
        areas.push_back({0, 0, outer.width(), outer.height()});
      } else {
        for (const gfx::Rect& rect : fDirty) {
          areas.push_back({rect.x0 + offset.x, rect.y0 + offset.y,
                           rect.x1 + offset.x, rect.y1 + offset.y});
        }
      }
    } else {
      areas = fDirty;
    }
    // only those rastered anew, the surface keeps the rest (24.12)
    if (fDecorator != nullptr) {
      // NewGUI's frame around the content, on a transparent window
      fBackend->begin_partial_frame(*fSurface, gfx::Color{0, 0, 0, 0}, areas);
      fBackend->render(*_WithFrame(fLastFrame, environment), {0, 0});
    } else {
      fBackend->begin_partial_frame(
          *fSurface, fPalette.get(look::ColorRole::panel_background), areas);
      fBackend->render(*fLastFrame, {0, 0});
    }
    fBackend->end_frame(*fSurface);

    if (fPlatformWindow != nullptr) {
      Present(*fPlatformWindow, *fSurface, areas, fScale);
    }
    fDirty.clear();
    fFrameDirty = false;
  }

  // by index: the drawing hooks may open or close popups
  for (std::size_t i = 0; i < fPopups.size(); i++) {
    _UpdatePopup(*fPopups[i], caps, text);
  }
  _UpdateAccessibility();
  _UpdateSystemMenuBar();
}

// Passes the accessibility tree on to the platform when it changed, while
// assistive technology listens.
void BWindow::_UpdateAccessibility() {
  if (fPlatformWindow == nullptr ||
      !fPlatformWindow->is_accessibility_active()) {
    fAccessibleTree.reset();
    return;
  }
  accessibility::AccessibleTree tree = GetAccessibleTree();
  if (fAccessibleTree.has_value() && *fAccessibleTree == tree) {
    return;
  }
  if (fDecorator != nullptr) {
    // the platform's window has NewGUI's frame around the content
    accessibility::AccessibleTree inWindow = tree;
    const gfx::Point offset = _ContentOffset();
    for (accessibility::AccessibleNode& node : inWindow.nodes) {
      node.bounds = {node.bounds.x0 + offset.x, node.bounds.y0 + offset.y,
                     node.bounds.x1 + offset.x, node.bounds.y1 + offset.y};
    }
    fPlatformWindow->update_accessibility(inWindow);
  } else {
    fPlatformWindow->update_accessibility(tree);
  }
  fAccessibleTree = std::move(tree);
}

void BWindow::_UpdatePopup(PopupSurface& popup,
                           const gfx::extension::Caps& caps,
                           const text::TextSystem& text) {
  if (popup.dirty.empty() && popup.surface != nullptr) {
    return;
  }
  const gfx::Rect frame = popup.root->Frame();
  const gfx::Rect outer = popup.Outer(frame);
  if (popup.surface == nullptr) {
    gfx::extension::NativeWindow native;
    if (popup.platformWindow != nullptr) {
      native = popup.platformWindow->native();
    }
    native.size = {outer.width(), outer.height()};
    native.scale = popup.scale;
    popup.surface = fBackend->create_window_surface(
        native, gfx::extension::SurfaceKind::cpu_raster);
    if (popup.surface == nullptr) {
      return;
    }
    popup.dirty.clear();
    popup.dirty.push_back({0, 0, outer.width(), outer.height()});
  }

  const DrawEnvironment environment{caps, fPalette, text, popup.scale,
                                    popup.material};
  popup.lastFrame =
      PopupList(popup.root->RecordTree(environment),
                {frame.width(), frame.height()}, popup.cornerRadius);
  if (popup.HasShadow()) {
    // the look's shadow around the menu, the menu beside it (18.16)
    gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
    look::DrawContext context{canvas, caps, fPalette, text, popup.scale};
    context.materials = popup.material;
    Look().draw_menu_shadow(context, popup.Inner(frame));
    canvas.draw_list(popup.lastFrame, {popup.shadow.left, popup.shadow.top});
    popup.lastFrame = canvas.finish();
  }
  _AddFonts(text);
  // only the changed areas rastered anew (24.12); transparent beside a
  // menu's rounded corners and in its shadow (18.16)
  fBackend->begin_partial_frame(
      *popup.surface,
      popup.cornerRadius > 0 || popup.HasShadow() || popup.material
          ? gfx::Color{0, 0, 0, 0}
          : fPalette.get(look::ColorRole::menu_background),
      popup.dirty);
  fBackend->render(*popup.lastFrame, {0, 0});
  fBackend->end_frame(*popup.surface);

  if (popup.platformWindow != nullptr) {
    Present(*popup.platformWindow, *popup.surface, popup.dirty, popup.scale);
  }
  popup.dirty.clear();
}

// The backend draws the glyph runs of the text system, so it needs its
// fonts: all of them for a new text system, then those it has loaded
// since (fallbacks found while recording the frame).
void BWindow::_AddFonts(const text::TextSystem& text) {
  if (fFontsOf != &text) {
    fFontsOf = &text;
    fFontsAdded = 0;
  }
  const std::vector<text::FontFile> fonts = text.fonts();
  for (std::size_t i = fFontsAdded; i < fonts.size(); i++) {
    (void)fBackend->add_font(fonts[i].id, fonts[i].data, fonts[i].face_index);
  }
  fFontsAdded = fonts.size();
}

// #pragma mark - snapshots

namespace {

// \a pixels of a CPU surface as a B_RGBA32 bitmap (B, G, R, A, not
// premultiplied), rounded as the test kit's Image::from_cpu_pixels().
std::expected<gfx::Bitmap, Error> BitmapOf(
    const gfx::extension::CpuPixels& pixels) {
  gfx::Bitmap bitmap({0, 0, static_cast<float>(pixels.width),
                      static_cast<float>(pixels.height)},
                     gfx::ColorSpace::rgba32);
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::out_of_range, "the snapshot is too large");
  }
  const bool bgra = pixels.format == gfx::extension::PixelFormat::bgra8_premul;
  const std::span<std::uint8_t> bits = bitmap.bits();
  const auto bytesPerRow = static_cast<std::size_t>(bitmap.bytes_per_row());
  for (std::int32_t y = 0; y < pixels.height; y++) {
    const std::byte* row =
        pixels.bytes.data() + static_cast<std::size_t>(y) * pixels.stride;
    std::uint8_t* out = bits.data() + static_cast<std::size_t>(y) * bytesPerRow;
    for (std::int32_t x = 0; x < pixels.width; x++) {
      const std::byte* p = row + static_cast<std::size_t>(x) * 4;
      const int alpha = static_cast<int>(p[3]);
      const auto straight = [alpha](std::byte value) {
        if (alpha == 0) {
          return std::uint8_t{0};
        }
        const int unpremultiplied =
            (static_cast<int>(value) * 255 + alpha / 2) / alpha;
        return static_cast<std::uint8_t>(std::min(unpremultiplied, 255));
      };
      const std::byte red = bgra ? p[2] : p[0];
      const std::byte blue = bgra ? p[0] : p[2];
      std::uint8_t* q = out + static_cast<std::size_t>(x) * 4;
      q[0] = straight(blue);
      q[1] = straight(p[1]);
      q[2] = straight(red);
      q[3] = static_cast<std::uint8_t>(alpha);
    }
  }
  return bitmap;
}

// A future that is ready with \a value.
template <typename T>
std::future<std::expected<T, Error>> Ready(std::expected<T, Error> value) {
  std::promise<std::expected<T, Error>> promise;
  promise.set_value(std::move(value));
  return promise.get_future();
}

// The window whose loop runs on this thread if \a messenger targets it or
// one of its handlers, else nullptr. NewGUI: by the thread, not only while
// the window dispatches: its filters run on that thread before (finding 9
// of the defect analysis of 2026-12-06).
BWindow* OwnWindowOf(const Messenger& messenger) {
  auto* const window = dynamic_cast<BWindow*>(details::looper_of_this_thread());
  if (window == nullptr) {
    return nullptr;
  }
  for (std::int32_t i = 0; i < window->count_handlers(); i++) {
    if (Messenger(window->handler_at(i)) == messenger) {
      return window;
    }
  }
  return nullptr;
}

// \a work's result, run on the thread of the window \a window: at once on
// its own thread; on a thread that serves work while it waits (the main
// thread) at once as well, after a wait that serves it; else from a thread
// of its own that waits for the window.
template <typename T>
std::future<std::expected<T, Error>> OnWindowThread(
    const Messenger& window,
    std::function<std::expected<T, Error>(BWindow&)> work) {
  // NewGUI: waiting for the window's own thread would never end
  if (BWindow* own = OwnWindowOf(window)) {
    return Ready(work(*own));
  }
  const auto wait = [window, work = std::move(work)] {
    std::expected<T, Error> result =
        failure(ErrorCode::not_found, "the window is gone");
    auto ran = details::run_on_looper(
        window,
        [&](Looper& looper) {
          if (auto* target = dynamic_cast<BWindow*>(&looper)) {
            result = work(*target);
          }
        },
        Messenger::infinite_timeout);
    if (!ran.has_value()) {
      return std::expected<T, Error>(std::unexpected(ran.error()));
    }
    return result;
  };
  // NewGUI: the window may need the main thread for its work (a GPU
  // window reads its frame there); a future the main thread waited for
  // would not serve that, the wait for the reply does (finding 8 of the
  // defect analysis of 2026-12-06, ADR-002)
  if (details::WaitingWork::current() != nullptr) {
    return Ready(wait());
  }
  return std::async(std::launch::async, wait);
}

}  // namespace

std::future<std::expected<gfx::Bitmap, Error>> BWindow::Snapshot(
    const BSnapshotOptions& options) {
  if (std::this_thread::get_id() == thread()) {
    return Ready(_Snapshot(options, nullptr));
  }
  return Snapshot(Messenger(this), options);
}

std::future<std::expected<gfx::Bitmap, Error>> BWindow::Snapshot(
    const Messenger& window, const BSnapshotOptions& options) {
  return OnWindowThread<gfx::Bitmap>(window, [options](BWindow& target) {
    return target._Snapshot(options, nullptr);
  });
}

std::future<std::expected<gfx::Bitmap, Error>> BWindow::CaptureFrame() {
  if (std::this_thread::get_id() == thread()) {
    return Ready(_CaptureFrame());
  }
  return CaptureFrame(Messenger(this));
}

std::future<std::expected<gfx::Bitmap, Error>> BWindow::CaptureFrame(
    const Messenger& window) {
  return OnWindowThread<gfx::Bitmap>(
      window, [](BWindow& target) { return target._CaptureFrame(); });
}

std::future<std::expected<gfx::DisplayListRef, Error>> BWindow::Record(
    const BSnapshotOptions& options) {
  if (std::this_thread::get_id() == thread()) {
    return Ready(_RecordForExport(options, nullptr));
  }
  return Record(Messenger(this), options);
}

std::future<std::expected<gfx::DisplayListRef, Error>> BWindow::Record(
    const Messenger& window, const BSnapshotOptions& options) {
  return OnWindowThread<gfx::DisplayListRef>(
      window, [options](BWindow& target) {
        return target._RecordForExport(options, nullptr);
      });
}

// The window, or \a view and its children, recorded anew over the area of
// \a options with \a caps at \a scale, after pending layout and drawing
// (S1); on the panel background if \a background.
std::expected<gfx::DisplayListRef, Error> BWindow::_Record(
    const BSnapshotOptions& options, BView* view,
    const gfx::extension::Caps& caps, float scale, bool background) {
  UpdateIfNeeded();
  if (view != nullptr && !view->IsLayoutValid()) {
    view->Layout(false);
  }

  // a view in a group on the group's surface (18.11)
  const look::Palette palette = view != nullptr ? view->_Palette() : fPalette;
  const DrawEnvironment environment{caps, palette,
                                    text::TextSystem::get_default(), scale};
  BView* root = view != nullptr ? view : fRoot.get();
  const gfx::Rect bounds = view != nullptr ? view->Bounds() : Bounds();
  const gfx::Rect area = options.area.value_or(bounds);
  if (!area.is_finite() || !(area.width() > 0) || !(area.height() > 0)) {
    return failure(ErrorCode::invalid_argument, "an empty area");
  }

  // The window as its frames have it, then its popups at their places on
  // the screen, each on its menu background.
  gfx::Canvas canvas({area.x0, area.y0, area.x1, area.y1});
  if (background) {
    canvas.fill_rect(
        area,
        gfx::Paint{.color = palette.get(look::ColorRole::panel_background)});
  }
  canvas.draw_list(root->RecordTree(environment), {0, 0});
  if (view == nullptr && options.includePopups) {
    // by index: the drawing hooks may open or close popups; what the
    // list needs of the popup is taken before them
    for (std::size_t i = 0; i < fPopups.size(); i++) {
      const PopupSurface& popup = *fPopups[i];
      const gfx::Rect frame = popup.root->Frame();
      const gfx::Point at{frame.x0 - fFrame.x0, frame.y0 - fFrame.y0};
      const float radius = popup.cornerRadius;
      if (popup.HasShadow()) {
        look::DrawContext context{canvas, caps, palette,
                                  text::TextSystem::get_default(), scale};
        Look().draw_menu_shadow(
            context, {at.x, at.y, at.x + frame.width(), at.y + frame.height()});
      }
      canvas.fill_rrect(
          {{at.x, at.y, at.x + frame.width(), at.y + frame.height()},
           gfx::Radii::uniform(radius)},
          gfx::Paint{.color = fPalette.get(look::ColorRole::menu_background)});
      const gfx::DisplayListRef list = popup.root->RecordTree(environment);
      canvas.draw_list(PopupList(list, {frame.width(), frame.height()}, radius),
                       at);
    }
  }
  return canvas.finish();
}

// The window, or \a view and its children, recorded for an export
// (specification 19): with the capabilities of the options' backend.
std::expected<gfx::DisplayListRef, Error> BWindow::_RecordForExport(
    const BSnapshotOptions& options, BView* view) {
  gfx::extension::Caps caps;
  if (!options.backend.empty() || fBackend == nullptr) {
    auto made =
        options.backend.empty()
            ? gfx::BackendRegistry::get_default().create_preferred({})
            : gfx::BackendRegistry::get_default().create(options.backend);
    if (!made.has_value()) {
      return std::unexpected(made.error());
    }
    caps = (*made)->capabilities();
  } else {
    caps = fBackend->capabilities();
  }
  return _Record(options, view, caps,
                 options.scale > 0 ? options.scale : fScale, true);
}

// \a view and its children recorded for a print job: drawn anew while
// BView::IsPrinting() is true, and anew for the screen afterwards.
std::expected<gfx::DisplayListRef, Error> BWindow::_RecordForPrint(
    const BSnapshotOptions& options, BView* view) {
  BView* root = view != nullptr ? view : fRoot.get();
  ForEachView(root, [](BView* each) { each->Invalidate(); });
  fPrinting = true;
  auto recorded = _RecordForExport(options, view);
  fPrinting = false;
  ForEachView(root, [](BView* each) { each->Invalidate(); });
  return recorded;
}

// The window, or \a view and its children, rendered anew into an
// offscreen CPU surface (specification 19.1, level a).
std::expected<gfx::Bitmap, Error> BWindow::_Snapshot(
    const BSnapshotOptions& options, BView* view) {
  std::unique_ptr<gfx::extension::Backend> own;
  gfx::extension::Backend* backend = fBackend.get();
  if (!options.backend.empty() || backend == nullptr) {
    auto made =
        options.backend.empty()
            ? gfx::BackendRegistry::get_default().create_preferred({})
            : gfx::BackendRegistry::get_default().create(options.backend);
    if (!made.has_value()) {
      return std::unexpected(made.error());
    }
    own = std::move(*made);
    backend = own.get();
  }
  const text::TextSystem& text = text::TextSystem::get_default();
  if (own != nullptr) {
    for (const text::FontFile& font : text.fonts()) {
      (void)own->add_font(font.id, font.data, font.face_index);
    }
  }
  backend->set_blending(Application::blending());

  const float scale = options.scale > 0 ? options.scale : fScale;
  const auto recorded =
      _Record(options, view, backend->capabilities(), scale, false);
  if (!recorded.has_value()) {
    return std::unexpected(recorded.error());
  }
  const gfx::DisplayListRef& list = *recorded;
  const gfx::Rect area = list->bounds();
  // fonts the recording loaded (fallbacks) for the window's backend too
  if (own == nullptr) {
    _AddFonts(text);
  } else {
    const std::vector<text::FontFile> fonts = text.fonts();
    for (const text::FontFile& font : fonts) {
      (void)own->add_font(font.id, font.data, font.face_index);
    }
  }

  const gfx::Size device{std::ceil(area.width() * scale),
                         std::ceil(area.height() * scale)};
  const gfx::extension::SurfaceRef surface =
      backend->create_offscreen_surface(device, scale);
  if (surface == nullptr) {
    return failure(ErrorCode::not_supported,
                   "the backend has no offscreen surfaces");
  }
  backend->begin_frame(*surface,
                       fPalette.get(look::ColorRole::panel_background));
  backend->render(*list, {-area.x0, -area.y0});
  backend->end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported, "the backend gives no CPU pixels");
  }
  return BitmapOf(*pixels);
}

// The frame shown last (specification 19.1, level b).
std::expected<gfx::Bitmap, Error> BWindow::_CaptureFrame() {
  if (fFrameCount == 0) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  // a frame the platform rendered (phase G): what it shows
  if (fPlatformWindow != nullptr && fPlatformWindow->draws_lists()) {
    const auto shown = fPlatformWindow->read_shown_frame();
    if (!shown.has_value()) {
      return std::unexpected(shown.error());
    }
    return BitmapOf(gfx::extension::CpuPixels{
        shown->width, shown->height, static_cast<std::size_t>(shown->width) * 4,
        gfx::extension::PixelFormat::rgba8_premul, shown->rgba});
  }
  if (fSurface == nullptr) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  const std::optional<gfx::extension::CpuPixels> pixels = fSurface->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported,
                   "the window's surface has no CPU pixels");
  }
  return BitmapOf(*pixels);
}

// #pragma mark - menus

BWindow* BWindow::_DispatchingWindow() { return sDispatchingWindow; }

void BWindow::_DisposeLater(std::unique_ptr<BView> view) {
  fDisposals.push_back(std::move(view));
}

void BWindow::_SetTextInputArea(gfx::Rect rect, std::int32_t cursor) {
  if (fPlatformWindow != nullptr) {
    // in the window, with NewGUI's frame around the content
    const gfx::Point offset = _ContentOffset();
    fPlatformWindow->set_text_input_area(
        {rect.x0 + offset.x, rect.y0 + offset.y, rect.x1 + offset.x,
         rect.y1 + offset.y},
        cursor);
  }
}

void BWindow::_ClearComposition() {
  if (fPlatformWindow != nullptr) {
    fPlatformWindow->clear_composition();
  }
}

// #pragma mark - shortcuts

void BWindow::AddShortcut(std::uint32_t key, BModifierFlags modifiers,
                          std::unique_ptr<Message> message) {
  AddShortcut(key, modifiers, std::move(message), this);
}

void BWindow::AddShortcut(std::uint32_t key, BModifierFlags modifiers,
                          std::unique_ptr<Message> message, Handler* target) {
  if (message == nullptr) {
    return;
  }

  auto shortcut = std::make_unique<Shortcut>();
  shortcut->fKey = Shortcut::PrepareKey(key);
  shortcut->fModifiers = Shortcut::PrepareModifiers(modifiers);
  shortcut->fMessage = std::move(message);
  shortcut->fTarget = target;

  // removes the shortcut if it already exists!
  RemoveShortcut(shortcut->fKey,
                 shortcut->fModifiers.has(BModifier::Command)
                     ? shortcut->fModifiers
                     : shortcut->fModifiers | BModifier::NoCommand);
  fShortcuts.push_back(std::move(shortcut));
}

void BWindow::RemoveShortcut(std::uint32_t key, BModifierFlags modifiers) {
  Shortcut* shortcut = _FindShortcut(key, modifiers);
  if (shortcut != nullptr) {
    std::erase_if(fShortcuts,
                  [shortcut](const std::unique_ptr<Shortcut>& entry) {
                    return entry.get() == shortcut;
                  });
  } else if (Shortcut::PrepareKey(key) == 'Q' &&
             Shortcut::PrepareModifiers(modifiers) ==
                 BModifierFlags(BModifier::Command)) {
    fNoQuitShortcut = true;  // the quit shortcut is a fake shortcut
  }
}

bool BWindow::HasShortcut(std::uint32_t key, BModifierFlags modifiers) const {
  return _FindShortcut(key, modifiers) != nullptr;
}

void BWindow::SetKeyMenuBar(widgets::MenuBar* bar) { fKeyMenuBar = bar; }

widgets::MenuBar* BWindow::KeyMenuBar() const { return fKeyMenuBar; }

namespace {

// The items of \a menu for the system's menu bar (module P3); the id of an
// entry is its item's address, checked against the menus when chosen.
std::vector<platform::extension::SystemMenuItem> SystemItemsOf(
    const widgets::Menu& menu) {
  std::vector<platform::extension::SystemMenuItem> items;
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    const widgets::MenuItem* item = menu.item_at(index);
    platform::extension::SystemMenuItem entry;
    entry.id = reinterpret_cast<std::uintptr_t>(item);
    if (dynamic_cast<const widgets::SeparatorItem*>(item) != nullptr) {
      entry.separator = true;
      items.push_back(std::move(entry));
      continue;
    }
    entry.label = item->label();
    entry.enabled = item->is_enabled();
    entry.marked = item->is_marked();
    entry.shortcut = item->shortcut(&entry.modifiers);
    if (const widgets::Menu* submenu = item->submenu()) {
      entry.items = SystemItemsOf(*submenu);
    }
    items.push_back(std::move(entry));
  }
  return items;
}

// The item of \a menu or its submenus with the address \a id.
widgets::MenuItem* FindSystemItem(const widgets::Menu& menu, std::uint64_t id) {
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    widgets::MenuItem* item = menu.item_at(index);
    if (reinterpret_cast<std::uintptr_t>(item) == id) {
      return item;
    }
    if (const widgets::Menu* submenu = item->submenu()) {
      if (widgets::MenuItem* found = FindSystemItem(*submenu, id)) {
        return found;
      }
    }
  }
  return nullptr;
}

}  // namespace

// Passes the key menu bar on to the system's menu bar when it changed, and
// hides it in the window (module P3).
void BWindow::_UpdateSystemMenuBar() {
  if (fPlatformWindow == nullptr || !fPlatformWindow->has_system_menu_bar()) {
    return;
  }
  std::vector<platform::extension::SystemMenuItem> menus;
  if (fKeyMenuBar != nullptr && fKeyMenuBar->uses_system_menu_bar()) {
    if (!fKeyMenuBar->hidden_for_system_menu_bar_) {
      fKeyMenuBar->hidden_for_system_menu_bar_ = true;
      fKeyMenuBar->Hide();
    }
    menus = SystemItemsOf(*fKeyMenuBar);
  }
  if (menus == fSystemMenus) {
    return;
  }
  fSystemMenus = menus;
  fPlatformWindow->set_system_menu_bar(std::move(menus));
}

widgets::MenuItem* BWindow::_SystemMenuItem(std::uint64_t id) const {
  if (id == 0 || fKeyMenuBar == nullptr ||
      !fKeyMenuBar->uses_system_menu_bar()) {
    return nullptr;
  }
  return FindSystemItem(*fKeyMenuBar, id);
}

void BWindow::_AddShortcut(std::uint32_t* key, BModifierFlags* modifiers,
                           widgets::MenuItem* item) {
  auto shortcut = std::make_unique<Shortcut>();
  shortcut->fKey = Shortcut::PrepareKey(*key);
  shortcut->fModifiers = Shortcut::PrepareModifiers(*modifiers);
  shortcut->fMenuItem = item;

  // removes the shortcut if it already exists!
  RemoveShortcut(shortcut->fKey,
                 shortcut->fModifiers.has(BModifier::Command)
                     ? shortcut->fModifiers
                     : shortcut->fModifiers | BModifier::NoCommand);

  // pass the prepared key and modifiers back to caller (Haiku's
  // Shortcut::Modifiers(): with B_NO_COMMAND_KEY if without Command)
  *key = shortcut->fKey;
  *modifiers = shortcut->fModifiers.has(BModifier::Command)
                   ? shortcut->fModifiers
                   : shortcut->fModifiers | BModifier::NoCommand;
  fShortcuts.push_back(std::move(shortcut));
}

BWindow::Shortcut* BWindow::_FindShortcut(std::uint32_t key,
                                          BModifierFlags modifiers) const {
  key = Shortcut::PrepareKey(key);
  const BModifierFlags prepared = Shortcut::PrepareModifiers(modifiers);
  for (const std::unique_ptr<Shortcut>& shortcut : fShortcuts) {
    if (shortcut->fKey == key && shortcut->fModifiers == prepared) {
      return shortcut.get();
    }
  }
  return nullptr;
}

bool BWindow::_HandleKeyDown(Message* event) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
  // the menu bar key, Command+Q and the shortcuts.
  const std::string_view bytes = event->get_string("bytes", "");
  if (bytes.empty()) {
    return false;
  }

  const std::uint32_t key =
      Shortcut::PrepareKey(static_cast<unsigned char>(bytes[0]));
  const auto modifiers = BModifierFlags::from_raw(
      static_cast<std::uint32_t>(event->get_int32("modifiers", 0)));

  // handle MenuBar key
  if (key == static_cast<std::uint32_t>(keys::kEscape) &&
      modifiers.has(BModifier::Command) && fKeyMenuBar != nullptr) {
    fKeyMenuBar->start_menu_bar(0, true, false, nullptr);
    return true;
  }

  // Special handling for Command+q
  if (modifiers.has(BModifier::Command)) {
    // Command+q has been pressed, so, we will quit
    // the shortcut mechanism doesn't allow handlers outside the window
    if (!fNoQuitShortcut && key == 'Q') {
      Message message(msg_quit_requested);
      (void)message.add_bool("shortcut", true);
      (void)app_messenger().send_message(message);
      return true;
    }
  }

  // Handle shortcuts
  {
    // Pretend that the user opened a menu, to give the subclass a
    // chance to update its menus. This may install new shortcuts,
    // which is why we have to call it here, before trying to find
    // a shortcut for the given key.
    // Only do this if Command key is down, it's too expensive to
    // do this on every key press.
    if (modifiers.has(BModifier::Command)) {
      MenusBeginning();
    }

    Shortcut* shortcut =
        _FindShortcut(key, modifiers.has(BModifier::Command)
                               ? modifiers
                               : modifiers | BModifier::NoCommand);
    if (shortcut != nullptr) {
      if (shortcut->fMenuItem != nullptr) {
        widgets::Menu* menu = shortcut->fMenuItem->menu();
        if (menu != nullptr && shortcut->fMenuItem->is_enabled()) {
          (void)shortcut->fMenuItem->invoke();
        } else {
          // Process disabled shortcuts as if they did not exist.
          // (This lets B_NO_COMMAND_KEY shortcuts fall back to
          // regular key events.)
          shortcut = nullptr;
        }
      } else {
        Handler* target = shortcut->fTarget;
        if (target == nullptr) {
          target = CurrentFocus();
        }
        Message message(*shortcut->fMessage);
        const auto now = Clock::get_default().now().count();
        if (message.has_int64("when")) {
          (void)message.replace_int64("when", now);
        } else {
          (void)message.add_int64("when", now);
        }
        if (message.has_bool("shortcut")) {
          (void)message.replace_bool("shortcut", true);
        } else {
          (void)message.add_bool("shortcut", true);
        }
        (void)post_message(message, target != nullptr ? target : this);
      }
    }

    if (modifiers.has(BModifier::Command)) {
      MenusEnded();
    }

    if (shortcut != nullptr) {
      return true;
    }
  }

  // we always eat the event if the command key was pressed
  return modifiers.has(BModifier::Command);
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
// sWindowPropInfo with the properties NewGUI's windows have; the indices
// are those of message_received().
const std::vector<PropertyInfoEntry> kWindowProperties = {
    {"Active",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Whether it is the active window.",
     0,
     {TypeCode::boolean}},
    {"Frame",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Its content area on the screen.",
     0,
     {TypeCode::rect}},
    {"Hidden",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Whether it is hidden.",
     0,
     {TypeCode::boolean}},
    {"Title",
     {msg_get_property, msg_set_property},
     {direct_specifier},
     "Its title.",
     0,
     {TypeCode::string}},
    {"View",
     {msg_count_properties},
     {direct_specifier},
     "How many top views it has.",
     0,
     {TypeCode::int32}},
    {"View",
     {},
     {},
     "A view by index or name; leads on to its properties.",
     0,
     {}},
};

}  // namespace

void BWindow::message_received(Message* message) {
  const auto specifier = message->has_specifiers()
                             ? message->get_current_specifier()
                             : std::expected<Specifier, Error>(std::unexpected(
                                   Error{ErrorCode::bad_script_syntax, ""}));
  if (!specifier.has_value()) {
    Looper::message_received(message);
    return;
  }
  const bool get = message->what == msg_get_property;
  const bool set = message->what == msg_set_property;
  Message reply(msg_reply);
  std::expected<void, Error> result;
  switch (PropertyInfo(kWindowProperties)
              .find_match(*message, specifier->index, specifier->form,
                          specifier->property)) {
    case 0:
      if (get) {
        result = reply.add_bool("result", IsActive());
      } else if (set) {
        const auto active = message->find_bool("data");
        if (active.has_value()) {
          Activate(*active);
        }
        result = active.has_value() ? std::expected<void, Error>()
                                    : std::unexpected(active.error());
      }
      break;
    case 1:
      if (get) {
        result = reply.add_rect("result", Frame());
      } else if (set) {
        const auto frame = message->find_rect("data");
        if (frame.has_value()) {
          MoveTo({frame->x0, frame->y0});
          ResizeTo(frame->width(), frame->height());
        }
        result = frame.has_value() ? std::expected<void, Error>()
                                   : std::unexpected(frame.error());
      }
      break;
    case 2:
      if (get) {
        result = reply.add_bool("result", IsHidden());
      } else if (set) {
        const auto hide = message->find_bool("data");
        if (hide.has_value()) {
          if (*hide && !IsHidden()) {
            Hide();
          } else if (!*hide && IsHidden()) {
            Show();
          }
        }
        result = hide.has_value() ? std::expected<void, Error>()
                                  : std::unexpected(hide.error());
      }
      break;
    case 3:
      if (get) {
        result = reply.add_string("result", Title());
      } else if (set) {
        const auto title = message->find_string("data");
        if (title.has_value()) {
          SetTitle(*title);
        }
        result = title.has_value() ? std::expected<void, Error>()
                                   : std::unexpected(title.error());
      }
      break;
    default:
      Looper::message_received(message);
      return;
  }
  details::send_scripting_reply(*message, std::move(reply), result);
}

Handler* BWindow::resolve_specifier(Message* message, std::int32_t index,
                                    const Message& specifier,
                                    std::uint32_t form,
                                    std::string_view property) {
  if (PropertyInfo(kWindowProperties)
          .find_match(*message, index, form, property) >= 0) {
    // the root view resolves the same specifier among its children
    if (property == "View") {
      return fRoot.get();
    }
    return this;
  }
  return Looper::resolve_specifier(message, index, specifier, form, property);
}

std::expected<void, Error> BWindow::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-window"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(kWindowProperties).to_message());
      !added) {
    return added;
  }
  return Looper::get_supported_suites(data);
}

}  // namespace ngui
