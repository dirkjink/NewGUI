/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of View that handles the drawing of a view: invalidation, its font
// and colors, the view bitmap, recording, snapshots, the drag message and the
// recording of the tree. The other parts are in view.cpp and the other
// view_*.cpp files.

#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_pictures.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <cassert>
#include <cmath>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// The font of \a role (be_plain_font, be_bold_font, be_fixed_font).
text::Font role_font(text::FontRole role) {
  switch (role) {
    case text::FontRole::bold:
      return text::Font::bold();
    case text::FontRole::fixed:
      return text::Font::fixed();
    default:
      return text::Font::plain();
  }
}

}  // namespace

bool View::is_printing() const {
  return window_ != nullptr && window_->printing_;
}

void View::draw(look::DrawContext& /*unused*/) {}

void View::draw_after_children(look::DrawContext& /*unused*/) {}

void View::invalidate() {
  list_.reset();
  list_after_children_.reset();
  damage(frame_);
}

void View::damage(const gfx::Rect& rect) {
  // \a rect is in the parent's coordinates; the window collects the
  // areas of the next frame in those of the view's surface.
  if (window_ == nullptr) {
    return;
  }
  if (parent_ != nullptr) {
    window_->add_dirty(root(), parent_->convert_to_window(rect));
  } else {
    // the root: its frame is the surface, from its origin
    window_->add_dirty(this, {rect.x0 - frame_.x0, rect.y0 - frame_.y0,
                              rect.x1 - frame_.x0, rect.y1 - frame_.y0});
  }
}

const View* View::root() const {
  const View* view = this;
  while (view->parent_ != nullptr) {
    view = view->parent_;
  }
  return view;
}

bool View::is_surface_root() const {
  // The root of the window's content area or of one of its popups.
  return parent_ == nullptr && window_ != nullptr;
}

bool View::is_valid() const { return list_ != nullptr; }

void View::set_font(const text::Font& font, text::FontModeFlags mode) {
  // Haiku's SetFont(): the parts \a mode names; NewGUI's fonts have the
  // family and style, the face, the size, the spacing and false bold
  text::Font changed = font_.value_or(role_font(font_role_));
  if (mode.has(text::FontMode::family_and_style)) {
    std::string family;
    std::string style;
    family = font.family();
    style = font.style();
    (void)changed.set_family_and_style(family, style);
  }
  if (mode.has(text::FontMode::face)) {
    (void)changed.set_face(font.face());
  }
  if (mode.has(text::FontMode::size)) {
    changed.set_size(font.size());
  }
  if (mode.has(text::FontMode::spacing)) {
    changed.set_spacing(font.spacing());
  }
  if (mode.has(text::FontMode::false_bold_width)) {
    changed.set_false_bold_width(font.false_bold_width());
  }
  if (font_.has_value() && *font_ == changed) {
    return;
  }
  font_ = std::move(changed);
  invalidate();
  // the text's size changes the view's (Haiku relayouts on the next
  // frame too); a view whose sizes were never asked for through the
  // layout drops what it measured all the same. NewGUI: the last step,
  // since layout_invalidated() is a hook that may take the view out of its
  // parent and destroy it; nothing here touches the view afterwards.
  if (min_max_valid_) {
    invalidate_layout();
  } else {
    layout_invalidated(false);
  }
}

const text::Font* View::own_font() const {
  return font_.has_value() ? &*font_ : nullptr;
}

void View::set_font_role(text::FontRole role) { font_role_ = role; }

text::FontRole View::font_role() const { return font_role_; }

text::Font View::font() const { return font_.value_or(role_font(font_role_)); }

void View::set_font_size(float size) {
  text::Font font;
  font.set_size(size);
  set_font(font, text::FontMode::size);
}

text::FontHeight View::font_height() const {
  // without a font of its own its font role, as the look measures
  const text::TextSystem& text = text::TextSystem::get_default();
  return font_.has_value() ? text.height(font_->spec())
                           : text.height(font_role_);
}

