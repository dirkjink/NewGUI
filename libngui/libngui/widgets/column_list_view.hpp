/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ColumnListView: rows of fields in columns, as a list or a tree.

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_view.hpp>

namespace ngui::widgets::details {
class ColumnRowView;
class ColumnTitleView;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class Column;
class ColumnListView;
class ScrollBar;

/// How draw_latch() draws the latch of a row (Haiku's LatchType).
enum class LatchType : std::uint8_t {
  none,     ///< B_NO_LATCH: the row has no subrows.
  open,     ///< B_OPEN_LATCH: the subrows are shown.
  pressed,  ///< B_PRESSED_LATCH: the mouse is pressed on it.
  closed    ///< B_CLOSED_LATCH: the subrows are hidden.
};

/// What the user may do with the columns of a column list view (Haiku's
/// column_flags).
enum class ColumnFlag : std::uint32_t {
  move = 1U << 0,  ///< B_ALLOW_COLUMN_MOVE: drag a title to another place.
  /// B_ALLOW_COLUMN_RESIZE: drag the right edge of a title; a double click on
  /// it fits the column to its fields.
  resize = 1U << 1,
  /// B_ALLOW_COLUMN_POPUP: a secondary click on the titles opens a menu that
  /// shows and hides columns.
  pop_up = 1U << 2,
  /// B_ALLOW_COLUMN_REMOVE: a title dragged off the titles hides its column.
  remove = 1U << 3
};
LIBNGUI_FLAG_ENUM(ColumnFlag)

/// A set of ColumnFlag.
using ColumnFlags = Flags<ColumnFlag>;

/// The colors of a column list view (Haiku's ColumnListViewColor). Each follows
/// a palette color until set_color() sets it.
enum class ColumnListViewColor : std::uint8_t {
  background,   ///< B_COLOR_BACKGROUND: behind the rows (list background).
  text,         ///< B_COLOR_TEXT: the fields (list item text).
  row_divider,  ///< B_COLOR_ROW_DIVIDER: the line below each row.
  /// B_COLOR_SELECTION: behind selected rows while the list has the focus.
  selection,
  selection_text,  ///< B_COLOR_SELECTION_TEXT: the fields of selected rows.
  /// B_COLOR_NON_FOCUS_SELECTION: behind selected rows otherwise.
  non_focus_selection,
  /// B_COLOR_EDIT_BACKGROUND: for columns that edit fields.
  edit_background,
  edit_text,          ///< B_COLOR_EDIT_TEXT: for columns that edit fields.
  header_background,  ///< B_COLOR_HEADER_BACKGROUND: the column titles.
  header_text,        ///< B_COLOR_HEADER_TEXT: the text of the titles.
  separator_line,     ///< B_COLOR_SEPARATOR_LINE: the dark line between titles.
  separator_border    ///< B_COLOR_SEPARATOR_BORDER: the light line beside it.
};

/// The fonts of a column list view (Haiku's ColumnListViewFont): its rows' and
/// its titles'. Each is the plain font until set.
enum class ColumnListViewFont : std::uint8_t {
  row,     ///< B_FONT_ROW: the fields.
  header,  ///< B_FONT_HEADER: the column titles.
};

/// The number of ColumnListViewColor values (B_COLOR_TOTAL).
inline constexpr std::size_t column_list_view_color_count = 12;

/// The data of one cell (Haiku's BField): a row holds one field for each
/// logical field index, a column draws and compares the fields of its index.
/// Derived classes hold the data; StringField (ColumnTypes.h) a string.
class LIBNGUI_EXPORT Field {
 public:
  /// An empty field.
  Field();
  virtual ~Field();
  Field(const Field&) = delete;
  Field& operator=(const Field&) = delete;
  Field(Field&&) = delete;
  Field& operator=(Field&&) = delete;
};

/// A row of a column list view (Haiku's BRow): its fields, its height and its
/// subrows. A row belongs to one list; added to it, it is drawn and can be
/// selected while all its parents are expanded.
///
/// Differences to Haiku: a row owns its fields (set_field() takes a
/// std::unique_ptr) and its subrows; the default height follows the font
/// (Haiku: 16 pixels); has_latch() is true when the row has subrows.
class LIBNGUI_EXPORT Row {
 public:
  /// A row as high as a line of the plain font and 4 pixels.
  Row();
  /// A row of \a height pixels.
  explicit Row(float height);
  Row(const Row&) = delete;
  Row& operator=(const Row&) = delete;
  /// Destroys its fields and subrows.
  virtual ~Row();
  Row(Row&&) = delete;
  Row& operator=(Row&&) = delete;

