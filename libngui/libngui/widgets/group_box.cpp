/*
 * Copyright 2001-2022 Haiku, Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Box.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI (see Box.h):
 * - Sizes and the layout data are pixel counts (Haiku's plus 1); the label
 *   box and the border are drawn on Haiku's pixels.
 * - The label view is added outside the layout (BView::_AddChild()), and
 *   SetLayout() keeps it out; DoLayout() therefore does not take it out and
 *   put it back.
 * - Draw() clips the label out with Canvas::clip_out_rect(); the label is
 *   bold (Haiku sets be_bold_font), measured with TextSystem::get_default().
 * - The view color is the panel background, or the parent's when attached
 *   (AdoptParentColors()).
 * - A look that fills groups (ControlLook::group_background(), specification
 *   18.11) gets a fancy box with its label above the surface, the child
 *   spaced by the look's group frame insets; the children but the label
 *   view lie on the surface (_ChildSurface()).
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Axel Dörfler, axeld@pinc-software.de
 *      Marc Flerackers, mflerackers@androme.be
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/group_box.hpp>

#include <cmath>

#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

using compat::BPoint;
using compat::BRect;
using compat::FromBRect;

namespace {

BRect to_brect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

}  // namespace

GroupBox::GroupBox(gfx::Rect frame, std::string_view name,
                   BResizingMode resizing_mode, BViewFlags flags,
                   BBorderStyle border)
    : BView(frame, name, resizing_mode,
            flags | BViewFlag::WillDraw | BViewFlag::FrameEvents),
      style_(border) {
  init_object();
}

GroupBox::GroupBox(std::string_view name, BViewFlags flags, BBorderStyle border,
                   std::unique_ptr<BView> child)
    : BView(name, flags | BViewFlag::WillDraw | BViewFlag::FrameEvents),
      style_(border) {
  init_object();

  if (child) {
    AddChild(std::move(child));
  }
}

GroupBox::GroupBox(BBorderStyle border, std::unique_ptr<BView> child)
    : BView(std::string_view{}, BViewFlag::WillDraw | BViewFlag::FrameEvents |
                                    BViewFlag::NavigableJump),
      style_(border) {
  init_object();

  if (child) {
    AddChild(std::move(child));
  }
}

GroupBox::~GroupBox() { clear_label(); }

void GroupBox::set_border(BBorderStyle border) {
  if (border == style_) {
    return;
  }

  style_ = border;

  InvalidateLayout();
  Invalidate();
  // NewGUI: the children lie on the surface of a fancy box or not (18.11)
  detail::InvalidateDescendants(*this);
}

BBorderStyle GroupBox::border() const { return style_; }

//! This function is not part of the R5 API and is not yet finalized yet
float GroupBox::top_border_offset() {
  validate_layout_data();

  if (!label_.empty() || label_view_ != nullptr) {
    // NewGUI: a filled box has its label above it (18.11)
    if (layout_data_.surface) {
      return layout_data_.label_height;
    }
    return to_brect(layout_data_.label_box).Height() / 2;
  }

  return 0;
}

//! This function is not part of the R5 API and is not yet finalized yet
gfx::Rect GroupBox::inner_frame() {
  validate_layout_data();

  gfx::Rect frame(Bounds());
  frame.x0 += layout_data_.inset_left;
  frame.y0 += layout_data_.inset_top;
  frame.x1 -= layout_data_.inset_right;
  frame.y1 -= layout_data_.inset_bottom;

  return frame;
}

void GroupBox::set_label(std::string_view string) {
  clear_label();

  label_ = string;

  InvalidateLayout();
  Invalidate();
}

void GroupBox::set_label(std::unique_ptr<BView> view_label) {
  clear_label();

  if (view_label) {
    view_label->MoveTo({10.0f, 0.0f});
    // NewGUI: not into the layout
    label_view_ = _AddChild(std::move(view_label), ChildAt(0));
  }

  InvalidateLayout();
  Invalidate();
}

const std::string& GroupBox::label() const { return label_; }

BView* GroupBox::label_view() const { return label_view_; }

void GroupBox::Draw(look::DrawContext& context) {
  validate_layout_data();

  gfx::Canvas& canvas = context.canvas;
  canvas.save();

  gfx::Rect label_box{0, 0, 1, 1};
  if (!label_.empty()) {
    label_box = layout_data_.label_box;
    canvas.clip_out_rect(label_box);
  } else if (label_view_ != nullptr) {
    label_box = label_view_->Bounds();
  }

  switch (style_) {
    case BBorderStyle::Fancy:
      draw_fancy(context, label_box);
      break;

    case BBorderStyle::Plain:
      draw_plain(context, label_box);
      break;

    default:
      break;
  }

  canvas.restore();

  if (!label_.empty()) {
    const text::FontHeight font_height =
        detail::ViewText::Height(context.font, context.text, _FontRole());

    // offset label up by 1/6 the font height
    float line_height = font_height.ascent + font_height.descent;
    float y_offset = std::round(line_height / 6.0f);

    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::panel_text)};
    const text::ShapedText shaped = detail::ViewText::Shape(
        context.font, context.text, label_, _FontRole());
    shaped.draw(canvas, {10.0f, font_height.ascent - y_offset}, paint);
  }
}

void GroupBox::AttachedToWindow() {
  BView::AttachedToWindow();

  // AdoptParentColors(); the system colors are already set
  if (Parent() != nullptr && Parent()->ViewColor().has_value()) {
    AdoptParentColors();
  }
}

void GroupBox::FrameResized(float width, float height) {
  BView::FrameResized(width, height);

  // NewGUI: the whole view is recorded anew (11.4), no invalid areas.
  if (style_ != BBorderStyle::None) {
    Invalidate();
  }
}

void GroupBox::ResizeToPreferred() {
  float width, height;
  GetPreferredSize(&width, &height);

  // make sure the box don't get smaller than it already is
  if (width < Bounds().width()) {
    width = Bounds().width();
  }
  if (height < Bounds().height()) {
    height = Bounds().height();
  }

  BView::ResizeTo(width, height);
}

void GroupBox::GetPreferredSize(float* width, float* height) {
  validate_layout_data();

  if (width) {
    *width = layout_data_.preferred.w;
  }
  if (height) {
    *height = layout_data_.preferred.h;
  }
}

gfx::Size GroupBox::MinSize() {
  validate_layout_data();

  gfx::Size size = (GetLayout() ? GetLayout()->min_size() : layout_data_.min);
  if (size.w < layout_data_.min.w) {
    size.w = layout_data_.min.w;
  }
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size GroupBox::MaxSize() {
  validate_layout_data();

  gfx::Size size = (GetLayout() ? GetLayout()->max_size() : layout_data_.max);
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

gfx::Size GroupBox::PreferredSize() {
  validate_layout_data();

  gfx::Size size =
      (GetLayout() ? GetLayout()->preferred_size() : layout_data_.preferred);
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(), size);
}

BAlignment GroupBox::LayoutAlignment() {
  validate_layout_data();

  BAlignment alignment =
      (GetLayout() ? GetLayout()->alignment() : layout_data_.alignment);
  return layout::LayoutUtils::compose_alignment(ExplicitAlignment(), alignment);
}

layout::Layout* GroupBox::SetLayout(std::unique_ptr<layout::Layout> layout) {
  // NewGUI: the label view stays out of the layout; BView::SetLayout()
  // adds all children.
  std::unique_ptr<BView> label_view;
  if (label_view_ != nullptr) {
    label_view = RemoveChild(label_view_);
  }

  layout::Layout* result = BView::SetLayout(std::move(layout));

  if (label_view != nullptr) {
    DisableLayoutInvalidation();
    label_view_ = _AddChild(std::move(label_view), ChildAt(0));
    EnableLayoutInvalidation();
  }

  return result;
}

void GroupBox::LayoutInvalidated(bool /* descendants*/) {
  layout_data_.valid = false;
}

