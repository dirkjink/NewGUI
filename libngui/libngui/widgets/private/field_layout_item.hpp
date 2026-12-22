/*
 * Copyright 2001-2020 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextControl.cpp (commit b1d497bb69)
 */
#pragma once

// The layout item of the field of a control with a divider (Haiku's
// TextViewLayoutItem of BTextControl and BAbstractSpinner and
// MenuBarLayoutItem of BMenuField, written three times there): the part
// right of the divider. Internal.
//
// Owner is TextField, MenuField or AbstractSpinner; each declares this
// class a friend and names it after its field. The sizes are the owner's:
// field_min_size() after validate_layout_data(), and the static
// field_max_size() and field_preferred_size() of the minimum size. The
// item calls the owner's frame(), is_hidden(), update_frame() and
// validate_layout_data(), and clears the owner's pointer to it, the member
// of the owner's layout data given to the constructor, when it goes.

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets::details {

template <class Owner>
class FieldLayoutItem final : public layout::AbstractLayoutItem {
 public:
  // The owner's pointer to this item, in its layout data.
  using Slot = FieldLayoutItem* Owner::LayoutData::*;

  FieldLayoutItem(Owner* parent, Slot slot)
      : parent_(parent), view_(parent), slot_(slot) {
    // by default the part right of the divider shall have an unlimited
    // maximum width
    set_explicit_max_size({layout::size_unlimited, layout::size_unset});
  }

  ~FieldLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.*slot_ = nullptr;
    }
  }
  FieldLayoutItem(const FieldLayoutItem&) = delete;
  FieldLayoutItem& operator=(const FieldLayoutItem&) = delete;
  FieldLayoutItem(FieldLayoutItem&&) = delete;
  FieldLayoutItem& operator=(FieldLayoutItem&&) = delete;

  [[nodiscard]] gfx::Rect frame_in_parent() const {
    const gfx::Rect parent = parent_->frame();
    return {frame_.x0 - parent.x0, frame_.y0 - parent.y0, frame_.x1 - parent.x0,
            frame_.y1 - parent.y0};
  }

  bool is_visible() override {
    return parent_ != nullptr && !parent_->is_hidden();
  }

  void set_visible(bool /* visible*/) override {
    // not allowed
  }

  gfx::Rect frame() override { return frame_; }

  void set_frame(gfx::Rect frame) override {
    frame_ = frame;
    if (parent_ != nullptr) {
      parent_->update_frame();
    }
  }

  View* view() override { return view_; }

  gfx::Size base_min_size() override {
    if (parent_ == nullptr) {
      return {0, 0};
    }

    parent_->validate_layout_data();
    return parent_->field_min_size();
  }

  gfx::Size base_max_size() override {
    return Owner::field_max_size(base_min_size());
  }

  gfx::Size base_preferred_size() override {
    return Owner::field_preferred_size(base_min_size());
  }

  layout::Alignment base_alignment() override {
    return {.horizontal = layout::HorizontalAlignment::use_full_width,
            .vertical = layout::VerticalAlignment::use_full_height};
  }

  // The control is going: forget it. An item in a layout went before, with
  // its control's place there; one the caller holds stands for no view now.
  void parent_gone() {
    parent_ = nullptr;
    view_ = nullptr;
  }

 private:
  // No frame yet (Haiku's invalid BRect()).
  static constexpr gfx::Rect no_frame = {0, 0, -1, -1};

  Owner* parent_;
  View* view_;
  Slot slot_;
  gfx::Rect frame_ = no_frame;
};

}  // namespace ngui::widgets::details
