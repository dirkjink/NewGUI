/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief TabView: pages of views, chosen by tabs.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>

namespace ngui::widgets {

class TabView;

/// Which tab is drawn (Haiku's tab_position).
enum class TabPosition : std::uint8_t {
  first,  ///< B_TAB_FIRST
  front,  ///< B_TAB_FRONT: the selected tab.
  any     ///< B_TAB_ANY
};

/// On which side of a tab view the tabs are (Haiku's BTabView::tab_side).
enum class TabSide : std::uint8_t {
  left,   ///< kLeftSide
  right,  ///< kRightSide
  top,    ///< kTopSide
  bottom  ///< kBottomSide
};

/// One tab of a BTabView: a label and the view shown when it is selected
/// (Haiku's BTab). The label is the view's name unless set.
///
/// Differences to Haiku: the tab owns its view while the view is not in the tab
/// view (Haiku: always; it deleted the view with the tab); drawing hooks get
/// the DrawContext.
class LIBNGUI_EXPORT Tab {
 public:
  /// A tab showing \a contents_view.
  explicit Tab(std::unique_ptr<View> contents_view = nullptr);
  /// Destroys the tab and a view it owns.
  virtual ~Tab();

  Tab(const Tab&) = delete;
  Tab& operator=(const Tab&) = delete;
  Tab(Tab&&) = delete;
  Tab& operator=(Tab&&) = delete;

  /// The label.
  [[nodiscard]] const std::string& label() const;
  /// Sets the label (ignored without a view, as in Haiku).
  virtual void set_label(std::string_view label);

  /// Whether it is the selected tab.
  [[nodiscard]] bool is_selected() const;
  /// Shows its view in \a owner, the container view.
  virtual void select(View* owner);
  /// Takes its view out (without a layout).
  virtual void deselect();

  /// Enables or disables the tab.
  virtual void set_enabled(bool enable);
  /// Whether the tab is enabled.
  [[nodiscard]] bool is_enabled() const;

  /// Marks it as the focused tab.
  void make_focus(bool focus = true);
  /// Whether it is the focused tab.
  [[nodiscard]] bool is_focus() const;

  /// Replaces its view (and the label with the view's name); the old view is
  /// destroyed.
  virtual void set_view(std::unique_ptr<View> view);
  /// Its view, or nullptr.
  [[nodiscard]] View* view() const;

  /// The focus line under the label.
  virtual void draw_focus_mark(look::DrawContext& context, gfx::Rect half_open);
  /// The label centered in \a frame.
  virtual void draw_label(look::DrawContext& context, gfx::Rect frame);
  /// The tab and its label.
  virtual void draw_tab(look::DrawContext& context, gfx::Rect frame,
                        TabPosition position, bool full = true);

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

/// Views on pages with a tab each, one page shown at a time (Haiku's BTabView).
/// Clicking a tab, or the arrows and Enter or Space with the focus, selects a
/// page; the back and forward mouse buttons go to the previous and next one.
/// For a layout, the pages are cards of a CardLayout in the container view; at
/// a frame, the selected page is the container's only child.
///
/// Differences to Haiku: tabs and views are owned (add_tab() takes them as
/// std::unique_ptr, remove_tab() gives the tab back with its view); the labels
/// of tabs on the left or right side are turned as in Haiku, but only their
/// text (Canvas::set_text_turn(); Haiku turned all the look drew); no
/// scripting. Sizes are pixel counts.
class LIBNGUI_EXPORT TabView : public View {
 public:
  /// A tab view for a layout.
  TabView(std::string_view name, ButtonWidth width = ButtonWidth::from_widest,
          ViewFlags flags = ViewFlag::full_update_on_resize |
                            ViewFlag::will_draw | ViewFlag::navigable_jump |
                            ViewFlag::frame_events | ViewFlag::navigable);
  /// A tab view at \a frame.
  TabView(gfx::Rect frame, std::string_view name,
          ButtonWidth width = ButtonWidth::as_usual,
          ResizingMode resizing_mode = follow_all,
          ViewFlags flags = ViewFlag::full_update_on_resize |
                            ViewFlag::will_draw | ViewFlag::navigable_jump |
                            ViewFlag::frame_events | ViewFlag::navigable);
  /// Destroys it with its tabs and views.
  ~TabView() override;
  TabView(const TabView&) = delete;
  TabView& operator=(const TabView&) = delete;
  TabView(TabView&&) = delete;
  TabView& operator=(TabView&&) = delete;

