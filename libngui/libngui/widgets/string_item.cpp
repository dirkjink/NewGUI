/*
 * Copyright 2001-2009 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StringItem.cpp (commit b1d497bb69),
 * without archiving. NewGUI: the text is shaped by the DrawContext's text
 * system in the plain role and drawn in the color the list gives.
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Rene Gollent
 */

#include <libngui/widgets/string_item.hpp>

#include <algorithm>
#include <cmath>

#include <libngui/gfx/canvas.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/outline_list_view.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

BStringItem::BStringItem(std::string_view text, uint32 level, bool expanded)
    : BListItem(level, expanded) {
  SetText(text);
}

BStringItem::~BStringItem() {}

void BStringItem::DrawItem(BView* owner, look::DrawContext& context,
                           gfx::Rect frame, const gfx::Color& textColor,
                           bool complete) {
  if (fText.empty()) {
    return;
  }

  // NewGUI (18.17): a look that draws the list's rows has drawn the
  // selection already
  const bool selectionByLook =
      IsSelected() && owner->Look().list_rows_by_look();
  if ((IsSelected() || complete) && !selectionByLook) {
    gfx::Color color;
    if (IsSelected()) {
      color = context.palette.get(look::ColorRole::list_selected_background);
    } else {
      color = owner->ViewColor().value_or(
          context.palette.get(look::ColorRole::list_background));
    }

    context.canvas.fill_rect(frame, gfx::Paint{.color = color});
  }

  const text::ShapedText shaped =
      detail::ViewText::Shape(context.font, context.text, fText);
  shaped.draw(
      context.canvas,
      {frame.x0 + _TextInset(owner, context.text), frame.y0 + fBaselineOffset},
      gfx::Paint{.color = textColor});
}

void BStringItem::SetText(std::string_view text) { fText = text; }

const std::string& BStringItem::Text() const { return fText; }

void BStringItem::Update(BView* owner, const text::TextSystem& text,
                         const text::Font* font) {
  const look::ControlLook& look = owner->Look();
  if (!fText.empty()) {
    SetWidth(detail::ViewText::Width(font, text, fText) +
             _TextInset(owner, text));
  }

  const text::FontHeight fheight = detail::ViewText::Height(font, text);

  // NewGUI (18.17): the look may make the row higher; the text stays in
  // the middle
  const float height = std::ceil(fheight.ascent) + std::ceil(fheight.descent) +
                       std::ceil(fheight.leading) + 4;
  const float rowHeight = look.list_row_height(height);
  fBaselineOffset = 2 + std::ceil(fheight.ascent + fheight.leading / 2) +
                    std::floor(std::max(rowHeight - height, 0.0f) / 2);

  SetHeight(rowHeight);
}

float BStringItem::_TextInset(const BView* owner,
                              const text::TextSystem& text) {
  // NewGUI (18.17): by the kind of list
  const auto* list = dynamic_cast<const BListView*>(owner);
  const look::ListKind kind =
      list != nullptr ? list->LookKind() : look::ListKind::list;
  return owner->Look().list_row_text_inset(text, kind);
}

float BStringItem::BaselineOffset() const { return fBaselineOffset; }

}  // namespace ngui