float View::string_width(std::string_view string) const {
  const text::TextSystem& text = text::TextSystem::get_default();
  return font_.has_value() ? text.string_width(string, font_->spec())
                           : text.string_width(string, font_role_);
}

void View::set_view_color(std::optional<gfx::Color> color) {
  if (color.has_value()) {
    // Only a color enters (ADR-138): its components are clamped, and one
    // that is not a number, which has no nearest value, keeps the old color.
    color = color->normalized();
    if (!color.has_value()) {
      return;
    }
  }
  if (color != view_color_ || view_ui_color_.has_value()) {
    invalidate();
  }
  view_color_ = color;
  view_ui_color_.reset();
  // The tint belongs to the UI color: without one, view_color_role() reports
  // no tint instead of the one of a UI color set earlier.
  view_ui_tint_ = look::no_tint;
  colors_set_ = true;
}

std::optional<gfx::Color> View::view_color() const {
  if (view_ui_color_.has_value()) {
    // in the colors of the frame being drawn, on the surface of its group
    return look::tint_color(palette().get(*view_ui_color_), view_ui_tint_);
  }
  return view_color_;
}

void View::set_view_color(look::ColorRole which, float tint) {
  if (std::isnan(tint)) {
    // no tint: the old color stays (ADR-138)
    return;
  }
  if (view_ui_color_ != which || view_ui_tint_ != tint) {
    invalidate();
  }
  view_ui_color_ = which;
  view_ui_tint_ = tint;
  view_color_.reset();
  colors_set_ = true;
}

std::optional<look::ColorRole> View::view_color_role(float* tint) const {
  if (tint != nullptr) {
    *tint = view_ui_tint_;
  }
  return view_ui_color_;
}

void View::adopt_parent_colors() { adopt_view_colors(parent()); }

void View::adopt_view_colors(const View* view) {
  if (view == nullptr) {
    return;
  }
  float tint = look::no_tint;
  if (const std::optional<look::ColorRole> which =
          view->view_color_role(&tint)) {
    set_view_color(*which, tint);
  } else {
    set_view_color(view->view_color());
  }
}

bool View::has_default_colors() const { return !colors_set_; }

bool View::has_system_colors() const {
  return view_ui_color_ == look::ColorRole::panel_background &&
         view_ui_tint_ == look::no_tint;
}

gfx::Point View::left_top() const {
  const gfx::Rect bounds = this->bounds();
  return {bounds.x0, bounds.y0};
}

void View::set_view_bitmap(const gfx::Bitmap& bitmap, gfx::Rect source,
                           gfx::Rect destination, ResizingMode follow,
                           ViewBitmapTiling tiling) {
  view_bitmap_ = std::make_shared<const gfx::Bitmap>(bitmap);
  bitmap_source_ = source;
  bitmap_destination_ = destination;
  bitmap_follow_ = follow;
  bitmap_tiling_ = tiling;
  invalidate();
}

void View::set_view_bitmap(const gfx::Bitmap& bitmap, ResizingMode follow,
                           ViewBitmapTiling tiling) {
  const gfx::Rect bounds = bitmap.bounds();
  const gfx::Rect at = this->bounds();
  set_view_bitmap(
      bitmap, bounds,
      {at.x0, at.y0, at.x0 + bounds.width(), at.y0 + bounds.height()}, follow,
      tiling);
}

void View::clear_view_bitmap() {
  if (view_bitmap_ == nullptr) {
    return;
  }
  view_bitmap_.reset();
  invalidate();
}