void GroupBox::DoLayout() {
  // Bail out, if we shan't do layout.
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    return;
  }

  layout::Layout* layout = GetLayout();

  // If the user set a layout, let the base class version call its hook.
  // NewGUI: the label view is not in the layout, so it need not be taken
  // out and put back.
  if (layout != nullptr) {
    BView::DoLayout();
  }

  validate_layout_data();

  // Even if the user set a layout, restore label view to it's
  // desired position.

  // layout the label view
  if (label_view_ != nullptr) {
    label_view_->MoveTo({layout_data_.label_box.x0, layout_data_.label_box.y0});
    label_view_->ResizeTo(layout_data_.label_box.width(),
                          layout_data_.label_box.height());
  }

  // If we have layout return here and do not layout the child
  if (layout != nullptr) {
    return;
  }

  // layout the child
  BView* child = content_child();
  if (child != nullptr) {
    gfx::Rect frame = inner_frame();
    if (child->Flags().has(BViewFlag::SupportsLayout)) {
      layout::LayoutUtils::align_in_frame(child, frame);
    } else {
      child->MoveTo({frame.x0, frame.y0});
    }
  }
}

// #pragma mark - private

void GroupBox::init_object() {
  label_.clear();
  label_view_ = nullptr;
  layout_data_ = LayoutData();

  // Haiku's be_bold_font, as long as the program sets no font
  _SetFontRole(text::FontRole::bold);

  // Haiku's AdoptSystemColors()
  SetViewUIColor(look::ColorRole::panel_background);
}

