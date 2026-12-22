/*
 * Copyright 2001-2020 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextControl.cpp (commit b1d497bb69)
 */
#pragma once

// The layout item of the label of a control with a divider (Haiku's
// LabelLayoutItem of BTextControl, BMenuField and BAbstractSpinner, written
// three times there): the part left of the divider, as wide as the label
// and the look's label spacing. Internal.
//
// Owner is TextField, MenuField or AbstractSpinner; each declares this
// class a friend and names it LabelLayoutItem. The item reads the owner's
// layout data (label_width, label_height, label_layout_item) and calls its
// frame(), is_hidden(), update_frame(), validate_layout_data(), label() and
// look().

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/abstract_layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets::details {

template <class Owner>
class LabelLayoutItem final : public layout::AbstractLayoutItem {
 public:
  explicit LabelLayoutItem(Owner* parent) : parent_(parent), view_(parent) {}

  ~LabelLayoutItem() override {
    if (parent_ != nullptr) {
      parent_->layout_data_.label_layout_item = nullptr;
    }
  }
  LabelLayoutItem(const LabelLayoutItem&) = delete;
  LabelLayoutItem& operator=(const LabelLayoutItem&) = delete;
  LabelLayoutItem(LabelLayoutItem&&) = delete;
  LabelLayoutItem& operator=(LabelLayoutItem&&) = delete;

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
    if (parent_->label().empty()) {
      return {0, 0};
    }

    // NewGUI: a pixel count
    return {parent_->layout_data_.label_width +
                parent_->look().default_label_spacing(
                    text::TextSystem::get_default()) +
                1,
            parent_->layout_data_.label_height};
  }

  gfx::Size base_max_size() override { return base_min_size(); }

  gfx::Size base_preferred_size() override { return base_min_size(); }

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
  gfx::Rect frame_ = no_frame;
};

}  // namespace ngui::widgets::details
