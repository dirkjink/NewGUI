// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/click_speed.hpp>
#include <libngui/widgets/private/column_list_view_private.hpp>
#include <libngui/widgets/private/role_font_in_context.hpp>
#include <libngui/widgets/private/window_focus.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ngui::widgets {

using namespace std::chrono_literals;

namespace {

// Haiku's default double click distance,
// as ListView's
constexpr float double_click_threshold = 6.0F;

// How far the mouse moves before a pressed title is dragged.
constexpr float drag_threshold = 4.0F;
// How far the mouse moves before a pressed row is dragged (Haiku's
// kRowDragSensitivity).
constexpr float row_drag_sensitivity = 5.0F;
// How near the right edge of a title a press resizes the column.
constexpr float edge_slop = 3.0F;

void fill_line(gfx::Canvas& canvas, const gfx::Rect& rect,
               const gfx::Color& color) {
  canvas.fill_rect(rect, gfx::Paint{.color = color});
}

// The focus frame: a line of \a color along each edge of \a rect.
void draw_focus_frame(gfx::Canvas& canvas, const gfx::Rect& rect,
                      const gfx::Color& color) {
  fill_line(canvas, {rect.x0, rect.y0, rect.x1, rect.y0 + 1}, color);
  fill_line(canvas, {rect.x0, rect.y1 - 1, rect.x1, rect.y1}, color);
  fill_line(canvas, {rect.x0, rect.y0, rect.x0 + 1, rect.y1}, color);
  fill_line(canvas, {rect.x1 - 1, rect.y0, rect.x1, rect.y1}, color);
}

}  // namespace

details::ColumnTitleView::ColumnTitleView(ColumnListView* master)
    : View({0, 0, 1, 1}, "titles", follow_left_top, ViewFlag::will_draw),
      master_(master) {
  set_view_color(std::nullopt);
}

void details::ColumnTitleView::draw(look::DrawContext& context) {
  const gfx::Rect bounds = this->bounds();
  const gfx::Color base = master_->color_in(
      ColumnListViewColor::header_background, context.palette);
  const gfx::Color text =
      master_->color_in(ColumnListViewColor::header_text, context.palette);
  const gfx::Color line =
      master_->color_in(ColumnListViewColor::separator_line, context.palette);
  const gfx::Color light =
      master_->color_in(ColumnListViewColor::separator_border, context.palette);

  // NewGUI (18.17): the look draws the titles' background, lines and sort
  // indicators
  const look::ControlLook& look = this->look();
  look.draw_column_title_background(context, bounds, base, {});

  float left = master_->latch_width_;
  for (const std::unique_ptr<Column>& column : master_->columns_) {
    if (!column->visible_) {
      continue;
    }

    const gfx::Rect rect = {left, bounds.y0, left + column->width_, bounds.y1};
    left += column->width_;
    if (rect.x1 <= bounds.x0 || rect.x0 >= bounds.x1) {
      continue;
    }

    if (column.get() == pressed_ && (pressed_inside_ || moving_)) {
      look.draw_column_title_background(context, rect, base,
                                        look::ControlState::clicked);
    }

    gfx::Rect title_rect = rect;
    const auto sort = std::ranges::find(master_->sort_columns_, column.get());
    const bool sorted =
        master_->sorting_enabled_ && sort != master_->sort_columns_.end();
    const bool primary = sorted && sort == master_->sort_columns_.begin();
    if (sorted) {
      const gfx::Rect indicator = look.sort_indicator_frame(rect);
      if (!indicator.is_empty()) {
        look.draw_sort_indicator(context, indicator, base,
                                 column->sort_ascending_, primary);
        title_rect.x1 = indicator.x0;
      }
    }

    if (column->show_heading_) {
      draw_heading(context, *column, title_rect, text, primary);
    }

    look.draw_column_title_separator(context, rect, line, light,
                                     layout::Orientation::vertical);
  }

  look.draw_column_title_separator(context, bounds, line, light,
                                   layout::Orientation::horizontal);
}

