/*
 * Copyright 2009-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/LayoutBuilder.h (commit
 * b1d497bb69), the Group, Grid, Split, Cards, Menu and MenuItem builders.
 */
#pragma once

/// \file
/// \brief Builders that set up groups, grids, splits and cards in one
/// expression.

#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/card_view.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/grid_view.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <cassert>
#include <cstdint>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ngui::layout::details {

// Haiku's AdoptSystemColors() for a view whose view color is
// default_view_color: one that was made with it and one that was set to it.
inline void adopt_panel_color(View* view) {
  if (view->view_color() == default_view_color) {
    view->set_view_color(look::ColorRole::panel_background);
  }
}

}  // namespace ngui::layout::details

// The namespace is documented in libngui/docs/libngui.dox.
namespace ngui::layout::builder {

template <typename ParentBuilder>
class Base;
template <typename ParentBuilder = void*>
class Group;
template <typename ParentBuilder = void*>
class Grid;
template <typename ParentBuilder = void*>
class Split;
template <typename ParentBuilder = void*>
class Cards;
template <typename ParentBuilder = void*>
class Menu;
template <typename ParentBuilder = void*>
class MenuItem;

/// What all builders share: the builder they came from.
///
/// The builder that add_group(), add_grid(), add_split(), add_cards()
/// or add_menu() returns keeps a pointer to the builder object it was called
/// on, and its end() returns a reference to that object. The object therefore
/// has to be alive when end() is called. In one expression it is: the builders
/// of a chain are temporaries that live to the end of the full expression. A
/// nested builder kept in a variable, to add items in a loop for example, needs
/// the builder it came from in a variable as well; end() after that one is
/// destroyed is undefined. The item builder that Menu::add_item() returns has
/// the parent of its menu's builder, not that builder. A builder made from a
/// window, a view, a layout or a menu did not come from another one: it has no
/// parent and no end(). The builders own nothing: what they
/// add belongs to the layouts and views it is added to.
///
/// NewGUI: an add can fail; a grid refuses cells that are taken or out of
/// range, and the layouts report that with nullptr. The view, item or layout
/// that was not added is destroyed with the failed add, so the builders do not
/// use it afterwards: they add nothing and go on. The builder that add_group(),
/// add_grid(), add_split() or add_cards() returns after a failed add has no
/// layout: its layout(), view() and the pointers from get_layout() and
/// get_view() are nullptr, everything added to it is discarded, and end()
/// returns to the builder it came from as usual. Haiku's builders went on with
/// the object that was not added.
///
/// nullptr where a parameter is documented as "not nullptr" is a programming
/// error: it is asserted and ignored (ADR-138). A builder made for a null
/// window or view has no layout, and a getter with a null destination writes
/// nothing. A null view, item, layout or control to add adds nothing.
template <typename ParentBuilder>
class Base {
 protected:
  /// A builder without parent.
  Base() = default;

 public:
  /// Conceptually private: set by the parent.
  /// \param parent The builder end() returns to.
  void set_parent(ParentBuilder* parent) { parent_ = parent; }
  /// The builder this one came from.
  /// \return The parent builder, which has to be alive still. Only for a
  /// builder that has one: a builder that did not come from another one has no
  /// end(), the call does not compile (see the class description).
  ParentBuilder& end()
    requires(!std::is_same_v<ParentBuilder, void*>)
  {
    return *parent_;
  }

 protected:
  /// The builder this one came from.
  ParentBuilder* parent_ = nullptr;
};

/// Builds a GroupLayout: a row or a column.
template <typename ParentBuilder>
class Group : public Base<ParentBuilder> {
 public:
  using ThisBuilder = Group<ParentBuilder>;  ///< This builder.
  using GroupBuilder = Group<ThisBuilder>;   ///< For a nested group.
  using GridBuilder = Grid<ThisBuilder>;     ///< For a nested grid.
  using SplitBuilder = Split<ThisBuilder>;   ///< For a nested split view.
  using CardBuilder = Cards<ThisBuilder>;    ///< For nested cards.

