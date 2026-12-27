// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief TabView: pages of views, chosen by tabs.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

/// One tab of a TabView: a label and the view shown when it is selected
/// (Haiku's BTab). The label is the view's name unless set.
///
/// Differences to Haiku: the tab owns its view while the view is not in the tab
/// view (Haiku: always; it deleted the view with the tab); drawing hooks get
/// the DrawContext.
class LIBNGUI_EXPORT Tab {
 public:
  /// A tab showing \a contents_view.
  /// \param contents_view The view of its page, taken over; its name becomes
  /// the
  /// label. nullptr for none.
  explicit Tab(std::unique_ptr<View> contents_view = nullptr);
  /// Destroys the tab and a view it owns.
  virtual ~Tab();

  Tab(const Tab&) = delete;
  Tab& operator=(const Tab&) = delete;
  Tab(Tab&&) = delete;
  Tab& operator=(Tab&&) = delete;

  /// The label.
  /// \return The label, UTF-8; empty if none.
  [[nodiscard]] const std::string& label() const;
  /// Sets the label (ignored without a view, as in Haiku).
  /// \param label The new label, UTF-8.
  virtual void set_label(std::string_view label);

  /// Whether it is the selected tab.
  /// \return true if it is the selected tab.
  [[nodiscard]] bool is_selected() const;
  /// Shows its view in \a owner, the container view.
  /// \param owner The container view the page goes into; nullptr only marks the
  /// tab selected.
  virtual void select(View* owner);
  /// Takes its view out (without a layout).
  virtual void deselect();

  /// Enables or disables the tab. The user cannot select a disabled tab: a
  /// click on it and Enter or Space on it do nothing, the back and forward
  /// mouse buttons go past it, and assistive technology is refused (NewGUI:
  /// Haiku only drew it disabled). TabView::select() still shows its page,
  /// and a tab stays selected when it is disabled.
  /// \param enable true to enable it, false to disable it.
  virtual void set_enabled(bool enable);
  /// Whether the tab is enabled.
  /// \return true if the tab is enabled (the default).
  [[nodiscard]] bool is_enabled() const;

  /// Marks it as the focused tab.
  /// \param focus true to mark it as the focused tab, false to unmark it.
  void make_focus(bool focus = true);
  /// Whether it is the focused tab.
  /// \return true if it is the focused tab.
  [[nodiscard]] bool is_focus() const;

  /// Replaces its view (and the label with the view's name) and gives the old
  /// one back.
  /// \param view The new view, taken over; nullptr is ignored.
  /// \return The old view, now the caller's (NewGUI: Haiku deleted it);
  /// nullptr if there was none or \a view is nullptr.
  [[nodiscard]] virtual std::unique_ptr<View> set_view(
      std::unique_ptr<View> view);
  /// Its view, or nullptr.
  /// \return Its view, owned by the tab or by the tab view's container; nullptr
  /// if it has none.
  [[nodiscard]] View* view();
  /// As above, for a tab that is only read (ADR-162).
  /// \return Its view, owned by the tab or by the tab view's container; nullptr
  /// if it has none.
  [[nodiscard]] const View* view() const;

  /// The focus line under the label.
  /// \param context The canvas, look and environment to draw with.
  /// \param half_open The tab's frame, in the tab view's coordinates.
  virtual void draw_focus_mark(look::DrawContext& context, gfx::Rect half_open);
  /// The label centered in \a frame.
  /// \param context The canvas, look and environment to draw with.
  /// \param frame The tab's frame, in the tab view's coordinates.
  virtual void draw_label(look::DrawContext& context, gfx::Rect frame);
  /// The tab and its label.
  /// \param context The canvas, look and environment to draw with.
  /// \param frame The tab's frame, in the tab view's coordinates.
  /// \param position Which tab it is; unused, the look decides from the index.
  /// \param full Whether the whole tab is drawn; unused.
  virtual void draw_tab(look::DrawContext& context, gfx::Rect frame,
                        TabPosition position, bool full = true);

 private:
  friend class TabView;

  [[nodiscard]] look::BorderFlags borders(View* owner, gfx::Rect frame) const;
  // In a tab view made for layouts: gives the tab its card at \a index of
  // \a cards, its view's or an empty one while it has no view.
  void add_card(layout::Layout& cards, std::int32_t index);

