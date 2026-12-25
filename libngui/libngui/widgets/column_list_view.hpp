// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ColumnListView: rows of fields in columns, as a list or a tree.

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_view.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
  /// shows and hides columns; it does not hide the last visible one.
  pop_up = 1U << 2,
  /// B_ALLOW_COLUMN_REMOVE: a title dragged off the titles hides its column,
  /// unless it is the last visible one.
  remove = 1U << 3
};
LIBNGUI_FLAG_ENUM(ColumnFlag)

/// A set of ColumnFlag.
using ColumnFlags = Flags<ColumnFlag>;

/// The colors of a column list view (Haiku's ColumnListViewColor, without its
/// two for editing: NewGUI's list edits no fields). Each follows a palette
/// color until set_color() sets it.
enum class ColumnListViewColor : std::uint8_t {
  background,   ///< B_COLOR_BACKGROUND: behind the rows (list background).
  text,         ///< B_COLOR_TEXT: the fields (list item text).
  row_divider,  ///< B_COLOR_ROW_DIVIDER: the line below each row.
  /// B_COLOR_SELECTION: behind selected rows while the list has the focus.
  selection,
  selection_text,  ///< B_COLOR_SELECTION_TEXT: the fields of selected rows.
  /// B_COLOR_NON_FOCUS_SELECTION: behind selected rows otherwise.
  non_focus_selection,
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
inline constexpr std::size_t column_list_view_color_count = 10;

/// The data of one cell (Haiku's BField): a row holds one field for each
/// logical field index, a column draws and compares the fields of its index.
/// Derived classes hold the data; StringField a string.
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
  /// A row whose content needs \a height pixels.
  /// \param height The height its content needs, in logical pixels; the look
  /// may show the row higher (see height()). A negative one and NaN count
  /// as 0.
  explicit Row(float height);
  Row(const Row&) = delete;
  Row& operator=(const Row&) = delete;
  /// Destroys its fields and subrows.
  virtual ~Row();
  Row(Row&&) = delete;
  Row& operator=(Row&&) = delete;

  /// Whether it shows a latch: it has subrows.
  /// \return true if it has subrows.
  [[nodiscard]] virtual bool has_latch() const;

  /// One more than the highest logical field index set.
  /// \return The number of field places; 0 without fields.
  [[nodiscard]] std::int32_t count_fields() const;
  /// The field of \a logical_field_index, or nullptr.
  /// \param logical_field_index The logical field index, from 0.
  /// \return The field, owned by the row; nullptr if none is set there.
  [[nodiscard]] Field* get_field(std::int32_t logical_field_index);
  /// The field of \a logical_field_index, or nullptr.
  /// \param logical_field_index The logical field index, from 0.
  /// \return The field, owned by the row; nullptr if none is set there.
  [[nodiscard]] const Field* get_field(std::int32_t logical_field_index) const;
  /// Puts \a field at \a logical_field_index (0 or more) and gives back the
  /// one there; redraws the row. ColumnListView::update_row() sorts it anew.
  /// \param field The field, taken over; nullptr empties the place.
  /// \param logical_field_index Where it goes, 0 or more; a negative index is
  /// ignored.
  /// \return The field that was there, now the caller's (NewGUI: Haiku
  /// deleted it); nullptr if there was none or the index is negative (then
  /// \a field is destroyed).
  [[nodiscard]] std::unique_ptr<Field> set_field(
      std::unique_ptr<Field> field, std::int32_t logical_field_index);

  /// The height its content needs, as the constructor got it: not the height
  /// it is shown with. A list lays the row out as high as its look makes a row
  /// of this height (ControlLook::list_row_height(), which may give more);
  /// ColumnListView::get_row_rect() gives the rectangle shown.
  /// \return The height asked for, in logical pixels.
  [[nodiscard]] float height() const;
  /// Whether its subrows are shown.
  /// \return true if its subrows are shown.
  [[nodiscard]] bool is_expanded() const;
  /// Whether it is selected.
  /// \return true if it is selected.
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
/// sorting. TitledColumn and the columns built on it (StringColumn,
/// DateColumn, SizeColumn, IntegerColumn, GraphColumn, BitmapColumn) derive
/// from it.
///
/// Differences to Haiku: the drawing hooks get the DrawContext and the color to
/// draw text in; get_column_name() fills a std::string. New: get_field_text()
/// for screen readers.
class LIBNGUI_EXPORT Column {
 public:
  /// A column of \a width pixels, kept between \a min_width and \a max_width.
  /// A negative size and NaN count as 0.
  /// \param width Its width in logical pixels.
  /// \param min_width The smallest width set_width() and the user allow.
  /// \param max_width The largest width set_width() and the user allow; at
  /// least \a min_width.
  /// \param alignment How fields and title are aligned.
  Column(float width, float min_width, float max_width,
         layout::HorizontalAlignment alignment =
             layout::HorizontalAlignment::left);
  Column(const Column&) = delete;
  Column& operator=(const Column&) = delete;
  virtual ~Column();
  Column(Column&&) = delete;
  Column& operator=(Column&&) = delete;

