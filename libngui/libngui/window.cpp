// SPDX-FileCopyrightText: 2001-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Adrian Oanca <adioanca@cotty.iren.ro>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Window.cpp (commit
// b1d497bb69), in parts, which the comments below name.

#include <libngui/window.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/private/window_menus.hpp>
#include <libngui/sound/private/user_input.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/window/private/look_frame.hpp>
#include <libngui/window/private/window_drag.hpp>
#include <libngui/window/private/window_frame_mouse.hpp>
#include <libngui/window/private/window_internal.hpp>
#include <libngui/window/private/window_popups.hpp>
#include <libngui/window/private/window_shortcuts.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// Draw a frame: the window posts it to itself once per batch of changes
// (Haiku's _UPDATE_).
constexpr std::uint32_t msg_update = four_char_code("_UPD");

// Asks a window to activate itself (from a window a modal one blocks).
constexpr std::uint32_t msg_activate_request = four_char_code("_ACQ");
// Mouse and keyboard input, which a modal window takes from the others.
bool is_input(std::uint32_t what) {
  return what == msg_mouse_down || what == msg_mouse_up ||
         what == msg_mouse_moved || what == msg_mouse_wheel_changed ||
         what == msg_key_down || what == msg_key_up ||
         what == msg_input_method_event;
}

}  // namespace

namespace {

// The window whose message this thread dispatches: set only while
// Window::dispatch_message() runs, so nullptr in its message filters and
// between messages. The window of this thread, filters included, is
// details::looper_of_this_thread().
Window*& window_dispatching_now() {
  thread_local Window* value = nullptr;
  return value;
}

}  // namespace

Window::Window(gfx::Rect frame, std::string_view title, WindowLook look,
               WindowFlags flags)
    : Looper(title),
      title_(title),
      flags_(flags),
      frame_(frame),
      window_look_(look),
      popups_(std::make_unique<details::PopupSurfaces>()),
      shortcuts_(std::make_unique<details::ShortcutTable>()),
      drag_(std::make_unique<details::WindowDrag>(*this)),
      look_frame_(std::make_unique<details::LookFrame>()) {
  {
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    serial_ = registry.next_serial++;
    registry.windows.push_back({.messenger = Messenger(this),
                                .title = title_,
                                .serial = serial_,
                                .frame = frame});
  }
  look_ = look::LookRegistry::default_look();
  palette_ = look::Palette::current();
  root_ = std::make_unique<View>(bounds(), "root", follow_all, ViewFlags());
  root_->set_view_color(look::ColorRole::panel_background);
  root_->attach(this);

  const details::PlatformUse use;
  if (platform::extension::Platform* platform = use.get()) {
    // NewGUI draws the frame where it is asked to and can (the look has
    // a decorator, the window may be transparent)
    if (Application::window_frames() == WindowFrames::look &&
        look != WindowLook::no_border && platform->has_transparent_windows()) {
      const std::shared_ptr<const look::ControlLook> frame_look =
          this->frame_look();
      if (std::unique_ptr<look::WindowDecorator> made =
              make_decorator(*frame_look)) {
        look_frame_->set(frame_look, std::move(made));
        look_frame_->set_changeable();
      }
    }
    platform::extension::WindowSpec spec;
    spec.title = title_;
    spec.frame = look_frame_->outer(frame);
    spec.decorated =
        look != WindowLook::no_border && look_frame_->decorator() == nullptr;
    spec.utility = look == WindowLook::floating;
    spec.transparent = look_frame_->decorator() != nullptr;
    spec.resizable = !flags.has(WindowFlag::not_resizable);
    spec.target = Messenger(this);
    auto window = platform->create_platform_window(spec);
    if (window.has_value()) {
      platform_window_ = std::move(*window);
      scale_ = details::usable_scale(platform_window_->scale());
      details::WindowRegistry& registry = details::window_registry();
      const std::scoped_lock lock(registry.lock);
      if (details::WindowRecord* own = registry.find(Messenger(this))) {
        own->platform_window = platform_window_.get();
      }
    } else {
      details::report_no_platform_window(title_, "", window.error());
      init_result_ = std::unexpected(window.error());
    }
    if (look_frame_->decorator() != nullptr) {
      frame_changed();
    }
  }
  add_dirty(bounds());

  // Haiku's shortcuts of every window (Command+Q is handled directly, its
  // message goes to the application). NewGUI: not the ones of window
  // management (minimize, zoom, hide, front, back).
  if (!flags_.has(WindowFlag::not_closable)) {
    add_shortcut('W', Modifier::command,
                 std::make_unique<Message>(msg_quit_requested));
  }
  add_shortcut('X', Modifier::command, std::make_unique<Message>(msg_cut),
               nullptr);
  add_shortcut('C', Modifier::command, std::make_unique<Message>(msg_copy),
               nullptr);
  add_shortcut('V', Modifier::command, std::make_unique<Message>(msg_paste),
               nullptr);
  add_shortcut('A', Modifier::command,
               std::make_unique<Message>(msg_select_all), nullptr);
}