void View::draw_view_bitmap(gfx::Canvas& canvas) const {
  // Haiku's app_server (View::draw()): the destination moved to the
  // view's left or top edge, then repeated across it
  gfx::Rect tile = bitmap_destination_;
  const float width = tile.width();
  const float height = tile.height();
  if (view_bitmap_ == nullptr || width <= 0 || height <= 0 ||
      bitmap_source_.width() <= 0 || bitmap_source_.height() <= 0) {
    return;
  }
  const gfx::Rect bounds = this->bounds();
  const bool across_x = bitmap_tiling_ == ViewBitmapTiling::horizontal ||
                        bitmap_tiling_ == ViewBitmapTiling::both;
  const bool across_y = bitmap_tiling_ == ViewBitmapTiling::vertical ||
                        bitmap_tiling_ == ViewBitmapTiling::both;
  // the first tile at the left or top edge: tile.x0 <= bounds.x0 < tile.x1
  if (across_x) {
    const float steps = std::floor((bounds.x0 - tile.x0) / width);
    tile = {tile.x0 + (steps * width), tile.y0, tile.x1 + (steps * width),
            tile.y1};
  }
  if (across_y) {
    const float steps = std::floor((bounds.y0 - tile.y0) / height);
    tile = {tile.x0, tile.y0 + (steps * height), tile.x1,
            tile.y1 + (steps * height)};
  }
  constexpr int max_tiles = 65536;
  int tiles = 0;
  canvas.save();
  canvas.clip_rect(bounds);
  for (float y = tile.y0; tiles < max_tiles; y += height) {
    for (float x = tile.x0; tiles < max_tiles; x += width) {
      canvas.draw_image(view_bitmap_->image(), bitmap_source_,
                        {x, y, x + width, y + height});
      tiles++;
      if (!across_x || x + width >= bounds.x1) {
        break;
      }
    }
    if (!across_y || y + height >= bounds.y1) {
      break;
    }
  }
  canvas.restore();
}

gfx::DisplayListRef View::record_own(const DrawEnvironment& environment) {
  gfx::Canvas canvas(bounds());
  if (view_ui_color_.has_value()) {
    canvas.fill_rect(bounds(),
                     gfx::Paint{.color = look::tint_color(
                                    environment.palette.get(*view_ui_color_),
                                    view_ui_tint_)});
  } else if (view_color_.has_value()) {
    canvas.fill_rect(bounds(), gfx::Paint{.color = *view_color_});
  }
  // Haiku's view bitmap: over the background, under draw()
  draw_view_bitmap(canvas);
  if (flags_.has(ViewFlag::will_draw)) {
    look::DrawContext context{.canvas = canvas,
                              .caps = environment.caps,
                              .palette = environment.palette,
                              .text = environment.text,
                              .scale = environment.scale,
                              .font = font_.has_value() ? &*font_ : nullptr,
                              .materials = environment.materials};
    draw(context);
  }
  return canvas.finish();
}

std::optional<gfx::Color> View::child_surface(
    const View& /* child*/, const look::Palette& /* palette*/) const {
  return std::nullopt;
}

look::Palette View::palette() const {
  if (parent_ == nullptr) {
    return window() != nullptr ? window()->frame_palette()
                               : look::Palette::current();
  }
  look::Palette palette = parent_->palette();
  if (const std::optional<gfx::Color> surface =
          parent_->child_surface(*this, palette)) {
    palette.set(look::ColorRole::panel_background, *surface);
  }
  return palette;
}

gfx::DisplayListRef View::record_children_over(
    const DrawEnvironment& environment) {
  gfx::Canvas canvas(bounds());
  look::DrawContext context{.canvas = canvas,
                            .caps = environment.caps,
                            .palette = environment.palette,
                            .text = environment.text,
                            .scale = environment.scale,
                            .font = font_.has_value() ? &*font_ : nullptr,
                            .materials = environment.materials};
  draw_after_children(context);
  return canvas.finish();
}