  /// Its width in pixels.
  /// \return The width in logical pixels.
  [[nodiscard]] float width() const;
  /// Sets the width, kept between min_width() and max_width(); the list
  /// follows.
  /// \param width The new width in logical pixels. NaN and an infinite one
  /// keep the old width (ADR-138).
  void set_width(float width);
  /// The smallest width.
  /// \return The smallest width in logical pixels.
  [[nodiscard]] float min_width() const;
  /// The largest width.
  /// \return The largest width in logical pixels.
  [[nodiscard]] float max_width() const;

  /// Hook: draws the title in \a rect; draws nothing. Called while the list
  /// walks its columns, as draw_field() while it walks its rows: neither may
  /// add, remove or move columns or rows of the list, nor expand or collapse a
  /// row (a change is posted as a message instead).
  /// \param owner The view of the titles.
  /// \param context The canvas, look and font to draw with.
  /// \param rect The title's place, in \a owner's coordinates.
  /// \param text_color The color to draw the title's text in.
  virtual void draw_title(View* owner, look::DrawContext& context,
                          gfx::Rect rect, const gfx::Color& text_color);
  /// Hook: draws \a field in \a rect, clipped to it; draws nothing. It must
  /// not change the rows or columns of the list (see draw_title()).
  /// \param field The field to draw; accepted by accepts_field().
  /// \param owner The view of the rows, scroll_view().
  /// \param context The canvas, look and font to draw with.
  /// \param rect The field's place, in \a owner's coordinates.
  /// \param text_color The color to draw text in, the selection's text color
  /// for selected rows.
  virtual void draw_field(Field* field, View* owner, look::DrawContext& context,
                          gfx::Rect rect, const gfx::Color& text_color);
  /// Hook: less than 0 if \a field1 comes first, more than 0 if \a field2
  /// does; 0.
  /// \param field1 The first field.
  /// \param field2 The second field.
  /// \return Negative if \a field1 comes first, positive if \a field2 does, 0
  /// if
  /// they are equal.
  virtual int compare_fields(const Field* field1, const Field* field2);

  /// Hook for wants_events(): the mouse moved over \a field, or pressed on it.
  /// \param parent The list.
  /// \param row The row under the mouse, or the row pressed on.
  /// \param field The row's field of this column; nullptr if it has none.
  /// \param field_rect The field's place, in the coordinates of the rows.
  /// \param point The mouse position, in the coordinates of the rows.
  /// \param buttons The pressed mouse buttons; none while none is pressed.
  /// \param transit Whether the mouse entered, moved inside or left the rows.
  virtual void mouse_moved(ColumnListView* parent, Row* row, Field* field,
                           gfx::Rect field_rect, gfx::Point point,
                           MouseButtons buttons, MouseTransit transit);
  /// Hook for wants_events(): pressed on \a field.
  /// \param parent The list.
  /// \param row The row pressed on.
  /// \param field The row's field of this column; nullptr if it has none.
  /// \param field_rect The field's place, in the coordinates of the rows.
  /// \param point The mouse position, in the coordinates of the rows.
  /// \param buttons The pressed mouse buttons.
  virtual void mouse_down(ColumnListView* parent, Row* row, Field* field,
                          gfx::Rect field_rect, gfx::Point point,
                          MouseButtons buttons);
  /// Hook for wants_events(): released after mouse_down().
  /// \param parent The list.
  /// \param row The row pressed on.
  /// \param field The row's field of this column; nullptr if it has none.
  virtual void mouse_up(ColumnListView* parent, Row* row, Field* field);

  /// Hook: its name, as in the menu of columns; empty (the column is not in the
  /// menu).
  /// \param into Receives the name, UTF-8.
  virtual void get_column_name(std::string* into) const;
  /// Hook: \a field as text, for assistive technology (the name of its cell);
  /// empty.
  /// \param field The field.
  /// \param into Receives the text, UTF-8.
  virtual void get_field_text(Field* field, std::string* into) const;
  /// Hook: how wide the column wants to be for \a field, or for its title if
  /// \a field is nullptr; its width.
  /// \param field The field to measure; nullptr for the title.
  /// \param parent The view it is drawn in: the rows' for a field, the titles'
  /// for the title.
  /// \return The wanted width in logical pixels; width() by default.
  [[nodiscard]] virtual float get_preferred_width(Field* field,
                                                  View* parent) const;

  /// Whether it is shown.
  /// \return true if the column is shown.
  [[nodiscard]] bool is_visible() const;
  /// Shows or hides it.
  /// \param visible true to show it, false to hide it.
  void set_visible(bool visible);
  /// Whether it gets the mouse hooks.
  /// \return true if it gets mouse_down(), mouse_moved() and mouse_up().
  [[nodiscard]] bool wants_events() const;
  /// Whether it gets the mouse hooks (default no).
  /// \param wants true to get the mouse hooks.
  void set_wants_events(bool wants);
  /// Whether its title is drawn.
  /// \return true if its title is drawn.
  [[nodiscard]] bool show_heading() const;
  /// Whether its title is drawn (default yes).
  /// \param show true to draw its title.
  void set_show_heading(bool show);
  /// How fields and title are aligned.
  /// \return The horizontal alignment; left by default.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// How fields and title are aligned.
  /// \param alignment The horizontal alignment.
  void set_alignment(layout::HorizontalAlignment alignment);
  /// The logical field index it shows, -1 before ColumnListView::add_column().
  /// \return The logical field index; -1 before it is added to a list.
  [[nodiscard]] std::int32_t logical_field_num() const;

