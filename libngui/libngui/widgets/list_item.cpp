/*
 * Copyright 2001-2013 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ListItem.cpp (commit b1d497bb69),
 * without archiving (see list_item.h).
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Rene Gollent
 */

#include <libngui/widgets/list_item.hpp>

#include <atomic>

#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui {

BListItem::BListItem(uint32 level, bool expanded)
    : fLevel(level), fExpanded(expanded) {}

BListItem::~BListItem() {}

uint64 BListItem::_NextSerial() {
  static std::atomic<uint64> sNext = 1;
  return sNext.fetch_add(1, std::memory_order_relaxed);
}

float BListItem::Height() const { return fHeight; }

float BListItem::Width() const { return fWidth; }

bool BListItem::IsSelected() const { return fSelected; }

void BListItem::Select() { fSelected = true; }

void BListItem::Deselect() { fSelected = false; }

void BListItem::SetEnabled(bool on) { fEnabled = on; }

bool BListItem::IsEnabled() const { return fEnabled; }

void BListItem::SetHeight(float height) { fHeight = height; }

void BListItem::SetWidth(float width) { fWidth = width; }

void BListItem::Update(BView* owner, const text::TextSystem& text,
                       const text::Font* font) {
  const text::FontHeight fh = detail::ViewText::Height(font, text);
  SetWidth(owner->Bounds().width());
  // NewGUI (18.17): as high as the look makes the row
  SetHeight(owner->Look().list_row_height(
      std::ceil(fh.ascent + fh.descent + fh.leading)));
}

void BListItem::SetExpanded(bool expanded) { fExpanded = expanded; }

bool BListItem::IsExpanded() const { return fExpanded; }

uint32 BListItem::OutlineLevel() const { return fLevel; }

void BListItem::SetOutlineLevel(uint32 level) { fLevel = level; }

bool BListItem::HasSubitems() const { return fHasSubitems; }

bool BListItem::IsItemVisible() const { return fVisible; }

void BListItem::SetTop(float top) { fTop = top; }

void BListItem::SetItemVisible(bool visible) { fVisible = visible; }

}  // namespace ngui