Window::Window(gfx::Rect frame, std::string_view title, WindowLook look,
               WindowFeel feel, WindowFlags flags)
    : Window(frame, title, look, flags) {
  feel_ = feel;
  apply_feel();
}

std::expected<void, Error> Window::init_check() const { return init_result_; }

Window::~Window() {
  {
    // Invariant: the record goes under the registry's lock, before the
    // platform window is destroyed below. Another window's send_behind()
    // reads WindowRecord::platform_window and calls into it while it holds
    // that lock (ADR-073), so this order must stay.
    const Messenger self(this);
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    std::erase_if(registry.windows,
                  [&self](const details::WindowRecord& record) {
                    return record.messenger == self;
                  });
    std::erase_if(registry.modal, [this](const details::ModalWindow& modal) {
      return modal.window == this;
    });
  }
  // another window may be in front now
  tell_floating_subsets();
  // done already when the window quit on its thread. One that never ran closes
  // here what open_popup() opened. It has no open menu, whose callbacks would
  // find the subclass gone: menus open only while the window dispatches a
  // message.
  close_popups();
  root_->detach();
  root_.reset();
  disposals_.clear();
  surface_.reset();
  platform_window_.reset();
  if (flags_.has(WindowFlag::quit_on_window_close)) {
    (void)app_messenger().send_message(msg_quit_requested);
  }
}

void Window::quit() {
  // The same check as Looper::quit(), which ignores the call from another
  // thread without telling (ADR-138): the popups, the menus and a drag belong
  // to the window's thread as well.
  assert(on_looper_thread() &&
         "Window::quit() from another thread; send msg_quit_requested");
  if (!on_looper_thread()) {
    return;
  }
  Looper::quit();
  close_popups();
}

// Ends the menus, the tooltip and a drag and closes the popups. Before the
// window quits, while it is whole: the menus' done callbacks and
// menus_ended() may use the subclass (NewGUI; Haiku closes the menu windows
// with their own loopers).
void Window::close_popups() {
  // Open menus give their popups back before the popups close; so does
  // the tooltip. Also a menu that a done callback opened meanwhile: its
  // popup must not destroy it while it is open.
  while (menu_tracking_ != nullptr) {
    menu_tracking_->cancel_tracking();
  }
  // NewGUI: retired, not destroyed. The tip's detached_from_window() may
  // show a tip again; in a new popup of the closing window its surface
  // would be closed below with the tip's view in it, which the tip would
  // go on pointing at.
  if (tool_tip_ != nullptr) {
    tool_tip_->retire();
  }
  idle_runner_.reset();
  // a drag from here ends; its image is one of the popups
  drag_->end();
  while (!popups_->list().empty()) {
    (void)close_popup_surface(popups_->list().back()->root.get());
  }
}

// Ends the menus, the tooltip and a drag from here, for a window that leaves
// the screen: whether the window system reports it as inactive then, and when,
// differs. Each once: a menu that a done callback opens meanwhile is the
// program's own.
void Window::end_interactions() {
  if (menu_tracking_ != nullptr) {
    menu_tracking_->cancel_tracking();
  }
  if (tool_tip_ != nullptr) {
    tool_tip_->close();
  }
  drag_->end();
}

std::expected<void, Error> Window::use_backend(
    std::unique_ptr<gfx::extension::Backend> backend) {
  if (backend == nullptr) {
    return failure(ErrorCode::invalid_argument, "no backend");
  }
  if (frame_count_ > 0) {
    return failure(ErrorCode::invalid_argument, "the window has drawn already");
  }
  surface_.reset();
  backend_ = std::move(backend);
  fonts_of_ = nullptr;
  return {};
}

View* Window::add_child(std::unique_ptr<View> child, View* before) {
  return root_->add_child(std::move(child), before);
}

