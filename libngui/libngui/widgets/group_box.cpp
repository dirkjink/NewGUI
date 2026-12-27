// SPDX-FileCopyrightText: 2001-2022 Haiku, Inc. All Rights Reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/Box.cpp (commit b1d497bb69),
// without archiving and scripting. NewGUI:
// - Sizes and the layout data are pixel counts (Haiku's plus 1); the label
//   box and the border are drawn on Haiku's pixels.
// - The label view is added outside the layout (View::attach_child()), and
//   set_layout() keeps it out; do_layout() therefore does not take it out and
//   put it back.
// - draw() clips the label out with Canvas::clip_out_rect(); the label is
//   bold (Haiku sets be_bold_font), measured with TextSystem::get_default().
// - The view color is the panel background, or the parent's when attached
//   (adopt_parent_colors()).
// - A look that fills groups (ControlLook::group_background(), specification
//   18.11) gets a fancy box with its label above the surface, or inside it
//   (ControlLook::group_label_insets()), the child
//   spaced by the look's group frame insets; the children but the label
//   view lie on the surface (child_surface()).

#include <libngui/widgets/group_box.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

GroupBox::GroupBox(gfx::Rect frame, std::string_view name,
                   ResizingMode resizing_mode, ViewFlags flags,
                   BorderStyle border)
    : View(frame, name, resizing_mode,
           flags | ViewFlag::will_draw | ViewFlag::frame_events),
      style_(border) {
  init_object();
}

GroupBox::GroupBox(std::string_view name, ViewFlags flags, BorderStyle border,
                   std::unique_ptr<View> child)
    : View(name, flags | ViewFlag::will_draw | ViewFlag::frame_events),
      style_(border) {
  init_object();

  if (child) {
    add_child(std::move(child));
  }
}

GroupBox::GroupBox(BorderStyle border, std::unique_ptr<View> child)
    : View(std::string_view{}, ViewFlag::will_draw | ViewFlag::frame_events |
                                   ViewFlag::navigable_jump),
      style_(border) {
  init_object();

  if (child) {
    add_child(std::move(child));
  }
}

GroupBox::~GroupBox() { (void)clear_label(); }

void GroupBox::set_border(BorderStyle border) {
  if (border == style_) {
    return;
  }

  style_ = border;

  invalidate();
  // NewGUI: the children lie on the surface of a fancy box or not (18.11)
  ngui::details::invalidate_descendants(*this);
  invalidate_layout();
}

BorderStyle GroupBox::border() const { return style_; }

float GroupBox::top_border_offset() {
  validate_layout_data();

  if (!label_.empty() || label_view_ != nullptr) {
    // NewGUI: a filled box has its label above it or in it (18.11)
    if (layout_data_.label_inside) {
      return 0;
    }
    if (layout_data_.surface) {
      return layout_data_.label_height;
    }
    return (layout_data_.label_box.height() - 1) / 2;
  }

  return 0;
}

gfx::Rect GroupBox::inner_frame() {
  validate_layout_data();

  gfx::Rect frame(bounds());
  frame.x0 += layout_data_.inset_left;
  frame.y0 += layout_data_.inset_top;
  frame.x1 -= layout_data_.inset_right;
  frame.y1 -= layout_data_.inset_bottom;

  return frame;
}

void GroupBox::set_label(std::string_view string) {
  // copied first: the view may point into the label or into the label
  // view, which go now
  std::string label(string);
  (void)clear_label();

  label_ = std::move(label);

  invalidate();
  invalidate_layout();
}

std::unique_ptr<View> GroupBox::set_label(std::unique_ptr<View> view_label) {
  // NewGUI: the old label view goes back to the caller (ADR-138; Haiku deleted
  // it)
  std::unique_ptr<View> old = clear_label();

  // NewGUI: the attach hooks of the label view and layout_invalidated() may
  // destroy this group box; then nothing is touched afterwards.
  const ngui::details::ViewWatch watch(this);
  if (view_label) {
    view_label->move_to({10.0F, 0.0F});
    // NewGUI: not into the layout
    View* const added = attach_child(std::move(view_label), child_at(0));
    if (watch.destroyed()) {
      return old;
    }
    label_view_ = added;
    layout_data_.valid = false;
    place_label_view();
    if (watch.destroyed()) {
      return old;
    }
  }

  invalidate_layout();
  if (watch.destroyed()) {
    return old;
  }
  invalidate();
  return old;
}

