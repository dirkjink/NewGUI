/*
 * Copyright 2010, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractLayout.cpp (commit
 * b1d497bb69), without archiving. owner_changed() goes back to the layout's
 * own data when the owner is removed; Haiku kept a proxy to no view.
 */

#include <libngui/layout/abstract_layout.hpp>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

namespace ngui::layout {

struct AbstractLayout::Proxy {
  virtual ~Proxy() {}

  virtual gfx::Size min_size() const = 0;
  virtual void set_min_size(const gfx::Size&) = 0;

  virtual gfx::Size max_size() const = 0;
  virtual void set_max_size(const gfx::Size&) = 0;

  virtual gfx::Size preferred_size() const = 0;
  virtual void set_preferred_size(const gfx::Size&) = 0;

  virtual BAlignment alignment() const = 0;
  virtual void set_alignment(const BAlignment&) = 0;

  virtual gfx::Rect frame() const = 0;
  virtual void set_frame(const gfx::Rect& frame) = 0;

  virtual bool is_visible(bool ancestor_hidden) const = 0;
  virtual void set_visible(bool visible) = 0;
};

struct AbstractLayout::DataProxy : Proxy {
  gfx::Size min_size() const override { return explicit_min; }

  void set_min_size(const gfx::Size& min) override { explicit_min = min; }

  gfx::Size max_size() const override { return explicit_max; }

  void set_max_size(const gfx::Size& max) override { explicit_max = max; }

  gfx::Size preferred_size() const override { return explicit_preferred; }

  void set_preferred_size(const gfx::Size& preferred) override {
    explicit_preferred = preferred;
  }

  BAlignment alignment() const override { return explicit_alignment; }

  void set_alignment(const BAlignment& align) override {
    explicit_alignment = align;
  }

  gfx::Rect frame() const override { return area; }

  void set_frame(const gfx::Rect& new_frame) override { area = new_frame; }

  bool is_visible(bool) const override { return visible; }

  void set_visible(bool is_visible) override { visible = is_visible; }

  gfx::Size explicit_min = unset_size;
  gfx::Size explicit_max = unset_size;
  gfx::Size explicit_preferred = unset_size;
  BAlignment explicit_alignment;
  gfx::Rect area = {-1, -1, 0, 0};
  bool visible = true;
};

struct AbstractLayout::ViewProxy : Proxy {
  explicit ViewProxy(BView* target) : view(target) {}

  gfx::Size min_size() const override { return view->ExplicitMinSize(); }

  void set_min_size(const gfx::Size& min) override {
    view->SetExplicitMinSize(min);
  }

  gfx::Size max_size() const override { return view->ExplicitMaxSize(); }

  void set_max_size(const gfx::Size& max) override {
    view->SetExplicitMaxSize(max);
  }

  gfx::Size preferred_size() const override {
    return view->ExplicitPreferredSize();
  }

  void set_preferred_size(const gfx::Size& preferred) override {
    view->SetExplicitPreferredSize(preferred);
  }

  BAlignment alignment() const override { return view->ExplicitAlignment(); }

  void set_alignment(const BAlignment& alignment) override {
    view->SetExplicitAlignment(alignment);
  }

  gfx::Rect frame() const override { return view->Frame(); }

  void set_frame(const gfx::Rect& frame) override {
    view->MoveTo(frame.left_top());
    view->ResizeTo(frame.width(), frame.height());
  }

  bool is_visible(bool ancestors_visible) const override {
    int show_level = view->_HideLevel();
    return (show_level - (ancestors_visible ? 0 : 1)) <= 0;
  }

  void set_visible(bool visible) override {
    // No need to check that we are not re-hiding, that is done
    // for us.
    if (visible) {
      view->Show();
    } else {
      view->Hide();
    }
  }

  BView* view;
};

AbstractLayout::AbstractLayout()
    : explicit_data_(std::make_unique<DataProxy>()) {}

AbstractLayout::~AbstractLayout() {}

gfx::Size AbstractLayout::min_size() {
  return LayoutUtils::compose_size(explicit_data_->min_size(), base_min_size());
}

gfx::Size AbstractLayout::max_size() {
  return LayoutUtils::compose_size(explicit_data_->max_size(), base_max_size());
}

gfx::Size AbstractLayout::preferred_size() {
  return LayoutUtils::compose_size(explicit_data_->preferred_size(),
                                   base_preferred_size());
}

BAlignment AbstractLayout::alignment() {
  return LayoutUtils::compose_alignment(explicit_data_->alignment(),
                                        base_alignment());
}

void AbstractLayout::set_explicit_min_size(gfx::Size size) {
  explicit_data_->set_min_size(size);
}

void AbstractLayout::set_explicit_max_size(gfx::Size size) {
  explicit_data_->set_max_size(size);
}

void AbstractLayout::set_explicit_preferred_size(gfx::Size size) {
  explicit_data_->set_preferred_size(size);
}

void AbstractLayout::set_explicit_alignment(BAlignment alignment) {
  explicit_data_->set_alignment(alignment);
}

gfx::Size AbstractLayout::base_min_size() { return {0, 0}; }

gfx::Size AbstractLayout::base_max_size() {
  return {size_unlimited, size_unlimited};
}

gfx::Size AbstractLayout::base_preferred_size() { return {0, 0}; }

BAlignment AbstractLayout::base_alignment() {
  return {BHorizontalAlignment::UseFullWidth,
          BVerticalAlignment::UseFullHeight};
}

gfx::Rect AbstractLayout::frame() { return explicit_data_->frame(); }

void AbstractLayout::set_frame(gfx::Rect frame) {
  if (frame != explicit_data_->frame()) {
    explicit_data_->set_frame(frame);
    if (!owner()) {
      relayout();
    }
  }
}

bool AbstractLayout::is_visible() {
  return explicit_data_->is_visible(ancestors_visible());
}

void AbstractLayout::set_visible(bool visible) {
  if (visible != explicit_data_->is_visible(ancestors_visible())) {
    explicit_data_->set_visible(visible);
    if (layout()) {
      layout()->invalidate_layout(false);
    }
    visibility_changed(visible);
  }
}

void AbstractLayout::owner_changed(BView* /* was*/) {
  if (owner() != nullptr) {
    explicit_data_ = std::make_unique<ViewProxy>(owner());
  } else {
    explicit_data_ = std::make_unique<DataProxy>();
  }
}

void AbstractLayout::ancestor_visibility_changed(bool shown) {
  if (ancestors_visible() == shown) {
    return;
  }

  if (BView* target = owner()) {
    if (shown) {
      target->Show();
    } else {
      target->Hide();
    }
  }
  Layout::ancestor_visibility_changed(shown);
}

}  // namespace ngui::layout