std::unique_ptr<View> Window::remove_child(View* child) {
  return root_->remove_child(child);
}

std::int32_t Window::count_children() const { return root_->count_children(); }

View* Window::child_at(std::int32_t index) { return root_->child_at(index); }

const View* Window::child_at(std::int32_t index) const {
  return root_view()->child_at(index);
}

View* Window::find_view(std::string_view name) {
  return root_->find_view(name);
}

const View* Window::find_view(std::string_view name) const {
  return root_view()->find_view(name);
}

View* Window::find_view(gfx::Point where) {
  return details::view_at(root_.get(), where);
}

const View* Window::find_view(gfx::Point where) const {
  return details::view_at(root_view(), where);
}

View* Window::current_focus() { return focus_; }

const View* Window::current_focus() const { return focus_; }

View* Window::root_view() { return root_.get(); }

const View* Window::root_view() const { return root_.get(); }

const look::ControlLook& Window::look() const { return *look_; }

widgets::Button* Window::default_button() { return default_button_; }

const widgets::Button* Window::default_button() const {
  return default_button_;
}

void Window::set_default_button(widgets::Button* button) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  // NewGUI: a button of no window or of another one is a programming error,
  // asserted and ignored (ADR-138). The window forgets its default button
  // when that leaves it; a button that never was in it would stay, also
  // once it is destroyed.
  assert((button == nullptr || button->window() == this) &&
         "Window::set_default_button() with a button that is not in this "
         "window");
  if (button != nullptr && button->window() != this) {
    return;
  }
  if (default_button_ == button) {
    return;
  }

  if (default_button_ != nullptr) {
    // tell old button it's no longer the default one
    widgets::Button* old_default = default_button_;
    old_default->make_default(false);
    old_default->invalidate();
  }

  default_button_ = button;

  if (button != nullptr) {
    // notify new default button
    default_button_->make_default(true);
    default_button_->invalidate();
  }
}

gfx::DisplayListRef Window::display_list() const { return last_frame_; }

std::uint64_t Window::frame_count() const { return frame_count_; }

void Window::update_if_needed() {
  if (update_pending_) {
    update();
  }
}

void Window::disable_updates() { updates_disabled_ = true; }

void Window::enable_updates() {
  if (!updates_disabled_) {
    return;
  }
  updates_disabled_ = false;
  if (!in_view_transaction_ && std::exchange(update_deferred_, false)) {
    schedule_update();
  }
}

void Window::set_pulse_rate(Clock::Time rate) {
  // Haiku's: a negative rate is refused; NewGUI: a programming error,
  // asserted (API consistency analysis 2026-12-16T15-02-14, finding 61)
  assert(rate >= Clock::Time::zero() && "Window::set_pulse_rate(): negative");
  if (rate < Clock::Time::zero()) {
    return;
  }
  pulse_rate_ = rate;
  if (rate == Clock::Time::zero()) {
    pulse_runner_.reset();
    return;
  }
  if (pulse_runner_ != nullptr) {
    (void)pulse_runner_->set_interval(rate);
    return;
  }
  if (pulse(nullptr)) {
    pulse_runner_ = std::make_unique<MessageRunner>(Messenger(this),
                                                    Message(msg_pulse), rate);
  }
}

Clock::Time Window::pulse_rate() const { return pulse_rate_; }

void Window::need_pulse() {
  // a view with ViewFlag::pulse_needed came (Haiku's BView::_Attach())
  if (pulse_runner_ == nullptr && pulse_rate_ > Clock::Time::zero()) {
    pulse_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_pulse), pulse_rate_);
  }
}

bool Window::pulse(View* view) {
  // Haiku's BView::_Pulse() for \a view and its children, or with nullptr
  // only whether a view needs it; true if one has ViewFlag::pulse_needed.
  std::vector<View*> pulsing = views_below(view);
  std::erase_if(pulsing, [](const View* node) {
    return !node->flags().has(ViewFlag::pulse_needed);
  });
  const bool needed = !pulsing.empty();
  if (view == nullptr) {
    return needed;
  }
  // NewGUI: a pulse() may take views out of the window and destroy them,
  // the pulsing one too (a display that ran out): each one still in the
  // window when its turn comes pulses
  // (WindowPlacementTest.AViewMayEndItselfInItsPulse).
  visit_views_that_stay(pulsing, [](View* node) {
    if (node->flags().has(ViewFlag::pulse_needed)) {
      node->pulse();
    }
  });
  return needed;
}