void GroupBox::draw_plain(look::DrawContext& context,
                          gfx::Rect /* label_box*/) {
  compat::CompatView view(context);
  BRect rect = to_brect(Bounds());
  rect.top += top_border_offset();

  float light_tint;
  float shadow_tint;
  light_tint = compat::B_LIGHTEN_1_TINT;
  shadow_tint = compat::B_DARKEN_1_TINT;

  const compat::rgb_color view_color = compat::ToRgbColor(ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background)));

  if (rect.Height() == 0.0f || rect.Width() == 0.0f) {
    // used as separator
    compat::rgb_color shadow =
        compat::tint_color(view_color, compat::B_DARKEN_2_TINT);

    view.SetHighColor(shadow);
    view.StrokeLine(rect.LeftTop(), rect.RightBottom());
  } else {
    // used as box
    compat::rgb_color light = compat::tint_color(view_color, light_tint);
    compat::rgb_color shadow = compat::tint_color(view_color, shadow_tint);

    view.BeginLineArray(4);
    view.AddLine(BPoint(rect.left, rect.bottom), BPoint(rect.left, rect.top),
                 light);
    view.AddLine(BPoint(rect.left + 1.0f, rect.top),
                 BPoint(rect.right, rect.top), light);
    view.AddLine(BPoint(rect.left + 1.0f, rect.bottom),
                 BPoint(rect.right, rect.bottom), shadow);
    view.AddLine(BPoint(rect.right, rect.bottom - 1.0f),
                 BPoint(rect.right, rect.top + 1.0f), shadow);
    view.EndLineArray();
  }
}

void GroupBox::draw_fancy(look::DrawContext& context,
                          gfx::Rect /* label_box*/) {
  BRect rect = to_brect(Bounds());
  rect.top += top_border_offset();

  const gfx::Color base = ViewColor().value_or(
      context.palette.get(look::ColorRole::panel_background));
  gfx::Rect frame = FromBRect(rect);
  if (rect.Height() == 1.0f) {
    // used as horizontal separator
    Look().draw_group_frame(context, frame, base, look::Border::top);
  } else if (rect.Width() == 1.0f) {
    // used as vertical separator
    Look().draw_group_frame(context, frame, base, look::Border::left);
  } else {
    // used as box
    Look().draw_group_frame(context, frame, base);
  }
}

std::optional<gfx::Color> GroupBox::_ChildSurface(
    const BView& child, const look::Palette& palette) const {
  // the label view lies above the surface, on the box's own background
  if (style_ != BBorderStyle::Fancy || &child == label_view_) {
    return std::nullopt;
  }
  return Look().group_background(palette);
}

void GroupBox::clear_label() {
  if (!label_.empty()) {
    label_.clear();
  } else if (label_view_ != nullptr) {
    std::unique_ptr<BView> removed = label_view_->RemoveSelf();
    label_view_ = nullptr;
  }
}