  /// Whether it shows a latch: it has subrows.
  [[nodiscard]] virtual bool has_latch() const;

  /// One more than the highest logical field index set.
  [[nodiscard]] std::int32_t count_fields() const;
  /// The field of \a logical_field_index, or nullptr.
  Field* get_field(std::int32_t logical_field_index);
  /// The field of \a logical_field_index, or nullptr.
  [[nodiscard]] const Field* get_field(std::int32_t logical_field_index) const;
  /// Puts \a field at \a logical_field_index (0 or more) and destroys the one
  /// there; redraws the row. ColumnListView::update_row() sorts it anew.
  void set_field(std::unique_ptr<Field> field,
                 std::int32_t logical_field_index);

  /// Its height in pixels.
  [[nodiscard]] float height() const;
  /// Whether its subrows are shown.
  [[nodiscard]] bool is_expanded() const;
  /// Whether it is selected.
  [[nodiscard]] bool is_selected() const;
  /// Redraws it, if it is in a list.
  void invalidate();

 private:
  friend class ColumnListView;
  friend class details::ColumnRowView;

  std::vector<std::unique_ptr<Field>> fields_;
  std::vector<std::unique_ptr<Row>> children_;
  Row* parent_ = nullptr;
  ColumnListView* list_ = nullptr;
  float height_;
  bool is_expanded_ = false;
  bool is_selected_ = false;
};

/// A column of a column list view (Haiku's BColumn): it draws the title and,
/// for each row, the field of its logical field index; it compares fields for
/// sorting. TitledColumn and the columns of ColumnTypes.h derive from it.
///
/// Differences to Haiku: the drawing hooks get the DrawContext and the color to
/// draw text in; get_column_name() fills a std::string. New: get_field_text()
/// for screen readers.
class LIBNGUI_EXPORT Column {
 public:
  /// A column of \a width pixels, kept between \a min_width and \a max_width.
  Column(float width, float min_width, float max_width,
         layout::HorizontalAlignment alignment =
             layout::HorizontalAlignment::left);
  Column(const Column&) = delete;
  Column& operator=(const Column&) = delete;
  virtual ~Column();
  Column(Column&&) = delete;
  Column& operator=(Column&&) = delete;

  /// Its width in pixels.
  [[nodiscard]] float width() const;
  /// Sets the width, kept between min_width() and max_width(); the list
  /// follows.
  void set_width(float width);
  /// The smallest width.
  [[nodiscard]] float min_width() const;
  /// The largest width.
  [[nodiscard]] float max_width() const;

  /// Hook: draws the title in \a rect; draws nothing.
  virtual void draw_title(View* owner, look::DrawContext& context,
                          gfx::Rect rect, const gfx::Color& text_color);
  /// Hook: draws \a field in \a rect, clipped to it; draws nothing.
  virtual void draw_field(Field* field, View* owner, look::DrawContext& context,
                          gfx::Rect rect, const gfx::Color& text_color);
  /// Hook: less than 0 if \a field1 comes first, more than 0 if \a field2
  /// does; 0.
  virtual int compare_fields(const Field* field1, const Field* field2);

  /// Hook for wants_events(): the mouse moved over \a field, or pressed on it.
  virtual void mouse_moved(ColumnListView* parent, Row* row, Field* field,
                           gfx::Rect field_rect, gfx::Point point,
                           std::int32_t buttons, MouseTransit transit);
  /// Hook for wants_events(): pressed on \a field.
  virtual void mouse_down(ColumnListView* parent, Row* row, Field* field,
                          gfx::Rect field_rect, gfx::Point point,
                          std::int32_t buttons);
  /// Hook for wants_events(): released after mouse_down().
  virtual void mouse_up(ColumnListView* parent, Row* row, Field* field);

  /// Hook: its name, as in the menu of columns; empty (the column is not in the
  /// menu).
  virtual void get_column_name(std::string* into) const;
  /// Hook: \a field as text, for assistive technology (the name of its cell);
  /// empty.
  virtual void get_field_text(Field* field, std::string* into) const;
  /// Hook: how wide the column wants to be for \a field, or for its title if \a
  /// field is nullptr; its width.
  virtual float get_preferred_width(Field* field, View* parent) const;

