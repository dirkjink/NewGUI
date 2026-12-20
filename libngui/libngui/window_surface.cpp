/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the surfaces of a window and its frame cycle,
// its fonts, and snapshots, captured frames, recordings, export and print. The
// other parts are in window.cpp and the other window_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// \a pixels of a CPU surface as a B_RGBA32 bitmap (B, G, R, A, not
// premultiplied), rounded as the test kit's Image::from_cpu_pixels().
std::expected<gfx::Bitmap, Error> bitmap_of(
    const gfx::extension::CpuPixels& pixels) {
  gfx::Bitmap bitmap({0, 0, static_cast<float>(pixels.width),
                      static_cast<float>(pixels.height)},
                     gfx::ColorSpace::rgba32);
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::out_of_range, "the snapshot is too large");
  }
  const bool bgra = pixels.format == gfx::extension::PixelFormat::bgra8_premul;
  const std::span<std::uint8_t> bits = bitmap.bits();
  const auto bytes_per_row = static_cast<std::size_t>(bitmap.bytes_per_row());
  const std::size_t row_bytes = static_cast<std::size_t>(pixels.width) * 4;
  for (std::size_t y = 0; std::cmp_less(y, pixels.height); y++) {
    const std::span<const std::byte> row =
        pixels.bytes.subspan(y * pixels.stride, row_bytes);
    const std::span<std::uint8_t> out =
        bits.subspan(y * bytes_per_row, row_bytes);
    for (std::size_t x = 0; x < row_bytes; x += 4) {
      const std::span<const std::byte> p = row.subspan(x, 4);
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
      const std::span<std::uint8_t> q = out.subspan(x, 4);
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
std::future<std::expected<T, Error>> ready(std::expected<T, Error> value) {
  std::promise<std::expected<T, Error>> promise;
  promise.set_value(std::move(value));
  return promise.get_future();
}

// The window whose loop runs on this thread if \a messenger targets it or
// one of its handlers, else nullptr. NewGUI: by the thread, not only while
// the window dispatches: its filters run on that thread before (finding 9
// of the defect analysis of 2026-12-06).
Window* own_window_of(const Messenger& messenger) {
  auto* const window = dynamic_cast<Window*>(details::looper_of_this_thread());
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
std::future<std::expected<T, Error>> on_window_thread(
    const Messenger& window,
    std::function<std::expected<T, Error>(Window&)> work) {
  // NewGUI: waiting for the window's own thread would never end
  if (Window* own = own_window_of(window)) {
    return ready(work(*own));
  }
  const auto wait = [window, work = std::move(work)] {
    std::expected<T, Error> result =
        failure(ErrorCode::not_found, "the window is gone");
    auto ran = details::run_on_looper(
        window,
        [&](Looper& looper) {
          if (auto* target = dynamic_cast<Window*>(&looper)) {
            result = work(*target);
          }
        },
        infinite_timeout);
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
    return ready(wait());
  }
  // The system may refuse a thread: an error like the looper's
  // (Looper::run()), in a future that is ready.
  try {
    return std::async(std::launch::async, wait);
  } catch (const std::system_error& error) {
    return ready(std::expected<T, Error>(failure(
        ErrorCode::out_of_memory,
        std::string("no thread to wait for the window: ") + error.what())));
  }
}

}  // namespace

// The platform renders the frame (phase G): the content's list goes to it,
// with NewGUI's frame around it.
void Window::present_main_list(const gfx::extension::Caps& caps,
                               const text::TextSystem& text) {
  const DrawEnvironment environment{
      .caps = caps, .palette = palette_, .text = text, .scale = scale_};
  last_frame_ = with_tracking(root_->record_tree(environment));
  frame_count_++;
  if (decorator_ != nullptr) {
    // NewGUI's frame around the content, on a transparent window
    (void)platform_window_->present_list(with_frame(last_frame_, environment),
                                         gfx::Color{0, 0, 0, 0});
  } else {
    (void)platform_window_->present_list(
        last_frame_, palette_.get(look::ColorRole::panel_background));
  }
  dirty_.clear();
  frame_dirty_ = false;
}

// Makes the surface of the whole window, with NewGUI's frame, all of it to
// be drawn; false if the backend has none.
bool Window::create_main_surface() {
  gfx::extension::NativeWindow native;
  if (platform_window_ != nullptr) {
    native = platform_window_->native();
  }
  const gfx::Rect outer = platform_frame(frame_);
  native.size = {outer.width(), outer.height()};
  native.scale = scale_;
  surface_ = backend_->create_window_surface(
      native, gfx::extension::SurfaceKind::cpu_raster);
  if (surface_ == nullptr) {
    return false;
  }
  frame_dirty_ = decorator_ != nullptr;
  // Workaround (GCC 13, -Warray-bounds): not `dirty_ = {bounds()}`. GCC 13,
  // the host compiler when this was written (2026-11-23), warned wrongly about
  // the bounds of the initializer list in optimized builds. Checked again on
  // 2026-12-19: GCC 13.3.0 accepts the short form in the preset `ci`; GCC 14
  // and the other presets were not tried. Remove once the short form builds
  // on every GCC of docs/TOOLSET.md, here and in the test
  // AccessibilityTest.EveryRoleHasAName, which has a copy.
  dirty_.clear();
  dirty_.push_back(bounds());
  return true;
}

// The surface's changed areas: with NewGUI's frame the content's moved by
// its offset, all of it when the frame changed.
std::vector<gfx::Rect> Window::surface_areas() const {
  std::vector<gfx::Rect> areas;
  if (decorator_ != nullptr) {
    const gfx::Rect outer = platform_frame(frame_);
    const gfx::Point offset = content_offset();
    if (frame_dirty_) {
      areas.emplace_back(0.0F, 0.0F, outer.width(), outer.height());
    } else {
      for (const gfx::Rect& rect : dirty_) {
        areas.emplace_back(rect.x0 + offset.x, rect.y0 + offset.y,
                           rect.x1 + offset.x, rect.y1 + offset.y);
      }
    }
  } else {
    areas = dirty_;
  }
  return areas;
}

// Rasters the content area, with NewGUI's frame, into the window's surface
// and presents it; false if there is no surface, or none any more after the
// views drew.
bool Window::draw_main_surface(const gfx::extension::Caps& caps,
                               const text::TextSystem& text) {
  if (surface_ == nullptr && !create_main_surface()) {
    return false;
  }

  const DrawEnvironment environment{
      .caps = caps, .palette = palette_, .text = text, .scale = scale_};
  last_frame_ = with_tracking(root_->record_tree(environment));
  // The views' draw() may change the window in a way that drops the surface
  // (a resize, new size limits, zoom(), another look, another backend
  // before the first frame). As for a popup, this frame ends here; the
  // next update draws the window as it is then. It is asked for here, since
  // not every such change asks for one itself.
  if (surface_ == nullptr) {
    main_update_wanted_ = true;
    schedule_update();
    return false;
  }
  add_fonts(text);
  frame_count_++;
  const std::vector<gfx::Rect> areas = surface_areas();
  // only those rastered anew, the surface keeps the rest (24.12)
  if (decorator_ != nullptr) {
    // NewGUI's frame around the content, on a transparent window
    backend_->begin_partial_frame(*surface_, gfx::Color{0, 0, 0, 0}, areas);
    backend_->render(*with_frame(last_frame_, environment), {0, 0});
  } else {
    backend_->begin_partial_frame(
        *surface_, palette_.get(look::ColorRole::panel_background), areas);
    backend_->render(*last_frame_, {0, 0});
  }
  backend_->end_frame(*surface_);

  if (platform_window_ != nullptr) {
    details::present(*platform_window_, *surface_, areas, scale_);
  }
  dirty_.clear();
  frame_dirty_ = false;
  return true;
}

void Window::update() {
  // A new cycle takes the look anew (L10).
  take_look();
  // Layout first, while the update is still pending: views it moves add
  // their areas to this frame instead of asking for another one.
  if (!root_->is_layout_valid()) {
    layout(false);
  }
  // the layout hooks may open or close popups (next_popup())
  std::vector<std::int32_t> laid_out;
  while (const PopupSurface* popup = next_popup(laid_out)) {
    View* const root = popup->root.get();
    if (!root->is_layout_valid()) {
      root->layout(false);
    }
  }
  update_pending_ = false;
  // disable_updates() or a view transaction: the frame waits, with its
  // areas, for enable_updates() or end_view_transaction()
  if (updates_disabled_ || in_view_transaction_) {
    update_deferred_ = true;
    return;
  }
  // The platform renders the frames itself (phase G, on the GPU): the
  // window hands over its list.
  const bool platform_draws =
      platform_window_ != nullptr && platform_window_->draws_lists();
  // NewGUI: a frame of the content area only if it needs one (not when
  // only a popup changed).
  const bool draw_main = main_update_wanted_ || frame_count_ == 0 ||
                         (!platform_draws && surface_ == nullptr);
  main_update_wanted_ = false;
  if (platform_window_ != nullptr && is_hidden()) {
    return;
  }
  if (backend_ == nullptr) {
    auto backend = gfx::BackendRegistry::get_default().create_preferred({});
    if (!backend.has_value()) {
      return;
    }
    backend_ = std::move(*backend);
  }
  // the application's way of blending (specification 24.1)
  backend_->set_blending(Application::blending());
  const text::TextSystem& text = text::TextSystem::get_default();
  const gfx::extension::Caps caps = backend_->capabilities();

  if (draw_main && platform_draws) {
    present_main_list(caps, text);
  } else if (draw_main) {
    if (!draw_main_surface(caps, text)) {
      return;
    }
  }

  // a draw() may open or close popups, its own too (next_popup()): the
  // popup behind one that closed itself is drawn in this frame as well
  std::vector<std::int32_t> drawn;
  while (PopupSurface* popup = next_popup(drawn)) {
    update_popup(*popup, caps, text);
  }
  update_accessibility();
  update_system_menu_bar();
}

// The backend draws the glyph runs of the text system, so it needs its
// fonts: all of them for a new text system, then those it has loaded
// since (fallbacks found while recording the frame).
void Window::add_fonts(const text::TextSystem& text) {
  if (fonts_of_ != &text) {
    // another text system's fonts may have the same ids
    if (fonts_of_ != nullptr) {
      backend_->remove_fonts();
    }
    fonts_of_ = &text;
    fonts_added_ = 0;
  }
  const std::vector<text::FontFile> fonts = text.fonts();
  for (std::size_t i = fonts_added_; i < fonts.size(); i++) {
    (void)backend_->add_font(fonts[i].id, fonts[i].data, fonts[i].face_index);
  }
  fonts_added_ = fonts.size();
}

// The member forms: at once on the window's thread, which for a window that
// does not run yet is the thread that made it (Handler::on_looper_thread());
// a window that does not run answers no message, so the Messenger form would
// report it as not found to that thread. From another thread as the
// Messenger form, also before the window runs.
std::future<std::expected<gfx::Bitmap, Error>> Window::snapshot(
    const SnapshotOptions& options) {
  if (on_looper_thread()) {
    return ready(take_snapshot(options, nullptr));
  }
  return snapshot(Messenger(this), options);
}

std::future<std::expected<gfx::Bitmap, Error>> Window::snapshot(
    const Messenger& window, const SnapshotOptions& options) {
  return on_window_thread<gfx::Bitmap>(window, [options](Window& target) {
    return target.take_snapshot(options, nullptr);
  });
}

std::future<std::expected<gfx::Bitmap, Error>> Window::capture_frame() {
  if (on_looper_thread()) {
    return ready(capture_frame_now());
  }
  return capture_frame(Messenger(this));
}

std::future<std::expected<gfx::Bitmap, Error>> Window::capture_frame(
    const Messenger& window) {
  return on_window_thread<gfx::Bitmap>(
      window, [](Window& target) { return target.capture_frame_now(); });
}

std::future<std::expected<gfx::DisplayListRef, Error>> Window::record(
    const SnapshotOptions& options) {
  if (on_looper_thread()) {
    return ready(record_for_export(options, nullptr));
  }
  return record(Messenger(this), options);
}

std::future<std::expected<gfx::DisplayListRef, Error>> Window::record(
    const Messenger& window, const SnapshotOptions& options) {
  return on_window_thread<gfx::DisplayListRef>(
      window, [options](Window& target) {
        return target.record_for_export(options, nullptr);
      });
}

// The window, or \a view and its children, recorded anew over the area of
// \a options with \a caps at \a scale, after pending layout and drawing
// (S1); on the panel background if \a background.
std::expected<gfx::DisplayListRef, Error> Window::record_display_list(
    const SnapshotOptions& options, View* view,
    const gfx::extension::Caps& caps, float scale, bool background) {
  // NewGUI: the pending frame and the layout run hooks of the views, which
  // may take \a view out of the window or destroy it. There is nothing of
  // this window to record then, and a view that is gone is not touched.
  const details::ViewWatch watch(view != nullptr ? view : root_.get());
  const auto gone = [this, view, &watch] {
    return view != nullptr && (watch.destroyed() || view->window() != this);
  };
  update_if_needed();
  if (gone()) {
    return failure(ErrorCode::invalid_argument, "the view left its window");
  }
  if (view != nullptr && !view->is_layout_valid()) {
    view->layout(false);
    if (gone()) {
      return failure(ErrorCode::invalid_argument, "the view left its window");
    }
  }

  // a view in a group on the group's surface (18.11)
  const look::Palette palette = view != nullptr ? view->palette() : palette_;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = palette,
                                    .text = text::TextSystem::get_default(),
                                    .scale = scale};
  View* root = view != nullptr ? view : root_.get();
  const gfx::Rect bounds = view != nullptr ? view->bounds() : this->bounds();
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
  canvas.draw_list(root->record_tree(environment), {0, 0});
  if (view == nullptr && options.include_popups) {
    // what the list needs of the popup is taken before the drawing hooks,
    // which may close it or another one (next_popup())
    std::vector<std::int32_t> recorded;
    while (const PopupSurface* open = next_popup(recorded)) {
      const PopupSurface& popup = *open;
      const gfx::Rect frame = popup.root->frame();
      const gfx::Point at{frame.x0 - frame_.x0, frame.y0 - frame_.y0};
      const float radius = popup.corner_radius;
      if (popup.has_shadow()) {
        look::DrawContext context{.canvas = canvas,
                                  .caps = caps,
                                  .palette = palette,
                                  .text = text::TextSystem::get_default(),
                                  .scale = scale};
        look().draw_menu_shadow(
            context, {at.x, at.y, at.x + frame.width(), at.y + frame.height()});
      }
      canvas.fill_rrect(
          {.rect = {at.x, at.y, at.x + frame.width(), at.y + frame.height()},
           .radii = gfx::Radii::uniform(radius)},
          gfx::Paint{.color = palette_.get(look::ColorRole::menu_background)});
      const gfx::DisplayListRef list = popup.root->record_tree(environment);
      canvas.draw_list(
          details::popup_list(list, {frame.width(), frame.height()}, radius),
          at);
    }
  }
  return canvas.finish();
}

// The window, or \a view and its children, recorded for an export
// (specification 19): with the capabilities of the options' backend.
std::expected<gfx::DisplayListRef, Error> Window::record_for_export(
    const SnapshotOptions& options, View* view) {
  gfx::extension::Caps caps;
  if (!options.backend.empty() || backend_ == nullptr) {
    auto made =
        options.backend.empty()
            ? gfx::BackendRegistry::get_default().create_preferred({})
            : gfx::BackendRegistry::get_default().create(options.backend);
    if (!made.has_value()) {
      return std::unexpected(made.error());
    }
    caps = (*made)->capabilities();
  } else {
    caps = backend_->capabilities();
  }
  return record_display_list(options, view, caps,
                             options.scale > 0 ? options.scale : scale_, true);
}

// \a view and its children recorded for a print job: drawn anew while
// View::is_printing() is true, and anew for the screen afterwards.
std::expected<gfx::DisplayListRef, Error> Window::record_for_print(
    const SnapshotOptions& options, View* view) {
  View* root = view != nullptr ? view : root_.get();
  details::for_each_view(root, [](View* each) { each->invalidate(); });
  // NewGUI: draw() is a hook also while a view is printed, and it may take
  // \a view out of the window and destroy it: a subtree that is gone is not
  // touched afterwards. One that was taken out and lives on drops what it
  // drew for the job like one that stayed.
  const details::ViewWatch watch(root);
  printing_ = true;
  auto recorded = record_for_export(options, view);
  printing_ = false;
  if (!watch.destroyed()) {
    details::for_each_view(root, [](View* each) { each->invalidate(); });
  }
  return recorded;
}

// The window, or \a view and its children, rendered anew into an
// offscreen CPU surface (specification 19.1, level a).
std::expected<gfx::Bitmap, Error> Window::take_snapshot(
    const SnapshotOptions& options, View* view) {
  std::unique_ptr<gfx::extension::Backend> own;
  gfx::extension::Backend* backend = backend_.get();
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

  const float scale = options.scale > 0 ? options.scale : scale_;
  const auto recorded =
      record_display_list(options, view, backend->capabilities(), scale, false);
  if (!recorded.has_value()) {
    return std::unexpected(recorded.error());
  }
  const gfx::DisplayListRef& list = *recorded;
  const gfx::Rect area = list->bounds();
  // fonts the recording loaded (fallbacks) for the window's backend too
  if (own == nullptr) {
    add_fonts(text);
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
                       palette_.get(look::ColorRole::panel_background));
  backend->render(*list, {-area.x0, -area.y0});
  backend->end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported, "the backend gives no CPU pixels");
  }
  return bitmap_of(*pixels);
}

// The frame shown last (specification 19.1, level b).
std::expected<gfx::Bitmap, Error> Window::capture_frame_now() {
  if (frame_count_ == 0) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  // a frame the platform rendered (phase G): what it shows
  if (platform_window_ != nullptr && platform_window_->draws_lists()) {
    const auto shown = platform_window_->read_shown_frame();
    if (!shown.has_value()) {
      return std::unexpected(shown.error());
    }
    return bitmap_of(gfx::extension::CpuPixels{
        .width = shown->width,
        .height = shown->height,
        .stride = static_cast<std::size_t>(shown->width) * 4,
        .format = gfx::extension::PixelFormat::rgba8_premul,
        .bytes = shown->rgba});
  }
  if (surface_ == nullptr) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  const std::optional<gfx::extension::CpuPixels> pixels = surface_->pixels();
  if (!pixels.has_value()) {
    return failure(ErrorCode::not_supported,
                   "the window's surface has no CPU pixels");
  }
  return bitmap_of(*pixels);
}

}  // namespace ngui