  /// A group as the layout of \a window.
  /// \param window The window that gets the new layout as its own; not nullptr.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  explicit Group(
      Window* window,
      layout::Orientation orientation = layout::Orientation::horizontal,
      float spacing = use_default_spacing)
      : layout_(nullptr) {
    assert(window != nullptr && "builder::Group: window is nullptr");
    if (window != nullptr) {
      layout_ = dynamic_cast<GroupLayout*>(window->set_layout(
          std::make_unique<GroupLayout>(orientation, spacing)));
    }
  }
  /// A group as the layout of \a view.
  /// \param view The view that gets the new layout as its own; not nullptr. A
  /// view whose view color is default_view_color (white) gets the panel color.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  explicit Group(
      View* view,
      layout::Orientation orientation = layout::Orientation::horizontal,
      float spacing = use_default_spacing)
      : layout_(nullptr) {
    assert(view != nullptr && "builder::Group: view is nullptr");
    if (view != nullptr) {
      details::adopt_panel_color(view);
      layout_ = dynamic_cast<GroupLayout*>(view->set_layout(
          std::make_unique<GroupLayout>(orientation, spacing)));
    }
  }
  /// Builds on \a layout, which needs a target view; nullptr makes a builder
  /// without layout (see Base).
  /// \param layout The layout to build on; may be nullptr.
  explicit Group(GroupLayout* layout) : layout_(layout) {}
  /// Builds on the layout of \a view; nullptr makes a builder without layout.
  /// \param view The view whose layout to build on; may be nullptr.
  explicit Group(GroupView* view)
      : layout_(view != nullptr ? view->group_layout() : nullptr) {}

  /// The layout built; nullptr after a failed add.
  /// \return The layout; nullptr for a builder without layout.
  [[nodiscard]] GroupLayout* layout() const { return layout_; }
  /// Its owner view; nullptr for a nested layout.
  /// \return The layout's owner view; nullptr for a nested layout or a builder
  /// without layout.
  [[nodiscard]] View* view() const {
    return layout_ != nullptr ? layout_->owner() : nullptr;
  }
  /// Stores layout() in \a layout.
  /// \param layout Receives layout(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_layout(GroupLayout** layout) {
    assert(layout != nullptr && "builder::Group::get_layout(): nullptr");
    if (layout != nullptr) {
      *layout = layout_;
    }
    return *this;
  }
  /// Stores view() in \a view.
  /// \param view Receives view(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_view(View** view) {
    assert(view != nullptr && "builder get_view(): nullptr");
    if (view != nullptr) {
      *view = this->view();
    }
    return *this;
  }

  /// Adds \a view.
  /// \param view The view to add, taken over by the layout's target view,
  /// destroyed if the add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view) {
    if (layout_ != nullptr) {
      layout_->add_view(std::move(view));
    }
    return *this;
  }
  /// Adds \a view with \a weight.
  /// \param view The view to add, taken over by the layout's target view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view, float weight) {
    if (layout_ != nullptr) {
      layout_->add_view(std::move(view), weight);
    }
    return *this;
  }
  /// Adds \a item.
  /// \param item The item to add, taken over by the layout, destroyed if the
  /// add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item) {
    if (layout_ != nullptr) {
      layout_->add_item(std::move(item));
    }
    return *this;
  }
  /// Adds \a item with \a weight.
  /// \param item The item to add, taken over by the layout, destroyed if the
  /// add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item, float weight) {
    if (layout_ != nullptr) {
      layout_->add_item(std::move(item), weight);
    }
    return *this;
  }

  /// Adds a nested group and builds it.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(layout::Orientation orientation,
                         float spacing = use_default_spacing,
                         float weight = 1.0F) {
    return add_group(std::make_unique<GroupLayout>(orientation, spacing),
                     weight);
  }
  /// Adds \a group_view and builds its layout.
  /// \param group_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupView> group_view,
                         float weight = 1.0F) {
    GroupView* view = group_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(group_view), weight) == nullptr) {
      view = nullptr;
    }
    GroupBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a group_layout nested and builds it.
  /// \param group_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupLayout> group_layout,
                         float weight = 1.0F) {
    GroupBuilder builder(dynamic_cast<GroupLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(group_layout), weight)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }

  /// Adds a nested grid and builds it.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(float horizontal = use_default_spacing,
                       float vertical = use_default_spacing,
                       float weight = 1.0F) {
    return add_grid(std::make_unique<GridLayout>(horizontal, vertical), weight);
  }
  /// Adds \a grid_layout nested and builds it.
  /// \param grid_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridLayout> grid_layout,
                       float weight = 1.0F) {
    GridBuilder builder(dynamic_cast<GridLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(grid_layout), weight)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a grid_view and builds its layout.
  /// \param grid_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridView> grid_view,
                       float weight = 1.0F) {
    GridView* view = grid_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(grid_view), weight) == nullptr) {
      view = nullptr;
    }
    GridBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a split view and builds it.
  /// \param orientation Orientation::horizontal for parts side by side,
  /// Orientation::vertical for parts one above the other.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(layout::Orientation orientation,
                         float spacing = use_default_spacing,
                         float weight = 1.0F) {
    return add_split(std::make_unique<SplitView>(orientation, spacing), weight);
  }
  /// Adds \a split_view and builds it.
  /// \param split_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(std::unique_ptr<SplitView> split_view,
                         float weight = 1.0F) {
    SplitView* view = split_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(split_view), weight) == nullptr) {
      view = nullptr;
    }
    SplitBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a card view and builds its layout.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(float weight = 1.0F) {
    return add_cards(std::make_unique<CardView>(), weight);
  }
  /// Adds \a card_layout nested and builds it (Haiku added its owner, which it
  /// does not have).
  /// \param card_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardLayout> card_layout,
                        float weight = 1.0F) {
    CardBuilder builder(dynamic_cast<CardLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(card_layout), weight)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a card_view and builds its layout.
  /// \param card_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardView> card_view,
                        float weight = 1.0F) {
    CardView* view = card_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(card_view), weight) == nullptr) {
      view = nullptr;
    }
    CardBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds glue with \a weight.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return This builder, for chaining.
  ThisBuilder& add_glue(float weight = 1.0F) {
    if (layout_ != nullptr) {
      layout_->add_item(SpaceLayoutItem::create_glue(), weight);
    }
    return *this;
  }
  /// Adds a strut of \a size along the group.
  /// \param size The strut's length along the group, in logical pixels.
  /// \return This builder, for chaining.
  ThisBuilder& add_strut(float size) {
    if (layout_ == nullptr) {
      return *this;
    }
    if (layout_->orientation() == layout::Orientation::horizontal) {
      layout_->add_item(SpaceLayoutItem::create_horizontal_strut(size));
    } else {
      layout_->add_item(SpaceLayoutItem::create_vertical_strut(size));
    }
    return *this;
  }

  /// Sets the insets.
  /// \param left The inset at the left, in logical pixels, or a spacing
  /// constant.
  /// \param top The inset at the top, in logical pixels, or a spacing constant.
  /// \param right The inset at the right, in logical pixels, or a spacing
  /// constant.
  /// \param bottom The inset at the bottom, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float left, float top, float right, float bottom) {
    if (layout_ != nullptr) {
      layout_->set_insets(left, top, right, bottom);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param horizontal The inset at the left and right, in logical pixels, or a
  /// spacing constant.
  /// \param vertical The inset at the top and bottom, in logical pixels, or a
  /// spacing constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float horizontal, float vertical) {
    if (layout_ != nullptr) {
      layout_->set_insets(horizontal, vertical);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param insets The inset on all four sides, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float insets) {
    if (layout_ != nullptr) {
      layout_->set_insets(insets);
    }
    return *this;
  }

  /// Sets the explicit minimum.
  /// \param size The explicit minimum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_min_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_min_size(size);
    }
    return *this;
  }
  /// Sets the explicit maximum.
  /// \param size The explicit maximum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_max_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_max_size(size);
    }
    return *this;
  }
  /// Sets the explicit preferred size.
  /// \param size The explicit preferred size, in logical pixels; size_unset for
  /// a part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_preferred_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_preferred_size(size);
    }
    return *this;
  }
  /// Sets the explicit alignment.
  /// \param alignment The explicit alignment; an unset part is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_alignment(layout::Alignment alignment) {
    if (layout_ != nullptr) {
      layout_->set_explicit_alignment(alignment);
    }
    return *this;
  }

  /// The layout built.
  /// \return The layout, as layout(); nullptr for a builder without layout,
  /// as after a failed add.
  // Haiku's builders convert to what they built, `GroupLayout* x =
  // builder::...;` NOLINTNEXTLINE(google-explicit-constructor)
  operator GroupLayout*() { return layout_; }

 private:
  GroupLayout* layout_;
};

/// Builds a GridLayout.
template <typename ParentBuilder>
class Grid : public Base<ParentBuilder> {
 public:
  using ThisBuilder = Grid<ParentBuilder>;  ///< This builder.
  using GroupBuilder = Group<ThisBuilder>;  ///< For a nested group.
  using GridBuilder = Grid<ThisBuilder>;    ///< For a nested grid.
  using SplitBuilder = Split<ThisBuilder>;  ///< For a nested split view.
  using CardBuilder = Cards<ThisBuilder>;   ///< For nested cards.