  /// Hook: whether it can draw and compare \a field; true. A field it does not
  /// accept is not drawn and sorts as missing.
  /// \param field The field to check.
  /// \return true if the column can draw and compare it.
  [[nodiscard]] virtual bool accepts_field(const Field* field) const;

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
/// Each change of the selection calls the hook selection_changed(), then
/// sends the selection message (NewGUI: the hook sent it); invoking calls
/// item_invoked(), which sends the invocation message, both with "when" and
/// "source". Messages go to the window unless a target is set.
///
/// Coordinates of rows and columns (row_at(), column_at(), get_row_rect(),
/// get_field_rect()) are those of scroll_view(), the view the rows are drawn
/// in: the latch area (latch_width()) is at its left, then the visible columns
/// follow. A subrow's first field is indented by the latch width per level; its
/// latch is drawn in the indentation.
///
/// Differences to Haiku:
/// - The list owns its rows (add_row() takes a std::unique_ptr,
///   remove_row() gives it back with its subrows, make_empty() destroys them)
///   and columns (add_column(), remove_column()); a status view the same.
/// - Sorting happens at once on the window's thread (Haiku sorts large
///   lists in a thread of its own); rows with a field missing sort last.
/// - Only visible rows are selected: collapsing a row deselects its
///   subrows; next_selected() goes through the selection in the order
///   of the rows.
/// - No deprecated color methods; SetEditMode() does not exist.
/// - Drag and drop: a press on a row that is selected already, in a
///   multiple selection list and without Shift or Command, changes the
///   selection when the button goes up (as Haiku's BListView), so that a
///   selection of several rows can be dragged; Haiku selects the row alone
///   at once. message_dropped() passes the message on to message_received()
///   by default (the list's parents and the window get it); Haiku's does
///   nothing.
/// - save_state() and load_state() keep the columns by their logical field
///   index, in a message of their own layout.
/// - The menu of columns opens with any secondary click on the titles.
///   The user cannot hide the last visible column, neither in that menu nor
///   by dragging its title off. This limits the user only, it is no invariant
///   of the list: set_column_visible(), Column::set_visible() and
///   load_state() hide any column, and a list has no visible column before
///   the first add_column(). Without one, suggest_text_position() gives
///   `(0, 0)`.
/// - New: draw_row_background() draws the background of each row, so that a
///   subclass can color rows by their data or let them alternate.
class LIBNGUI_EXPORT ColumnListView : public View, public Invoker {
 public:
  /// A list at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window; will_draw and frame_events are
  /// always added.
  /// \param border The border style.
  /// \param show_horizontal_scroll_bar Whether it has a horizontal scroll bar.
  ColumnListView(gfx::Rect frame, std::string_view name,
                 ResizingMode resizing_mode, ViewFlags flags,
                 BorderStyle border = BorderStyle::none,
                 bool show_horizontal_scroll_bar = true);
  /// A list for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param flags What it asks of its window.
  /// \param border The border style.
  /// \param show_horizontal_scroll_bar Whether it has a horizontal scroll bar.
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
  /// the focus row out of them. Row has no setter of its own for this: to add
  /// a row already expanded, call this before add_row().
  /// \param row A row of the list, or a row that is in no list: that one only
  /// takes the state and keeps it until it is added. nullptr and a row of
  /// another list are ignored (the other list would not update its rows).
  /// \param expand true to show its subrows, false to hide them.
  virtual void expand_or_collapse(Row* row, bool expand);
  /// Sends \a message (or the invocation message) with "when" and "source".
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for the invocation message.
  /// \return Nothing on success; ErrorCode::invalid_argument if there is no
  /// message to send, or the error of Invoker::invoke().
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;
  /// Hook: a row was invoked; calls invoke().
  virtual void item_invoked();
  /// The message item_invoked() sends.
  /// \param message The message, taken over; nullptr for none.
  virtual void set_invocation_message(std::unique_ptr<Message> message);
  /// Hook: the mouse was pressed on a row at \a where (in the coordinates of
  /// the rows, as row_at()) and moved more than 5 pixels away with the button
  /// down; \a was_selected: the row is selected. A list that drags its rows
  /// starts the drag here (drag_message() of scroll_view()) and returns true;
  /// the selection then stays as it is. Nothing by default (false), as in
  /// Haiku.
  /// \param where Where the mouse was pressed, in the coordinates of the rows.
  /// \param was_selected Whether the pressed row is selected.
  /// \return true if a drag was started, false otherwise.
  virtual bool initiate_drag(gfx::Point where, bool was_selected);
  /// Hook: \a message was dropped on the rows at \a where (in the coordinates
  /// of the rows, as row_at()): rows dragged with drag_message(), or files
  /// (msg_simple_data with "paths") and data from other applications. By
  /// default it goes on to message_received().
  /// \param message The dropped message; owned by the caller.
  /// \param where The drop position, in the coordinates of the rows.
  virtual void message_dropped(Message* message, gfx::Point where);
  /// The invocation message, or nullptr.
  /// \return The message, owned by the list; nullptr if none is set.
  [[nodiscard]] Message* invocation_message();
  /// As above, for a list that is only read (ADR-162).
  /// \return The message, owned by the list; nullptr if none is set.
  [[nodiscard]] const Message* invocation_message() const;
  /// Its what, or 0.
  /// \return The invocation message's what; 0 if there is none.
  [[nodiscard]] std::uint32_t invocation_command() const;