std::vector<View*> Window::views_below(View* root) const {
  std::vector<View*> views;
  const auto list = [&views](View* node) { views.push_back(node); };
  if (root != nullptr) {
    details::for_each_view(root, list);
    return views;
  }
  details::for_each_view(root_.get(), list);
  for (const std::unique_ptr<details::PopupSurface>& popup : popups_->list()) {
    details::for_each_view(popup->root.get(), list);
  }
  return views;
}

void Window::visit_views_that_stay(const std::vector<View*>& views,
                                   const std::function<void(View*)>& visit) {
  // The views are listed before the first hook runs, not walked from
  // inside the tree: a hook may take views out of the window and destroy
  // them, and the walk would go on with the children of a view that is
  // gone. Once a view left (views_detached_), the rest of the list is
  // looked up among the views the window has now.
  visit_views_still_there(
      views, &views_detached_, [this] { return views_below(nullptr); }, visit);
}

// The walk over views of a window whose hooks may take views out of it and
// destroy them (ADR-150): calls \a visit with each of \a views that is
// still among current() when its turn comes. A view is told apart by its
// handler token, never by its address, which a view made meanwhile may get
// again. Whenever \a changes, a count of the changes that may take views
// out, has grown (nullptr: before each visit), the views left are looked up
// among current() by their tokens; those still there are the views they
// were, and their pointers hold.
void Window::visit_views_still_there(
    const std::vector<View*>& views, const std::uint64_t* changes,
    const std::function<std::vector<View*>()>& current,
    const std::function<void(View*)>& visit) {
  struct Entry {
    View* view;
    std::int64_t token;
  };
  std::vector<Entry> entries;
  entries.reserve(views.size());
  for (View* view : views) {
    entries.push_back({.view = view, .token = details::handler_token(*view)});
  }
  std::uint64_t seen = changes != nullptr ? *changes : 0;
  for (std::size_t i = 0; i < entries.size(); i++) {
    if (changes == nullptr || *changes != seen) {
      seen = changes != nullptr ? *changes : 0;
      std::vector<std::int64_t> present;
      for (const View* view : current()) {
        present.push_back(details::handler_token(*view));
      }
      std::ranges::sort(present);
      const auto gone = [&present](const Entry& entry) {
        return !std::ranges::binary_search(present, entry.token);
      };
      entries.erase(
          std::remove_if(entries.begin() + static_cast<std::ptrdiff_t>(i),
                         entries.end(), gone),
          entries.end());
      if (i >= entries.size()) {
        break;
      }
    }
    visit(entries[i].view);
  }
}

void Window::frame_moved(gfx::Point /*unused*/) {}

void Window::frame_resized(float /*unused*/, float /*unused*/) {}

void Window::window_activated(bool /*unused*/) {}

void Window::menus_beginning() {}

void Window::menus_ended() {}

// Whether \a message is input for the window itself or one of its popups.
bool Window::is_own_input(const Message& message,
                          const Handler* handler) const {
  return is_input(message.what) && !message.was_dropped() &&
         (handler == this ||
          std::ranges::any_of(
              popups_->list(),
              [handler](const std::unique_ptr<details::PopupSurface>& popup) {
                return static_cast<const Handler*>(popup.get()) == handler;
              }));
}

// View::delayed_invalidate(): \a handler invalidated, if it is a view of
// this window.
void Window::on_delayed_invalidate(Handler* handler) {
  if (auto* view = dynamic_cast<View*>(handler);
      view != nullptr && view->window() == this) {
    view->invalidate();
  }
}

// Whether a shown modal window takes \a message, input of this window or of
// its popups; a click brings the modal window to the front.
bool Window::blocked_input(const Message& message, const Handler* handler) {
  if (is_own_input(message, handler)) {
    Messenger modal;
    if (blocked_by_modal(&modal)) {
      if (message.what == msg_mouse_down) {
        (void)modal.send_message(msg_activate_request);
      }
      return true;
    }
  }
  return false;
}

// msg_minimize: the window minimized or restored.
void Window::on_minimize(const Message& message) {
  // from the window system; the hook only for a change
  const bool minimize = message.get_bool("minimize", !minimized_);
  if (minimize != minimized_) {
    if (message.get_bool(reported_field, false)) {
      reported_minimize_ = minimize;
    }
    this->minimize(minimize);
    reported_minimize_.reset();
  }
}