// Draws the heading of \a column, clipped to \a title_rect, in the font the
// look wants for titles; in bold if it wants the primary sort column so.
void details::ColumnTitleView::draw_heading(look::DrawContext& context,
                                            Column& column,
                                            const gfx::Rect& title_rect,
                                            const gfx::Color& text,
                                            bool primary) {
  gfx::Canvas& canvas = context.canvas;
  canvas.save();
  canvas.clip_rect(title_rect);
  const RoleFontInContext font(context, look().column_title_font_role());
  if (primary && look().bold_sorted_column_title()) {
    text::Font bold(context.font != nullptr ? *context.font
                                            : text::Font::plain());
    (void)bold.set_face(text::FontFace::bold);
    const text::Font* const plain = context.font;
    context.font = &bold;
    column.draw_title(this, context, title_rect, text);
    context.font = plain;
  } else {
    column.draw_title(this, context, title_rect, text);
  }
  canvas.restore();
}

void details::ColumnTitleView::mouse_down(gfx::Point where) {
  if (ngui::details::current_mouse_buttons(*this).has(MouseButton::secondary)) {
    if (master_->column_flags_.has(ColumnFlag::pop_up)) {
      open_menu(where);
    }
    return;
  }

  Column* edge = edge_at(where.x);
  if (edge != nullptr) {
    const Clock::Time now = Clock::get_default().now();
    if (edge == last_edge_ && last_edge_time_.has_value() &&
        now - *last_edge_time_ < details::click_speed) {
      last_edge_ = nullptr;
      last_edge_time_.reset();
      master_->resize_column_to_preferred(master_->index_of_column(edge));
      return;
    }
    last_edge_ = edge;
    last_edge_time_ = now;
    resizing_ = edge;
    resize_offset_ = where.x - (master_->column_left(edge) + edge->width_);
    set_mouse_event_mask(EventMask::pointer);
    return;
  }

  pressed_ = master_->column_at(gfx::Point{where.x, 0});
  if (pressed_ == nullptr) {
    View::mouse_down(where);
    return;
  }

  pressed_inside_ = true;
  moving_ = false;
  drag_start_ = where.x;
  set_mouse_event_mask(EventMask::pointer);
  invalidate();
}

void details::ColumnTitleView::mouse_up(gfx::Point where) {
  if (resizing_ != nullptr) {
    resizing_ = nullptr;
    update_cursor(where);
    return;
  }
  if (pressed_ == nullptr) {
    View::mouse_up(where);
    return;
  }

  Column* column = pressed_;
  const bool moved = moving_;
  const bool inside = pressed_inside_;
  pressed_ = nullptr;
  pressed_inside_ = false;
  moving_ = false;
  invalidate();

  // dragged off the titles: hidden, unless it is the last one shown
  const gfx::Rect bounds = this->bounds();
  const bool off = where.y < bounds.y0 - bounds.height() ||
                   where.y >= bounds.y1 + bounds.height();
  if (off && master_->column_flags_.has(ColumnFlag::remove) &&
      master_->count_visible_columns() > 1) {
    master_->set_column_visible(column, false);
    return;
  }

  if (!moved && inside) {
    master_->title_clicked(column, ngui::details::current_modifiers(*master_));
  }
}

void details::ColumnTitleView::mouse_moved(gfx::Point where,
                                           MouseTransit transit,
                                           const Message* drag_message) {
  if (resizing_ != nullptr) {
    resizing_->set_width(where.x - resize_offset_ -
                         master_->column_left(resizing_));
    return;
  }

  if (pressed_ == nullptr) {
    update_cursor(transit == MouseTransit::exited ? gfx::Point{-1e9F, 0}
                                                  : where);
    View::mouse_moved(where, transit, drag_message);
    return;
  }

  if (!moving_ && master_->column_flags_.has(ColumnFlag::move) &&
      std::fabs(where.x - drag_start_) > drag_threshold) {
    moving_ = true;
  }

  if (moving_) {
    // past the middle of a neighbor: change places with it
    const Column* target = master_->column_at(gfx::Point{where.x, 0});
    if (target != nullptr && target != pressed_) {
      const float left = master_->column_left(target);
      const float middle = left + (target->width_ / 2);
      const float pressed_left = master_->column_left(pressed_);
      if ((left > pressed_left && where.x > middle) ||
          (left < pressed_left && where.x < middle)) {
        master_->move_column(pressed_, master_->index_of_column(target));
      }
    }
  }

  const gfx::Rect bounds = this->bounds();
  const bool inside =
      where.y >= bounds.y0 && where.y < bounds.y1 &&
      (moving_ || master_->column_at(gfx::Point{where.x, 0}) == pressed_);
  if (inside != pressed_inside_) {
    pressed_inside_ = inside;
    invalidate();
  }
}