  /// Selects the first tab if none is; places the pages below the tabs at the
  /// height of the window's look.
  void attached_to_window() override;
  /// msg_look_changed: places the pages below the tabs at the new look's
  /// height.
  void message_received(Message* message) override;
  /// Arrows move the focus tab; Enter and Space select it.
  void key_down(std::string_view bytes) override;
  /// Selects the tab clicked, or the previous or next one with the back and
  /// forward buttons.
  void mouse_down(gfx::Point where) override;

  /// Shows page \a index.
  virtual void select(std::int32_t index);
  /// The selected page, or -1.
  [[nodiscard]] std::int32_t selection() const;

  /// Draws the focus mark anew.
  void window_activated(bool active) override;
  /// Takes the focus; the selected tab is the focus tab.
  void make_focus(bool focused = true) override;
  /// Moves the keyboard focus to \a tab.
  virtual void set_focus_tab(std::int32_t tab, bool focused);
  /// The tab with the keyboard focus, or -1.
  [[nodiscard]] std::int32_t focus_tab() const;

  /// Tabs, box and focus mark; the box first if the look runs it through the
  /// tabs (TabBar()).
  void draw(look::DrawContext& context) override;
  /// The tab frame and the tabs; returns the selected tab's frame.
  virtual gfx::Rect draw_tabs(look::DrawContext& context);
  /// The frame around the pages; from the middle of the tabs if the look runs
  /// it through them (TabBar()).
  virtual void draw_box(look::DrawContext& context,
                        gfx::Rect selected_tab_rect);
  /// Where tab \a index is; empty for an invalid index. Neighboring tabs share
  /// a pixel, as in Haiku. The tabs start after the window spacing, or lie in
  /// the middle of their side if the look centers them (TabBar()).
  [[nodiscard]] virtual gfx::Rect tab_frame(std::int32_t index) const;

  /// Its layout's, or the tabs and the container's.
  gfx::Size min_size() override;
  /// Its layout's, or the tabs and the container's.
  gfx::Size max_size() override;
  /// Its layout's, or the tabs and the container's.
  gfx::Size preferred_size() override;

  /// Adds a page with \a target in \a tab (a new Tab by default).
  virtual void add_tab(std::unique_ptr<View> target,
                       std::unique_ptr<Tab> tab = nullptr);
  /// Takes tab \a tab_index out, with its view.
  virtual std::unique_ptr<Tab> remove_tab(std::int32_t tab_index);
  /// Tab \a index, or nullptr.
  [[nodiscard]] Tab* tab_at(std::int32_t index) const;

  /// How wide the tabs are.
  virtual void set_tab_width(ButtonWidth width);
  /// How wide the tabs are.
  [[nodiscard]] ButtonWidth tab_width() const;

  /// How high the tabs are (Haiku's measure: the bottom row of the tabs).
  virtual void set_tab_height(float height);
  /// How high the tabs are: what set_tab_height() set, or else the look's
  /// height (control_height(), a pixel count, one more) or Haiku's from the
  /// font.
  [[nodiscard]] float tab_height() const;

  /// The frame around the pages.
  virtual void set_border(BorderStyle border_style);
  /// The frame around the pages.
  [[nodiscard]] BorderStyle border() const;

  /// On which side the tabs are.
  virtual void set_tab_side(TabSide tab_side);
  /// On which side the tabs are.
  [[nodiscard]] TabSide tab_side() const;

  /// The view the pages are shown in.
  [[nodiscard]] View* container_view() const;
  /// The number of tabs.
  [[nodiscard]] std::int32_t count_tabs() const;
  /// The view of tab \a tab_index, or nullptr.
  [[nodiscard]] View* view_for_tab(std::int32_t tab_index) const;
  /// The index of \a tab, or -1.
  std::int32_t index_of(const Tab* tab) const;

  // Accessibility

  /// Role tab_list.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its tabs: Tab with the label as name, Selected for the selected one,
  /// Disabled; Click.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// Click selects the tab.
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 private:
  void init_object(bool layouted, ButtonWidth width);
  void init_container_view(bool layouted);
  [[nodiscard]] gfx::Size tabs_min_size() const;
  [[nodiscard]] float border_width() const;
  [[nodiscard]] float tabs_offset(float length) const;
  void layout_container_view(bool layouted);
  [[nodiscard]] gfx::Size size(gfx::Size container_size) const;
  [[nodiscard]] std::optional<gfx::Color> child_surface(
      const View& child, const look::Palette& palette) const override;

  std::vector<std::unique_ptr<Tab>> tab_list_;
  View* container_view_ = nullptr;
  ButtonWidth tab_width_setting_{};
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