// msg_pulse (Haiku's B_PULSE): the views that need it pulse; the pulse ends
// once none does.
void Window::on_pulse() {
  bool needed = pulse(root_.get());
  // a pulse may open or close popups (PopupSurfaces::for_each())
  popups_->for_each([this, &needed](const details::PopupSurface& popup) {
    needed = pulse(popup.root.get()) || needed;
  });
  if (!needed) {
    pulse_runner_.reset();
  }
}

// A mouse press, release or move to the frame or the views.
void Window::on_mouse(Message* message) {
  // with NewGUI's frame: the content's coordinates, and the frame
  // takes what is meant for it
  look_frame_->to_content(message);
  if (look_frame_->decorator() != nullptr &&
      details::FrameMouse::event(*this, message)) {
    return;
  }
  mouse_event(message, root_.get());
}

// msg_input_method_event to the focus view, as Haiku's _DetermineTarget();
// not while menus are open.
void Window::on_input_method(Message* message) {
  if (focus_ != nullptr && menu_tracking_ == nullptr) {
    focus_->message_received(message);
  }
}

// msg_mouse_wheel_changed: while menus are open to their tracking (Haiku: to
// the menu window's view under the mouse), else to the view under the mouse,
// as Haiku's _DetermineTarget(); it passes the wheel on to its parents if it
// cannot scroll.
void Window::on_mouse_wheel(Message* message) {
  if (menu_tracking_ != nullptr) {
    wheel_to_menus(message);
    return;
  }
  if (mouse_view_ != nullptr) {
    mouse_view_->message_received(message);
  }
}

// msg_window_resized: the content area takes the new size.
void Window::on_window_resized(const Message& message) {
  // the whole window with NewGUI's frame; a window system may report
  // less than the frame (GNOME for a transparent window), the
  // content is then empty, never negative
  const gfx::Rect outer = look_frame_->outer(frame_);
  const float width = std::max(0.0F, message.get_float("width", outer.width()) -
                                         (outer.width() - frame_.width()));
  const float height =
      std::max(0.0F, message.get_float("height", outer.height()) -
                         (outer.height() - frame_.height()));
  if (look_frame_->decorator() != nullptr) {
    look_frame_->decorator()->set_content_size({width, height});
  }
  resized(width, height, message.get_float("be:scale", scale_));
  frame_changed();
}

// msg_colors_updated (Haiku's B_COLORS_UPDATED), the application's colors
// changed: the views hear it and draw anew, the frame NewGUI draws too. Then
// it goes on to \a handler, unless a view took the message.
void Window::on_colors_updated(Message* message, Handler* handler) {
  take_look();
  const details::DispatchedMessage dispatched(this, message);
  const bool still_dispatched = tell_views(message, *message, dispatched);
  if (look_frame_->decorator() != nullptr) {
    frame_changed();
  }
  if (still_dispatched) {
    Looper::dispatch_message(message, handler);
  }
}

// Lets the views of the window and of its popups hear \a message; false if
// a hook took it (Looper::detach_current_message()) since \a dispatched was
// made, so that the caller does not use it any more.
bool Window::tell_views(Message* message, Message copy,
                        const details::DispatchedMessage& dispatched) {
  // The message is the taker's then, who may destroy it at once: the views
  // after it hear \a copy. Such a message comes seldom (the colors or the
  // look changed), so the copy does not count.
  // a view may take views out of the window as it hears it
  const auto tell = [&dispatched, &copy, message](View* view) {
    view->message_received(dispatched.taken() ? &copy : message);
  };
  visit_views_that_stay(views_below(root_.get()), tell);
  // the views may open or close popups (PopupSurfaces::for_each())
  popups_->for_each([this, &tell](const details::PopupSurface& popup) {
    visit_views_that_stay(views_below(popup.root.get()), tell);
  });
  return !dispatched.taken();
}

// msg_look_changed: the window and its views take the application's look.
// Then it goes on to \a handler, unless a view took the message.
void Window::on_look_changed(Message* message, Handler* handler) {
  // before the first hook: the new layout reaches layout_invalidated() of the
  // views, which may take the message like any hook called for it
  const details::DispatchedMessage dispatched(this, message);
  Message copy = *message;
  // a window with a look of its own keeps it (18.5)
  if (own_look_ == nullptr) {
    look_changed();
  } else {
    // NewGUI: the role fonts follow the application's look
    // (LookInfo::fonts), so laid out and drawn anew, the open popups too
    invalidate_all_views();
  }
  // the views hear it: a text view takes the new role fonts
  if (tell_views(message, std::move(copy), dispatched)) {
    Looper::dispatch_message(message, handler);
  }
}