  /// A grid as the layout of \a window.
  /// \param window The window that gets the new layout as its own; not nullptr.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  explicit Grid(Window* window, float horizontal = use_default_spacing,
                float vertical = use_default_spacing)
      : layout_(nullptr) {
    assert(window != nullptr && "builder::Grid: window is nullptr");
    if (window != nullptr) {
      layout_ = dynamic_cast<GridLayout*>(window->set_layout(
          std::make_unique<GridLayout>(horizontal, vertical)));
    }
  }
  /// A grid as the layout of \a view.
  /// \param view The view that gets the new layout as its own; not nullptr. A
  /// view whose view color is default_view_color (white) gets the panel color.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  explicit Grid(View* view, float horizontal = use_default_spacing,
                float vertical = use_default_spacing)
      : layout_(nullptr) {
    assert(view != nullptr && "builder::Grid: view is nullptr");
    if (view != nullptr) {
      details::adopt_panel_color(view);
      layout_ = dynamic_cast<GridLayout*>(
          view->set_layout(std::make_unique<GridLayout>(horizontal, vertical)));
    }
  }
  /// Builds on \a layout, which needs a target view; nullptr makes a builder
  /// without layout (see Base).
  /// \param layout The layout to build on; may be nullptr.
  explicit Grid(GridLayout* layout) : layout_(layout) {}
  /// Builds on the layout of \a view; nullptr makes a builder without layout.
  /// \param view The view whose layout to build on; may be nullptr.
  explicit Grid(GridView* view)
      : layout_(view != nullptr ? view->grid_layout() : nullptr) {}

  /// The layout built; nullptr after a failed add.
  /// \return The layout; nullptr for a builder without layout.
  [[nodiscard]] GridLayout* layout() const { return layout_; }
  /// Its owner view; nullptr for a nested layout.
  /// \return The layout's owner view; nullptr for a nested layout or a builder
  /// without layout.
  [[nodiscard]] View* view() const {
    return layout_ != nullptr ? layout_->owner() : nullptr;
  }
  /// Stores layout() in \a layout.
  /// \param layout Receives layout(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_layout(GridLayout** layout) {
    assert(layout != nullptr && "builder::Grid::get_layout(): nullptr");
    if (layout != nullptr) {
      *layout = layout_;
    }
    return *this;
  }
  /// Stores view() in \a view.
  /// \param view Receives view(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_view(View** view) {
    assert(view != nullptr && "builder get_view(): nullptr");
    if (view != nullptr) {
      *view = this->view();
    }
    return *this;
  }

  /// Adds \a view covering these cells.
  /// \param view The view to add, taken over by the layout's target view,
  /// destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view, std::int32_t column,
                   std::int32_t row, std::int32_t column_count = 1,
                   std::int32_t row_count = 1) {
    if (layout_ != nullptr) {
      layout_->add_view(std::move(view), column, row, column_count, row_count);
    }
    return *this;
  }
  /// Adds \a item covering these cells.
  /// \param item The item to add, taken over by the layout, destroyed if the
  /// add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item, std::int32_t column,
                   std::int32_t row, std::int32_t column_count = 1,
                   std::int32_t row_count = 1) {
    if (layout_ != nullptr) {
      layout_->add_item(std::move(item), column, row, column_count, row_count);
    }
    return *this;
  }
  /// Adds \a menu_field with its label in these columns and its menu bar in the
  /// next ones, so that fields in rows below line up. Adds nothing if the cells
  /// of either part are taken.
  /// \param menu_field The menu field to add, taken over by the grid,
  /// destroyed if it is not added. nullptr adds nothing.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param label_alignment How the label is aligned in its cells; unset keeps
  /// the label's own.
  /// \param label_column_count The number of columns the label spans, from
  /// \a column on.
  /// \param field_column_count The number of columns the menu bar spans, after
  /// the label's.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return This builder, for chaining.
  ThisBuilder& add_menu_field(std::unique_ptr<widgets::MenuField> menu_field,
                              std::int32_t column, std::int32_t row,
                              layout::HorizontalAlignment label_alignment =
                                  layout::HorizontalAlignment::unset,
                              std::int32_t label_column_count = 1,
                              std::int32_t field_column_count = 1,
                              std::int32_t row_count = 1) {
    if (layout_ == nullptr || menu_field == nullptr) {
      return *this;
    }
    widgets::MenuField* field = menu_field.get();
    std::unique_ptr<LayoutItem> item = field->create_label_layout_item();
    if (item == nullptr) {
      return *this;
    }
    item->set_explicit_alignment(
        {.horizontal = label_alignment,
         .vertical = layout::VerticalAlignment::unset});
    (void)item->take_view(std::move(menu_field));
    // NewGUI: a failed add destroys the item and the
    // field it took along
    LayoutItem* label = layout_->add_item(std::move(item), column, row,
                                          label_column_count, row_count);
    if (label == nullptr) {
      return *this;
    }
    if (layout_->add_item(field->create_menu_bar_layout_item(),
                          column + label_column_count, row, field_column_count,
                          row_count) == nullptr) {
      (void)layout_->remove_item(label);
    }
    return *this;
  }
  /// Adds \a text_control with its label in these columns and its field in the
  /// next ones. Adds nothing if the cells of either part are taken.
  /// \param text_control The text control to add, taken over by the grid,
  /// destroyed if it is not added. nullptr adds nothing.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param label_alignment How the label is aligned in its cells; unset keeps
  /// the label's own.
  /// \param label_column_count The number of columns the label spans, from
  /// \a column on.
  /// \param text_column_count The number of columns the field spans, after the
  /// label's.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return This builder, for chaining.
  ThisBuilder& add_text_control(
      std::unique_ptr<widgets::TextField> text_control, std::int32_t column,
      std::int32_t row,
      layout::HorizontalAlignment label_alignment =
          layout::HorizontalAlignment::unset,
      std::int32_t label_column_count = 1, std::int32_t text_column_count = 1,
      std::int32_t row_count = 1) {
    if (layout_ == nullptr || text_control == nullptr) {
      return *this;
    }
    widgets::TextField* control = text_control.get();
    std::unique_ptr<LayoutItem> item = control->create_label_layout_item();
    if (item == nullptr) {
      return *this;
    }
    item->set_explicit_alignment(
        {.horizontal = label_alignment,
         .vertical = layout::VerticalAlignment::unset});
    (void)item->take_view(std::move(text_control));
    // NewGUI: a failed add destroys the item and the
    // control it took along
    LayoutItem* label = layout_->add_item(std::move(item), column, row,
                                          label_column_count, row_count);
    if (label == nullptr) {
      return *this;
    }
    if (layout_->add_item(control->create_text_view_layout_item(),
                          column + label_column_count, row, text_column_count,
                          row_count) == nullptr) {
      (void)layout_->remove_item(label);
    }
    return *this;
  }

  /// Adds a nested group in these cells.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(layout::Orientation orientation, float spacing,
                         std::int32_t column, std::int32_t row,
                         std::int32_t column_count = 1,
                         std::int32_t row_count = 1) {
    return add_group(std::make_unique<GroupLayout>(orientation, spacing),
                     column, row, column_count, row_count);
  }
  /// Adds \a group_view in these cells.
  /// \param group_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupView> group_view,
                         std::int32_t column, std::int32_t row,
                         std::int32_t column_count = 1,
                         std::int32_t row_count = 1) {
    GroupView* view = group_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(group_view), column, row, column_count,
                          row_count) == nullptr) {
      view = nullptr;
    }
    GroupBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a group_layout nested in these cells.
  /// \param group_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupLayout> group_layout,
                         std::int32_t column, std::int32_t row,
                         std::int32_t column_count = 1,
                         std::int32_t row_count = 1) {
    GroupBuilder builder(dynamic_cast<GroupLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(group_layout), column,
                                               row, column_count, row_count)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }

  /// Adds a nested grid in these cells.
  /// \param horizontal_spacing The space between columns, in logical pixels, or
  /// a spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical_spacing The space between rows, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(float horizontal_spacing, float vertical_spacing,
                       std::int32_t column, std::int32_t row,
                       std::int32_t column_count = 1,
                       std::int32_t row_count = 1) {
    return add_grid(
        std::make_unique<GridLayout>(horizontal_spacing, vertical_spacing),
        column, row, column_count, row_count);
  }
  /// Adds \a grid_layout nested in these cells.
  /// \param grid_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridLayout> grid_layout,
                       std::int32_t column, std::int32_t row,
                       std::int32_t column_count = 1,
                       std::int32_t row_count = 1) {
    GridBuilder builder(dynamic_cast<GridLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(grid_layout), column,
                                               row, column_count, row_count)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a grid_view in these cells.
  /// \param grid_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridView> grid_view, std::int32_t column,
                       std::int32_t row, std::int32_t column_count = 1,
                       std::int32_t row_count = 1) {
    GridView* view = grid_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(grid_view), column, row, column_count,
                          row_count) == nullptr) {
      view = nullptr;
    }
    GridBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a split view in these cells.
  /// \param orientation Orientation::horizontal for parts side by side,
  /// Orientation::vertical for parts one above the other.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(layout::Orientation orientation, float spacing,
                         std::int32_t column, std::int32_t row,
                         std::int32_t column_count = 1,
                         std::int32_t row_count = 1) {
    return add_split(std::make_unique<SplitView>(orientation, spacing), column,
                     row, column_count, row_count);
  }
  /// Adds \a split_view in these cells.
  /// \param split_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(std::unique_ptr<SplitView> split_view,
                         std::int32_t column, std::int32_t row,
                         std::int32_t column_count = 1,
                         std::int32_t row_count = 1) {
    SplitView* view = split_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(split_view), column, row, column_count,
                          row_count) == nullptr) {
      view = nullptr;
    }
    SplitBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a card view in these cells.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::int32_t column, std::int32_t row,
                        std::int32_t column_count = 1,
                        std::int32_t row_count = 1) {
    return add_cards(std::make_unique<CardView>(), column, row, column_count,
                     row_count);
  }
  /// Adds \a card_layout nested in these cells.
  /// \param card_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardLayout> card_layout,
                        std::int32_t column, std::int32_t row,
                        std::int32_t column_count = 1,
                        std::int32_t row_count = 1) {
    CardBuilder builder(dynamic_cast<CardLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(card_layout), column,
                                               row, column_count, row_count)
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a card_view in these cells.
  /// \param card_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardView> card_view,
                        std::int32_t column, std::int32_t row,
                        std::int32_t column_count = 1,
                        std::int32_t row_count = 1) {
    CardView* view = card_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(card_view), column, row, column_count,
                          row_count) == nullptr) {
      view = nullptr;
    }
    CardBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds glue in these cells.
  /// \param column The leftmost column, from 0.
  /// \param row The top row, from 0.
  /// \param column_count The number of columns it spans, 1 by default.
  /// \param row_count The number of rows it spans, 1 by default.
  /// \return This builder, for chaining.
  ThisBuilder& add_glue(std::int32_t column, std::int32_t row,
                        std::int32_t column_count = 1,
                        std::int32_t row_count = 1) {
    if (layout_ != nullptr) {
      layout_->add_item(SpaceLayoutItem::create_glue(), column, row,
                        column_count, row_count);
    }
    return *this;
  }

  /// Sets the spacing between columns.
  /// \param spacing The space between columns, in logical pixels, or a spacing
  /// constant such as use_default_spacing.
  /// \return This builder, for chaining.
  ThisBuilder& set_horizontal_spacing(float spacing) {
    if (layout_ != nullptr) {
      layout_->set_horizontal_spacing(spacing);
    }
    return *this;
  }
  /// Sets the spacing between rows.
  /// \param spacing The space between rows, in logical pixels, or a spacing
  /// constant such as use_default_spacing.
  /// \return This builder, for chaining.
  ThisBuilder& set_vertical_spacing(float spacing) {
    if (layout_ != nullptr) {
      layout_->set_vertical_spacing(spacing);
    }
    return *this;
  }
  /// Sets both spacings.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  /// \return This builder, for chaining.
  ThisBuilder& set_spacing(float horizontal, float vertical) {
    if (layout_ != nullptr) {
      layout_->set_spacing(horizontal, vertical);
    }
    return *this;
  }

  /// Sets the weight of \a column.
  /// \param column The column, from 0.
  /// \param weight Its share of the width beyond the preferred sizes; 1 by
  /// default.
  /// \return This builder, for chaining.
  ThisBuilder& set_column_weight(std::int32_t column, float weight) {
    if (layout_ != nullptr) {
      layout_->set_column_weight(column, weight);
    }
    return *this;
  }
  /// Sets the weight of \a row.
  /// \param row The row, from 0.
  /// \param weight Its share of the height beyond the preferred sizes; 1 by
  /// default.
  /// \return This builder, for chaining.
  ThisBuilder& set_row_weight(std::int32_t row, float weight) {
    if (layout_ != nullptr) {
      layout_->set_row_weight(row, weight);
    }
    return *this;
  }

  /// Sets the insets.
  /// \param left The inset at the left, in logical pixels, or a spacing
  /// constant.
  /// \param top The inset at the top, in logical pixels, or a spacing constant.
  /// \param right The inset at the right, in logical pixels, or a spacing
  /// constant.
  /// \param bottom The inset at the bottom, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float left, float top, float right, float bottom) {
    if (layout_ != nullptr) {
      layout_->set_insets(left, top, right, bottom);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param horizontal The inset at the left and right, in logical pixels, or a
  /// spacing constant.
  /// \param vertical The inset at the top and bottom, in logical pixels, or a
  /// spacing constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float horizontal, float vertical) {
    if (layout_ != nullptr) {
      layout_->set_insets(horizontal, vertical);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param insets The inset on all four sides, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float insets) {
    if (layout_ != nullptr) {
      layout_->set_insets(insets);
    }
    return *this;
  }

  /// Sets the explicit minimum.
  /// \param size The explicit minimum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_min_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_min_size(size);
    }
    return *this;
  }
  /// Sets the explicit maximum.
  /// \param size The explicit maximum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_max_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_max_size(size);
    }
    return *this;
  }
  /// Sets the explicit preferred size.
  /// \param size The explicit preferred size, in logical pixels; size_unset for
  /// a part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_preferred_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_preferred_size(size);
    }
    return *this;
  }
  /// Sets the explicit alignment.
  /// \param alignment The explicit alignment; an unset part is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_alignment(layout::Alignment alignment) {
    if (layout_ != nullptr) {
      layout_->set_explicit_alignment(alignment);
    }
    return *this;
  }

  /// The layout built.
  /// \return The layout, as layout(); nullptr for a builder without layout,
  /// as after a failed add.
  // Haiku's builders convert to what they built, `GridLayout* x =
  // builder::...;` NOLINTNEXTLINE(google-explicit-constructor)
  operator GridLayout*() { return layout_; }

 private:
  GridLayout* layout_;
};

