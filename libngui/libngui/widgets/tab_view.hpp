/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/support_defs.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

class TabView;

/*! Which tab is drawn (Haiku's tab_position). */
enum class TabPosition : std::uint8_t {
  first, /*!< B_TAB_FIRST */
  front, /*!< B_TAB_FRONT: the selected tab. */
  any    /*!< B_TAB_ANY */
};

/*! On which side of a tab view the tabs are (Haiku's BTabView::tab_side). */
enum class TabSide : std::uint8_t {
  left,  /*!< kLeftSide */
  right, /*!< kRightSide */
  top,   /*!< kTopSide */
  bottom /*!< kBottomSide */
};

/*! One tab of a BTabView: a label and the view shown when it is selected
    (Haiku's BTab). The label is the view's name unless set.

    Differences to Haiku: the tab owns its view while the view is not in
    the tab view (Haiku: always; it deleted the view with the tab); drawing
    hooks get the DrawContext.
*/
class NGUI_EXPORT Tab {
 public:
  explicit Tab(std::unique_ptr<View> contents_view = nullptr);
  /*!< A tab showing \a contents_view. */
  virtual ~Tab();
  /*!< Destroys the tab and a view it owns. */

  Tab(const Tab&) = delete;
  Tab& operator=(const Tab&) = delete;

  const std::string& label() const;
  /*!< The label. */
  virtual void set_label(std::string_view label);
  /*!< Sets the label (ignored without a view, as in
       Haiku). */

  bool is_selected() const;
  /*!< Whether it is the selected tab. */
  virtual void select(View* owner);
  /*!< Shows its view in \a owner, the container view. */
  virtual void deselect();
  /*!< Takes its view out (without a layout). */

  virtual void set_enabled(bool enable);
  /*!< Enables or disables the tab. */
  bool is_enabled() const;
  /*!< Whether the tab is enabled. */

  void make_focus(bool focus = true);
  /*!< Marks it as the focused tab. */
  bool is_focus() const;
  /*!< Whether it is the focused tab. */

  virtual void set_view(std::unique_ptr<View> view);
  /*!< Replaces its view (and the label with the view's
       name); the old view is destroyed. */
  View* view() const;
  /*!< Its view, or nullptr. */

  virtual void draw_focus_mark(look::DrawContext& context, gfx::Rect frame);
  /*!< The focus line under the label. */
  virtual void draw_label(look::DrawContext& context, gfx::Rect frame);
  /*!< The label centered in \a frame. */
  virtual void draw_tab(look::DrawContext& context, gfx::Rect frame,
                        TabPosition position, bool full = true);
  /*!< The tab and its label. */

 private:
  friend class TabView;

  look::BorderFlags borders(View* owner, gfx::Rect frame) const;
  std::unique_ptr<View> take_view();

  bool enabled_ = true;
  bool selected_ = false;
  bool focus_ = false;
  View* view_ = nullptr;
  std::unique_ptr<View> owned_view_;
  TabView* tab_view_ = nullptr;
  std::string label_;
};

/*! Views on pages with a tab each, one page shown at a time (Haiku's
    BTabView). Clicking a tab, or the arrows and Enter or Space with the
    focus, selects a page; the back and forward mouse buttons go to the
    previous and next one. For a layout, the pages are cards of a
    CardLayout in the container view; at a frame, the selected page is
    the container's only child.

    Differences to Haiku: tabs and views are owned (add_tab() takes them as
    std::unique_ptr, remove_tab() gives the tab back with its view); the
    labels of tabs on the left or right side are turned as in Haiku, but
    only their text (Canvas::set_text_turn(); Haiku turned all the look
    drew); no scripting. Sizes are pixel counts.
*/
class NGUI_EXPORT TabView : public View {
 public:
  TabView(std::string_view name, ButtonWidth width = ButtonWidth::from_widest,
          ViewFlags flags = ViewFlag::full_update_on_resize |
                            ViewFlag::will_draw | ViewFlag::navigable_jump |
                            ViewFlag::frame_events | ViewFlag::navigable);
  /*!< A tab view for a layout. */
  TabView(gfx::Rect frame, std::string_view name,
          ButtonWidth width = ButtonWidth::as_usual,
          ResizingMode resizing_mode = follow_all,
          ViewFlags flags = ViewFlag::full_update_on_resize |
                            ViewFlag::will_draw | ViewFlag::navigable_jump |
                            ViewFlag::frame_events | ViewFlag::navigable);
  /*!< A tab view at \a frame. */
  ~TabView() override;
  /*!< Destroys it with its tabs and views. */