  /// Whether it is shown.
  [[nodiscard]] bool is_visible() const;
  /// Shows or hides it.
  void set_visible(bool visible);
  /// Whether it gets the mouse hooks.
  [[nodiscard]] bool wants_events() const;
  /// Whether it gets the mouse hooks (default no).
  void set_wants_events(bool wants);
  /// Whether its title is drawn.
  [[nodiscard]] bool show_heading() const;
  /// Whether its title is drawn (default yes).
  void set_show_heading(bool show);
  /// How fields and title are aligned.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// How fields and title are aligned.
  void set_alignment(layout::HorizontalAlignment alignment);
  /// The logical field index it shows, -1 before ColumnListView::add_column().
  [[nodiscard]] std::int32_t logical_field_num() const;

  /// Hook: whether it can draw and compare \a field; true. A field it does not
  /// accept is not drawn and sorts as missing.
  virtual bool accepts_field(const Field* field) const;

 private:
  friend class ColumnListView;
  friend class details::ColumnRowView;
  friend class details::ColumnTitleView;

  float width_;
  float min_width_;
  float max_width_;
  std::int32_t field_id_ = -1;
  ColumnListView* list_ = nullptr;
  layout::HorizontalAlignment alignment_;
  bool visible_ = true;
  bool sort_ascending_ = true;
  bool wants_events_ = false;
  bool show_heading_ = true;
};

/// A list of rows in columns, with titles above (Haiku's BColumnListView, an
/// own implementation after its API): rows can have subrows, shown below them
/// when expanded; a click on a title sorts by that column, again in the other
/// direction, with Shift by one more column. Rows are selected with the mouse
/// (Shift selects a range, Command toggles in a multiple selection list) and
/// the keys: Up, Down, Page Up, Page Down, Home and End move the focus row and
/// select it (Shift extends, Control only moves), Space selects it (toggles
/// with several), Left collapses it or moves to its parent, Right expands it or
/// moves to its first subrow. A double click or Enter invokes. The list has
/// scroll bars and a place for a status view left of the horizontal one.
///
/// As the column flags allow (set_column_flags(), all by default), the user
/// drags a title to move its column, its right edge to resize it (a double
/// click there fits it), a title off the titles to hide its column, and opens
/// the menu of columns with a secondary click on the titles.
///
/// Each change of the selection calls selection_changed(), which sends the
/// selection message; invoking calls item_invoked(), which sends the invocation
/// message, both with "when" and "source". Messages go to the window unless a
/// target is set.
///
/// Coordinates of rows and columns (row_at(), column_at(), get_row_rect(),
/// get_field_rect()) are those of scroll_view(), the view the rows are drawn
/// in: the latch area (latch_width()) is at its left, then the visible columns
/// follow. A subrow's first field is indented by the latch width per level; its
/// latch is drawn in the indentation.
///
/// Differences to Haiku:
/// - The list owns its rows (add_row() takes a std::unique_ptr,
///   remove_row() gives it back with its subrows, clear() destroys them)
///   and columns (add_column(), remove_column()); a status view the same.
/// - Sorting happens at once in the window's thread (Haiku sorts large
///   lists in a thread of its own); rows with a field missing sort last.
/// - Only visible rows are selected: collapsing a row deselects its
///   subrows; current_selection() goes through the selection in the order
///   of the rows.
/// - No fonts per part (rows and titles use the plain font), no
///   deprecated color methods; SetEditMode() does not exist.
/// - Drag and drop: a press on a row that is selected already, in a
///   multiple selection list and without Shift or Command, changes the
///   selection when the button goes up (as Haiku's BListView), so that a
///   selection of several rows can be dragged; Haiku selects the row alone
///   at once. message_dropped() passes the message on to message_received()
///   by default (the list's parents and the window get it); Haiku's does
///   nothing.
/// - save_state() and load_state() keep the columns by their logical field
///   index, in a message of their own layout.
/// - The menu of columns opens with any secondary click on the titles;
///   the last visible column cannot be hidden.
/// - New: draw_row_background() draws the background of each row, so that a
///   subclass can color rows by their data or let them alternate.
class LIBNGUI_EXPORT ColumnListView : public View, public Invoker {
 public:
  /// A list at \a frame.
  ColumnListView(gfx::Rect frame, std::string_view name,
                 ResizingMode resizing_mode, ViewFlags flags,
                 BorderStyle border = BorderStyle::none,
                 bool show_horizontal_scroll_bar = true);
  /// A list for a layout.
  ColumnListView(std::string_view name, ViewFlags flags,
                 BorderStyle border = BorderStyle::none,
                 bool show_horizontal_scroll_bar = true);
  /// Destroys the rows and columns.
  ~ColumnListView() override;
  ColumnListView(const ColumnListView&) = delete;
  ColumnListView& operator=(const ColumnListView&) = delete;
  ColumnListView(ColumnListView&&) = delete;
  ColumnListView& operator=(ColumnListView&&) = delete;