/// Builds a SplitView: views and layouts with splitters between them.
template <typename ParentBuilder>
class Split : public Base<ParentBuilder> {
 public:
  using ThisBuilder = Split<ParentBuilder>;  ///< This builder.
  using GroupBuilder = Group<ThisBuilder>;   ///< For a nested group.
  using GridBuilder = Grid<ThisBuilder>;     ///< For a nested grid.
  using SplitBuilder = Split<ThisBuilder>;   ///< For a nested split view.
  using CardBuilder = Cards<ThisBuilder>;    ///< For nested cards.

  /// Builds on \a view. (Haiku's Split(orientation) made a view without an
  /// owner.) nullptr makes a builder without view, as after a failed add (see
  /// Base).
  /// \param view The split view to build on; may be nullptr.
  explicit Split(SplitView* view) : view_(view) {}

  /// The split view built; nullptr after a failed add.
  /// \return The split view; nullptr for a builder without view.
  [[nodiscard]] SplitView* view() const { return view_; }
  /// Stores view() in \a view.
  /// \param view Receives view(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_view(View** view) {
    assert(view != nullptr && "builder get_view(): nullptr");
    if (view != nullptr) {
      *view = view_;
    }
    return *this;
  }
  /// Stores view() in \a view.
  /// \param view Receives view(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_split_view(SplitView** view) {
    assert(view != nullptr && "builder::Split::get_split_view(): nullptr");
    if (view != nullptr) {
      *view = view_;
    }
    return *this;
  }

  /// Adds \a view.
  /// \param view The view to add, taken over by the split view, destroyed if
  /// the add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view) {
    return add(std::move(view), 1.0F);
  }
  /// Adds \a view with \a weight.
  /// \param view The view to add, taken over by the split view, destroyed if
  /// the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view, float weight) {
    if (view_ != nullptr) {
      view_->add_view(std::move(view), weight);
    }
    return *this;
  }
  /// Adds \a item.
  /// \param item The item to add, taken over by the split view, destroyed if
  /// the add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item) {
    return add(std::move(item), 1.0F);
  }
  /// Adds \a item with \a weight.
  /// \param item The item to add, taken over by the split view, destroyed if
  /// the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item, float weight) {
    if (view_ != nullptr) {
      view_->add_item(std::move(item), weight);
    }
    return *this;
  }

  /// Adds a nested group and builds it.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(layout::Orientation orientation,
                         float spacing = use_default_spacing,
                         float weight = 1.0F) {
    return add_group(std::make_unique<GroupLayout>(orientation, spacing),
                     weight);
  }
  /// Adds \a group_view and builds its layout.
  /// \param group_view The view to add, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupView> group_view,
                         float weight = 1.0F) {
    GroupView* view = group_view.get();
    if (view_ == nullptr ||
        view_->add_view(std::move(group_view), weight) == nullptr) {
      view = nullptr;
    }
    GroupBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a group_layout nested and builds it.
  /// \param group_layout The layout to nest, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupLayout> group_layout,
                         float weight = 1.0F) {
    GroupBuilder builder(dynamic_cast<GroupLayout*>(
        view_ != nullptr ? view_->add_item(std::move(group_layout), weight)
                         : nullptr));
    builder.set_parent(this);
    return builder;
  }

  /// Adds a nested grid and builds it.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(float horizontal = use_default_spacing,
                       float vertical = use_default_spacing,
                       float weight = 1.0F) {
    return add_grid(std::make_unique<GridLayout>(horizontal, vertical), weight);
  }
  /// Adds \a grid_view and builds its layout.
  /// \param grid_view The view to add, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridView> grid_view,
                       float weight = 1.0F) {
    GridView* view = grid_view.get();
    if (view_ == nullptr ||
        view_->add_view(std::move(grid_view), weight) == nullptr) {
      view = nullptr;
    }
    GridBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a grid_layout nested and builds it.
  /// \param grid_layout The layout to nest, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridLayout> grid_layout,
                       float weight = 1.0F) {
    GridBuilder builder(dynamic_cast<GridLayout*>(
        view_ != nullptr ? view_->add_item(std::move(grid_layout), weight)
                         : nullptr));
    builder.set_parent(this);
    return builder;
  }

  /// Adds a nested split view and builds it.
  /// \param orientation Orientation::horizontal for parts side by side,
  /// Orientation::vertical for parts one above the other.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(layout::Orientation orientation,
                         float spacing = use_default_spacing,
                         float weight = 1.0F) {
    return add_split(std::make_unique<SplitView>(orientation, spacing), weight);
  }
  /// Adds \a split_view and builds it.
  /// \param split_view The view to add, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(std::unique_ptr<SplitView> split_view,
                         float weight = 1.0F) {
    SplitView* view = split_view.get();
    if (view_ == nullptr ||
        view_->add_view(std::move(split_view), weight) == nullptr) {
      view = nullptr;
    }
    SplitBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a card view and builds its layout.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(float weight = 1.0F) {
    return add_cards(std::make_unique<CardView>(), weight);
  }
  /// Adds \a card_layout nested and builds it.
  /// \param card_layout The layout to nest, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardLayout> card_layout,
                        float weight = 1.0F) {
    CardBuilder builder(dynamic_cast<CardLayout*>(
        view_ != nullptr ? view_->add_item(std::move(card_layout), weight)
                         : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a card_view and builds its layout.
  /// \param card_view The view to add, taken over by the split view,
  /// destroyed if the add fails.
  /// \param weight Its share of the space beyond the preferred sizes, relative
  /// to the others.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardView> card_view,
                        float weight = 1.0F) {
    CardView* view = card_view.get();
    if (view_ == nullptr ||
        view_->add_view(std::move(card_view), weight) == nullptr) {
      view = nullptr;
    }
    CardBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Whether all items may collapse.
  /// \param collapsible Whether the items may collapse.
  /// \return This builder, for chaining.
  ThisBuilder& set_collapsible(bool collapsible) {
    if (view_ != nullptr) {
      view_->set_collapsible(collapsible);
    }
    return *this;
  }
  /// Whether item \a index may collapse.
  /// \param index The item's index, from 0.
  /// \param collapsible Whether the item may collapse.
  /// \return This builder, for chaining.
  ThisBuilder& set_collapsible(std::int32_t index, bool collapsible) {
    if (view_ != nullptr) {
      view_->set_collapsible(index, collapsible);
    }
    return *this;
  }
  /// Whether items \a first to \a last may collapse.
  /// \param first The first item's index, from 0.
  /// \param last The last item's index, inclusive.
  /// \param collapsible Whether the items may collapse.
  /// \return This builder, for chaining.
  ThisBuilder& set_collapsible(std::int32_t first, std::int32_t last,
                               bool collapsible) {
    if (view_ != nullptr) {
      view_->set_collapsible(first, last, collapsible);
    }
    return *this;
  }

  /// Sets the insets.
  /// \param left The inset at the left, in logical pixels, or a spacing
  /// constant.
  /// \param top The inset at the top, in logical pixels, or a spacing constant.
  /// \param right The inset at the right, in logical pixels, or a spacing
  /// constant.
  /// \param bottom The inset at the bottom, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float left, float top, float right, float bottom) {
    if (view_ != nullptr) {
      view_->set_insets(left, top, right, bottom);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param horizontal The inset at the left and right, in logical pixels, or a
  /// spacing constant.
  /// \param vertical The inset at the top and bottom, in logical pixels, or a
  /// spacing constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float horizontal, float vertical) {
    if (view_ != nullptr) {
      view_->set_insets(horizontal, vertical);
    }
    return *this;
  }
  /// Sets the insets.
  /// \param insets The inset on all four sides, in logical pixels, or a spacing
  /// constant.
  /// \return This builder, for chaining.
  ThisBuilder& set_insets(float insets) {
    if (view_ != nullptr) {
      view_->set_insets(insets);
    }
    return *this;
  }

  /// The split view built.
  /// \return The split view, as view(); nullptr for a builder without split
  /// view, as after a failed add.
  // Haiku's builders convert to what they built, `SplitView* x = builder::...;`
  // NOLINTNEXTLINE(google-explicit-constructor)
  operator SplitView*() { return view_; }

 private:
  SplitView* view_;
};

/// Builds a CardLayout: pages of which one is shown.
template <typename ParentBuilder>
class Cards : public Base<ParentBuilder> {
 public:
  using ThisBuilder = Cards<ParentBuilder>;  ///< This builder.
  using GroupBuilder = Group<ThisBuilder>;   ///< For a nested group.
  using GridBuilder = Grid<ThisBuilder>;     ///< For a nested grid.
  using SplitBuilder = Split<ThisBuilder>;   ///< For a nested split view.
  using CardBuilder = Cards<ThisBuilder>;    ///< For nested cards.

  /// Cards as the layout of \a window.
  /// \param window The window that gets the new layout as its own; not nullptr.
  explicit Cards(Window* window) : layout_(nullptr) {
    assert(window != nullptr && "builder::Cards: window is nullptr");
    if (window != nullptr) {
      layout_ = dynamic_cast<CardLayout*>(
          window->set_layout(std::make_unique<CardLayout>()));
    }
  }
  /// Cards as the layout of \a view.
  /// \param view The view that gets the new layout as its own; not nullptr. A
  /// view whose view color is default_view_color (white) gets the panel color.
  explicit Cards(View* view) : layout_(nullptr) {
    assert(view != nullptr && "builder::Cards: view is nullptr");
    if (view != nullptr) {
      details::adopt_panel_color(view);
      layout_ = dynamic_cast<CardLayout*>(
          view->set_layout(std::make_unique<CardLayout>()));
    }
  }
  /// Builds on \a layout, which needs a target view; nullptr makes a builder
  /// without layout (see Base).
  /// \param layout The layout to build on; may be nullptr.
  explicit Cards(CardLayout* layout) : layout_(layout) {}
  /// Builds on the layout of \a view; nullptr makes a builder without layout.
  /// \param view The view whose layout to build on; may be nullptr.
  explicit Cards(CardView* view)
      : layout_(view != nullptr ? view->card_layout() : nullptr) {}

  /// The layout built; nullptr after a failed add.
  /// \return The layout; nullptr for a builder without layout.
  [[nodiscard]] CardLayout* layout() const { return layout_; }
  /// Its owner view; nullptr for a nested layout.
  /// \return The layout's owner view; nullptr for a nested layout or a builder
  /// without layout.
  [[nodiscard]] View* view() const {
    return layout_ != nullptr ? layout_->owner() : nullptr;
  }
  /// Stores layout() in \a layout.
  /// \param layout Receives layout(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_layout(CardLayout** layout) {
    assert(layout != nullptr && "builder::Cards::get_layout(): nullptr");
    if (layout != nullptr) {
      *layout = layout_;
    }
    return *this;
  }
  /// Stores view() in \a view.
  /// \param view Receives view(); not nullptr.
  /// \return This builder, for chaining.
  ThisBuilder& get_view(View** view) {
    assert(view != nullptr && "builder get_view(): nullptr");
    if (view != nullptr) {
      *view = this->view();
    }
    return *this;
  }

  /// Adds \a view as a page.
  /// \param view The view to add, taken over by the layout's target view,
  /// destroyed if the add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<View> view) {
    if (layout_ != nullptr) {
      layout_->add_view(std::move(view));
    }
    return *this;
  }
  /// Adds \a item as a page.
  /// \param item The item to add, taken over by the layout, destroyed if the
  /// add fails.
  /// \return This builder, for chaining.
  ThisBuilder& add(std::unique_ptr<LayoutItem> item) {
    if (layout_ != nullptr) {
      layout_->add_item(std::move(item));
    }
    return *this;
  }

  /// Adds a nested group as a page.
  /// \param orientation Orientation::horizontal for a row,
  /// Orientation::vertical for a column.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(layout::Orientation orientation,
                         float spacing = use_default_spacing) {
    return add_group(std::make_unique<GroupLayout>(orientation, spacing));
  }
  /// Adds \a group_view as a page.
  /// \param group_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupView> group_view) {
    GroupView* view = group_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(group_view)) == nullptr) {
      view = nullptr;
    }
    GroupBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a group_layout nested as a page.
  /// \param group_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \return A builder for the new group, whose end() returns to this builder;
  /// without layout if the add failed.
  GroupBuilder add_group(std::unique_ptr<GroupLayout> group_layout) {
    GroupBuilder builder(dynamic_cast<GroupLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(group_layout))
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }

  /// Adds a nested grid as a page.
  /// \param horizontal The space between columns, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \param vertical The space between rows, in logical pixels, or a spacing
  /// constant; use_default_spacing for the look's item spacing.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(float horizontal = use_default_spacing,
                       float vertical = use_default_spacing) {
    return add_grid(std::make_unique<GridLayout>(horizontal, vertical));
  }
  /// Adds \a grid_layout nested as a page.
  /// \param grid_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridLayout> grid_layout) {
    GridBuilder builder(dynamic_cast<GridLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(grid_layout))
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a grid_view as a page.
  /// \param grid_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \return A builder for the new grid, whose end() returns to this builder;
  /// without layout if the add failed.
  GridBuilder add_grid(std::unique_ptr<GridView> grid_view) {
    GridView* view = grid_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(grid_view)) == nullptr) {
      view = nullptr;
    }
    GridBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a split view as a page.
  /// \param orientation Orientation::horizontal for parts side by side,
  /// Orientation::vertical for parts one above the other.
  /// \param spacing The space between the items, in logical pixels, or a
  /// spacing constant; use_default_spacing for the look's item spacing.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(layout::Orientation orientation,
                         float spacing = use_default_spacing) {
    return add_split(std::make_unique<SplitView>(orientation, spacing));
  }
  /// Adds \a split_view as a page.
  /// \param split_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \return A builder for the new split view, whose end() returns to this
  /// builder; without view if the add failed.
  SplitBuilder add_split(std::unique_ptr<SplitView> split_view) {
    SplitView* view = split_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(split_view)) == nullptr) {
      view = nullptr;
    }
    SplitBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Adds a card view as a page.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards() { return add_cards(std::make_unique<CardView>()); }
  /// Adds \a card_layout nested as a page.
  /// \param card_layout The layout to nest, taken over by the layout,
  /// destroyed if the add fails.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardLayout> card_layout) {
    CardBuilder builder(dynamic_cast<CardLayout*>(
        layout_ != nullptr ? layout_->add_item(std::move(card_layout))
                           : nullptr));
    builder.set_parent(this);
    return builder;
  }
  /// Adds \a card_view as a page.
  /// \param card_view The view to add; the layout's target view takes
  /// ownership, destroyed if the add fails.
  /// \return A builder for the new cards, whose end() returns to this builder;
  /// without layout if the add failed.
  CardBuilder add_cards(std::unique_ptr<CardView> card_view) {
    CardView* view = card_view.get();
    if (layout_ == nullptr ||
        layout_->add_view(std::move(card_view)) == nullptr) {
      view = nullptr;
    }
    CardBuilder builder(view);
    builder.set_parent(this);
    return builder;
  }

  /// Sets the explicit minimum.
  /// \param size The explicit minimum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_min_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_min_size(size);
    }
    return *this;
  }
  /// Sets the explicit maximum.
  /// \param size The explicit maximum size, in logical pixels; size_unset for a
  /// part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_max_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_max_size(size);
    }
    return *this;
  }
  /// Sets the explicit preferred size.
  /// \param size The explicit preferred size, in logical pixels; size_unset for
  /// a part that is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_preferred_size(gfx::Size size) {
    if (layout_ != nullptr) {
      layout_->set_explicit_preferred_size(size);
    }
    return *this;
  }
  /// Sets the explicit alignment.
  /// \param alignment The explicit alignment; an unset part is not overridden.
  /// \return This builder, for chaining.
  ThisBuilder& set_explicit_alignment(layout::Alignment alignment) {
    if (layout_ != nullptr) {
      layout_->set_explicit_alignment(alignment);
    }
    return *this;
  }

  /// Shows page \a index.
  /// \param index The page's index, from 0, in the order the pages were added.
  /// \return This builder, for chaining.
  ThisBuilder& set_visible_item(std::int32_t index) {
    if (layout_ != nullptr) {
      layout_->set_visible_item(index);
    }
    return *this;
  }

  /// The layout built.
  /// \return The layout, as layout(); nullptr for a builder without layout,
  /// as after a failed add.
  // Haiku's builders convert to what they built, `CardLayout* x =
  // builder::...;` NOLINTNEXTLINE(google-explicit-constructor)
  operator CardLayout*() { return layout_; }

 private:
  CardLayout* layout_;
};