void details::ColumnTitleView::detached_from_window() {
  // the window drops the mouse capture of a view that leaves, so no release
  // will come for a press on a title or an edge
  pressed_ = nullptr;
  pressed_inside_ = false;
  moving_ = false;
  resizing_ = nullptr;
  View::detached_from_window();
}

void details::ColumnTitleView::message_received(Message* message) {
  if (message->what != toggle_column) {
    View::message_received(message);
    return;
  }

  // The item names its column, not the place the column had when the menu
  // opened: the program may have moved or removed columns since. The
  // pointer is only looked up among the columns, not followed.
  const void* const chosen = message->get_pointer("column", nullptr);
  const auto found = std::ranges::find_if(
      master_->columns_, [chosen](const std::unique_ptr<Column>& candidate) {
        return candidate.get() == chosen;
      });
  if (found == master_->columns_.end()) {
    return;
  }
  Column* column = found->get();
  if (column->visible_ && master_->count_visible_columns() <= 1) {
    return;
  }
  master_->set_column_visible(column, !column->visible_);
}

void details::ColumnTitleView::forget_column(const Column* column) {
  if (pressed_ == column) {
    pressed_ = nullptr;
    pressed_inside_ = false;
    moving_ = false;
  }
  if (resizing_ == column) {
    resizing_ = nullptr;
  }
  if (last_edge_ == column) {
    last_edge_ = nullptr;
    last_edge_time_.reset();
  }
}

Column* details::ColumnTitleView::edge_at(float x) const {
  if (!master_->column_flags_.has(ColumnFlag::resize)) {
    return nullptr;
  }

  float left = master_->latch_width_;
  for (const std::unique_ptr<Column>& column : master_->columns_) {
    if (!column->visible_) {
      continue;
    }
    left += column->width_;
    if (std::fabs(x - left) <= edge_slop) {
      return column.get();
    }
  }
  return nullptr;
}

void details::ColumnTitleView::open_menu(gfx::Point where) {
  auto menu = std::make_unique<PopUpMenu>("columns", false, false);
  const bool last_shown = master_->count_visible_columns() <= 1;
  for (std::int32_t i = 0; i < master_->count_columns(); i++) {
    const Column* column = master_->column_at(i);
    std::string name;
    column->get_column_name(&name);
    if (name.empty()) {
      continue;
    }

    auto message = std::make_unique<Message>(toggle_column);
    (void)message->add_pointer("column", column);
    auto item = std::make_unique<MenuItem>(name, std::move(message));
    item->set_marked(column->visible_);
    item->set_enabled(!column->visible_ || !last_shown);
    (void)item->set_target(this);  // attached: in the window
    (void)menu->add_item(std::move(item));
  }
  if (menu->count_items() == 0) {
    return;
  }

  (void)PopUpMenu::go(std::move(menu), convert_to_screen(where),
                      {.auto_invoke = true});
}

void details::ColumnTitleView::update_cursor(gfx::Point where) {
  const bool edge = edge_at(where.x) != nullptr;
  if (edge == resize_cursor_) {
    return;
  }

  resize_cursor_ = edge;
  if (edge) {
    set_view_cursor(Cursor(StandardCursor::resize_east_west));
  } else {
    clear_view_cursor();
  }
}

details::ColumnRowView::ColumnRowView(ColumnListView* master)
    : View({0, 0, 1, 1}, "rows", follow_left_top,
           ViewFlag::will_draw | ViewFlag::frame_events),
      master_(master) {
  set_view_color(std::nullopt);
}