// An item chosen in the system's menu bar is invoked, if it still is there.
void Window::on_system_menu_invoked(const Message& message) {
  if (key_menu_bar_ != nullptr) {
    const sound::details::UserInput input(sound::details::Origin::user);
    key_menu_bar_->invoke_system_item(
        static_cast<std::uint64_t>(message.get_int64("id", 0)));
  }
}

// msg_window_activated: the window, its frame and its views hear whether it
// is active.
void Window::on_window_activated(const Message& message) {
  active_ = message.get_bool("active", false);
  if (active_) {
    publish_place(true);
    tell_floating_subsets();
  }
  if (!active_ && menu_tracking_ != nullptr) {
    menu_tracking_->cancel_tracking();
  }
  if (active_) {
    // activated by the window system, but a modal window has the
    // input: it comes to the front
    Messenger modal;
    if (blocked_by_modal(&modal)) {
      (void)modal.send_message(msg_activate_request);
    }
  }
  if (look_frame_->decorator() != nullptr) {
    look_frame_->decorator()->set_focus(active_);
    frame_changed();
  }
  window_activated(active_);
  // a view may take views out of the window as it hears it (one that
  // closes when the window is no longer active)
  visit_views_that_stay(views_below(root_.get()), [this](View* view) {
    view->window_activated(active_);
  });
}