  void attached_to_window() override;
  /*!< Selects the first tab if none is; places the pages
       below the tabs at the height of the window's look. */
  void message_received(Message* message) override;
  /*!< msg_look_changed: places the pages below the tabs at
       the new look's height. */
  void key_down(std::string_view bytes) override;
  /*!< Arrows move the focus tab; Enter and Space select
       it. */
  void mouse_down(gfx::Point where) override;
  /*!< Selects the tab clicked, or the previous or next
       one with the back and forward buttons. */

  virtual void select(std::int32_t index);
  /*!< Shows page \a index. */
  std::int32_t selection() const;
  /*!< The selected page, or -1. */

  void window_activated(bool active) override;
  /*!< Draws the focus mark anew. */
  void make_focus(bool focused = true) override;
  /*!< Takes the focus; the selected tab is the focus tab. */
  virtual void set_focus_tab(std::int32_t tab, bool focused);
  /*!< Moves the keyboard focus to \a tab. */
  std::int32_t focus_tab() const;
  /*!< The tab with the keyboard focus, or -1. */

  void draw(look::DrawContext& context) override;
  /*!< Tabs, box and focus mark; the box first if the
       look runs it through the tabs (TabBar()). */
  virtual gfx::Rect draw_tabs(look::DrawContext& context);
  /*!< The tab frame and the tabs; returns the selected
       tab's frame. */
  virtual void draw_box(look::DrawContext& context,
                        gfx::Rect selected_tab_rect);
  /*!< The frame around the pages; from the middle of the
       tabs if the look runs it through them (TabBar()). */
  virtual gfx::Rect tab_frame(std::int32_t index) const;
  /*!< Where tab \a index is; empty for an invalid index.
       Neighboring tabs share a pixel, as in Haiku. The
       tabs start after the window spacing, or lie in the
       middle of their side if the look centers them
       (TabBar()). */

  gfx::Size min_size() override;
  /*!< Its layout's, or the tabs and the container's. */
  gfx::Size max_size() override;
  /*!< Its layout's, or the tabs and the container's. */
  gfx::Size preferred_size() override;
  /*!< Its layout's, or the tabs and the container's. */

  virtual void add_tab(std::unique_ptr<View> target,
                       std::unique_ptr<Tab> tab = nullptr);
  /*!< Adds a page with \a target in \a tab (a new Tab
       by default). */
  virtual std::unique_ptr<Tab> remove_tab(std::int32_t tab_index);
  /*!< Takes tab \a tab_index out, with its view. */
  Tab* tab_at(std::int32_t index) const;
  /*!< Tab \a index, or nullptr. */

  virtual void set_tab_width(ButtonWidth width);
  /*!< How wide the tabs are. */
  ButtonWidth tab_width() const;
  /*!< How wide the tabs are. */

  virtual void set_tab_height(float height);
  /*!< How high the tabs are (Haiku's measure: the bottom
       row of the tabs). */
  float tab_height() const;
  /*!< How high the tabs are: what set_tab_height() set, or
       else the look's height (control_height(), a pixel
       count, one more) or Haiku's from the font. */

  virtual void set_border(BorderStyle border_style);
  /*!< The frame around the pages. */
  BorderStyle border() const;
  /*!< The frame around the pages. */

  virtual void set_tab_side(TabSide tab_side);
  /*!< On which side the tabs are. */
  TabSide tab_side() const;
  /*!< On which side the tabs are. */

  View* container_view() const;
  /*!< The view the pages are shown in. */
  std::int32_t count_tabs() const;
  /*!< The number of tabs. */
  View* view_for_tab(std::int32_t tab_index) const;
  /*!< The view of tab \a tab_index, or nullptr. */
  std::int32_t index_of(const Tab* tab) const;
  /*!< The index of \a tab, or -1. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role tab_list. */
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< Its tabs: Tab with the label as name, Selected for the
       selected one, Disabled; Click. */
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;
  /*!< Click selects the tab. */

 private:
  void init_object(bool layouted, ButtonWidth width);
  void init_container_view(bool layouted);
  gfx::Size tabs_min_size() const;
  float border_width() const;
  float tabs_offset(float length) const;
  void layout_container_view(bool layouted);
  gfx::Size size(gfx::Size container_size) const;
  std::optional<gfx::Color> child_surface(
      const View& child, const look::Palette& palette) const override;

  std::vector<std::unique_ptr<Tab>> tab_list_;
  View* container_view_ = nullptr;
  ButtonWidth tab_width_setting_;
  float tab_height_ = 0;
  bool tab_height_set_ = false;
  // set_tab_height() was called: the look's height
  // (control_height()) does not count
  std::int32_t selection_ = -1;
  std::int32_t focus_ = -1;
  BorderStyle border_style_ = BorderStyle::fancy;
  TabSide tab_side_ = TabSide::top;
};

}  // namespace ngui::widgets