  // Interaction

  /// Shows or hides the subrows of \a row; collapsing deselects them and moves
  /// the focus row out of them.
  virtual void expand_or_collapse(Row* row, bool expand);
  /// Sends \a message (or the invocation message) with "when" and "source".
  std::expected<void, Error> invoke(const Message* message = nullptr) override;
  /// Hook: a row was invoked; calls invoke().
  virtual void item_invoked();
  /// The message item_invoked() sends.
  virtual void set_invocation_message(std::unique_ptr<Message> message);
  /// Hook: the mouse was pressed on a row at \a where (in the coordinates of
  /// the rows, as row_at()) and moved more than 5 pixels away with the button
  /// down; \a was_selected: the row is selected. A list that drags its rows
  /// starts the drag here (drag_message() of scroll_view()) and returns true;
  /// the selection then stays as it is. Nothing by default (false), as in
  /// Haiku.
  virtual bool initiate_drag(gfx::Point where, bool was_selected);
  /// Hook: \a message was dropped on the rows at \a where (in the coordinates
  /// of the rows, as row_at()): rows dragged with drag_message(), or files
  /// (msg_simple_data with "paths") and data from other applications. By
  /// default it goes on to message_received().
  virtual void message_dropped(Message* message, gfx::Point where);
  /// The invocation message, or nullptr.
  Message* invocation_message() const;
  /// Its what, or 0.
  std::uint32_t invocation_command() const;

  /// The row the keys work on, or nullptr.
  Row* focus_row() const;
  /// Makes top level row \a index the focus row.
  void set_focus_row(std::int32_t index, bool select = false);
  /// Makes \a row the focus row, a visible row of the list; selects it alone
  /// with \a select.
  void set_focus_row(Row* row, bool select = false);
  /// Whether columns that want events get mouse_moved() also without a pressed
  /// button.
  void set_mouse_tracking_enabled(bool enabled);

  // Selection

  /// Single or multiple selection.
  ListViewType selection_mode() const;
  /// Single or multiple selection; a single selection keeps the first selected
  /// row.
  void set_selection_mode(ListViewType mode);
  /// Deselects \a row.
  void deselect(Row* row);
  /// Selects \a row, a visible row of the list; in a single selection list
  /// instead of the selected one.
  void add_to_selection(Row* row);
  /// Deselects all rows.
  void deselect_all();
  /// The first selected row after \a last_selected (nullptr: the first), in the
  /// order of the rows; or nullptr.
  Row* current_selection(Row* last_selected = nullptr) const;
  /// Hook: the selection changed; sends the selection message.
  virtual void selection_changed();
  /// The message selection_changed() sends.
  virtual void set_selection_message(std::unique_ptr<Message> message);
  /// The selection message, or nullptr.
  Message* selection_message() const;
  /// Its what, or 0.
  std::uint32_t selection_command() const;

  // Sorting

  /// Whether the rows are sorted and the titles sort (default yes).
  void set_sorting_enabled(bool enabled);
  /// Whether sorting is enabled.
  bool sorting_enabled() const;
  /// Sorts by \a column, \a ascending or descending; with \a add after the
  /// columns it sorts by already, otherwise alone.
  void set_sort_column(Column* column, bool add, bool ascending);
  /// Sorts by no column; the rows keep their order.
  void clear_sort_columns();
  /// How many columns it sorts by.
  std::int32_t count_sort_columns() const;
  /// The \a index-th column it sorts by, or nullptr.
  Column* sort_column_at(std::int32_t index) const;
  /// Whether \a column sorts ascending.
  static bool is_sort_ascending(const Column* column);