void details::ColumnRowView::draw(look::DrawContext& context) {
  const gfx::Rect bounds = this->bounds();
  gfx::Canvas& canvas = context.canvas;
  const look::Palette& palette = context.palette;
  fill_line(canvas, bounds,
            master_->color_in(ColumnListViewColor::background, palette));

  const std::vector<ColumnListView::VisibleRow>& rows = master_->visible_rows();
  if (rows.empty()) {
    return;
  }

  const bool highlighted = this->highlighted();
  const gfx::Color divider =
      master_->color_in(ColumnListViewColor::row_divider, palette);
  const gfx::Color text = master_->color_in(ColumnListViewColor::text, palette);
  const gfx::Color selected_text =
      master_->color_in(ColumnListViewColor::selection_text, palette);
  const gfx::Color focus = palette.get(look::ColorRole::keyboard_navigation);
  const look::ControlLook& look = this->look();
  const bool rows_by_look = look.list_rows_by_look();
  const bool dividers = look.column_row_dividers();

  // the first row reaching into the bounds
  auto first = std::ranges::upper_bound(rows, bounds.y0, {},
                                        &ColumnListView::VisibleRow::top);
  if (first != rows.begin()) {
    first = std::prev(first);
  }

  for (auto shown = first; shown != rows.end() && shown->top < bounds.y1;
       ++shown) {
    Row* row = shown->row;
    const gfx::Rect row_rect = {bounds.x0, shown->top, bounds.x1,
                                shown->top + shown->height};
    if (row_rect.y1 <= bounds.y0 || row_rect.is_empty()) {
      continue;
    }

    // NewGUI (18.17): the look may draw the selected row
    const look::ControlStateFlags row_flags =
        row_state(rows, shown, highlighted);
    // NewGUI: the hook draws the background, by default the look's row or
    // the selection; clipped, so that an override stays in its row
    canvas.save();
    canvas.clip_rect(row_rect);
    master_->draw_row_background(
        this, context, row_rect, row,
        static_cast<std::int32_t>(shown - rows.begin()), row_flags);
    canvas.restore();
    // NewGUI: unless the look leaves them out (18.17)
    if (dividers) {
      fill_line(canvas,
                {row_rect.x0, row_rect.y1 - 1, row_rect.x1, row_rect.y1},
                divider);
    }

    draw_row_latch(context, *shown);

    gfx::Color field_text_color = row->is_selected_ ? selected_text : text;
    if (rows_by_look) {
      field_text_color = look.list_item_text_color(palette, row_flags,
                                                   look::ListKind::columns);
    }
    draw_fields(context, *shown, bounds, field_text_color);

    if (row == master_->focus_row_ && highlighted) {
      draw_focus_frame(canvas, row_rect, focus);
    }
  }
}

// The state of the row \a shown of \a rows for the look: selected, focused
// and whether the next row continues the selection.
look::ControlStateFlags details::ColumnRowView::row_state(
    const std::vector<ColumnListView::VisibleRow>& rows,
    std::vector<ColumnListView::VisibleRow>::const_iterator shown,
    bool highlighted) {
  const Row* row = shown->row;
  look::ControlStateFlags row_flags;
  if (row->is_selected_) {
    row_flags |= look::ControlState::activated;
  }
  if (highlighted) {
    row_flags |= look::ControlState::focused;
  }
  // and whether the next row continues the selection
  if (const auto next = std::next(shown);
      row->is_selected_ && next != rows.end() && next->row->is_selected_) {
    row_flags |= look::ControlState::selected_below;
  }
  return row_flags;
}

// Draws the latch of the row \a shown, if it has one.
void details::ColumnRowView::draw_row_latch(
    look::DrawContext& context, const ColumnListView::VisibleRow& shown) {
  Row* row = shown.row;
  if (row->has_latch() && master_->latch_width_ > 0) {
    LatchType type = row->is_expanded_ ? LatchType::open : LatchType::closed;
    if (row == latch_row_ && latch_pressed_) {
      type = LatchType::pressed;
    }
    master_->draw_latch(this, context, master_->latch_rect(shown), type, row);
  }
}