  /// The row the keys work on, or nullptr.
  /// \return The focus row, owned by the list; nullptr if none.
  [[nodiscard]] Row* focus_row();
  /// As above, for a list that is only read (ADR-162).
  /// \return The focus row, owned by the list; nullptr if none.
  [[nodiscard]] const Row* focus_row() const;
  /// Makes top level row \a index the focus row.
  /// \param index The top level row's index, from 0; out of range clears the
  /// focus row.
  /// \param select true to also select it alone.
  void set_focus_row(std::int32_t index, bool select = false);
  /// Makes \a row the focus row, a visible row of the list; selects it alone
  /// with \a select.
  /// \param row A visible row of the list; nullptr clears the focus row, a row
  /// that is not shown is ignored.
  /// \param select true to also select it alone.
  void set_focus_row(Row* row, bool select = false);
  /// Whether columns that want events get mouse_moved() also without a pressed
  /// button.
  /// \param enabled true to call mouse_moved() also without a pressed button.
  void set_mouse_tracking_enabled(bool enabled);

  // Selection

  /// Single or multiple selection.
  /// \return ListViewType::single_selection or ListViewType::multiple_selection
  /// (the default).
  [[nodiscard]] ListViewType selection_mode() const;
  /// Single or multiple selection; a single selection keeps the first selected
  /// row.
  /// \param mode ListViewType::single_selection or
  /// ListViewType::multiple_selection.
  void set_selection_mode(ListViewType mode);
  /// Deselects \a row.
  /// \param row A row of the list; another row or nullptr is ignored.
  void deselect(Row* row);
  /// Selects \a row, a visible row of the list; in a single selection list
  /// instead of the selected one.
  /// \param row A visible row of the list; another row or nullptr is ignored.
  void add_to_selection(Row* row);
  /// Deselects all rows.
  void deselect_all();
  /// The first selected row after \a after (nullptr: the first), in the order
  /// of the rows; or nullptr (NewGUI: Haiku's CurrentSelection(), named
  /// apart from ListView::current_selection(), which takes an index and returns
  /// one).
  /// \param after The row to continue after; nullptr to start at the first
  /// row.
  /// \return The next selected row; nullptr if there is none, or if \a after
  /// is not shown.
  [[nodiscard]] Row* next_selected(const Row* after = nullptr);
  /// As above, for a list that is only read (ADR-162).
  /// \param after The row to continue after; nullptr to start at the first
  /// row.
  /// \return The next selected row; nullptr if there is none, or if \a after
  /// is not shown.
  [[nodiscard]] const Row* next_selected(const Row* after = nullptr) const;
  /// Hook: the selection changed. Does nothing; the selection message is
  /// sent after it, whether an override calls it or not (NewGUI: it sent the
  /// message). The hook must not destroy the list, which sends that message
  /// and goes on after it; a list that is to go when a row is chosen is ended
  /// from the handler of the message.
  virtual void selection_changed();
  /// The message sent after each change of the selection.
  /// \param message The message, taken over; nullptr for none.
  virtual void set_selection_message(std::unique_ptr<Message> message);
  /// The selection message, or nullptr.
  /// \return The message, owned by the list; nullptr if none is set.
  [[nodiscard]] Message* selection_message();
  /// As above, for a list that is only read (ADR-162).
  /// \return The message, owned by the list; nullptr if none is set.
  [[nodiscard]] const Message* selection_message() const;
  /// Its what, or 0.
  /// \return The selection message's what; 0 if there is none.
  [[nodiscard]] std::uint32_t selection_command() const;

  // Sorting

  /// Whether the rows are sorted and the titles sort (default yes).
  /// \param enabled true to sort the rows and let the titles sort.
  void set_sorting_enabled(bool enabled);
  /// Whether sorting is enabled.
  /// \return true if sorting is enabled.
  [[nodiscard]] bool sorting_enabled() const;
  /// Sorts by \a column, \a ascending or descending; with \a add after the
  /// columns it sorts by already, otherwise alone.
  /// \param column A column of the list; another column or nullptr is ignored.
  /// \param add true to sort by it after the columns already sorted by, false
  /// to sort by it alone.
  /// \param ascending true for ascending, false for descending.
  void set_sort_column(Column* column, bool add, bool ascending);
  /// Sorts by no column; the rows keep their order.
  void clear_sort_columns();
  /// How many columns it sorts by.
  /// \return The number of sort columns; 0 if the rows keep their order.
  [[nodiscard]] std::int32_t count_sort_columns() const;
  /// The \a index-th column it sorts by, or nullptr.
  /// \param index The place among the sort columns, from 0.
  /// \return The column, owned by the list; nullptr for an index out of range.
  [[nodiscard]] Column* sort_column_at(std::int32_t index);
  /// As above, for a list that is only read (ADR-162).
  /// \param index The place among the sort columns, from 0.
  /// \return The column, owned by the list; nullptr for an index out of range.
  [[nodiscard]] const Column* sort_column_at(std::int32_t index) const;
  /// Whether \a column sorts ascending.
  /// \param column The column; may be nullptr.
  /// \return true if it sorts ascending; false for descending or nullptr.
  static bool is_sort_ascending(const Column* column);

  // Status view