  bool enabled_ = true;
  bool selected_ = false;
  bool focus_ = false;
  View* view_ = nullptr;
  std::unique_ptr<View> owned_view_;
  TabView* tab_view_ = nullptr;
  std::string label_;
  // expires with the tab, which a hook of its view may destroy
  std::shared_ptr<const bool> alive_{std::make_shared<const bool>(true)};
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
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param width How wide the tabs are.
  /// \param flags What it asks of its window.
  explicit TabView(std::string_view name,
                   ButtonWidth width = ButtonWidth::from_widest,
                   ViewFlags flags = ViewFlag::full_update_on_resize |
                                     ViewFlag::will_draw |
                                     ViewFlag::navigable_jump |
                                     ViewFlag::frame_events |
                                     ViewFlag::navigable);
  /// A tab view at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param width How wide the tabs are.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window.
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
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Arrows move the focus tab; Enter and Space select it unless it is
  /// disabled.
  /// \param bytes The typed text, UTF-8; arrow keys as their key codes.
  void key_down(std::string_view bytes) override;
  /// Selects the tab clicked, or the previous or next one with the back and
  /// forward buttons; never a disabled tab.
  /// \param where The mouse position, in the tab view's coordinates.
  void mouse_down(gfx::Point where) override;
  /// Draws the tab under the mouse with ControlState::hover.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, left or moved inside.
  /// \param dragged The dragged message; nullptr without one.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* dragged) override;

  /// Shows page \a index, also of a disabled tab.
  /// \param index The tab's index, from 0; out of range keeps the selection.
  virtual void select(std::int32_t index);
  /// The selected page, or -1.
  /// \return The index of the selected tab, from 0; -1 if none is selected.
  [[nodiscard]] std::int32_t selection() const;

  /// Draws the focus mark anew.
  /// \param active true if the window became active, false if inactive.
  void window_activated(bool active) override;
  /// Takes the focus; the selected tab is the focus tab.
  /// \param focused true to take the focus, false to give it up.
  void make_focus(bool focused = true) override;
  /// Moves the keyboard focus to \a tab.
  /// \param tab The tab's index, from 0; beyond the last wraps to the first, a
  /// negative one to the last.
  /// \param focused true to give \a tab the focus, false to take it from the
  /// focus tab.
  virtual void set_focus_tab(std::int32_t tab, bool focused);
  /// The tab with the keyboard focus, or -1.
  /// \return The index of the focus tab, from 0; -1 if none.
  [[nodiscard]] std::int32_t focus_tab() const;

  /// Tabs, box and focus mark; the box first if the look runs it through the
  /// tabs (look::ControlLook::tab_bar()).
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// The tab frame and the tabs; returns the selected tab's frame.
  /// \param context The canvas, look and environment to draw with.
  /// \return The selected tab's frame, in the tab view's coordinates; empty if
  /// none is selected.
  virtual gfx::Rect draw_tabs(look::DrawContext& context);
  /// The frame around the pages; from the middle of the tabs if the look runs
  /// it through them (look::ControlLook::tab_bar()).
  /// \param context The canvas, look and environment to draw with.
  /// \param selected_tab_rect The selected tab's frame; unused.
  virtual void draw_box(look::DrawContext& context,
                        gfx::Rect selected_tab_rect);
  /// Where tab \a index is; empty for an invalid index. Neighboring tabs share
  /// a pixel, as in Haiku. The tabs start after the window spacing, or lie in
  /// the middle of their side if the look centers them
  /// (look::ControlLook::tab_bar()).
  /// \param index The tab's index, from 0.
  /// \return The tab's frame, in the tab view's coordinates; empty for an index
  /// out of range.
  [[nodiscard]] virtual gfx::Rect tab_frame(std::int32_t index) const;

  /// Its layout's, or the tabs and the container's.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Its layout's, or the tabs and the container's.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Its layout's, or the tabs and the container's.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;

  /// Adds a page with \a target in \a tab (a new Tab by default).
  /// \param target The view of the new page, taken over; its name becomes the
  /// label. nullptr leaves \a tab the view it has; a tab without a view shows
  /// an empty page until Tab::set_view() gives it one.
  /// \param tab The tab, taken over; nullptr makes a new Tab. With a \a target,
  /// a view \a tab already has is destroyed (as in Haiku): to keep it, take it
  /// out with Tab::set_view() before the call.
  virtual void add_tab(std::unique_ptr<View> target,
                       std::unique_ptr<Tab> tab = nullptr);
  /// Takes tab \a tab_index out, with its view. The selection follows: a tab
  /// removed before the selected one keeps that page selected, selection() one
  /// lower; removing the selected tab selects the one before it, or the first;
  /// removing the only tab leaves none selected. No message tells of it.
  /// \param tab_index The tab's index, from 0.
  /// \return The tab, which owns its view again; nullptr for an index out of
  /// range.
  [[nodiscard]] virtual std::unique_ptr<Tab> remove_tab(std::int32_t tab_index);
  /// Tab \a index, or nullptr.
  /// \param index The tab's index, from 0.
  /// \return The tab, owned by the tab view; nullptr for an index out of range.
  [[nodiscard]] Tab* tab_at(std::int32_t index);
  /// As above, for a view that is only read (ADR-162).
  /// \param index The tab's index, from 0.
  /// \return The tab, owned by the tab view; nullptr for an index out of range.
  [[nodiscard]] const Tab* tab_at(std::int32_t index) const;