// Draws the fields of the row \a shown in the visible columns within
// \a bounds, each clipped to its rectangle.
void details::ColumnRowView::draw_fields(
    look::DrawContext& context, const ColumnListView::VisibleRow& shown,
    const gfx::Rect& bounds, const gfx::Color& field_text_color) {
  gfx::Canvas& canvas = context.canvas;
  Row* row = shown.row;
  for (const std::unique_ptr<Column>& column : master_->columns_) {
    if (!column->visible_) {
      continue;
    }
    const gfx::Rect field_rect = master_->field_rect(shown, column.get());
    if (field_rect.is_empty() || field_rect.x1 <= bounds.x0 ||
        field_rect.x0 >= bounds.x1) {
      continue;
    }
    Field* field = row->get_field(column->field_id_);
    if (field == nullptr || !column->accepts_field(field)) {
      continue;
    }

    canvas.save();
    canvas.clip_rect(field_rect);
    column->draw_field(field, this, context, field_rect, field_text_color);
    canvas.restore();
  }
}

void details::ColumnRowView::mouse_down(gfx::Point where) {
  const ModifierFlags modifiers = ngui::details::current_modifiers(*master_);
  if (!master_->is_focus()) {
    // the hook of the view that had the focus may destroy the list, and this
    // view with it, or take it out (ADR-150)
    const ngui::details::ViewWatch watch(this);
    master_->make_focus(true);
    if (watch.left_window()) {
      return;
    }
  }

  const ColumnListView::VisibleRow* shown = master_->visible_row_at(where.y);
  if (shown != nullptr && shown->row->has_latch() &&
      master_->latch_width_ > 0 &&
      master_->latch_rect(*shown).contains(where)) {
    latch_row_ = shown->row;
    latch_pressed_ = true;
    set_mouse_event_mask(EventMask::pointer);
    invalidate();
    return;
  }

  if (shown == nullptr) {
    if (!modifiers.has(Modifier::shift) && !modifiers.has(Modifier::command)) {
      master_->deselect_all();
    }
    View::mouse_down(where);
    return;
  }

  Row* row = shown->row;
  Column* column = master_->column_at(where);
  if (column != nullptr && column->wants_events_) {
    event_column_ = column;
    event_row_ = row;
    column->mouse_down(master_, row, row->get_field(column->field_id_),
                       master_->field_rect(*shown, column), where,
                       ngui::details::current_mouse_buttons(*this));
    // the hook may have removed the row (or the column): forget_row()
    // and forget_column() clear event_row_, the click ends here
    if (event_row_ != row) {
      return;
    }
    set_mouse_event_mask(EventMask::pointer);
    // or have hidden it
    if (master_->visible_index_of(row) < 0) {
      return;
    }
  }

  const Clock::Time now = Clock::get_default().now();
  const bool double_click =
      last_click_time_.has_value() &&
      now - *last_click_time_ < details::click_speed &&
      last_click_row_ == row &&
      std::fabs(where.x - last_click_point_.x) < double_click_threshold &&
      std::fabs(where.y - last_click_point_.y) < double_click_threshold;
  if (double_click) {
    last_click_time_.reset();
    last_click_row_ = nullptr;
    master_->item_invoked();
    return;
  }

  last_click_time_ = now;
  last_click_row_ = row;
  last_click_point_ = where;

  // The row may be dragged; a row selected with others stays so until
  // the button goes up, so that they can be dragged together
  pressed_row_ = row;
  press_point_ = where;
  drag_tried_ = false;
  dragging_ = false;
  select_on_release_ =
      row->is_selected_ &&
      master_->selection_mode_ == ListViewType::multiple_selection &&
      !modifiers.has(Modifier::shift) && !modifiers.has(Modifier::command) &&
      (master_->next_selected() != row ||
       master_->next_selected(row) != nullptr);
  set_mouse_event_mask(EventMask::pointer);
  if (select_on_release_) {
    master_->focus_row_ = row;
    master_->anchor_row_ = row;
    invalidate();
    return;
  }
  master_->click_row(row, modifiers);
}

void details::ColumnRowView::mouse_up(gfx::Point where) {
  if (latch_row_ != nullptr) {
    Row* row = latch_row_;
    const bool inside = latch_pressed_;
    latch_row_ = nullptr;
    latch_pressed_ = false;
    invalidate();
    if (inside) {
      master_->expand_or_collapse(row, !row->is_expanded_);
    }
    return;
  }

  Row* pressed = pressed_row_;
  const bool select_on_release = select_on_release_ && !dragging_;
  pressed_row_ = nullptr;
  drag_tried_ = false;
  dragging_ = false;
  select_on_release_ = false;

  if (event_column_ != nullptr) {
    Column* column = event_column_;
    Row* row = event_row_;
    event_column_ = nullptr;
    event_row_ = nullptr;
    column->mouse_up(master_, row, row->get_field(column->field_id_));
    return;
  }

  if (select_on_release && pressed != nullptr) {
    master_->click_row(pressed, {});
  }

  View::mouse_up(where);
}