  /// Puts \a view left of the horizontal scroll bar, as wide as its frame and
  /// as high as the bar; replaces one there. A list made without a horizontal
  /// scroll bar gives it no height, so it is not seen.
  /// \param view The status view, taken over; nullptr is ignored.
  /// \return The status view it replaces, now the caller's (NewGUI: it was
  /// destroyed); nullptr if there was none or \a view is nullptr.
  [[nodiscard]] std::unique_ptr<View> add_status_view(
      std::unique_ptr<View> view);
  /// Takes the status view out and gives it back.
  /// \return The status view, now the caller's; nullptr if there is none.
  [[nodiscard]] std::unique_ptr<View> remove_status_view();

  // Columns

  /// Appends \a column, showing the fields of \a logical_field_index (0 or
  /// more). The call is refused for nullptr, a column that is in a list
  /// already and a negative \a logical_field_index; \a column is destroyed
  /// then (ADR-138, \ref ownership), and nothing reports it: a pointer kept to
  /// the column is dangling. count_columns() tells whether it was added.
  /// \param column The column, taken over; destroyed if the call is refused.
  /// \param logical_field_index The field index of the rows it shows, 0 or
  /// more; a negative one refuses the call.
  void add_column(std::unique_ptr<Column> column,
                  std::int32_t logical_field_index);
  /// Moves \a column to place \a index.
  /// \param column A column of the list; another column is ignored.
  /// \param index The new place, from 0 to count_columns() - 1; out of range
  /// is ignored (it was clamped).
  void move_column(Column* column, std::int32_t index);
  /// Takes \a column out and gives it back.
  /// \param column A column of the list.
  /// \return The column, now the caller's; nullptr if it is not in the list.
  [[nodiscard]] std::unique_ptr<Column> remove_column(Column* column);
  /// The number of columns, hidden ones too.
  /// \return The number of columns.
  [[nodiscard]] std::int32_t count_columns() const;
  /// The column at place \a index, or nullptr.
  /// \param index The place, from 0.
  /// \return The column, owned by the list; nullptr for an index out of range.
  [[nodiscard]] Column* column_at(std::int32_t index);
  /// As above, for a list that is only read (ADR-162).
  /// \param index The place, from 0.
  /// \return The column, owned by the list; nullptr for an index out of range.
  [[nodiscard]] const Column* column_at(std::int32_t index) const;
  /// The visible column at \a point, or nullptr.
  /// \param point The position, in the coordinates of the rows.
  /// \return The column, owned by the list; nullptr if no visible column is
  /// there.
  [[nodiscard]] Column* column_at(gfx::Point point);
  /// As above, for a list that is only read (ADR-162).
  /// \param point The position, in the coordinates of the rows.
  /// \return The column, owned by the list; nullptr if no visible column is
  /// there.
  [[nodiscard]] const Column* column_at(gfx::Point point) const;
  /// Shows or hides \a column.
  /// \param column The column; nullptr and a column of another list are
  /// ignored (the other list would not update its rows). A column in no list
  /// only takes the state and keeps it until it is added.
  /// \param visible true to show it, false to hide it.
  void set_column_visible(Column* column, bool visible);
  /// Shows or hides the column at place \a index.
  /// \param index The place, from 0; out of range is ignored.
  /// \param visible true to show it, false to hide it.
  void set_column_visible(std::int32_t index, bool visible);
  /// Whether the column at place \a index is shown.
  /// \param index The place, from 0.
  /// \return true if it is shown; false for an index out of range.
  [[nodiscard]] bool is_column_visible(std::int32_t index) const;
  /// What the user may do with the columns (default: all).
  /// \param flags What the user may do with the columns.
  void set_column_flags(ColumnFlags flags);
  /// What the user may do with the columns.
  /// \return What the user may do with the columns.
  [[nodiscard]] ColumnFlags column_flags() const;
  /// Fits the column at place \a index to its title and the fields of all rows
  /// (Column::get_preferred_width()), the first visible column with their
  /// indentation.
  /// \param index The place, from 0; out of range is ignored.
  void resize_column_to_preferred(std::int32_t index);
  /// Fits every column.
  void resize_all_columns_to_preferred();

  // Rows