BView* GroupBox::content_child() const {
  for (std::int32_t i = 0; BView* view = ChildAt(i); i++) {
    if (view != label_view_) {
      return view;
    }
  }

  return nullptr;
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
        detail::ViewText::Height(_OwnFont(), text, _FontRole());
    layout_data_.label_box = FromBRect(BRect(
        6.0f, 0,
        14.0f + detail::ViewText::Width(_OwnFont(), text, label_, _FontRole()),
        std::ceil(font_height.ascent)));
    label_height = std::ceil(font_height.ascent + font_height.descent) + 1;
  } else if (label_view_ != nullptr) {
    // the label view is placed at (10, 0) at its preferred size
    gfx::Size size = label_view_->PreferredSize();
    layout_data_.label_box = {10, 0, 10 + size.w, size.h};
    label_height = size.h;
  } else {
    label = false;
  }
  layout_data_.label_height = label ? label_height : 0;

  // border; NewGUI: a look that fills groups (18.11) puts the label above
  // the surface and spaces the child from its edges by its frame insets
  layout_data_.surface = style_ == BBorderStyle::Fancy &&
                         Look().group_background(_Palette()).has_value();
  if (layout_data_.surface) {
    const look::Insets insets = Look().frame_insets(
        text::TextSystem::get_default(), look::FrameType::group, {});
    layout_data_.inset_left = insets.left;
    layout_data_.inset_top = label_height + insets.top;
    layout_data_.inset_right = insets.right;
    layout_data_.inset_bottom = insets.bottom;
  } else {
    switch (style_) {
      case BBorderStyle::Plain:
        layout_data_.inset_left = layout_data_.inset_top = 1;
        layout_data_.inset_right = layout_data_.inset_bottom = 1;
        break;
      case BBorderStyle::Fancy:
        layout_data_.inset_left = layout_data_.inset_top = 3;
        layout_data_.inset_right = layout_data_.inset_bottom = 3;
        break;
      case BBorderStyle::None:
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
  float add_width = layout_data_.inset_left + layout_data_.inset_right;
  float add_height = layout_data_.inset_top + layout_data_.inset_bottom;

  // compute the minimal width induced by the label (NewGUI: pixel counts)
  float min_width;
  if (label) {
    min_width = layout_data_.label_box.x1 + layout_data_.inset_right;
  } else {
    min_width = add_width;
  }

  BAlignment alignment{BHorizontalAlignment::Center,
                       BVerticalAlignment::Middle};

  // finally consider the child constraints, if we shall support layout
  BView* child = content_child();
  if (child && child->Flags().has(BViewFlag::SupportsLayout)) {
    gfx::Size min = child->MinSize();
    gfx::Size max = child->MaxSize();
    gfx::Size preferred = child->PreferredSize();

    min.w += add_width;
    min.h += add_height;
    preferred.w += add_width;
    preferred.h += add_height;
    max.w = layout::LayoutUtils::add_distances(max.w, add_width);
    max.h = layout::LayoutUtils::add_distances(max.h, add_height);

    if (min.w < min_width) {
      min.w = min_width;
    }
    layout::LayoutUtils::fix_size_constraints(min, max, preferred);

    layout_data_.min = min;
    layout_data_.max = max;
    layout_data_.preferred = preferred;

    BAlignment child_alignment = child->LayoutAlignment();
    if (child_alignment.horizontal == BHorizontalAlignment::UseFullWidth) {
      alignment.horizontal = BHorizontalAlignment::UseFullWidth;
    }
    if (child_alignment.vertical == BVerticalAlignment::UseFullHeight) {
      alignment.vertical = BVerticalAlignment::UseFullHeight;
    }

    layout_data_.alignment = alignment;
  } else {
    layout_data_.min = {min_width, add_height};
    layout_data_.max = {layout::size_unlimited, layout::size_unlimited};
    layout_data_.preferred = layout_data_.min;
    layout_data_.alignment = alignment;
  }

  layout_data_.valid = true;
  ResetLayoutInvalidation();
}

// #pragma mark - accessibility

void GroupBox::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::group;
  if (info->name.empty()) {
    info->name = label();
  }
}

}  // namespace ngui::widgets
