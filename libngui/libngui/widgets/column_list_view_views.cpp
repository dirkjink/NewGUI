/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/private/column_list_view_private.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>

#include <libngui/cursor.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

namespace ngui {

using namespace std::chrono_literals;

namespace {

// Haiku's default double click distance and click speed (get_click_speed()),
// as BListView's
constexpr float kDoubleClickThreshold = 6.0f;
constexpr Clock::Time kClickSpeed = 500ms;

// B_SECONDARY_MOUSE_BUTTON
constexpr int32 kSecondaryMouseButton = 2;

// How far the mouse moves before a pressed title is dragged, and how near
// the right edge of a title it resizes the column.
constexpr float kDragThreshold = 4.0f;
// How far the mouse moves before a pressed row is dragged (Haiku's
// kRowDragSensitivity).
constexpr float kRowDragSensitivity = 5.0f;
constexpr float kEdgeSlop = 3.0f;

int32 Buttons(const BView& view) {
  const BMessage* current =
      view.Window() != nullptr ? view.Window()->CurrentMessage() : nullptr;
  return current != nullptr ? current->GetInt32("buttons", 0) : 0;
}

void FillLine(gfx::Canvas& canvas, const gfx::Rect& rect,
              const gfx::Color& color) {
  canvas.fill_rect(rect, gfx::Paint{.color = color});
}

}  // namespace

// #pragma mark - ColumnTitleView

ColumnTitleView::ColumnTitleView(BColumnListView* master)
    : BView({0, 0, 1, 1}, "titles", kFollowLeftTop, BViewFlag::WillDraw),
      fMaster(master) {
  SetViewColor(std::nullopt);
}

void ColumnTitleView::Draw(look::DrawContext& context) {
  const gfx::Rect bounds = Bounds();
  gfx::Canvas& canvas = context.canvas;
  const gfx::Color base =
      fMaster->_Color(BColumnListViewColor::HeaderBackground, context.palette);
  const gfx::Color text =
      fMaster->_Color(BColumnListViewColor::HeaderText, context.palette);
  const gfx::Color line =
      fMaster->_Color(BColumnListViewColor::SeparatorLine, context.palette);
  const gfx::Color light =
      fMaster->_Color(BColumnListViewColor::SeparatorBorder, context.palette);

  // NewGUI (18.17): the look draws the titles' background, lines and sort
  // indicators
  const look::ControlLook& look = Look();
  look.draw_column_title_background(context, bounds, base, {});

  float left = fMaster->fLatchWidth;
  for (const std::unique_ptr<BColumn>& column : fMaster->fColumns) {
    if (!column->fVisible) {
      continue;
    }

    const gfx::Rect rect = {left, bounds.y0, left + column->fWidth, bounds.y1};
    left += column->fWidth;
    if (rect.x1 <= bounds.x0 || rect.x0 >= bounds.x1) {
      continue;
    }

    if (column.get() == fPressed && (fPressedInside || fMoving)) {
      look.draw_column_title_background(context, rect, base,
                                        look::ControlState::clicked);
    }

    gfx::Rect titleRect = rect;
    const auto sort = std::find(fMaster->fSortColumns.begin(),
                                fMaster->fSortColumns.end(), column.get());
    const bool sorted =
        fMaster->fSortingEnabled && sort != fMaster->fSortColumns.end();
    const bool primary = sorted && sort == fMaster->fSortColumns.begin();
    if (sorted) {
      const gfx::Rect indicator = look.sort_indicator_frame(rect);
      if (!indicator.is_empty()) {
        look.draw_sort_indicator(context, indicator, base,
                                 column->fSortAscending, primary);
        titleRect.x1 = indicator.x0;
      }
    }

    if (column->fShowHeading) {
      canvas.save();
      canvas.clip_rect(titleRect);
      if (primary && look.bold_sorted_column_title()) {
        text::Font bold(context.font != nullptr ? *context.font
                                                : text::Font::plain());
        bold.set_face(text::FontFace::bold);
        const text::Font* const plain = context.font;
        context.font = &bold;
        column->DrawTitle(this, context, titleRect, text);
        context.font = plain;
      } else {
        column->DrawTitle(this, context, titleRect, text);
      }
      canvas.restore();
    }

    look.draw_column_title_separator(context, rect, line, light,
                                     BOrientation::Vertical);
  }

  look.draw_column_title_separator(context, bounds, line, light,
                                   BOrientation::Horizontal);
}

void ColumnTitleView::MouseDown(gfx::Point where) {
  const int32 buttons = Buttons(*this);
  if ((buttons & kSecondaryMouseButton) != 0) {
    if (fMaster->fColumnFlags.Has(BColumnFlag::PopUp)) {
      _OpenMenu(where);
    }
    return;
  }

  BColumn* edge = _EdgeAt(where.x);
  if (edge != nullptr) {
    const Clock::Time now = Clock::Default().Now();
    if (edge == fLastEdge && fLastEdgeTime.has_value() &&
        now - *fLastEdgeTime < kClickSpeed) {
      fLastEdge = nullptr;
      fLastEdgeTime.reset();
      fMaster->ResizeColumnToPreferred(fMaster->_IndexOfColumn(edge));
      return;
    }
    fLastEdge = edge;
    fLastEdgeTime = now;
    fResizing = edge;
    fResizeOffset = where.x - (fMaster->_ColumnLeft(edge) + edge->fWidth);
    SetMouseEventMask(BEventMask::Pointer);
    return;
  }

  fPressed = fMaster->ColumnAt(gfx::Point{where.x, 0});
  if (fPressed == nullptr) {
    return BView::MouseDown(where);
  }

  fPressedInside = true;
  fMoving = false;
  fDragStart = where.x;
  SetMouseEventMask(BEventMask::Pointer);
  Invalidate();
}

void ColumnTitleView::MouseUp(gfx::Point where) {
  if (fResizing != nullptr) {
    fResizing = nullptr;
    _UpdateCursor(where);
    return;
  }
  if (fPressed == nullptr) {
    return BView::MouseUp(where);
  }

  BColumn* column = fPressed;
  const bool moved = fMoving;
  const bool inside = fPressedInside;
  fPressed = nullptr;
  fPressedInside = false;
  fMoving = false;
  Invalidate();

  // dragged off the titles: hidden, unless it is the last one shown
  const gfx::Rect bounds = Bounds();
  const bool off = where.y < bounds.y0 - bounds.height() ||
                   where.y >= bounds.y1 + bounds.height();
  if (off && fMaster->fColumnFlags.Has(BColumnFlag::Remove) &&
      fMaster->_CountVisibleColumns() > 1) {
    fMaster->SetColumnVisible(column, false);
    return;
  }

  if (!moved && inside) {
    fMaster->_TitleClicked(column, fMaster->_Modifiers());
  }
}

void ColumnTitleView::MouseMoved(gfx::Point where, BMouseTransit transit,
                                 const BMessage* dragMessage) {
  if (fResizing != nullptr) {
    fResizing->SetWidth(where.x - fResizeOffset -
                        fMaster->_ColumnLeft(fResizing));
    return;
  }

  if (fPressed == nullptr) {
    _UpdateCursor(transit == BMouseTransit::Exited ? gfx::Point{-1e9f, 0}
                                                   : where);
    return BView::MouseMoved(where, transit, dragMessage);
  }

  if (!fMoving && fMaster->fColumnFlags.Has(BColumnFlag::Move) &&
      std::fabs(where.x - fDragStart) > kDragThreshold) {
    fMoving = true;
  }

  if (fMoving) {
    // past the middle of a neighbor: change places with it
    BColumn* target = fMaster->ColumnAt(gfx::Point{where.x, 0});
    if (target != nullptr && target != fPressed) {
      const float left = fMaster->_ColumnLeft(target);
      const float middle = left + target->fWidth / 2;
      const float pressedLeft = fMaster->_ColumnLeft(fPressed);
      if ((left > pressedLeft && where.x > middle) ||
          (left < pressedLeft && where.x < middle)) {
        fMaster->MoveColumn(fPressed, fMaster->_IndexOfColumn(target));
      }
    }
  }

  const gfx::Rect bounds = Bounds();
  const bool inside =
      where.y >= bounds.y0 && where.y < bounds.y1 &&
      (fMoving || fMaster->ColumnAt(gfx::Point{where.x, 0}) == fPressed);
  if (inside != fPressedInside) {
    fPressedInside = inside;
    Invalidate();
  }
}

void ColumnTitleView::MessageReceived(BMessage* message) {
  if (message->what != kToggleColumn) {
    return BView::MessageReceived(message);
  }

  BColumn* column = fMaster->ColumnAt(message->GetInt32("index", -1));
  if (column == nullptr ||
      (column->fVisible && fMaster->_CountVisibleColumns() <= 1)) {
    return;
  }
  fMaster->SetColumnVisible(column, !column->fVisible);
}

void ColumnTitleView::ForgetColumn(const BColumn* column) {
  if (fPressed == column) {
    fPressed = nullptr;
    fPressedInside = false;
    fMoving = false;
  }
  if (fResizing == column) {
    fResizing = nullptr;
  }
  if (fLastEdge == column) {
    fLastEdge = nullptr;
    fLastEdgeTime.reset();
  }
}

BColumn* ColumnTitleView::_EdgeAt(float x) const {
  if (!fMaster->fColumnFlags.Has(BColumnFlag::Resize)) {
    return nullptr;
  }

  float left = fMaster->fLatchWidth;
  for (const std::unique_ptr<BColumn>& column : fMaster->fColumns) {
    if (!column->fVisible) {
      continue;
    }
    left += column->fWidth;
    if (std::fabs(x - left) <= kEdgeSlop) {
      return column.get();
    }
  }
  return nullptr;
}

void ColumnTitleView::_OpenMenu(gfx::Point where) {
  auto menu = std::make_unique<BPopUpMenu>("columns", false, false);
  const bool lastShown = fMaster->_CountVisibleColumns() <= 1;
  for (int32 i = 0; i < fMaster->CountColumns(); i++) {
    const BColumn* column = fMaster->ColumnAt(i);
    std::string name;
    column->GetColumnName(&name);
    if (name.empty()) {
      continue;
    }

    auto message = std::make_unique<BMessage>(kToggleColumn);
    (void)message->AddInt32("index", i);
    auto item = std::make_unique<BMenuItem>(name, std::move(message));
    item->SetMarked(column->fVisible);
    item->SetEnabled(!column->fVisible || !lastShown);
    (void)item->SetTarget(this);
    (void)menu->AddItem(std::move(item));
  }
  if (menu->CountItems() == 0) {
    return;
  }

  (void)BPopUpMenu::Go(std::move(menu), ConvertToScreen(where),
                       {.autoInvoke = true});
}

void ColumnTitleView::_UpdateCursor(gfx::Point where) {
  const bool edge = _EdgeAt(where.x) != nullptr;
  if (edge == fResizeCursor) {
    return;
  }

  fResizeCursor = edge;
  if (edge) {
    SetViewCursor(BCursor(BCursorID::ResizeEastWest));
  } else {
    ClearViewCursor();
  }
}

// #pragma mark - ColumnRowView

ColumnRowView::ColumnRowView(BColumnListView* master)
    : BView({0, 0, 1, 1}, "rows", kFollowLeftTop,
            BViewFlag::WillDraw | BViewFlag::FrameEvents),
      fMaster(master) {
  SetViewColor(std::nullopt);
}

void ColumnRowView::Draw(look::DrawContext& context) {
  const gfx::Rect bounds = Bounds();
  gfx::Canvas& canvas = context.canvas;
  const look::Palette& palette = context.palette;
  FillLine(canvas, bounds,
           fMaster->_Color(BColumnListViewColor::Background, palette));

  const std::vector<BColumnListView::VisibleRow>& rows =
      fMaster->_VisibleRows();
  if (rows.empty()) {
    return;
  }

  const bool highlighted = _Highlighted();
  const gfx::Color divider =
      fMaster->_Color(BColumnListViewColor::RowDivider, palette);
  const gfx::Color text = fMaster->_Color(BColumnListViewColor::Text, palette);
  const gfx::Color selectedText =
      fMaster->_Color(BColumnListViewColor::SelectionText, palette);
  const gfx::Color focus = palette.get(look::ColorRole::keyboard_navigation);
  const look::ControlLook& look = Look();
  const bool rowsByLook = look.list_rows_by_look();
  const bool dividers = look.column_row_dividers();

  // the first row reaching into the bounds
  auto first =
      std::upper_bound(rows.begin(), rows.end(), bounds.y0,
                       [](float value, const BColumnListView::VisibleRow& row) {
                         return value < row.top;
                       });
  if (first != rows.begin()) {
    first = std::prev(first);
  }

  for (auto shown = first; shown != rows.end() && shown->top < bounds.y1;
       ++shown) {
    BRow* row = shown->row;
    const gfx::Rect rowRect = {bounds.x0, shown->top, bounds.x1,
                               shown->top + shown->height};
    if (rowRect.y1 <= bounds.y0 || rowRect.is_empty()) {
      continue;
    }

    // NewGUI (18.17): the look may draw the selected row
    look::ControlStateFlags rowFlags;
    if (row->fIsSelected) {
      rowFlags |= look::ControlState::activated;
    }
    if (highlighted) {
      rowFlags |= look::ControlState::focused;
    }
    // and whether the next row continues the selection
    if (const auto next = std::next(shown);
        row->fIsSelected && next != rows.end() && next->row->fIsSelected) {
      rowFlags |= look::ControlState::selected_below;
    }
    // NewGUI: the hook draws the background, by default the look's row or
    // the selection; clipped, so that an override stays in its row
    canvas.save();
    canvas.clip_rect(rowRect);
    fMaster->DrawRowBackground(this, context, rowRect, row,
                               static_cast<int32>(shown - rows.begin()),
                               rowFlags);
    canvas.restore();
    // NewGUI: unless the look leaves them out (18.17)
    if (dividers) {
      FillLine(canvas, {rowRect.x0, rowRect.y1 - 1, rowRect.x1, rowRect.y1},
               divider);
    }

    if (row->HasLatch() && fMaster->fLatchWidth > 0) {
      BLatchType type =
          row->fIsExpanded ? BLatchType::Open : BLatchType::Closed;
      if (row == fLatchRow && fLatchPressed) {
        type = BLatchType::Pressed;
      }
      fMaster->DrawLatch(this, context, fMaster->_LatchRect(*shown), type, row);
    }

    for (const std::unique_ptr<BColumn>& column : fMaster->fColumns) {
      if (!column->fVisible) {
        continue;
      }
      const gfx::Rect fieldRect = fMaster->_FieldRect(*shown, column.get());
      if (fieldRect.is_empty() || fieldRect.x1 <= bounds.x0 ||
          fieldRect.x0 >= bounds.x1) {
        continue;
      }
      BField* field = row->GetField(column->fFieldID);
      if (field == nullptr || !column->AcceptsField(field)) {
        continue;
      }

      canvas.save();
      canvas.clip_rect(fieldRect);
      column->DrawField(field, this, context, fieldRect,
                        rowsByLook
                            ? look.list_item_text_color(palette, rowFlags,
                                                        look::ListKind::columns)
                        : row->fIsSelected ? selectedText
                                           : text);
      canvas.restore();
    }

    if (row == fMaster->fFocusRow && highlighted) {
      FillLine(canvas, {rowRect.x0, rowRect.y0, rowRect.x1, rowRect.y0 + 1},
               focus);
      FillLine(canvas, {rowRect.x0, rowRect.y1 - 1, rowRect.x1, rowRect.y1},
               focus);
      FillLine(canvas, {rowRect.x0, rowRect.y0, rowRect.x0 + 1, rowRect.y1},
               focus);
      FillLine(canvas, {rowRect.x1 - 1, rowRect.y0, rowRect.x1, rowRect.y1},
               focus);
    }
  }
}

void ColumnRowView::MouseDown(gfx::Point where) {
  const BModifierFlags modifiers = fMaster->_Modifiers();
  if (!fMaster->IsFocus()) {
    fMaster->MakeFocus(true);
  }

  const BColumnListView::VisibleRow* shown = fMaster->_VisibleRowAt(where.y);
  if (shown != nullptr && shown->row->HasLatch() && fMaster->fLatchWidth > 0 &&
      fMaster->_LatchRect(*shown).contains(where)) {
    fLatchRow = shown->row;
    fLatchPressed = true;
    SetMouseEventMask(BEventMask::Pointer);
    Invalidate();
    return;
  }

  if (shown == nullptr) {
    if (!modifiers.Has(BModifier::Shift) &&
        !modifiers.Has(BModifier::Command)) {
      fMaster->DeselectAll();
    }
    return BView::MouseDown(where);
  }

  BRow* row = shown->row;
  BColumn* column = fMaster->ColumnAt(where);
  if (column != nullptr && column->fWantsEvents) {
    fEventColumn = column;
    fEventRow = row;
    column->MouseDown(fMaster, row, row->GetField(column->fFieldID),
                      fMaster->_FieldRect(*shown, column), where,
                      Buttons(*this));
    // the hook may have removed the row (or the column): ForgetRow()
    // and ForgetColumn() clear fEventRow, the click ends here
    if (fEventRow != row) {
      return;
    }
    SetMouseEventMask(BEventMask::Pointer);
  }

  const Clock::Time now = Clock::Default().Now();
  const bool doubleClick =
      fLastClickTime.has_value() && now - *fLastClickTime < kClickSpeed &&
      fLastClickRow == row &&
      std::fabs(where.x - fLastClickPoint.x) < kDoubleClickThreshold &&
      std::fabs(where.y - fLastClickPoint.y) < kDoubleClickThreshold;
  if (doubleClick) {
    fLastClickTime.reset();
    fLastClickRow = nullptr;
    fMaster->ItemInvoked();
    return;
  }

  fLastClickTime = now;
  fLastClickRow = row;
  fLastClickPoint = where;

  // The row may be dragged; a row selected with others stays so until
  // the button goes up, so that they can be dragged together
  fPressedRow = row;
  fPressPoint = where;
  fDragTried = false;
  fDragging = false;
  fSelectOnRelease =
      row->fIsSelected &&
      fMaster->fSelectionMode == BListViewType::MultipleSelection &&
      !modifiers.Has(BModifier::Shift) && !modifiers.Has(BModifier::Command) &&
      (fMaster->CurrentSelection() != row ||
       fMaster->CurrentSelection(row) != nullptr);
  SetMouseEventMask(BEventMask::Pointer);
  if (fSelectOnRelease) {
    fMaster->fFocusRow = row;
    fMaster->fAnchorRow = row;
    Invalidate();
    return;
  }
  fMaster->_ClickRow(row, modifiers);
}

void ColumnRowView::MouseUp(gfx::Point where) {
  if (fLatchRow != nullptr) {
    BRow* row = fLatchRow;
    const bool inside = fLatchPressed;
    fLatchRow = nullptr;
    fLatchPressed = false;
    Invalidate();
    if (inside) {
      fMaster->ExpandOrCollapse(row, !row->fIsExpanded);
    }
    return;
  }

  BRow* pressed = fPressedRow;
  const bool selectOnRelease = fSelectOnRelease && !fDragging;
  fPressedRow = nullptr;
  fDragTried = false;
  fDragging = false;
  fSelectOnRelease = false;

  if (fEventColumn != nullptr) {
    BColumn* column = fEventColumn;
    BRow* row = fEventRow;
    fEventColumn = nullptr;
    fEventRow = nullptr;
    column->MouseUp(fMaster, row, row->GetField(column->fFieldID));
    return;
  }

  if (selectOnRelease && pressed != nullptr) {
    fMaster->_ClickRow(pressed, {});
  }

  BView::MouseUp(where);
}

void ColumnRowView::MouseMoved(gfx::Point where, BMouseTransit transit,
                               const BMessage* dragMessage) {
  if (fLatchRow != nullptr) {
    const int32 index = fMaster->_VisibleIndexOf(fLatchRow);
    const bool inside =
        index >= 0 &&
        fMaster
            ->_LatchRect(
                fMaster->_VisibleRows()[static_cast<std::size_t>(index)])
            .contains(where);
    if (inside != fLatchPressed) {
      fLatchPressed = inside;
      Invalidate();
    }
    return;
  }

  if (fEventColumn != nullptr) {
    fEventColumn->MouseMoved(fMaster, fEventRow,
                             fEventRow->GetField(fEventColumn->fFieldID),
                             fMaster->GetFieldRect(fEventRow, fEventColumn),
                             where, Buttons(*this), transit);
    return;
  }

  // a pressed row moved far enough: the list may drag it (Haiku's
  // DRAGGING_ROWS); once only per press
  if (fPressedRow != nullptr && !fDragTried && Buttons(*this) != 0 &&
      (std::fabs(where.x - fPressPoint.x) > kRowDragSensitivity ||
       std::fabs(where.y - fPressPoint.y) > kRowDragSensitivity)) {
    fDragTried = true;
    fDragging = fMaster->InitiateDrag(fPressPoint, fPressedRow->fIsSelected);
    return;
  }

  if (fMaster->fMouseTracking) {
    const BColumnListView::VisibleRow* shown = fMaster->_VisibleRowAt(where.y);
    BColumn* column = fMaster->ColumnAt(where);
    if (shown != nullptr && column != nullptr && column->fWantsEvents) {
      column->MouseMoved(
          fMaster, shown->row, shown->row->GetField(column->fFieldID),
          fMaster->_FieldRect(*shown, column), where, Buttons(*this), transit);
    }
  }

  BView::MouseMoved(where, transit, dragMessage);
}

void ColumnRowView::FrameResized(float newWidth, float newHeight) {
  BView::FrameResized(newWidth, newHeight);
  fMaster->_FixScrollBars();
}

void ColumnRowView::MessageReceived(BMessage* message) {
  // As Haiku's OutlineView: what is dropped on the rows goes to the list
  if (message->WasDropped()) {
    fMaster->MessageDropped(message, ConvertFromScreen(message->DropPoint()));
    return;
  }
  BView::MessageReceived(message);
}

void ColumnRowView::ForgetRow(const BRow* row) {
  if (row == nullptr || fLatchRow == row) {
    fLatchRow = nullptr;
    fLatchPressed = false;
  }
  if (row == nullptr || fEventRow == row) {
    fEventRow = nullptr;
    fEventColumn = nullptr;
  }
  if (row == nullptr || fLastClickRow == row) {
    fLastClickRow = nullptr;
    fLastClickTime.reset();
  }
  if (row == nullptr || fPressedRow == row) {
    fPressedRow = nullptr;
    fDragTried = false;
    fDragging = false;
    fSelectOnRelease = false;
  }
}

void ColumnRowView::ForgetColumn(const BColumn* column) {
  if (fEventColumn == column) {
    fEventColumn = nullptr;
    fEventRow = nullptr;
  }
}

bool ColumnRowView::_Highlighted() const {
  return fMaster->IsFocus() && Window() != nullptr && Window()->IsActive();
}

// #pragma mark - ColumnScrollBar

ColumnScrollBar::ColumnScrollBar(BView* target, BView* titles)
    : BScrollBar(gfx::Rect{0, 0, 14, 14}, "horizontal", target, 0.0f, 0.0f,
                 BOrientation::Horizontal),
      fTitles(titles) {}

void ColumnScrollBar::ValueChanged(float newValue) {
  BScrollBar::ValueChanged(newValue);
  fTitles->ScrollTo({Value(), 0});
}

}  // namespace ngui