  /// Subrow \a index of \a parent (nullptr: of the top level), or nullptr.
  /// \param index The subrow's index, from 0.
  /// \param parent A row of the list; nullptr for the top level.
  /// \return The row, owned by the list; nullptr for an index out of range or a
  /// \a parent not in the list.
  [[nodiscard]] Row* row_at(std::int32_t index, const Row* parent = nullptr);
  /// As above, for a list that is only read (ADR-162).
  /// \param index The subrow's index, from 0.
  /// \param parent A row of the list; nullptr for the top level.
  /// \return The row, owned by the list; nullptr for an index out of range or a
  /// \a parent not in the list.
  [[nodiscard]] const Row* row_at(std::int32_t index,
                                  const Row* parent = nullptr) const;
  /// The visible row at \a point, or nullptr.
  /// \param point The position, in the coordinates of the rows.
  /// \return The row, owned by the list; nullptr if no visible row is there.
  [[nodiscard]] Row* row_at(gfx::Point point);
  /// As above, for a list that is only read (ADR-162).
  /// \param point The position, in the coordinates of the rows.
  /// \return The row, owned by the list; nullptr if no visible row is there.
  [[nodiscard]] const Row* row_at(gfx::Point point) const;
  /// Where \a row is, if it is visible.
  /// \param row The row.
  /// \param rect Receives its rectangle, in the coordinates of the rows, across
  /// the width of the rows; may be nullptr.
  /// \return true if the row is visible, false otherwise.
  bool get_row_rect(const Row* row, gfx::Rect* rect) const;
  /// The parent of \a row and whether it is visible; false for a top level row
  /// or one not in the list.
  /// \param row The row.
  /// \param parent Receives its parent; may be nullptr.
  /// \param is_visible Receives whether the parent is shown; may be nullptr.
  /// \return true if \a row has a parent in the list, false otherwise.
  bool find_parent(const Row* row, Row** parent, bool* is_visible);
  /// As above, for a list that is only read (ADR-162).
  /// \param row The row.
  /// \param parent Receives its parent; may be nullptr.
  /// \param is_visible Receives whether the parent is shown; may be nullptr.
  /// \return true if \a row has a parent in the list, false otherwise.
  bool find_parent(const Row* row, const Row** parent, bool* is_visible) const;
  /// The index of \a row among its parent's subrows, or -1.
  /// \param row The row.
  /// \return Its index among its siblings, from 0; -1 if it is not in the list.
  [[nodiscard]] std::int32_t index_of(const Row* row) const;
  /// The number of subrows of \a parent (nullptr: of the top level).
  /// \param parent A row of the list; nullptr for the top level.
  /// \return The number of its subrows; 0 for a \a parent not in the list.
  [[nodiscard]] std::int32_t count_rows(const Row* parent = nullptr) const;
  /// Appends \a row, with its subrows, to \a parent (nullptr: the top level),
  /// sorted in when sorting.
  /// \param row The row, taken over.
  /// \param parent A row of the list; nullptr for the top level.
  /// \return true if it was added; false (and the row is destroyed) for
  /// nullptr,
  /// a row of a list, or a \a parent not in the list.
  bool add_row(std::unique_ptr<Row> row, Row* parent = nullptr);
  /// Inserts \a row at \a index of \a parent; sorted in instead when sorting.
  /// \param row The row, taken over.
  /// \param index Its place among the subrows of \a parent, from 0 to
  /// count_rows(\a parent). Ignored when sorting, but checked.
  /// \param parent A row of the list; nullptr for the top level.
  /// \return true if it was added; false (and the row is destroyed) for
  /// nullptr, a row of a list, a \a parent not in the list or an \a index
  /// out of range (it appended before).
  bool add_row(std::unique_ptr<Row> row, std::int32_t index,
               Row* parent = nullptr);
  /// Inserts \a rows from \a index on.
  /// \param rows The rows, taken over.
  /// \param index The place of the first among the subrows of \a parent,
  /// from 0 to count_rows(\a parent). Ignored when sorting, but checked.
  /// \param parent A row of the list; nullptr for the top level.
  /// \return true if all were added, also none of an empty \a rows; false,
  /// adding none and destroying all, if one cannot be added (as add_row()) or
  /// \a index is out of range.
  bool add_rows(std::vector<std::unique_ptr<Row>> rows, std::int32_t index,
                Row* parent = nullptr);
  /// Takes \a row out with its subrows and gives it back, deselected.
  /// \param row A row of the list.
  /// \return The row, now the caller's; nullptr if it is not in the list.
  [[nodiscard]] std::unique_ptr<Row> remove_row(Row* row);
  /// Takes \a rows out, one after the other in the order given, each with its
  /// subrows. A subrow named after its parent came with the parent and is
  /// skipped; one named before its parent is taken out on its own first and
  /// returned as an entry of its own, and the parent comes back without it.
  /// \param rows Rows of the list; others are skipped.
  /// \return The rows taken out, now the caller's, in the order given.
  [[nodiscard]] std::vector<std::unique_ptr<Row>> remove_rows(
      const std::vector<Row*>& rows);
  /// \a row changed: sorts it in anew and redraws.
  /// \param row A row of the list; another row or nullptr is ignored.
  void update_row(Row* row);
  /// Swaps subrow \a index1 of \a parent1 with subrow \a index2 of \a parent2;
  /// false if one contains the other. While the list sorts, the new order lasts
  /// only until it sorts again, and until then add_row() may place a new row
  /// elsewhere than the sorting would: it expects sorted rows.
  /// \param index1 The index of the first row among the subrows of \a parent1.
  /// \param index2 The index of the second row among the subrows of \a parent2.
  /// \param parent1 A row of the list; nullptr for the top level.
  /// \param parent2 A row of the list; nullptr for the top level.
  /// \return true if the rows were swapped (or are the same), false for an
  /// index
  /// out of range, a parent not in the list, or one row containing the other.
  bool swap_rows(std::int32_t index1, std::int32_t index2,
                 Row* parent1 = nullptr, Row* parent2 = nullptr);
  /// Destroys all rows (NewGUI: Haiku's Clear(); make_empty() as ListView,
  /// Message and Region name it).
  void make_empty();
  /// Redraws \a row.
  /// \param row A row of the list.
  void invalidate_row(Row* row);
  using View::scroll_to;
  /// Scrolls the rows so that \a row is visible.
  /// \param row A visible row of the list; another row is ignored.
  void scroll_to(const Row* row);

  // Appearance