/// Fills a Menu (or a MenuBar) with items and submenus.
///
/// NewGUI: as with the layouts (see Base), an add can fail: a menu laid out as
/// a matrix refuses items without a frame, and destroys them. The item builder
/// of a failed add_item() has no item: its setters do nothing, get_item()
/// stores nullptr. The builder of a failed add_menu() has no menu: get_menu()
/// stores nullptr, everything added to it is discarded, and end() returns as
/// usual. Haiku's builder went on with the item or menu that was not added.
template <typename ParentBuilder>
class Menu : public Base<ParentBuilder> {
 public:
  using ThisBuilder = Menu<ParentBuilder>;      ///< This builder.
  using ItemBuilder = MenuItem<ParentBuilder>;  ///< For the item just added.
  using MenuBuilder = Menu<ThisBuilder>;        ///< For a submenu.

  /// Builds on \a menu; nullptr discards all adds.
  /// \param menu The menu to fill; may be nullptr.
  explicit Menu(widgets::Menu* menu) : menu_(menu) {}

  /// Stores the menu in \a menu.
  /// \param menu Receives the menu; nullptr after a failed add_menu().
  /// \return This builder, for chaining.
  ThisBuilder& get_menu(widgets::Menu*& menu) {
    menu = menu_;
    return *this;
  }