  // Status view

  /// Puts \a view left of the horizontal scroll bar, as wide as its frame;
  /// replaces one there.
  void add_status_view(std::unique_ptr<View> view);
  /// Takes the status view out and gives it back.
  std::unique_ptr<View> remove_status_view();

  // Columns

  /// Appends \a column, showing the fields of \a logical_field_index (0 or
  /// more).
  void add_column(std::unique_ptr<Column> column,
                  std::int32_t logical_field_index);
  /// Moves \a column to place \a index.
  void move_column(Column* column, std::int32_t index);
  /// Takes \a column out and gives it back.
  std::unique_ptr<Column> remove_column(Column* column);
  /// The number of columns, hidden ones too.
  std::int32_t count_columns() const;
  /// The column at place \a index, or nullptr.
  Column* column_at(std::int32_t index) const;
  /// The visible column at \a point, or nullptr.
  Column* column_at(gfx::Point point) const;
  /// Shows or hides \a column.
  void set_column_visible(Column* column, bool visible);
  /// Shows or hides the column at place \a index.
  void set_column_visible(std::int32_t index, bool visible);
  /// Whether the column at place \a index is shown.
  bool is_column_visible(std::int32_t index) const;
  /// What the user may do with the columns (default: all).
  void set_column_flags(ColumnFlags flags);
  /// What the user may do with the columns.
  ColumnFlags column_flags() const;
  /// Fits the column at place \a index to its title and the fields of all rows
  /// (Column:: get_preferred_width()), the first visible column with their
  /// indentation.
  void resize_column_to_preferred(std::int32_t index);
  /// Fits every column.
  void resize_all_columns_to_preferred();

  // Rows

  /// Subrow \a index of \a parent (nullptr: of the top level), or nullptr.
  Row* row_at(std::int32_t index, Row* parent = nullptr) const;
  /// The visible row at \a point, or nullptr.
  Row* row_at(gfx::Point point) const;
  /// Where \a row is, if it is visible.
  bool get_row_rect(const Row* row, gfx::Rect* rect) const;
  /// The parent of \a row and whether it is visible; false for a top level row
  /// or one not in the list.
  bool find_parent(const Row* row, Row** parent, bool* is_visible) const;
  /// The index of \a row among its parent's subrows, or -1.
  std::int32_t index_of(const Row* row) const;
  /// The number of subrows of \a parent (nullptr: of the top level).
  std::int32_t count_rows(Row* parent = nullptr) const;
  /// Appends \a row, with its subrows, to \a parent (nullptr: the top level),
  /// sorted in when sorting.
  bool add_row(std::unique_ptr<Row> row, Row* parent = nullptr);
  /// Inserts \a row at \a index of \a parent; sorted in instead when sorting.
  bool add_row(std::unique_ptr<Row> row, std::int32_t index,
               Row* parent = nullptr);
  /// Inserts \a rows from \a index on.
  bool add_rows(std::vector<std::unique_ptr<Row>> rows, std::int32_t index,
                Row* parent = nullptr);
  /// Takes \a row out with its subrows and gives it back, deselected.
  std::unique_ptr<Row> remove_row(Row* row);
  /// Takes \a rows out; those in a removed row come with it.
  std::vector<std::unique_ptr<Row>> remove_rows(const std::vector<Row*>& rows);
  /// \a row changed: sorts it in anew and redraws.
  void update_row(Row* row);
  /// Swaps subrow \a index1 of \a parent1 with subrow \a index2 of \a parent2;
  /// false if one contains the other.
  bool swap_rows(std::int32_t index1, std::int32_t index2,
                 Row* parent1 = nullptr, Row* parent2 = nullptr);
  /// Destroys all rows.
  void clear();
  /// Redraws \a row.
  void invalidate_row(Row* row);
  using View::scroll_to;
  /// Scrolls the rows so that \a row is visible.
  void scroll_to(const Row* row);

  // Appearance

