/*
 * Copyright 2010, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/AbstractLayout.cpp (commit
 * b1d497bb69), without archiving. owner_changed() goes back to the layout's
 * own data when the owner is removed; Haiku kept a proxy to no view. The
 * explicit sizes and alignment set before the first owner go to it; Haiku
 * dropped them.
 */

#include <libngui/layout/abstract_layout.hpp>

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <utility>

namespace ngui::layout {

struct AbstractLayout::Proxy {
  Proxy() = default;
  virtual ~Proxy() = default;
  Proxy(const Proxy&) = delete;
  Proxy& operator=(const Proxy&) = delete;
  Proxy(Proxy&&) = delete;
  Proxy& operator=(Proxy&&) = delete;

  [[nodiscard]] virtual gfx::Size min_size() const = 0;
  virtual void set_min_size(const gfx::Size&) = 0;

  [[nodiscard]] virtual gfx::Size max_size() const = 0;
  virtual void set_max_size(const gfx::Size&) = 0;

  [[nodiscard]] virtual gfx::Size preferred_size() const = 0;
  virtual void set_preferred_size(const gfx::Size&) = 0;

  [[nodiscard]] virtual layout::Alignment alignment() const = 0;
  virtual void set_alignment(const layout::Alignment&) = 0;

  [[nodiscard]] virtual gfx::Rect frame() const = 0;
  virtual void set_frame(const gfx::Rect& frame) = 0;

  [[nodiscard]] virtual bool is_visible(bool ancestors_visible) const = 0;
  virtual void set_visible(bool visible) = 0;
};

struct AbstractLayout::DataProxy : Proxy {
  [[nodiscard]] gfx::Size min_size() const override { return explicit_min; }

  void set_min_size(const gfx::Size& min) override { explicit_min = min; }

  [[nodiscard]] gfx::Size max_size() const override { return explicit_max; }

  void set_max_size(const gfx::Size& max) override { explicit_max = max; }

  [[nodiscard]] gfx::Size preferred_size() const override {
    return explicit_preferred;
  }

  void set_preferred_size(const gfx::Size& preferred) override {
    explicit_preferred = preferred;
  }

  [[nodiscard]] layout::Alignment alignment() const override {
    return explicit_alignment;
  }

  void set_alignment(const layout::Alignment& align) override {
    explicit_alignment = align;
  }

  [[nodiscard]] gfx::Rect frame() const override { return area; }

  void set_frame(const gfx::Rect& new_frame) override { area = new_frame; }

  [[nodiscard]] bool is_visible(bool /*ancestors_visible*/) const override {
    return visible;
  }

  void set_visible(bool is_visible) override { visible = is_visible; }

  gfx::Size explicit_min = unset_size;
  gfx::Size explicit_max = unset_size;
  gfx::Size explicit_preferred = unset_size;
  layout::Alignment explicit_alignment;
  // empty until laid out, as SpaceLayoutItem's; Haiku's inclusive
  // "invalid" {-1, -1, 0, 0} is a 1 × 1 rectangle when half-open (API
  // consistency analysis 2026-12-16T15-02-14, finding 67)
  gfx::Rect area = {0, 0, 0, 0};
  bool visible = true;
};

struct AbstractLayout::ViewProxy : Proxy {
  explicit ViewProxy(View* target) : view(target) {}

  [[nodiscard]] gfx::Size min_size() const override {
    return view->explicit_min_size();
  }

  void set_min_size(const gfx::Size& min) override {
    view->set_explicit_min_size(min);
  }

  [[nodiscard]] gfx::Size max_size() const override {
    return view->explicit_max_size();
  }

  void set_max_size(const gfx::Size& max) override {
    view->set_explicit_max_size(max);
  }

  [[nodiscard]] gfx::Size preferred_size() const override {
    return view->explicit_preferred_size();
  }

  void set_preferred_size(const gfx::Size& preferred) override {
    view->set_explicit_preferred_size(preferred);
  }

  [[nodiscard]] layout::Alignment alignment() const override {
    return view->explicit_alignment();
  }

  void set_alignment(const layout::Alignment& alignment) override {
    view->set_explicit_alignment(alignment);
  }

  [[nodiscard]] gfx::Rect frame() const override { return view->frame(); }

  void set_frame(const gfx::Rect& frame) override {
    // Nothing after this call: a frame hook of the view may destroy it,
    // and with it the layout this proxy belongs to.
    view->move_and_resize_to(frame);
  }

