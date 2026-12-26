// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The part of Window that handles the popup surfaces of a window (menus, tool
// tips): opening, closing, their events and their frames. The other parts are
// in window.cpp and the other window_*.cpp files.

#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/private/window_menus.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/window.hpp>
#include <libngui/window/private/window_drag.hpp>
#include <libngui/window/private/window_internal.hpp>
#include <libngui/window/private/window_popups.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// NewGUI (18.16): the farthest a menu's shadow may reach beyond it on a
// side, so that a look cannot make its window huge
constexpr float max_menu_shadow = 64;

}  // namespace

// Every view of the window and of its popups laid out and drawn anew.
void Window::invalidate_all_views() {
  root_->invalidate_layout(true);
  details::for_each_view(root_.get(), [](View* view) { view->invalidate(); });
  // a layout hook may open or close popups (PopupSurfaces::for_each())
  popups_->for_each([this](const details::PopupSurface& popup) {
    View* const root = popup.root.get();
    root->invalidate_layout(true);
    // View::layout_invalidated() may have closed this popup
    if (popups_->of_root(root) != nullptr) {
      details::for_each_view(root, [](View* view) { view->invalidate(); });
    }
  });
}

void Window::root_frame_changed(View* root) {
  details::PopupSurface* popup = popups_->of_root(root);
  if (popup == nullptr) {
    return;
  }
  const gfx::Rect frame = root->frame();
  const gfx::Rect outer = popup->outer(frame);
  if (popup->platform_window != nullptr) {
    const gfx::Rect current = popup->platform_window->frame();
    if (current.x0 != outer.x0 || current.y0 != outer.y0) {
      popup->platform_window->move_to({outer.x0, outer.y0});
    }
    if (current.width() != outer.width() ||
        current.height() != outer.height()) {
      popup->platform_window->resize_to({outer.width(), outer.height()});
      popup->set_input_shape(frame);
      popup->set_material(frame, palette_.is_dark());
    }
  }
  // A frame that changed, also by a move only, gets a new surface.
  popup->surface.reset();
  popup->dirty.clear();
  popup->dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  schedule_update();
}

View* Window::open_popup(std::unique_ptr<View> view) {
  return open_popup_surface(std::move(view), false);
}

View* Window::open_popup_surface(std::unique_ptr<View> view, bool tooltip) {
  if (view == nullptr || view->parent() != nullptr ||
      view->window() != nullptr) {
    return nullptr;
  }

  auto popup = std::make_unique<details::PopupSurface>(this);
  add_handler(popup.get());
  const gfx::Rect frame = view->frame();
  // NewGUI: a menu with the look's rounded corners (18.16), where the
  // platform's windows can be transparent there
  const bool menu =
      dynamic_cast<const details::MenuPopupRoot*>(view.get()) != nullptr;
  popup->corner_radius = menu ? look().menu_corner_radius() : 0.0F;
  if (menu) {
    // and its shadow around it, none where the look gives no sensible
    // one
    const look::Insets insets = look().menu_shadow_insets();
    const auto reach = [](float value) {
      return std::isfinite(value) && value > 0
                 ? std::min(value, max_menu_shadow)
                 : 0.0F;
    };
    popup->shadow = {.left = reach(insets.left),
                     .top = reach(insets.top),
                     .right = reach(insets.right),
                     .bottom = reach(insets.bottom)};
  }
  if (platform_window_ != nullptr) {
    const details::PlatformUse use;
    platform::extension::Platform* platform = use.get();
    if (platform == nullptr || !platform->has_transparent_windows()) {
      popup->corner_radius = 0;
      popup->shadow = {.left = 0, .top = 0, .right = 0, .bottom = 0};
    } else if (menu && platform->has_materials() &&
               look()
                   .material_tint(look::Material::menu, palette_)
                   .has_value()) {
      // NewGUI (18.20): the window system's material behind the menu;
      // the look draws its shadow beside it, not over the material
      popup->material = true;
    }
    if (platform != nullptr) {
      platform::extension::WindowSpec spec;
      spec.transparent =
          popup->corner_radius > 0 || popup->has_shadow() || popup->material;
      spec.title = title_;
      spec.frame = popup->outer(frame);
      spec.decorated = false;
      spec.resizable = false;
      spec.target = Messenger(popup.get(), this);
      spec.parent = platform_window_.get();
      spec.popup = true;
      spec.tooltip = tooltip;
      auto window = platform->create_platform_window(spec);
      if (window.has_value()) {
        popup->platform_window = std::move(*window);
        popup->scale = details::usable_scale(popup->platform_window->scale());
        popup->set_input_shape(frame);
        popup->set_material(frame, palette_.is_dark());
        popup->platform_window->show();
      } else {
        details::report_no_platform_window(title_, " for a popup",
                                           window.error());
      }
    }
  }
  popup->root = std::move(view);
  View* root = popup->root.get();
  const gfx::Rect outer = popup->outer(frame);
  popup->dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  popups_->add(std::move(popup));
  root->attach(this);
  schedule_update();
  return root;
}

