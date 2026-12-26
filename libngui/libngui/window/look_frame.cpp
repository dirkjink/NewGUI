// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/window/private/look_frame.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <optional>
#include <utility>

namespace ngui::details {

namespace {

// NewGUI (18.9): what a press on a frame's \a region that resizes does in
// the window system; nullopt for a region that is no border or corner.
std::optional<platform::extension::WindowFrameHit> resize_hit(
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

void LookFrame::set(std::shared_ptr<const look::ControlLook> look,
                    std::unique_ptr<look::WindowDecorator> decorator) {
  // the old frame goes before the look that made it
  decorator_ = std::move(decorator);
  look_ = std::move(look);
}

void LookFrame::remove() {
  decorator_.reset();
  look_.reset();
  tracking_.reset();
  cursor_.reset();
}

gfx::Rect LookFrame::outer(gfx::Rect content) const {
  if (decorator_ == nullptr) {
    return content;
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {content.x0 + bounds.x0, content.y0 + bounds.y0,
          content.x0 + bounds.x1, content.y0 + bounds.y1};
}

gfx::Point LookFrame::content_offset() const {
  if (decorator_ == nullptr) {
    return {0, 0};
  }
  const gfx::Rect bounds = decorator_->bounds();
  return {-bounds.x0, -bounds.y0};
}

void LookFrame::to_content(Message* message) const {
  if (decorator_ == nullptr || !message->has_point("where")) {
    return;
  }
  const gfx::Point offset = content_offset();
  const gfx::Point where = message->get_point("where", {0, 0});
  (void)message->replace_point("where",
                               {where.x - offset.x, where.y - offset.y});
}

platform::extension::WindowFrameLayout LookFrame::layout(gfx::Size size) const {
  platform::extension::WindowFrameLayout layout;
  layout.content_offset = content_offset();
  layout.content_size = size;
  const gfx::Point offset = layout.content_offset;
  const auto moved = [offset](const gfx::Rect& area) {
    return gfx::Rect{area.x0 + offset.x, area.y0 + offset.y, area.x1 + offset.x,
                     area.y1 + offset.y};
  };
  for (const gfx::Rect& area : decorator_->footprint()) {
    layout.shape.push_back(moved(area));
  }
  // the mouse only on the frame and the content, not on a shadow
  // around them (18.16)
  layout.input = layout.shape;
  layout.input.push_back(moved({0, 0, size.w, size.h}));
  // for a window system that moves and resizes by itself (Wayland):
  // the buttons for the window, the corner resizes, the rest moves
  using Region = look::WindowDecorator::Region;
  for (const Region region :
       {Region::close_button, Region::zoom_button, Region::minimize_button}) {
    const gfx::Rect button = decorator_->button_rect(region);
    if (button.x1 > button.x0 && button.y1 > button.y0) {
      layout.areas.push_back(
          {.rect = moved(button),
           .hit = platform::extension::WindowFrameHit::normal});
    }
  }
  if (const gfx::Rect corner = decorator_->resize_rect();
      corner.x1 > corner.x0 && corner.y1 > corner.y0) {
    layout.areas.push_back(
        {.rect = moved(corner),
         .hit = platform::extension::WindowFrameHit::resize_bottom_right});
  }
  // NewGUI (18.9): the borders and corners that resize, before the
  // frame's parts that move
  if (decorator_->is_resizable()) {
    for (const look::WindowDecorator::ResizeArea& area :
         decorator_->resize_areas()) {
      if (const std::optional<platform::extension::WindowFrameHit> hit =
              resize_hit(area.region)) {
        layout.areas.push_back({.rect = moved(area.rect), .hit = *hit});
      }
    }
  }
  for (const gfx::Rect& area : layout.shape) {
    layout.areas.push_back(
        {.rect = area, .hit = platform::extension::WindowFrameHit::move});
  }
  return layout;
}

gfx::DisplayListRef LookFrame::draw(const gfx::DisplayListRef& content,
                                    gfx::Size size,
                                    const DrawEnvironment& environment) const {
  const gfx::Rect window = outer({0, 0, size.w, size.h});
  const gfx::Point offset = content_offset();
  gfx::Canvas canvas({0, 0, window.width(), window.height()});
  look::DrawContext context{.canvas = canvas,
                            .caps = environment.caps,
                            .palette = environment.palette,
                            .text = environment.text,
                            .scale = environment.scale};
  canvas.save();
  canvas.translate(offset.x, offset.y);
  decorator_->draw(context);
  canvas.restore();
  if (content != nullptr) {
    // the content leaves out what the frame covers (a document window's
    // resize knob), as Haiku's footprint does
    canvas.save();
    if (const gfx::Rect cutout = decorator_->content_cutout();
        cutout.x1 > cutout.x0) {
      canvas.clip_out_rect({cutout.x0 + offset.x, cutout.y0 + offset.y,
                            cutout.x1 + offset.x, cutout.y1 + offset.y});
    }
    // NewGUI: cut to the frame's rounded corners (18.16)
    if (const gfx::RRect shape = decorator_->content_shape();
        !shape.rect.is_empty()) {
      canvas.clip_rrect(
          {.rect = {shape.rect.x0 + offset.x, shape.rect.y0 + offset.y,
                    shape.rect.x1 + offset.x, shape.rect.y1 + offset.y},
           .radii = shape.radii});
    }
    canvas.draw_list(content, offset);
    canvas.restore();
  }
  return canvas.finish();
}

}  // namespace ngui::details