void Window::dispatch_message(Message* message, Handler* handler) {
  // The window dispatching on this thread; what was disposed of while
  // dispatching goes when the outermost dispatch is done.
  const struct Scope {
    Window* window;
    Window* previous = window_dispatching_now();
    explicit Scope(Window* self) : window(self) {
      window_dispatching_now() = self;
    }
    ~Scope() {
      window_dispatching_now() = previous;
      if (previous != window) {
        window->disposals_.clear();
      }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    Scope(Scope&&) = delete;
    Scope& operator=(Scope&&) = delete;
  } scope(this);

  // View::delayed_invalidate(): before the view's own message_received()
  if (message->what == details::delayed_invalidate) {
    on_delayed_invalidate(handler);
    return;
  }
  // NewGUI: a shown modal window of the application takes the input of
  // the others, that of their popups too (Haiku's app_server does that;
  // open question Q5 of the defect analysis of 2026-12-06); a click
  // brings it to the front.
  if (blocked_input(*message, handler)) {
    return;
  }
  // a dropped message is data whatever its what, also for the window
  if (handler != this || message->was_dropped()) {
    Looper::dispatch_message(message, handler);
    return;
  }

  switch (message->what) {
    case msg_update:
      if (update_pending_) {
        update();
      }
      return;
    case details::app_active_changed:
      apply_feel();
      return;
    case msg_minimize:
      on_minimize(*message);
      return;
    case msg_screen_changed:
      screen_changed(message->get_rect("frame", {}),
                     message->get_float("scale", scale_));
      return;
    case msg_pulse:
      on_pulse();
      return;
    case msg_activate_request:
      activate();
      return;
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      on_mouse(message);
      return;
    case msg_key_down:
    case msg_key_up:
      key_event(message);
      return;
    case msg_input_method_event:
      on_input_method(message);
      return;
    case details::menu_tracker_tick:
      if (menu_tracking_ != nullptr) {
        menu_tracking_->tick();
      }
      return;
    case details::menu_tracker_hook_tick:
      if (menu_tracking_ != nullptr) {
        menu_tracking_->poll_hook();
      }
      return;
    case widgets::details::mouse_idle_check:
      mouse_idle_check();
      return;
    case msg_drop_begin:
    case msg_drop_position:
    case msg_drop_file:
    case msg_drop_text:
    case msg_drop_complete:
    case platform::extension::drop_data:
      look_frame_->to_content(message);
      drag_->external_event(message);
      return;
    case details::msg_drag_track:
      drag_->track(message, message->return_address());
      return;
    case widgets::details::tool_tip_close:
      if (tool_tip_ != nullptr) {
        tool_tip_->close_if_hidden();
      }
      return;
    case msg_mouse_wheel_changed:
      on_mouse_wheel(message);
      return;
    case msg_window_resized:
      on_window_resized(*message);
      return;
    case msg_window_moved: {
      const gfx::Point offset = look_frame_->content_offset();
      const gfx::Point outer = message->get_point(
          "where", {frame_.x0 - offset.x, frame_.y0 - offset.y});
      const gfx::Point where = {outer.x + offset.x, outer.y + offset.y};
      frame_ = {where.x, where.y, where.x + frame_.width(),
                where.y + frame_.height()};
      publish_place(false);
      frame_moved(where);
      return;
    }
    case msg_colors_updated:
      // the views first, then the window's message_received(), as Haiku's
      // BWindow does
      on_colors_updated(message, handler);
      return;
    case msg_blending_changed:
      // the application blends otherwise (specification 24.1): every
      // surface anew, all of it drawn
      surface_.reset();
      for (const std::unique_ptr<details::PopupSurface>& popup :
           popups_->list()) {
        popup->surface.reset();
      }
      main_update_wanted_ = true;
      schedule_update();
      return;
    case msg_look_changed:
      // the views first, then the window's message_received()
      on_look_changed(message, handler);
      return;
    case msg_command_key_changed: {
      // the menus show the key's symbol: measured and drawn anew, open
      // ones too
      invalidate_all_views();
      return;
    }
    case accessibility::accessible_action: {
      // asked by the user, through assistive technology
      const sound::details::UserInput input(sound::details::Origin::user);
      accessible_action(message);
      return;
    }
    case accessibility::announce:
      announcement_ = message->get_string("text", "");
      announcement_live_ =
          static_cast<accessibility::AccessibleLive>(message->get_int32(
              "live", static_cast<std::int32_t>(
                          accessibility::AccessibleLive::polite)));
      announcements_++;
      schedule_update();
      return;
    case accessibility::accessibility_requested:
      // assistive technology listens: the whole tree at the next update
      accessible_tree_.reset();
      schedule_update();
      return;
    case platform::extension::system_menu_invoked:
      on_system_menu_invoked(*message);
      return;
    case platform::extension::system_menus_beginning:
      // the items as the program makes them up for the opening menu
      menus_beginning();
      update_system_menu_bar();
      return;
    case platform::extension::system_menus_ended:
      menus_ended();
      return;
    case details::window_state_request:
      // a recording begins: its frame and scale as it has them
      if (auto* const observer = details::platform_event_observer()) {
        observer->window_state(*this, frame_, scale_);
      }
      return;
    case msg_window_activated:
      on_window_activated(*message);
      return;
    case msg_quit_requested: {
      // The user's request to close a window that may not be closed: the
      // close event of the window system, or the close button of NewGUI's
      // frame (FrameMouse::tracking_released()), which both mark it with
      // user_close_field. A request of the program still counts, whatever
      // else it carries: a control, a menu item or a shortcut adds "when".
      if (flags_.has(WindowFlag::not_closable) &&
          message->get_bool(user_close_field, false)) {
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

void Window::add_dirty(const gfx::Rect& rect) {
  const gfx::Rect clipped = rect & bounds();
  if (clipped.is_empty()) {
    return;
  }
  // An area inside one already noted adds nothing; noted areas (none is
  // empty) inside the new one are dropped, so that the presenter copies each
  // pixel once.
  const bool covered = std::ranges::any_of(
      dirty_, [&](const gfx::Rect& noted) { return noted.contains(clipped); });
  if (!covered) {
    // Workaround (GCC 13, -Wdangling-pointer): `clipped` by value, not [&].
    // Once window.cpp was split into several files (2026-12-20), GCC 13.3.0
    // at -O3 (preset `ci`) wrongly reported a dangling pointer to `clipped` in
    // the push_back() below; GCC 14.2.0 accepts [&]. Remove once every GCC of
    // docs/TOOLSET.md builds [&] here with warnings as errors.
    std::erase_if(dirty_, [clipped](const gfx::Rect& noted) {
      return clipped.contains(noted);
    });
    dirty_.push_back(clipped);
  }
  main_update_wanted_ = true;
  schedule_update();
}

void Window::add_dirty(const View* root, const gfx::Rect& rect) {
  if (root == root_.get()) {
    add_dirty(rect);
    return;
  }
  details::PopupSurface* popup = popups_->of_root(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect bounds = {0, 0, root->frame().width(),
                            root->frame().height()};
  const gfx::Rect clipped = {
      std::max(rect.x0, bounds.x0), std::max(rect.y0, bounds.y0),
      std::min(rect.x1, bounds.x1), std::min(rect.y1, bounds.y1)};
  if (clipped.x1 <= clipped.x0 || clipped.y1 <= clipped.y0) {
    return;
  }
  // in the platform window, beside the shadow
  popup->dirty.emplace_back(
      clipped.x0 + popup->shadow.left, clipped.y0 + popup->shadow.top,
      clipped.x1 + popup->shadow.left, clipped.y1 + popup->shadow.top);
  schedule_update();
}

void Window::schedule_update() {
  if (update_pending_) {
    return;
  }
  update_pending_ = true;
  (void)post_message(Message(msg_update), this);
}

gfx::Point Window::surface_origin(const View* root) const {
  // The content area's origin on the screen, or the popup's.
  if (root == root_.get() || root == nullptr) {
    return {frame_.x0, frame_.y0};
  }
  const gfx::Rect frame = root->frame();
  return {frame.x0, frame.y0};
}

void Window::view_detached(View* view) {
  if (focus_ == view) {
    focus_ = nullptr;
  }
  if (mouse_view_ == view) {
    mouse_view_ = nullptr;
  }
  if (capture_ == view) {
    capture_ = nullptr;
  }
  if (key_capture_ == view) {
    key_capture_ = nullptr;
  }
  std::erase(pointer_listeners_, view);
  std::erase(key_listeners_, view);
  if (default_button_ == view) {
    default_button_ = nullptr;
  }
  if (key_menu_bar_ == view) {
    key_menu_bar_ = nullptr;
  }
  if (menu_tracking_ != nullptr) {
    menu_tracking_->view_detached(view);
  }
  if (tool_tip_ != nullptr) {
    tool_tip_->view_detached(view);
  }
  if (cursor_view_ == view) {
    cursor_view_ = nullptr;
  }
  drag_->view_detached(view);
  // NewGUI: a shortcut for the view goes with it (Haiku keeps the
  // pointer)
  shortcuts_->remove_all_to(view);
  views_detached_++;
}

void Window::set_focus(View* view) {
  if (view == focus_) {
    return;
  }
  View* old = focus_;
  focus_ = view;
  // Focused views usually draw a mark.
  if (old != nullptr) {
    old->invalidate();
  }
  if (view != nullptr) {
    view->invalidate();
  }
}

void Window::set_mouse_capture(View* view) {
  // Only while a button is down, as Haiku's SetMouseEventMask() in
  // mouse_down().
  if (!buttons_.is_empty()) {
    capture_ = view;
  }
}

void Window::set_key_capture(View* view) {
  // the keys until the buttons are up
  // (set_mouse_event_mask(EventMask::keyboard))
  if (!buttons_.is_empty()) {
    key_capture_ = view;
  }
}

void Window::set_event_mask(View* view, EventMaskFlags mask) {
  std::erase(pointer_listeners_, view);
  std::erase(key_listeners_, view);
  if (mask.has(EventMask::pointer)) {
    pointer_listeners_.push_back(view);
  }
  if (mask.has(EventMask::keyboard)) {
    key_listeners_.push_back(view);
  }
}

void Window::to_listeners(const std::vector<View*>& listeners, const View* skip,
                          const std::function<void(View&)>& send) {
  // a hook may change the views and the listeners; each still listening
  // hears it once (ADR-150)
  std::vector<View*> others;
  others.reserve(listeners.size());
  for (View* view : listeners) {
    if (view != skip) {
      others.push_back(view);
    }
  }
  visit_views_still_there(
      others, nullptr, [&listeners] { return listeners; },
      [&send](View* view) { send(*view); });
}

Window* Window::dispatching_window() { return window_dispatching_now(); }

void Window::dispose_later(std::unique_ptr<View> view) {
  disposals_.push_back(std::move(view));
}

void Window::set_text_input_area(gfx::Rect rect, std::int32_t cursor) {
  if (platform_window_ != nullptr) {
    // in the window, with NewGUI's frame around the content
    const gfx::Point offset = look_frame_->content_offset();
    platform_window_->set_text_input_area(
        {rect.x0 + offset.x, rect.y0 + offset.y, rect.x1 + offset.x,
         rect.y1 + offset.y},
        cursor);
  }
}

void Window::clear_composition() {
  if (platform_window_ != nullptr) {
    platform_window_->clear_composition();
  }
}

}  // namespace ngui