  /// Adds \a item.
  /// \param item The item to add, taken over by the menu, destroyed if the
  /// add fails.
  /// \return A builder for the new item that goes on adding to this menu;
  /// without item if the add failed.
  ItemBuilder add_item(std::unique_ptr<widgets::MenuItem> item) {
    widgets::MenuItem* added = item.get();
    if (menu_ == nullptr || !menu_->add_item(std::move(item))) {
      added = nullptr;
    }
    return ItemBuilder(this->parent_, menu_, added);
  }
  /// Adds an item for the submenu \a menu.
  /// \param menu The submenu, taken over by the menu through its new item,
  /// destroyed if the add fails.
  /// \return A builder for the new item that goes on adding to this menu;
  /// without item if the add failed.
  ItemBuilder add_item(std::unique_ptr<widgets::Menu> menu) {
    widgets::MenuItem* added =
        menu_ != nullptr && menu_->add_item(std::move(menu))
            ? menu_->item_at(menu_->count_items() - 1)
            : nullptr;
    return ItemBuilder(this->parent_, menu_, added);
  }
  /// Adds an item sending \a message, with an optional shortcut.
  /// \param label The item's label; empty for none.
  /// \param message The message the item sends when chosen; the item owns it.
  /// nullptr for none.
  /// \param shortcut The shortcut character, typed with Command; 0 for none.
  /// \param modifiers The shortcut's modifier keys; Command is added unless
  /// Modifier::no_command is given. Ignored without a shortcut.
  /// \return A builder for the new item that goes on adding to this menu;
  /// without item if the add failed.
  ItemBuilder add_item(std::string_view label, std::unique_ptr<Message> message,
                       char shortcut = 0, ModifierFlags modifiers = {}) {
    return add_item(std::make_unique<widgets::MenuItem>(
        label, std::move(message),
        static_cast<std::uint32_t>(static_cast<unsigned char>(shortcut)),
        modifiers));
  }
  /// Adds an item sending a message \a message_what.
  /// \param label The item's label; empty for none.
  /// \param message_what The what of the message the item sends.
  /// \param shortcut The shortcut character, typed with Command; 0 for none.
  /// \param modifiers The shortcut's modifier keys; Command is added unless
  /// Modifier::no_command is given. Ignored without a shortcut.
  /// \return A builder for the new item that goes on adding to this menu;
  /// without item if the add failed.
  ItemBuilder add_item(std::string_view label, std::uint32_t message_what,
                       char shortcut = 0, ModifierFlags modifiers = {}) {
    return add_item(label, std::make_unique<Message>(message_what), shortcut,
                    modifiers);
  }