std::unique_ptr<View> Window::close_popup(View* view) {
  // The window's own popups close with their owners, which keep their
  // views: the tooltip, the drag image and a menu still in its frame (a
  // menu takes itself out before it closes its frame).
  if (view == nullptr || (tool_tip_ != nullptr && view == tool_tip_->popup()) ||
      drag_->is_image(view)) {
    return nullptr;
  }
  if (const auto* menu = dynamic_cast<const details::MenuPopupRoot*>(view);
      menu != nullptr && menu->holds_menu()) {
    return nullptr;
  }
  return close_popup_surface(view);
}

std::unique_ptr<View> Window::close_popup_surface(View* view) {
  std::unique_ptr<details::PopupSurface> popup =
      popups_->take(popups_->of_root(view));
  if (popup == nullptr) {
    return nullptr;
  }
  popup->root->detach();
  (void)remove_handler(popup.get());
  popup->surface.reset();
  popup->platform_window.reset();
  return std::move(popup->root);
}

std::int32_t Window::count_popups() const {
  return static_cast<std::int32_t>(popups_->list().size());
}

View* Window::popup_at(std::int32_t index) {
  if (index < 0 || index >= count_popups()) {
    return nullptr;
  }
  return popups_->list()[static_cast<std::size_t>(index)]->root.get();
}

const View* Window::popup_at(std::int32_t index) const {
  if (index < 0 || index >= count_popups()) {
    return nullptr;
  }
  return popups_->list()[static_cast<std::size_t>(index)]->root.get();
}

void Window::popup_event(details::PopupSurface* popup, Message* message) {
  // The tooltip takes no input; should the mouse reach it anyway, it
  // follows or closes (Haiku's ToolTipView::MouseMoved()).
  if (tool_tip_ != nullptr && popup->root.get() == tool_tip_->popup()) {
    if (message->what == msg_mouse_moved && message->has_point("where")) {
      const gfx::Point where = message->get_point("where", {0, 0});
      const gfx::Point origin = surface_origin(popup->root.get());
      tool_tip_->mouse_moved_over({where.x + origin.x, where.y + origin.y});
    }
    return;
  }

  switch (message->what) {
    case msg_mouse_down:
    case msg_mouse_up:
    case msg_mouse_moved:
      // in the root's coordinates, beside a menu's shadow
      if (popup->has_shadow() && message->has_point("where")) {
        const gfx::Point where = message->get_point("where", {0, 0});
        (void)message->replace_point("where", {where.x - popup->shadow.left,
                                               where.y - popup->shadow.top});
      }
      mouse_event(message, popup->root.get());
      return;
    case msg_mouse_wheel_changed:
      if (menu_tracking_ != nullptr) {
        wheel_to_menus(message);
        return;
      }
      if (mouse_view_ != nullptr) {
        mouse_view_->message_received(message);
      }
      return;
    case msg_key_down:
    case msg_key_up:
      // Popups get no keyboard focus; should a key arrive, it goes
      // where the window's keys go.
      key_event(message);
      return;
    case msg_window_resized: {
      const float scale = message->get_float("be:scale", popup->scale);
      if (scale != popup->scale) {
        popup->scale = details::usable_scale(scale);
        popup->surface.reset();
        details::for_each_view(popup->root.get(),
                               [](View* view) { view->invalidate(); });
      }
      return;
    }
    case msg_quit_requested:
      // The window system closed the popup (Wayland does on a click
      // elsewhere): the menus end.
      if (menu_tracking_ != nullptr) {
        menu_tracking_->cancel_tracking();
      }
      return;
    default:
      // The opener decides when a popup closes.
      return;
  }
}