const std::string& GroupBox::label() const { return label_; }

View* GroupBox::label_view() { return label_view_; }

const View* GroupBox::label_view() const { return label_view_; }

void GroupBox::draw(look::DrawContext& context) {
  validate_layout_data();

  gfx::Canvas& canvas = context.canvas;
  canvas.save();

  gfx::Rect label_box{0, 0, 1, 1};
  if (!label_.empty()) {
    label_box = layout_data_.label_box;
    // NewGUI: a label in the frame lies on the surface, not across a line
    if (!layout_data_.label_inside) {
      canvas.clip_out_rect(label_box);
    }
  } else if (label_view_ != nullptr) {
    label_box = label_view_->bounds();
  }

  switch (style_) {
    case BorderStyle::fancy:
      draw_fancy(context, label_box);
      break;

    case BorderStyle::plain:
      draw_plain(context, label_box);
      break;

    default:
      break;
  }

  canvas.restore();

  if (!label_.empty()) {
    const text::FontHeight font_height =
        details::ViewText::height(context.font, context.text, font_role());

    // offset label up by 1/6 the font height
    const float line_height = font_height.ascent + font_height.descent;
    const float y_offset = std::round(line_height / 6.0F);

    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::panel_text)};
    const text::ShapedText shaped = details::ViewText::shape(
        context.font, context.text, label_, font_role());
    const gfx::Point where =
        layout_data_.label_inside
            ? gfx::Point{label_box.x0,
                         label_box.y0 + std::ceil(font_height.ascent)}
            : gfx::Point{10.0F, font_height.ascent - y_offset};
    shaped.draw(canvas, where, paint);
  }
}

void GroupBox::attached_to_window() {
  View::attached_to_window();

  // adopt_parent_colors(); the system colors are already set
  if (parent() != nullptr && parent()->view_color().has_value()) {
    adopt_parent_colors();
  }
  // NewGUI: the window's look may put the label inside and want another font
  // for it (18.11)
  set_font_role(look().group_label_font_role());
  layout_data_.valid = false;
  place_label_view();
}

void GroupBox::message_received(Message* message) {
  if (message->what == msg_look_changed) {
    set_font_role(look().group_label_font_role());
    layout_data_.valid = false;
    place_label_view();
  }
  View::message_received(message);
}

// A box without layout support puts its label view where the look wants it;
// with it, do_layout() does.
void GroupBox::place_label_view() {
  if (label_view_ == nullptr || flags().has(ViewFlag::supports_layout)) {
    return;
  }
  const bool was_inside = layout_data_.label_inside;
  validate_layout_data();
  if (was_inside || layout_data_.label_inside) {
    label_view_->move_to(
        {layout_data_.label_box.x0, layout_data_.label_box.y0});
  }
}

void GroupBox::frame_resized(float width, float height) {
  View::frame_resized(width, height);

  // NewGUI: the whole view is recorded anew (11.4), no invalid areas.
  if (style_ != BorderStyle::none) {
    invalidate();
  }
}

void GroupBox::resize_to_preferred() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  // make sure the box don't get smaller than it already is
  width = std::max(width, bounds().width());
  height = std::max(height, bounds().height());

  View::resize_to(width, height);
}

void GroupBox::get_preferred_size(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    *width = layout_data_.preferred.w;
  }
  if (height != nullptr) {
    *height = layout_data_.preferred.h;
  }
}