  /// The font of the rows and of the titles (Haiku: deprecated, but kept).
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;
  /// The font of the rows or of the titles; the titles' height follows theirs
  /// (Haiku: the plain font's, and row heights stay as set, as Haiku's).
  void set_font(ColumnListViewFont which, const text::Font& font,
                text::FontModeFlags mode = text::font_all);
  /// The font of the rows or of the titles.
  void get_font(ColumnListViewFont which, text::Font* font) const;
  using View::get_font;
  /// Sets a color instead of the palette's.
  void set_color(ColumnListViewColor which, gfx::Color color);
  /// All colors follow the palette again.
  void reset_colors();
  /// A color, from the default palette unless set.
  gfx::Color color(ColumnListViewColor which) const;
  /// Where text starts in the field of \a row and \a column (nullptr: the first
  /// visible one): its left plus a margin, on the baseline of the plain font
  /// centered in the row.
  gfx::Point suggest_text_position(const Row* row,
                                   const Column* column = nullptr) const;
  /// Where the field of \a row and \a column is drawn; empty if one is not
  /// visible.
  gfx::Rect get_field_rect(const Row* row, const Column* column) const;
  /// The width of the latch area and of each level of indentation (default 15;
  /// 0: no latches).
  void set_latch_width(float width);
  /// The width of the latch area.
  float latch_width() const;
  /// Hook: draws the latch of \a row in \a frame, the look's
  /// (ControlLook::draw_disclosure(), 18.17), by default an arrow pointing
  /// right (closed) or down (open).
  virtual void draw_latch(View* view, look::DrawContext& context,
                          gfx::Rect frame, LatchType type, Row* row);
  /// Hook (NewGUI): draws the background of \a row in \a frame, the row across
  /// the whole width of the rows. \a shown_index counts the shown rows from 0,
  /// expanded subrows included, so that rows can alternate. \a state has
  /// ControlState::activated when the row is selected, Focused while the list
  /// has the focus in the active window and selected_below when the next shown
  /// row is selected too. By default the look draws the row
  /// (ControlLook::draw_list_row() with ListKind::columns, 18.17) if it draws
  /// the rows; otherwise a selected row is filled with the selection color and
  /// the others are left alone, so that the list's background shows. The
  /// divider line, the latch, the fields and the focus frame are drawn over it.
  /// Override it to color rows by their data, and call it for the rows you
  /// leave as they are.
  virtual void draw_row_background(View* view, look::DrawContext& context,
                                   gfx::Rect frame, Row* row,
                                   std::int32_t shown_index,
                                   look::ControlStateFlags state);
  /// Adds the order, widths and visibility of the columns ("columnID",
  /// "columnWidth", "columnVisible", in order) and the sorting ("sortID",
  /// "sortAscending", "sorting_enabled") to \a state.
  void save_state(Message* state) const;
  /// Puts the columns named in \a state (by logical field index) first, in its
  /// order, with its widths and visibility, and sorts as it says.
  void load_state(const Message& state);
  /// The view the rows are drawn in.
  View* scroll_view() const;
  /// Sorts all rows anew and redraws.
  void refresh();

  // BView

  /// Highlights the border and the selection.
  void make_focus(bool focus = true) override;
  /// The border.
  void draw(look::DrawContext& context) override;
  /// The window is the target if none is set.
  void attached_to_window() override;
  /// Lays the rows out once the scroll bars know the window's look (18.15).
  void all_attached() override;
  /// msg_look_changed lays the rows out anew: under the scroll bars if the look
  /// lays them over the content (18.15).
  void message_received(Message* message) override;
  void window_activated(bool active) override;
  void frame_resized(float new_width, float new_height) override;
  /// Moves the focus row, selects and invokes.
  void key_down(std::string_view bytes) override;
  /// The titles, a row and the scroll bars (those beside the rows, 18.15).
  gfx::Size min_size() override;
  /// The visible columns, the titles and eight rows.
  gfx::Size preferred_size() override;
  /// Unlimited.
  gfx::Size max_size() override;
  /// Places titles, rows, scroll bars and status view.
  void do_layout() override;

  // Accessibility

  /// Role table (tree_table if a row has subrows), with the number of rows (the
  /// titles' row too) and of visible columns.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// A Row of ColumnHeaders (the column names), then a Row for each shown row
  /// (Selected, Expanded or Collapsed, Focused for the focus row; its level in
  /// a tree_table) with a Cell for each visible column
  /// (Column::get_field_text()).
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// On a column header, Click sorts as a click on the title. On a row or its
  /// cells, Click selects the row alone, Focus makes it the focus row (and
  /// focuses the list), Expand and Collapse show and hide its subrows.
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 private:
  friend class Row;
  friend class Column;
  friend class details::ColumnRowView;
  friend class details::ColumnTitleView;