void Window::update_popup(details::PopupSurface& popup,
                          const gfx::extension::Caps& caps,
                          const text::TextSystem& text) {
  if (popup.dirty.empty() && popup.surface != nullptr) {
    return;
  }
  const gfx::Rect frame = popup.root->frame();
  const gfx::Rect outer = popup.outer(frame);
  if (popup.surface == nullptr) {
    gfx::extension::NativeWindow native;
    if (popup.platform_window != nullptr) {
      native = popup.platform_window->native();
    }
    native.size = {outer.width(), outer.height()};
    native.scale = popup.scale;
    popup.surface = backend_->create_window_surface(
        native, gfx::extension::SurfaceKind::cpu_raster);
    if (popup.surface == nullptr) {
      report_no_surface(native.size);
      return;
    }
    popup.dirty.clear();
    popup.dirty.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
  }

  const DrawEnvironment environment{.caps = caps,
                                    .palette = palette_,
                                    .text = text,
                                    .scale = popup.scale,
                                    .materials = popup.material};
  // The views' draw() may close this popup, which destroys `popup`, and
  // open another one at its address: it is found again by its handler token,
  // which no other handler of the process gets. A draw() that resizes the
  // popup's view drops the surface; the update it asks for draws the popup.
  const std::int64_t token = details::handler_token(popup);
  // taken before the views draw: what a draw() invalidates or adds stays
  // noted for the next frame (ADR-150)
  const std::vector<gfx::Rect> areas = std::exchange(popup.dirty, {});
  const gfx::DisplayListRef recorded = popup.root->record_tree(environment);
  const bool still_open = std::ranges::any_of(
      popups_->list(),
      [token](const std::unique_ptr<details::PopupSurface>& each) {
        return details::handler_token(*each) == token;
      });
  if (!still_open || popup.surface == nullptr) {
    return;
  }
  popup.last_frame = details::popup_list(
      recorded, {frame.width(), frame.height()}, popup.corner_radius);
  if (popup.has_shadow()) {
    // the look's shadow around the menu, the menu beside it (18.16)
    gfx::Canvas canvas({0, 0, outer.width(), outer.height()});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette_,
                              .text = text,
                              .scale = popup.scale};
    context.materials = popup.material;
    look().draw_menu_shadow(context, popup.inner(frame));
    canvas.draw_list(popup.last_frame, {popup.shadow.left, popup.shadow.top});
    popup.last_frame = canvas.finish();
  }
  add_fonts(text);
  // only the changed areas rastered anew (24.12); transparent beside a
  // menu's rounded corners and in its shadow (18.16)
  backend_->begin_partial_frame(
      *popup.surface,
      popup.corner_radius > 0 || popup.has_shadow() || popup.material
          ? gfx::Color{0, 0, 0, 0}
          : palette_.get(look::ColorRole::menu_background),
      areas);
  backend_->render(*popup.last_frame, {0, 0});
  backend_->end_frame(*popup.surface);

  if (popup.platform_window != nullptr) {
    report_present(details::present(*popup.platform_window, *popup.surface,
                                    areas, popup.scale));
  }
}

// details::PopupSurfaces

namespace details {

void PopupSurfaces::add(std::unique_ptr<PopupSurface> popup) {
  list_.push_back(std::move(popup));
}

std::unique_ptr<PopupSurface> PopupSurfaces::take(const PopupSurface* popup) {
  const auto found = std::ranges::find_if(
      list_, [popup](const std::unique_ptr<PopupSurface>& each) {
        return each.get() == popup;
      });
  if (found == list_.end()) {
    return nullptr;
  }
  std::unique_ptr<PopupSurface> taken = std::move(*found);
  list_.erase(found);
  return taken;
}

PopupSurface* PopupSurfaces::of_root(const View* root) const {
  for (const std::unique_ptr<PopupSurface>& popup : list_) {
    if (popup->root.get() == root) {
      return popup.get();
    }
  }
  return nullptr;
}

bool PopupSurfaces::has_view(const View* view) const {
  if (view == nullptr) {
    return false;
  }
  while (view->parent() != nullptr) {
    view = view->parent();
  }
  return of_root(view) != nullptr;
}

// The first open popup that is not among \a visited, which it joins;
// nullptr once every open popup is there. The step of for_each(), the walk
// over the popups whose steps run hooks of the views, which may open and
// close popups: it comes to every popup that is open when its turn comes,
// once, also to those opened meanwhile. A walk by index left out the popup
// behind one that closed. The popups are told apart by their handler
// tokens, which no other handler of the process gets, not by their
// addresses, which a new popup may get again.
PopupSurface* PopupSurfaces::next(std::vector<std::int64_t>& visited) const {
  for (const std::unique_ptr<PopupSurface>& popup : list_) {
    const std::int64_t token = handler_token(*popup);
    if (std::ranges::find(visited, token) == visited.end()) {
      visited.push_back(token);
      return popup.get();
    }
  }
  return nullptr;
}

void PopupSurfaces::for_each(
    const std::function<void(PopupSurface&)>& visit) const {
  std::vector<std::int64_t> visited;
  while (PopupSurface* popup = next(visited)) {
    visit(*popup);
  }
}

}  // namespace details

}  // namespace ngui