  /// Adds the submenu \a menu and builds on it; end() comes back here.
  /// \param menu The submenu to add, taken over by the menu, destroyed if the
  /// add fails.
  /// \return A builder for the submenu, whose end() returns to this builder;
  /// without menu if the add failed.
  MenuBuilder add_menu(std::unique_ptr<widgets::Menu> menu) {
    // a refused submenu is destroyed: the builder
    // goes on without one
    widgets::Menu* added = menu.get();
    if (menu_ == nullptr || !menu_->add_item(std::move(menu))) {
      added = nullptr;
    }
    MenuBuilder builder(added);
    builder.set_parent(this);
    return builder;
  }
  /// Adds a new submenu \a title and builds on it.
  /// \param title The submenu's title, which its item shows.
  /// \param layout How the submenu arranges its items.
  /// \return A builder for the submenu, whose end() returns to this builder;
  /// without menu if the add failed.
  MenuBuilder add_menu(
      std::string_view title,
      widgets::MenuLayout layout = widgets::MenuLayout::in_column) {
    return add_menu(std::make_unique<widgets::Menu>(title, layout));
  }

  /// Adds a separator.
  /// \return This builder, for chaining.
  ThisBuilder& add_separator() {
    if (menu_ != nullptr) {
      (void)menu_->add_separator_item();
    }
    return *this;
  }