  // A row as shown: its top in the row view and its level.
  struct VisibleRow {
    Row* row;
    float top;
    std::int32_t level;
    float height;  // the look's (list_row_height())
  };

  void init(BorderStyle border, bool show_horizontal_scroll_bar);
  void layout_children();
  bool bars_overlay() const;
  float bottom_row_height() const;
  void rows_changed();
  void fix_scroll_bars();
  const std::vector<VisibleRow>& visible_rows() const;
  std::int32_t visible_index_of(const Row* row) const;
  const VisibleRow* visible_row_at(float y) const;
  float content_width() const;
  float content_height() const;
  float column_left(const Column* column) const;
  Column* first_visible_column() const;
  gfx::Rect latch_rect(const VisibleRow& row) const;
  gfx::Rect field_rect(const VisibleRow& row, const Column* column) const;
  float title_height() const;
  float default_row_height() const;
  gfx::Color color_in(ColumnListViewColor which,
                      const look::Palette& palette) const;

  std::vector<std::unique_ptr<Row>>* siblings(Row* parent);
  const std::vector<std::unique_ptr<Row>>* siblings(const Row* parent) const;
  bool owns(const Row* row) const;
  bool sorting() const;
  bool row_less(const Row* a, const Row* b) const;
  void sort_rows(std::vector<std::unique_ptr<Row>>& rows);
  void sort_all();
  std::int32_t insert_index(const std::vector<std::unique_ptr<Row>>& rows,
                            const Row* row, std::int32_t index) const;
  void attach(Row* row, Row* parent);
  std::unique_ptr<Row> take_row(Row* row, bool* selection_changed);
  bool deselect_hidden();
  static bool deselect_subtree(Row* row, bool include_self);
  void forget_subtree(Row* row);
  void fix_focus_after_hiding(std::int32_t visible_index);

  bool select_only(Row* row);
  bool select_range(Row* from, Row* to, bool extend);
  void notify_selection();
  void click_row(Row* row, ModifierFlags modifiers);
  void move_focus(std::int32_t visible_index, ModifierFlags modifiers);
  void move_focus_by_page(bool up, const std::vector<VisibleRow>& rows,
                          std::int32_t focus, ModifierFlags modifiers);
  void on_left_arrow(ModifierFlags modifiers);
  void on_right_arrow(std::int32_t focus, ModifierFlags modifiers);
  void toggle_focus_selection();
  void add_accessible_titles(std::vector<accessibility::AccessibleItem>& items,
                             const std::vector<Column*>& columns) const;
  [[nodiscard]] accessibility::AccessibleItem accessible_row(
      const VisibleRow& shown, std::size_t k, bool tree, float width) const;
  void title_clicked(Column* column, ModifierFlags modifiers);
  std::int32_t index_of_column(const Column* column) const;
  std::int32_t count_visible_columns() const;
  ModifierFlags modifiers() const;

  std::vector<std::unique_ptr<Column>> columns_;
  std::vector<Column*> sort_columns_;
  std::vector<std::unique_ptr<Row>> rows_;
  mutable std::vector<VisibleRow> visible_rows_;
  mutable bool visible_rows_valid_ = false;
  std::array<std::optional<gfx::Color>, column_list_view_color_count> colors_;
  details::ColumnTitleView* title_view_ = nullptr;
  details::ColumnRowView* row_view_ = nullptr;
  widgets::ScrollBar* horizontal_scroll_bar_ = nullptr;
  widgets::ScrollBar* vertical_scroll_bar_ = nullptr;
  View* status_view_ = nullptr;
  Row* focus_row_ = nullptr;
  Row* anchor_row_ = nullptr;
  std::unique_ptr<Message> selection_message_;
  ListViewType selection_mode_ = ListViewType::multiple_selection;
  BorderStyle border_style_ = BorderStyle::none;
  float latch_width_ = 15.0F;
  bool sorting_enabled_ = true;
  ColumnFlags column_flags_ = ColumnFlag::move | ColumnFlag::resize |
                              ColumnFlag::pop_up | ColumnFlag::remove;
  bool mouse_tracking_ = false;
};

}  // namespace ngui::widgets