  /// The font of the rows and of the titles (Haiku: deprecated, but kept).
  /// \param font The new font.
  /// \param mode Which parts of \a font to take; all by default.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;
  /// The font of the rows or of the titles; the titles' height follows theirs
  /// (Haiku: the plain font's, and row heights stay as set, as Haiku's).
  /// \param which The rows or the titles.
  /// \param font The new font.
  /// \param mode Which parts of \a font to take; all by default.
  void set_font(ColumnListViewFont which, const text::Font& font,
                text::FontModeFlags mode = text::font_all);
  /// The font of the rows or of the titles (NewGUI: returned; Haiku's GetFont()
  /// writes it into an out-parameter).
  /// \param which The rows or the titles.
  /// \return The font.
  [[nodiscard]] text::Font font(ColumnListViewFont which) const;
  using View::font;
  /// Sets a color instead of the palette's.
  /// \param which The color to set. A value that is no enumerator is a
  /// programming error: it asserts and nothing is set (ADR-138).
  /// \param color The new color.
  void set_color(ColumnListViewColor which, gfx::Color color);
  /// All colors follow the palette again.
  void reset_colors();
  /// A color, from the default palette unless set.
  /// \param which The color to get. A value that is no enumerator is a
  /// programming error: it asserts and gives transparent black (ADR-138).
  /// \return The color set with set_color(), or else the current palette's.
  [[nodiscard]] gfx::Color color(ColumnListViewColor which) const;
  /// Where text starts in the field of \a row and \a column (nullptr: the first
  /// visible one): its left plus a margin, on the baseline of the rows' font
  /// centered in the row.
  /// \param row A visible row of the list.
  /// \param column A visible column of the list; nullptr for the first visible
  /// one.
  /// \return The position, in the coordinates of the rows; `(0, 0)` if the row
  /// or column is not visible.
  [[nodiscard]] gfx::Point suggest_text_position(
      const Row* row, const Column* column = nullptr) const;
  /// Where the field of \a row and \a column is drawn; empty if one is not
  /// visible.
  /// \param row A visible row of the list.
  /// \param column A visible column of the list.
  /// \return The field's place, in the coordinates of the rows; empty if the
  /// row
  /// or column is not visible.
  [[nodiscard]] gfx::Rect get_field_rect(const Row* row,
                                         const Column* column) const;
  /// The width of the latch area and of each level of indentation (default 15;
  /// 0: no latches).
  /// \param width The width in logical pixels; a negative one counts as 0,
  /// NaN and an infinite one keep the old width (ADR-138).
  void set_latch_width(float width);
  /// The width of the latch area.
  /// \return The width in logical pixels; 0 for no latches.
  [[nodiscard]] float latch_width() const;
  /// Hook: draws the latch of \a row in \a frame, the look's
  /// (ControlLook::draw_list_latch() with ListKind::columns, 18.17), by
  /// default an arrow pointing right (closed) or down (open). Called while
  /// the list walks its rows, as draw_row_background(): neither may add,
  /// remove or move rows or columns of the list, nor expand or collapse a row.
  /// \param view The view of the rows.
  /// \param context The canvas, look and font to draw with.
  /// \param frame The latch's place, in the coordinates of the rows.
  /// \param type Which latch to draw; LatchType::none draws nothing.
  /// \param row The row the latch belongs to.
  virtual void draw_latch(View* view, look::DrawContext& context,
                          gfx::Rect frame, LatchType type, Row* row);
  /// Hook (NewGUI): draws the background of \a row in \a frame, the row across
  /// the whole width of the rows. \a shown_index counts the shown rows from 0,
  /// expanded subrows included, so that rows can alternate. \a state has
  /// ControlState::activated when the row is selected, ControlState::focused
  /// while the list has the focus in the active window and
  /// ControlState::selected_below when the next shown row is selected too. By
  /// default the look draws the row
  /// (ControlLook::draw_list_row() with ListKind::columns, 18.17) if it draws
  /// the rows; otherwise a selected row is filled with the selection color and
  /// the others are left alone, so that the list's background shows. The
  /// divider line, the latch, the fields and the focus frame are drawn over it.
  /// Override it to color rows by their data, and call it for the rows you
  /// leave as they are.
  /// \param view The view of the rows.
  /// \param context The canvas, look and font to draw with.
  /// \param frame The row's place, in the coordinates of the rows.
  /// \param row The row.
  /// \param shown_index The row's place among the shown rows, from 0.
  /// \param state The row's state, as described above.
  virtual void draw_row_background(View* view, look::DrawContext& context,
                                   gfx::Rect frame, Row* row,
                                   std::int32_t shown_index,
                                   look::ControlStateFlags state);
  /// Adds the order, widths and visibility of the columns ("columnID",
  /// "columnWidth", "columnVisible", in order) and the sorting ("sortID",
  /// "sortAscending", "sortingEnabled") to \a state.
  /// \param state Receives the fields; nullptr is ignored.
  void save_state(Message* state) const;
  /// Puts the columns named in \a state (by logical field index) first, in its
  /// order, with its widths and visibility, and sorts as it says.
  /// \param state A message filled by save_state().
  void load_state(const Message& state);
  /// The view the rows are drawn in.
  /// \return The view of the rows, owned by the list; like the titles and the
  /// scroll bars a part of the list that must stay its child
  /// (View::remove_child()).
  [[nodiscard]] View* scroll_view();
  /// As above, for a list that is only read (ADR-162).
  /// \return The view of the rows, owned by the list; like the titles and the
  /// scroll bars a part of the list that must stay its child
  /// (View::remove_child()).
  [[nodiscard]] const View* scroll_view() const;
  /// Sorts all rows anew and redraws.
  void refresh();