  [[nodiscard]] bool is_visible(bool ancestors_visible) const override {
    const int show_level = view->hide_level();
    return (show_level - (ancestors_visible ? 0 : 1)) <= 0;
  }

  void set_visible(bool visible) override {
    // No need to check that we are not re-hiding, that is done
    // for us.
    if (visible) {
      view->show();
    } else {
      view->hide();
    }
  }

  View* view;
};

AbstractLayout::AbstractLayout()
    : explicit_data_(std::make_unique<DataProxy>()) {}

AbstractLayout::~AbstractLayout() = default;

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

layout::Alignment AbstractLayout::alignment() {
  return LayoutUtils::compose_alignment(explicit_data_->alignment(),
                                        base_alignment());
}

// NewGUI: a changed value invalidates the layout. With an owner the view
// does it; a layout without one, nested in another layout, does it itself
// (Haiku's only stored the value there).
void AbstractLayout::set_explicit_min_size(gfx::Size size) {
  if (size != explicit_data_->min_size()) {
    explicit_data_->set_min_size(size);
    if (owner() == nullptr) {
      invalidate_layout();
    }
  }
}

void AbstractLayout::set_explicit_max_size(gfx::Size size) {
  if (size != explicit_data_->max_size()) {
    explicit_data_->set_max_size(size);
    if (owner() == nullptr) {
      invalidate_layout();
    }
  }
}

void AbstractLayout::set_explicit_preferred_size(gfx::Size size) {
  if (size != explicit_data_->preferred_size()) {
    explicit_data_->set_preferred_size(size);
    if (owner() == nullptr) {
      invalidate_layout();
    }
  }
}

void AbstractLayout::set_explicit_alignment(layout::Alignment alignment) {
  if (alignment != explicit_data_->alignment()) {
    explicit_data_->set_alignment(alignment);
    if (owner() == nullptr) {
      invalidate_layout();
    }
  }
}

gfx::Size AbstractLayout::base_min_size() { return {0, 0}; }

gfx::Size AbstractLayout::base_max_size() {
  return {size_unlimited, size_unlimited};
}

gfx::Size AbstractLayout::base_preferred_size() { return {0, 0}; }

layout::Alignment AbstractLayout::base_alignment() {
  return {.horizontal = layout::HorizontalAlignment::use_full_width,
          .vertical = layout::VerticalAlignment::use_full_height};
}

gfx::Rect AbstractLayout::frame() { return explicit_data_->frame(); }

void AbstractLayout::set_frame(gfx::Rect frame) {
  if (frame != explicit_data_->frame()) {
    explicit_data_->set_frame(frame);
    if (owner() == nullptr) {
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
    if (layout() != nullptr) {
      layout()->invalidate_layout(false);
    }
    visibility_changed(visible);
  }
}

void AbstractLayout::owner_changed(View* was) {
  if (owner() == nullptr) {
    explicit_data_ = std::make_unique<DataProxy>();
    return;
  }
  const std::unique_ptr<Proxy> before = std::move(explicit_data_);
  explicit_data_ = std::make_unique<ViewProxy>(owner());
  if (was != nullptr) {
    return;
  }
  // NewGUI: the explicit sizes and alignment set before the layout had an
  // owner go to it where it has none of its own (Haiku dropped them)
  Proxy& now = *explicit_data_;
  if (const gfx::Size min =
          LayoutUtils::compose_size(now.min_size(), before->min_size());
      min != now.min_size()) {
    now.set_min_size(min);
  }
  if (const gfx::Size max =
          LayoutUtils::compose_size(now.max_size(), before->max_size());
      max != now.max_size()) {
    now.set_max_size(max);
  }
  if (const gfx::Size preferred = LayoutUtils::compose_size(
          now.preferred_size(), before->preferred_size());
      preferred != now.preferred_size()) {
    now.set_preferred_size(preferred);
  }
  if (const layout::Alignment alignment =
          LayoutUtils::compose_alignment(now.alignment(), before->alignment());
      alignment != now.alignment()) {
    now.set_alignment(alignment);
  }
}

void AbstractLayout::ancestor_visibility_changed(bool shown) {
  if (ancestors_visible() == shown) {
    return;
  }

  if (View* target = owner()) {
    if (shown) {
      target->show();
    } else {
      target->hide();
    }
  }
  Layout::ancestor_visibility_changed(shown);
}

}  // namespace ngui::layout