 private:
  widgets::Menu* menu_;
};

/// The item a Menu builder just added: sets it up, then goes on adding to the
/// same menu. It is that menu's builder, so end() ends the menu, not the item:
/// it returns to the builder the menu was added to, as in Haiku. One end() per
/// menu after its items:
///
///     builder.add_menu("File")
///         .add_item("Open", msg_open, 'O')
///         .add_separator()
///         .add_item("Quit", msg_quit_requested, 'Q')
///         .end()  // back to the menu bar
///         .add_menu("Edit")…
template <typename ParentBuilder>
class MenuItem : public Menu<ParentBuilder> {
 public:
  using ThisBuilder = MenuItem<ParentBuilder>;  ///< This builder.

  /// For \a item of \a menu.
  /// \param parent_builder The builder end() returns to.
  /// \param menu The menu the item is in; nullptr if the builder has none.
  /// \param item The item to set up; nullptr after a failed add.
  MenuItem(ParentBuilder* parent_builder, widgets::Menu* menu,
           widgets::MenuItem* item)
      : Menu<ParentBuilder>(menu), menu_item_(item) {
    this->set_parent(parent_builder);
  }

  /// Stores the item in \a item.
  /// \param item Receives the item; nullptr after a failed add.
  /// \return This builder, for chaining.
  ThisBuilder& get_item(widgets::MenuItem*& item) {
    item = menu_item_;
    return *this;
  }

  /// Enables or disables the item.
  /// \param enabled true to enable the item, false to disable it.
  /// \return This builder, for chaining.
  ThisBuilder& set_enabled(bool enabled) {
    if (menu_item_ != nullptr) {
      menu_item_->set_enabled(enabled);
    }
    return *this;
  }
  /// Where the item sends its message (Haiku: a handler and looper).
  /// \param target Where the item sends its message.
  /// \return This builder, for chaining.
  ThisBuilder& set_target(Messenger target) {
    if (menu_item_ != nullptr) {
      menu_item_->set_target(std::move(target));
    }
    return *this;
  }
  /// Marks the item.
  /// \param marked true to mark the item, false to unmark it.
  /// \return This builder, for chaining.
  ThisBuilder& set_marked(bool marked) {
    if (menu_item_ != nullptr) {
      menu_item_->set_marked(marked);
    }
    return *this;
  }

 private:
  widgets::MenuItem* menu_item_;
};

}  // namespace ngui::layout::builder