  // View

  /// Highlights the border and the selection.
  /// \param focus true to take the focus, false to give it up.
  void make_focus(bool focus = true) override;
  /// The border.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// The window is the target if none is set.
  void attached_to_window() override;
  /// Lays the rows out once the scroll bars know the window's look (18.15).
  void all_attached() override;
  /// msg_look_changed lays the rows out anew: under the scroll bars if the look
  /// lays them over the content (18.15).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  void window_activated(bool active) override;
  void frame_resized(float new_width, float new_height) override;
  /// Moves the focus row, selects and invokes. Other than in ListView, Page Up
  /// and Down select, and Space selects instead of invoking (ADR-066).
  /// \param bytes The typed text, UTF-8; arrow and other keys as their key
  /// codes.
  void key_down(std::string_view bytes) override;
  /// The titles, a row and the scroll bars (those beside the rows, 18.15).
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// The visible columns, the titles and eight rows.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Unlimited.
  /// \return The explicit maximum where set, else layout::size_unlimited.
  gfx::Size max_size() override;
  /// Places titles, rows, scroll bars and status view.
  void do_layout() override;

  // Accessibility

  /// Role table (tree_table if a row has subrows), with the number of rows (the
  /// titles' row too) and of visible columns.
  /// \param info Filled in; nothing happens if it is nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// An AccessibleRole::row of AccessibleRole::column_header items (the
  /// column names), then an AccessibleRole::row for each shown row
  /// (AccessibleState::selected, AccessibleState::expanded or
  /// AccessibleState::collapsed, AccessibleState::focused for the focus row;
  /// its level in a tree_table) with an AccessibleRole::cell for each visible
  /// column (Column::get_field_text()).
  /// \param items Receives the items, in their order; nothing happens if it is
  /// nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// On a column header, AccessibleAction::click sorts as a click on the
  /// title. On a row or its cells, AccessibleAction::click selects the row
  /// alone, AccessibleAction::focus makes it the focus row (and focuses the
  /// list), AccessibleAction::expand and AccessibleAction::collapse show and
  /// hide its subrows.
  /// \param index The item's position in get_accessible_items(), from 0.
  /// \param action The action asked for.
  /// \param data What the action needs; unused.
  /// \return Nothing on success; ErrorCode::not_found for an index out of
  /// range,
  /// ErrorCode::not_supported for an action the item does not take
  /// (AccessibleAction::expand and AccessibleAction::collapse on a row without
  /// subrows).
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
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
    // as high as the look makes it (ControlLook::list_row_height() of
    // Row::height())
    float height;
  };

  void init(BorderStyle border, bool show_horizontal_scroll_bar);
  void layout_children();
  [[nodiscard]] bool bars_overlay() const;
  [[nodiscard]] float bottom_row_height() const;
  void rows_changed();
  void fix_scroll_bars();
  [[nodiscard]] const std::vector<VisibleRow>& visible_rows() const;
  [[nodiscard]] std::int32_t visible_index_of(const Row* row) const;
  [[nodiscard]] const VisibleRow* visible_row_at(float y) const;
  [[nodiscard]] float content_width() const;
  [[nodiscard]] float content_height() const;
  [[nodiscard]] float column_left(const Column* column) const;
  [[nodiscard]] Column* first_visible_column() const;
  // the place of the visible column at \a point, or -1
  [[nodiscard]] std::int32_t column_index_at(gfx::Point point) const;
  // among the visible rows the first selected one after \a after, or nullptr
  [[nodiscard]] const VisibleRow* visible_selected_after(
      const Row* after) const;
  [[nodiscard]] gfx::Rect latch_rect(const VisibleRow& row) const;
  [[nodiscard]] gfx::Rect field_rect(const VisibleRow& row,
                                     const Column* column) const;
  [[nodiscard]] float title_height() const;
  [[nodiscard]] float default_row_height() const;
  [[nodiscard]] gfx::Color color_in(ColumnListViewColor which,
                                    const look::Palette& palette) const;

  [[nodiscard]] std::vector<std::unique_ptr<Row>>* siblings(Row* parent);
  [[nodiscard]] const std::vector<std::unique_ptr<Row>>* siblings(
      const Row* parent) const;
  [[nodiscard]] bool owns(const Row* row) const;
  [[nodiscard]] bool sorting() const;
  [[nodiscard]] bool row_less(const Row* a, const Row* b) const;
  void sort_rows(std::vector<std::unique_ptr<Row>>& rows);
  void sort_all();
  [[nodiscard]] std::int32_t insert_index(
      const std::vector<std::unique_ptr<Row>>& rows, const Row* row,
      std::int32_t index) const;
  void attach(Row* row, Row* parent);
  [[nodiscard]] std::unique_ptr<Row> take_row(Row* row,
                                              bool* selection_changed);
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
  [[nodiscard]] std::int32_t index_of_column(const Column* column) const;
  [[nodiscard]] std::int32_t count_visible_columns() const;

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