  /// How wide the tabs are.
  /// \param width A fixed width, all as wide as the widest label, or each as
  /// wide as its label.
  virtual void set_tab_width(ButtonWidth width);
  /// How wide the tabs are.
  /// \return How the width of the tabs is chosen.
  [[nodiscard]] ButtonWidth tab_width() const;

  /// How high the tabs are (Haiku's measure: the bottom row of the tabs).
  /// \param height The height in logical pixels; overrides the look's height.
  /// A negative height is 0; NaN and an infinite one keep the old height
  /// (ADR-138).
  virtual void set_tab_height(float height);
  /// How high the tabs are: what set_tab_height() set, or else the look's
  /// height (control_height(), a pixel count, one more) or Haiku's from the
  /// font.
  /// \return The height in logical pixels.
  [[nodiscard]] float tab_height() const;

  /// The frame around the pages.
  /// \param border_style BorderStyle::plain, BorderStyle::fancy (the default)
  /// or
  /// BorderStyle::none.
  virtual void set_border(BorderStyle border_style);
  /// The frame around the pages.
  /// \return BorderStyle::plain, BorderStyle::fancy or BorderStyle::none.
  [[nodiscard]] BorderStyle border() const;

  /// On which side the tabs are.
  /// \param tab_side The side the tabs are on; TabSide::top by default.
  virtual void set_tab_side(TabSide tab_side);
  /// On which side the tabs are.
  /// \return The side the tabs are on.
  [[nodiscard]] TabSide tab_side() const;

  /// The view the pages are shown in.
  /// \return The container view, owned by the tab view.
  [[nodiscard]] View* container_view();
  /// As above, for a view that is only read (ADR-162).
  /// \return The container view, owned by the tab view.
  [[nodiscard]] const View* container_view() const;
  /// The number of tabs.
  /// \return The number of tabs.
  [[nodiscard]] std::int32_t count_tabs() const;
  /// The view of tab \a tab_index, or nullptr.
  /// \param tab_index The tab's index, from 0.
  /// \return The tab's view; nullptr for an index out of range or a tab without
  /// a view.
  [[nodiscard]] View* view_for_tab(std::int32_t tab_index);
  /// As above, for a view that is only read (ADR-162).
  /// \param tab_index The tab's index, from 0.
  /// \return The tab's view; nullptr for an index out of range or a tab without
  /// a view.
  [[nodiscard]] const View* view_for_tab(std::int32_t tab_index) const;
  /// The index of \a tab, or -1.
  /// \param tab The tab to look for; may be nullptr.
  /// \return Its index, from 0; -1 if it is not a tab of this view.
  [[nodiscard]] std::int32_t index_of(const Tab* tab) const;

  // Accessibility

  /// Role tab_list.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its tabs: AccessibleRole::tab with the label as name,
  /// AccessibleState::selected for the selected one,
  /// AccessibleState::disabled; AccessibleAction::click.
  /// \param items Receives one item per tab, in their order; nothing happens if
  /// it is nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// AccessibleAction::click selects the tab.
  /// \param index The tab's index, from 0.
  /// \param action The action asked for; others than click go to
  /// View::perform_accessible_item_action().
  /// \param data What the action needs; unused for click.
  /// \return Nothing on success; ErrorCode::not_found for an index out of
  /// range,
  /// ErrorCode::not_supported for a disabled tab, otherwise the result of
  /// View::perform_accessible_item_action().
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 private:
  friend class Tab;  // draws itself with hover_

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
  // set_tab_height(); none for the height of the look
  std::optional<float> tab_height_;
  std::int32_t selection_ = -1;
  std::int32_t focus_ = -1;
  std::int32_t hover_ = -1;  // the tab under the mouse, -1 for none
  BorderStyle border_style_ = BorderStyle::fancy;
  TabSide tab_side_ = TabSide::top;
};

}  // namespace ngui::widgets