std::expected<gfx::Bitmap, Error> View::snapshot(
    const SnapshotOptions& options) {
  if (window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return details::WindowPictures::snapshot(*window(), options, this);
}

std::expected<gfx::DisplayListRef, Error> View::record(
    const SnapshotOptions& options) {
  if (window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return details::WindowPictures::record_for_export(*window(), options, this);
}

void View::drag_message(const Message& message, gfx::Rect drag_rect,
                        Handler* reply_to) {
  Window* window = this->window();
  if (window == nullptr) {
    return;
  }
  // Made before the snapshot, whose hooks may destroy the handler.
  Messenger replies(reply_to != nullptr ? reply_to : this, window);
  // NewGUI: the part of the view itself under the mouse, at scale 1. The
  // snapshot draws the pending frame first, and a hook of it may take this
  // view out of the window or destroy it: nothing is dragged then.
  const details::ViewWatch watch(this);
  std::unique_ptr<gfx::Bitmap> image;
  SnapshotOptions options;
  options.area = drag_rect;
  options.scale = 1;
  if (auto shot = snapshot(options); shot.has_value()) {
    image = std::make_unique<gfx::Bitmap>(std::move(*shot));
  }
  if (watch.left_window()) {
    return;
  }
  const gfx::Point corner = convert_to_screen({drag_rect.x0, drag_rect.y0});
  const gfx::Point mouse = window->last_mouse_.value_or(corner);
  window->start_drag(message, std::move(image),
                     {mouse.x - corner.x, mouse.y - corner.y},
                     std::move(replies));
}

void View::drag_message(const Message& message,
                        std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                        Handler* reply_to) {
  Window* window = this->window();
  if (window == nullptr) {
    return;
  }
  Handler* replies = reply_to != nullptr ? reply_to : this;
  window->start_drag(message, std::move(image), offset,
                     Messenger(replies, window));
}

gfx::DisplayListRef View::record_tree(const DrawEnvironment& environment) {
  // NewGUI: draw() and draw_after_children() are hooks. One may add or
  // remove siblings, or take its own view out of its parent and destroy
  // it: a view that is gone is not touched afterwards, and the list
  // recorded so far is what the caller gets.
  const details::ViewWatch watch(this);
  // A view that a hook took out of its parent or its window and that lives
  // on is not part of this walk any more: its children are not drawn, and it
  // gets no draw_after_children().
  const auto taken_out = [&watch] {
    return watch.left_parent() || watch.left_window();
  };
  if (list_ == nullptr) {
    gfx::DisplayListRef own = record_own(environment);
    if (watch.destroyed()) {
      return own;
    }
    list_ = std::move(own);
    if (taken_out()) {
      return list_;
    }
  }
  if (children_.empty() && !flags_.has(ViewFlag::draw_on_children)) {
    return list_;
  }

  // Put together for every frame; only references are copied (11.4).
  const gfx::Rect bounds = this->bounds();
  gfx::Canvas canvas(bounds);
  canvas.draw_list(list_, {0, 0});
  // each child that is still one when its turn comes; those added
  // meanwhile are drawn with the next frame, which adding them asks for
  details::for_each_child_still_there(watch, children_, [&](View* child) {
    if (child->hide_level_ > 0 || taken_out()) {
      return;
    }
    const gfx::Rect frame = child->frame();
    const gfx::Rect child_bounds = child->bounds();
    // a group's child on its surface (18.11)
    const std::optional<gfx::Color> surface =
        child_surface(*child, environment.palette);
    const details::ViewWatch child_watch(child);
    gfx::DisplayListRef list;
    if (surface.has_value()) {
      look::Palette inside = environment.palette;
      inside.set(look::ColorRole::panel_background, *surface);
      list = child->record_tree({.caps = environment.caps,
                                 .palette = inside,
                                 .text = environment.text,
                                 .scale = environment.scale,
                                 .materials = environment.materials});
    } else {
      list = child->record_tree(environment);
    }
    // a child that left while it was drawn is not part of the frame
    if (child_watch.destroyed() || child->parent_ != this) {
      return;
    }
    canvas.save();
    canvas.clip_rect(frame);
    canvas.draw_list(list,
                     {frame.x0 - child_bounds.x0, frame.y0 - child_bounds.y0});
    canvas.restore();
  });
  if (watch.destroyed() || taken_out()) {
    return canvas.finish();
  }
  if (flags_.has(ViewFlag::draw_on_children)) {
    if (list_after_children_ == nullptr) {
      gfx::DisplayListRef over = record_children_over(environment);
      if (watch.destroyed()) {
        return canvas.finish();
      }
      list_after_children_ = std::move(over);
    }
    canvas.draw_list(list_after_children_, {0, 0});
  }
  return canvas.finish();
}

}  // namespace ngui