void details::ColumnRowView::mouse_moved(gfx::Point where, MouseTransit transit,
                                         const Message* drag_message) {
  if (latch_row_ != nullptr) {
    const std::int32_t index = master_->visible_index_of(latch_row_);
    const bool inside =
        index >= 0 &&
        master_
            ->latch_rect(
                master_->visible_rows()[static_cast<std::size_t>(index)])
            .contains(where);
    if (inside != latch_pressed_) {
      latch_pressed_ = inside;
      invalidate();
    }
    return;
  }

  if (event_column_ != nullptr) {
    event_column_->mouse_moved(
        master_, event_row_, event_row_->get_field(event_column_->field_id_),
        master_->get_field_rect(event_row_, event_column_), where,
        ngui::details::current_mouse_buttons(*this), transit);
    return;
  }

  // a pressed row moved far enough: the list may drag it (Haiku's
  // DRAGGING_ROWS); once only per press
  if (pressed_row_ != nullptr && !drag_tried_ &&
      !ngui::details::current_mouse_buttons(*this).is_empty() &&
      (std::fabs(where.x - press_point_.x) > row_drag_sensitivity ||
       std::fabs(where.y - press_point_.y) > row_drag_sensitivity)) {
    drag_tried_ = true;
    dragging_ =
        master_->initiate_drag(press_point_, pressed_row_->is_selected_);
    return;
  }

  if (master_->mouse_tracking_) {
    const ColumnListView::VisibleRow* shown = master_->visible_row_at(where.y);
    Column* column = master_->column_at(where);
    if (shown != nullptr && column != nullptr && column->wants_events_) {
      column->mouse_moved(master_, shown->row,
                          shown->row->get_field(column->field_id_),
                          master_->field_rect(*shown, column), where,
                          ngui::details::current_mouse_buttons(*this), transit);
    }
  }

  View::mouse_moved(where, transit, drag_message);
}

void details::ColumnRowView::detached_from_window() {
  // the window drops the mouse capture of a view that leaves, so no release
  // will come for a press on a latch, a row or a field
  forget_row(nullptr);
  View::detached_from_window();
}

void details::ColumnRowView::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);
  master_->fix_scroll_bars();
}

void details::ColumnRowView::message_received(Message* message) {
  // As Haiku's OutlineView: what is dropped on the rows goes to the list
  if (message->was_dropped()) {
    master_->message_dropped(message,
                             convert_from_screen(message->drop_point()));
    return;
  }
  View::message_received(message);
}

void details::ColumnRowView::forget_row(const Row* row) {
  if (row == nullptr || latch_row_ == row) {
    latch_row_ = nullptr;
    latch_pressed_ = false;
  }
  if (row == nullptr || event_row_ == row) {
    event_row_ = nullptr;
    event_column_ = nullptr;
  }
  if (row == nullptr || last_click_row_ == row) {
    last_click_row_ = nullptr;
    last_click_time_.reset();
  }
  if (row == nullptr || pressed_row_ == row) {
    pressed_row_ = nullptr;
    drag_tried_ = false;
    dragging_ = false;
    select_on_release_ = false;
  }
}

void details::ColumnRowView::forget_column(const Column* column) {
  if (event_column_ == column) {
    event_column_ = nullptr;
    event_row_ = nullptr;
  }
}

bool details::ColumnRowView::highlighted() const {
  return has_active_focus(*master_);
}

details::ColumnScrollBar::ColumnScrollBar(View* target, View* titles)
    : ScrollBar(gfx::Rect{0, 0, 14, 14}, "horizontal", target, 0.0F, 0.0F,
                layout::Orientation::horizontal),
      titles_(titles) {}

void details::ColumnScrollBar::value_changed(float new_value) {
  ScrollBar::value_changed(new_value);
  titles_->scroll_to({value(), 0});
}

}  // namespace ngui::widgets