gfx::Size GroupBox::min_size() {
  validate_layout_data();

  gfx::Size size =
      ((get_layout() != nullptr) ? get_layout()->min_size() : layout_data_.min);
  size.w = std::max(size.w, layout_data_.min.w);
  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size GroupBox::max_size() {
  validate_layout_data();

  const gfx::Size size =
      ((get_layout() != nullptr) ? get_layout()->max_size() : layout_data_.max);
  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size GroupBox::preferred_size() {
  validate_layout_data();

  const gfx::Size size =
      ((get_layout() != nullptr) ? get_layout()->preferred_size()
                                 : layout_data_.preferred);
  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

layout::Alignment GroupBox::layout_alignment() {
  validate_layout_data();

  const layout::Alignment alignment =
      ((get_layout() != nullptr) ? get_layout()->alignment()
                                 : layout_data_.alignment);
  return layout::LayoutUtils::compose_alignment(explicit_alignment(),
                                                alignment);
}

layout::Layout* GroupBox::set_layout(std::unique_ptr<layout::Layout> layout) {
  // NewGUI: the label view stays out of the layout; View::set_layout()
  // adds all children. The hooks that removing, setting and attaching run
  // may destroy this group box; then nothing is touched afterwards.
  const ngui::details::ViewWatch watch(this);
  std::unique_ptr<View> label_view;
  if (label_view_ != nullptr) {
    label_view = remove_child(label_view_);
    if (watch.destroyed()) {
      return nullptr;
    }
  }

  layout::Layout* result = View::set_layout(std::move(layout));
  if (watch.destroyed()) {
    return nullptr;
  }

  if (label_view != nullptr) {
    disable_layout_invalidation();
    View* const added = attach_child(std::move(label_view), child_at(0));
    if (watch.destroyed()) {
      return nullptr;
    }
    label_view_ = added;
    enable_layout_invalidation();
  }

  return result;
}

void GroupBox::invalidate_layout(bool descendants) {
  // A label view that a program took out through the child interface is no
  // child any more, and label_view_ must not outlive that (the invariant at
  // View::remove_child(), which ends with this call).
  if (label_view_ != nullptr && label_view_->parent() != this) {
    label_view_ = nullptr;
    layout_data_.valid = false;
  }
  View::invalidate_layout(descendants);
}

void GroupBox::layout_invalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void GroupBox::do_layout() {
  // Bail out, if we shan't do layout.
  if (!flags().has(ViewFlag::supports_layout)) {
    return;
  }

  const layout::Layout* layout = get_layout();

  // If the user set a layout, let the base class version call its hook.
  // NewGUI: the label view is not in the layout, so it need not be taken
  // out and put back.
  if (layout != nullptr) {
    View::do_layout();
  }

  validate_layout_data();

  // Even if the user set a layout, restore label view to it's
  // desired position.

  // layout the label view
  if (label_view_ != nullptr) {
    label_view_->move_to(
        {layout_data_.label_box.x0, layout_data_.label_box.y0});
    label_view_->resize_to(layout_data_.label_box.width(),
                           layout_data_.label_box.height());
  }

  // If we have layout return here and do not layout the child
  if (layout != nullptr) {
    return;
  }

  // layout the child
  View* child = content_child();
  if (child != nullptr) {
    const gfx::Rect frame = inner_frame();
    if (child->flags().has(ViewFlag::supports_layout)) {
      layout::LayoutUtils::align_in_frame(child, frame);
    } else {
      child->move_to({frame.x0, frame.y0});
    }
  }
}

void GroupBox::init_object() {
  label_.clear();
  label_view_ = nullptr;
  layout_data_ = LayoutData();

  // Haiku's be_bold_font, as long as the program sets no font; NewGUI: or
  // what the look wants
  set_font_role(look().group_label_font_role());

  // Haiku's AdoptSystemColors()
  set_view_color(look::ColorRole::panel_background);
}

void GroupBox::draw_plain(look::DrawContext& context,
                          gfx::Rect /* label_box*/) {
  gfx::Rect rect = bounds();
  rect.y0 += top_border_offset();
  // the last pixels at the right and at the bottom
  const float right = rect.x1 - 1;
  const float bottom = rect.y1 - 1;

  const gfx::Color view_color = this->view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));

  if (rect.height() == 1.0F || rect.width() == 1.0F) {
    // used as separator
    gfx::details::draw_pixel_line(
        context.canvas, rect.left_top(), {right, bottom},
        look::tint_color(view_color, look::darken2_tint));
  } else {
    // used as box
    const gfx::Color light = look::tint_color(view_color, look::lighten1_tint);
    const gfx::Color shadow = look::tint_color(view_color, look::darken1_tint);
    using gfx::details::pixel_line;
    const std::array lines = {
        pixel_line({rect.x0, bottom}, {rect.x0, rect.y0}, light),
        pixel_line({rect.x0 + 1.0F, rect.y0}, {right, rect.y0}, light),
        pixel_line({rect.x0 + 1.0F, bottom}, {right, bottom}, shadow),
        pixel_line({right, bottom - 1.0F}, {right, rect.y0 + 1.0F}, shadow)};
    gfx::details::draw_pixel_lines(context.canvas, lines);
  }
}

void GroupBox::draw_fancy(look::DrawContext& context,
                          gfx::Rect /* label_box*/) {
  gfx::Rect frame = bounds();
  frame.y0 += top_border_offset();

  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  if (frame.height() == 2.0F) {
    // used as horizontal separator
    look().draw_group_frame(context, frame, base, look::Border::top);
  } else if (frame.width() == 2.0F) {
    // used as vertical separator
    look().draw_group_frame(context, frame, base, look::Border::left);
  } else {
    // used as box
    look().draw_group_frame(context, frame, base);
  }
}

std::optional<gfx::Color> GroupBox::child_surface(
    const View& child, const look::Palette& palette) const {
  if (style_ != BorderStyle::fancy) {
    return std::nullopt;
  }
  // the label view lies above the surface, on the box's own background, unless
  // the look puts it inside
  if (&child == label_view_ &&
      !look().group_label_insets(text::TextSystem::get_default()).has_value()) {
    return std::nullopt;
  }
  return look().group_background(palette);
}

std::unique_ptr<View> GroupBox::clear_label() {
  std::unique_ptr<View> removed;
  if (!label_.empty()) {
    label_.clear();
  } else if (label_view_ != nullptr) {
    removed = label_view_->remove_self();
    label_view_ = nullptr;
  }
  return removed;
}

View* GroupBox::content_child() {
  for (std::int32_t i = 0; i < count_children(); i++) {
    View* view = child_at(i);
    if (view != label_view_) {
      return view;
    }
  }

  return nullptr;
}

float GroupBox::put_label_inside(float label_height) {
  const text::TextSystem& text = text::TextSystem::get_default();
  const std::optional<look::Insets> room = look().group_label_insets(text);
  if (!room.has_value()) {
    return 0;
  }
  const float width = label_view_ != nullptr
                          ? layout_data_.label_box.width()
                          : std::ceil(details::ViewText::width(
                                own_font(), text, label_, font_role()));
  layout_data_.label_inside = true;
  layout_data_.label_box = {room->left, room->top, room->left + width,
                            room->top + label_height};
  layout_data_.inset_top = room->top + label_height + room->bottom;
  return room->right;
}

void GroupBox::validate_layout_data() {
  if (layout_data_.valid) {
    return;
  }

  // compute the label box, width and height
  bool label = true;
  float label_height = 0;  // height of the label (pixel count)
  if (!label_.empty()) {
    // leave 6 pixels of the frame, and have a gap of 4 pixels between
    // the frame and the text on either side
    const text::TextSystem& text = text::TextSystem::get_default();
    const text::FontHeight font_height =
        details::ViewText::height(own_font(), text, font_role());
    layout_data_.label_box = {
        6.0F, 0,
        15.0F + details::ViewText::width(own_font(), text, label_, font_role()),
        std::ceil(font_height.ascent) + 1};
    label_height = std::ceil(font_height.ascent + font_height.descent) + 1;
  } else if (label_view_ != nullptr) {
    // the label view is placed at (10, 0) at its preferred size
    const gfx::Size size = label_view_->preferred_size();
    layout_data_.label_box = {10, 0, 10 + size.w, size.h};
    label_height = size.h;
  } else {
    label = false;
  }
  layout_data_.label_height = label ? label_height : 0;

  // border; NewGUI: a look that fills groups (18.11) puts the label above
  // the surface, or inside it (group_label_insets()), and spaces the child from
  // its edges by its frame insets
  float label_room_right = 0;  // of a label inside
  layout_data_.label_inside = false;
  layout_data_.surface = style_ == BorderStyle::fancy &&
                         look().group_background(palette()).has_value();
  if (layout_data_.surface) {
    const look::Insets insets = look().frame_insets(
        text::TextSystem::get_default(), look::FrameType::group, {});
    layout_data_.inset_left = insets.left;
    layout_data_.inset_top = label_height + insets.top;
    layout_data_.inset_right = insets.right;
    layout_data_.inset_bottom = insets.bottom;
    if (label) {
      label_room_right = put_label_inside(label_height);
    }
  } else {
    switch (style_) {
      case BorderStyle::plain:
        layout_data_.inset_left = layout_data_.inset_top = 1;
        layout_data_.inset_right = layout_data_.inset_bottom = 1;
        break;
      case BorderStyle::fancy:
        layout_data_.inset_left = layout_data_.inset_top = 3;
        layout_data_.inset_right = layout_data_.inset_bottom = 3;
        break;
      case BorderStyle::none:
      default:
        layout_data_.inset_left = layout_data_.inset_top = 0;
        layout_data_.inset_right = layout_data_.inset_bottom = 0;
        break;
    }
  }

  // if there's a label, the top inset will be dictated by the label
  if (!layout_data_.surface && label && label_height > layout_data_.inset_top) {
    layout_data_.inset_top = label_height;
  }

  // total number of pixel the border adds
  const float add_width = layout_data_.inset_left + layout_data_.inset_right;
  const float add_height = layout_data_.inset_top + layout_data_.inset_bottom;

  // compute the minimal width induced by the label (NewGUI: pixel counts)
  float min_width = 0.0F;
  if (layout_data_.label_inside) {
    min_width = layout_data_.label_box.x1 + label_room_right;
  } else if (label) {
    min_width = layout_data_.label_box.x1 + layout_data_.inset_right;
  } else {
    min_width = add_width;
  }

  layout::Alignment alignment{.horizontal = layout::HorizontalAlignment::center,
                              .vertical = layout::VerticalAlignment::middle};

  // finally consider the child constraints, if we shall support layout
  View* child = content_child();
  if ((child != nullptr) && child->flags().has(ViewFlag::supports_layout)) {
    gfx::Size min = child->min_size();
    gfx::Size max = child->max_size();
    gfx::Size preferred = child->preferred_size();

    min.w += add_width;
    min.h += add_height;
    preferred.w += add_width;
    preferred.h += add_height;
    max.w = layout::LayoutUtils::add_distances(max.w, add_width);
    max.h = layout::LayoutUtils::add_distances(max.h, add_height);

    min.w = std::max(min.w, min_width);
    layout::LayoutUtils::fix_size_constraints(min, max, preferred);

    layout_data_.min = min;
    layout_data_.max = max;
    layout_data_.preferred = preferred;

    const layout::Alignment child_alignment = child->layout_alignment();
    if (child_alignment.horizontal ==
        layout::HorizontalAlignment::use_full_width) {
      alignment.horizontal = layout::HorizontalAlignment::use_full_width;
    }
    if (child_alignment.vertical ==
        layout::VerticalAlignment::use_full_height) {
      alignment.vertical = layout::VerticalAlignment::use_full_height;
    }

    layout_data_.alignment = alignment;
  } else {
    layout_data_.min = {min_width, add_height};
    layout_data_.max = {layout::size_unlimited, layout::size_unlimited};
    layout_data_.preferred = layout_data_.min;
    layout_data_.alignment = alignment;
  }

  layout_data_.valid = true;
  reset_layout_invalidation();
}

void GroupBox::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::group;
  if (info->name.empty()) {
    info->name = label();
  }
}

}  // namespace ngui::widgets
