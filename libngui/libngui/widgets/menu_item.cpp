/*
 * Copyright 2001-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuItem.cpp and SeparatorItem.cpp
 * (commit b1d497bb69), without archiving and BeOS compatibility. NewGUI
 * (see MenuItem.h):
 * - fBounds is Haiku's inclusive rectangle; Frame() gives it half-open.
 * - Drawing goes to the DrawContext; the colors Haiku set as the menu's low
 *   and high color are LowColor() and HighColor().
 * - The trigger index is a byte offset into the UTF-8 label (Haiku: a
 *   character index from SetTrigger(), a byte offset from the menu's
 *   automatic triggers); the underline is measured by the text system.
 *
 * Authors (Haiku):
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Marc Flerackers, mflerackers@androme.be
 *      Bill Hayden, haydentech@users.sourceforge.net
 *      Olivier Milla
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/menu_item.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>

#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>

namespace ngui {

using compat::BPoint;
using compat::BRect;
using compat::FromBRect;

namespace {

constexpr float kMarkTint = 0.75f;

// map control key shortcuts to drawable Unicode characters
// cf. http://unicode.org/charts/PDF/U2190.pdf
constexpr std::array<const char*, 33> kUTF8ControlMap = {
    nullptr,        "\xe2\x86\xb8",                 /* B_HOME U+21B8 */
    nullptr,        nullptr,        nullptr,        /* B_END */
    nullptr,                                        /* B_INSERT */
    nullptr,        nullptr,        "\xe2\x8c\xab", /* B_BACKSPACE U+232B */
    "\xe2\x86\xb9",                                 /* B_TAB U+21B9 */
    "\xe2\x8f\x8e",                                 /* B_ENTER, U+23CE */
    nullptr,                                        /* B_PAGE_UP */
    nullptr,                                        /* B_PAGE_DOWN */
    nullptr,        nullptr,        nullptr,        nullptr, nullptr,
    nullptr,        nullptr,        nullptr,        nullptr, nullptr,
    nullptr,        nullptr,        nullptr,        nullptr, nullptr,
    "\xe2\x86\x90", /* B_LEFT_ARROW */
    "\xe2\x86\x92", /* B_RIGHT_ARROW */
    "\xe2\x86\x91", /* B_UP_ARROW */
    "\xe2\x86\x93", /* B_DOWN_ARROW */
    "\xe2\x90\xa3"  /* B_SPACE */
};

constexpr const char* kDeleteShortcutUTF8 =
    "\xe2\x8c\xa6"; /* B_DELETE U+2326 */

constexpr uint32 kSpace = 0x20;
constexpr uint32 kDelete = 0x7f;

BRect Inclusive(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1, rect.y1);
}

// UTF-8 of the code point \a c.
std::string ToUTF8(uint32 c) {
  std::string out;
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xc0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else if (c < 0x10000) {
    out += static_cast<char>(0xe0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else {
    out += static_cast<char>(0xf0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  }
  return out;
}

// The number of bytes of the UTF-8 character starting with \a lead.
std::size_t UTF8Length(unsigned char lead) {
  if (lead < 0x80) {
    return 1;
  }
  if ((lead & 0xe0) == 0xc0) {
    return 2;
  }
  if ((lead & 0xf0) == 0xe0) {
    return 3;
  }
  if ((lead & 0xf8) == 0xf0) {
    return 4;
  }
  return 1;
}

}  // namespace

BMenuItem::BMenuItem(std::string_view label, std::unique_ptr<BMessage> message,
                     uint32 shortcut, BModifierFlags modifiers)
    : fLabel(label) {
  SetMessage(std::move(message));

  fShortcut = shortcut;
  fModifiers = (fShortcut != 0 ? modifiers : BModifierFlags());
}

BMenuItem::BMenuItem(std::unique_ptr<BMenu> menu,
                     std::unique_ptr<BMessage> message) {
  SetMessage(std::move(message));
  _InitMenuData(std::move(menu));
}

uint64 BMenuItem::_NextSerial() {
  static std::atomic<uint64> sNext = 1;
  return sNext.fetch_add(1, std::memory_order_relaxed);
}

BMenuItem::~BMenuItem() {
  // NewGUI: the menu owns its items, so an item is destroyed after it was
  // taken out (Haiku removed it here). A submenu that is shown is in its
  // popup; hiding it gives it back.
  if (fSubmenu != nullptr && fOwnedSubmenu == nullptr) {
    fSubmenu->_Hide();
  }
  // NewGUI: an item destroyed while installed takes its shortcut along.
  if (fShortcut != 0 && fWindow != nullptr) {
    fWindow->RemoveShortcut(fShortcut, fModifiers);
  }
}

void BMenuItem::SetLabel(std::string_view string) {
  fLabel = string;

  if (fSuper != nullptr) {
    fSuper->InvalidateLayout();
    fSuper->Invalidate();
  }
}

void BMenuItem::SetEnabled(bool enable) {
  if (fEnabled == enable) {
    return;
  }

  fEnabled = enable;

  if (fSubmenu != nullptr) {
    fSubmenu->SetEnabled(enable);
  }

  if (fSuper != nullptr) {
    fSuper->Invalidate();
  }
}

void BMenuItem::SetMarked(bool mark) {
  fMark = mark;

  if (mark && fSuper != nullptr) {
    fSuper->_ItemMarked(this);
  }

  if (fSuper != nullptr) {
    fSuper->Invalidate();
  }
}

void BMenuItem::SetTrigger(char trigger) {
  fUserTrigger = trigger;

  // try uppercase letters first
  std::size_t pos = fLabel.find(
      static_cast<char>(std::toupper(static_cast<unsigned char>(trigger))));
  trigger =
      static_cast<char>(std::tolower(static_cast<unsigned char>(trigger)));

  if (pos == std::string::npos) {
    // take lowercase, too
    pos = fLabel.find(trigger);
  }

  if (pos != std::string::npos && trigger != 0) {
    // NewGUI: a byte offset
    fTriggerIndex = static_cast<int32>(pos);
    fTrigger = static_cast<unsigned char>(trigger);
  } else {
    fTrigger = 0;
    fTriggerIndex = -1;
  }

  if (fSuper != nullptr) {
    fSuper->InvalidateLayout();
  }
}

void BMenuItem::SetShortcut(uint32 shortcut, BModifierFlags modifiers) {
  if (fShortcut != 0 && fWindow != nullptr) {
    fWindow->RemoveShortcut(fShortcut, fModifiers);
  }

  if (shortcut != 0 && fWindow != nullptr) {
    fWindow->_AddShortcut(&shortcut, &modifiers, this);
  }

  fShortcut = shortcut;
  fModifiers = (fShortcut != 0 ? modifiers : BModifierFlags());

  if (fSuper != nullptr) {
    fSuper->InvalidateLayout();
    fSuper->Invalidate();
  }
}

const std::string& BMenuItem::Label() const { return fLabel; }

bool BMenuItem::IsEnabled() const {
  if (fSubmenu) {
    return fSubmenu->IsEnabled();
  }

  if (!fEnabled) {
    return false;
  }

  return fSuper != nullptr ? fSuper->IsEnabled() : true;
}

bool BMenuItem::IsMarked() const { return fMark; }

char BMenuItem::Trigger() const { return fUserTrigger; }

uint32 BMenuItem::Shortcut(BModifierFlags* modifiers) const {
  if (modifiers != nullptr) {
    *modifiers = fModifiers;
  }

  return fShortcut;
}

BMenu* BMenuItem::Submenu() const { return fSubmenu; }

BMenu* BMenuItem::Menu() const { return fSuper; }

gfx::Rect BMenuItem::Frame() const { return FromBRect(Inclusive(fBounds)); }

void BMenuItem::GetContentSize(float* _width, float* _height) {
  // TODO: Get rid of this. BMenu should handle this
  // automatically. Maybe it's not even needed, since our
  // Haiku's BFont::Height() caches the value locally
  fSuper->_CacheFontInfo();

  // in the menu's font (BView::SetFont())
  fCachedWidth = detail::ViewText::Width(
      fSuper->_OwnFont(), text::TextSystem::get_default(), fLabel);

  if (_width) {
    *_width = std::ceil(fCachedWidth);
  }
  if (_height) {
    *_height = fSuper->fFontHeight;
  }
}

std::string BMenuItem::TruncateLabel(float maxWidth) {
  std::string shown = detail::ViewText::Truncate(
      fSuper->_OwnFont(), text::TextSystem::get_default(), fLabel, maxWidth,
      text::TruncationMode::middle);
  text::TextSystem::report_truncation(fLabel, shown);
  return shown;
}

void BMenuItem::DrawContent(look::DrawContext& context) {
  fSuper->_CacheFontInfo();

  const gfx::Point location = ContentLocation();
  BPoint lineStart(location.x, location.y + fSuper->fAscent);

  float labelWidth;
  float labelHeight;
  GetContentSize(&labelWidth, &labelHeight);

  const gfx::Rect& padding = fSuper->fPad;
  float maxContentWidth = fSuper->MaxContentWidth();
  // NewGUI: Haiku's Frame().Width() is the pixel count - 1
  float frameWidth = maxContentWidth > 0 ? maxContentWidth
                                         : fSuper->Frame().width() - 1 -
                                               padding.x0 - padding.x1;

  const gfx::Color high = HighColor(context);
  const text::TextSystem& text = context.text;
  const std::string label = std::round(frameWidth) >= std::round(labelWidth)
                                ? fLabel
                                : TruncateLabel(frameWidth);
  const text::ShapedText shaped =
      detail::ViewText::Shape(context.font, text, label);
  shaped.draw(context.canvas, {lineStart.x, lineStart.y},
              gfx::Paint{.color = high});

  if (fSuper->AreTriggersEnabled() && fTriggerIndex != -1 &&
      static_cast<std::size_t>(fTriggerIndex) < fLabel.size()) {
    // NewGUI: the widths of the label up to and of the trigger
    const auto index = static_cast<std::size_t>(fTriggerIndex);
    lineStart.x += detail::ViewText::Width(
        context.font, text, std::string_view(fLabel).substr(0, index));
    lineStart.x--;
    lineStart.y++;

    BPoint lineEnd(lineStart);
    lineEnd.x += detail::ViewText::Width(
        context.font, text,
        std::string_view(fLabel).substr(
            index, UTF8Length(static_cast<unsigned char>(fLabel[index]))));

    compat::CompatView view(context);
    view.SetHighColor(compat::ToRgbColor(high));
    view.StrokeLine(lineStart, lineEnd);
  }
}

void BMenuItem::Draw(look::DrawContext& context) {
  if (_IsActivated()) {
    // fill in the background
    gfx::Rect frame(Frame());
    fSuper->Look().draw_menu_item_background(context, frame, LowColor(context),
                                             look::ControlState::activated);
  }

  // draw content
  DrawContent(context);

  // draw extra symbols
  const BMenuLayout layout = fSuper->Layout();
  if (layout != BMenuLayout::InRow) {
    if (IsMarked()) {
      _DrawMarkSymbol(context);
    }
  }

  if (layout == BMenuLayout::InColumn) {
    if (fShortcut != 0) {
      _DrawShortcutSymbol(context, fSuper->fHasSubmenus);
    }
    if (Submenu() != nullptr) {
      _DrawSubmenuSymbol(context);
    }
  }
}

void BMenuItem::Highlight(bool /* highlight*/) { fSuper->Invalidate(); }

bool BMenuItem::IsSelected() const { return fSelected; }

gfx::Point BMenuItem::ContentLocation() const {
  const gfx::Rect& padding = fSuper->fPad;

  return {fBounds.x0 + padding.x0, fBounds.y0 + padding.y0};
}

gfx::Color BMenuItem::LowColor(const look::DrawContext& context) const {
  return _IsActivated()
             ? context.palette.get(look::ColorRole::menu_selected_background)
             : context.palette.get(look::ColorRole::menu_background);
}

gfx::Color BMenuItem::HighColor(const look::DrawContext& context) const {
  bool isEnabled = IsEnabled();
  bool isSelected = IsSelected();

  if (isEnabled && isSelected) {
    return context.palette.get(look::ColorRole::menu_selected_item_text);
  }
  if (isEnabled) {
    return context.palette.get(look::ColorRole::menu_item_text);
  }

  // Haiku: a tint of the menu's low color, which is LowColor() here
  const compat::rgb_color bgColor = compat::ToRgbColor(LowColor(context));
  if (bgColor.red + bgColor.green + bgColor.blue > 128 * 3) {
    return compat::ToColor(
        compat::tint_color(bgColor, compat::B_DISABLED_LABEL_TINT));
  }
  return compat::ToColor(compat::tint_color(bgColor, compat::B_LIGHTEN_2_TINT));
}

std::expected<void, Error> BMenuItem::Invoke(const BMessage* message) {
  if (!IsEnabled()) {
    return Failure(ErrorCode::NotSupported, "the item is disabled");
  }

  if (fSuper != nullptr && fSuper->IsRadioMode()) {
    SetMarked(true);
  }

  // NewGUI: no watching (Haiku: InvokeKind(), SendNotices())
  if (message == nullptr) {
    message = Message();
  }
  if (message == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message to send");
  }

  BMessage clone = *message;
  (void)clone.AddInt32("index", fSuper != nullptr ? fSuper->IndexOf(this) : -1);
  (void)clone.AddInt64("when", Clock::Default().Now().count());
  (void)clone.AddPointer("source", this);

  return BInvoker::Invoke(&clone);
}

// #pragma mark - private

void BMenuItem::Install(BWindow* window) {
  if (fSubmenu != nullptr) {
    fSubmenu->_Install(window);
  }

  fWindow = window;

  uint32 shortcut = fShortcut;
  BModifierFlags modifiers = fModifiers;

  if (shortcut != 0 && fWindow != nullptr) {
    fWindow->_AddShortcut(&shortcut, &modifiers, this);
  }

  fShortcut = shortcut;
  fModifiers = (fShortcut != 0 ? modifiers : BModifierFlags());

  if (!Messenger().IsValid() && fWindow != nullptr) {
    SetTarget(fWindow);
  }
}

void BMenuItem::Uninstall() {
  if (fSubmenu != nullptr) {
    fSubmenu->_Uninstall();
  }

  if (fWindow != nullptr && Messenger() == BMessenger(fWindow)) {
    SetTarget(BMessenger());
  }

  if (fShortcut != 0 && fWindow != nullptr) {
    fWindow->RemoveShortcut(fShortcut, fModifiers);
  }

  fWindow = nullptr;
}

void BMenuItem::SetSuper(BMenu* super) {
  if (fSubmenu != nullptr) {
    fSubmenu->fSuper = super;
  }

  fSuper = super;
}

void BMenuItem::Select(bool selected) {
  if (fSelected == selected) {
    return;
  }

  // NewGUI: a disabled item with a submenu is not selected either (Haiku
  // selected it and opened its submenu, ADR-117); deselecting always
  // works, also for an item disabled while selected
  if (IsEnabled() || !selected) {
    fSelected = selected;
    Highlight(selected);
  }
}

void BMenuItem::SetAutomaticTrigger(int32 index, uint32 trigger) {
  fTriggerIndex = index;
  fTrigger = trigger;
}

void BMenuItem::_InitMenuData(std::unique_ptr<BMenu> menu) {
  fOwnedSubmenu = std::move(menu);
  fSubmenu = fOwnedSubmenu.get();

  fSubmenu->fSuperitem = this;

  BMenuItem* item = fSubmenu->FindMarked();

  if (fSubmenu->IsRadioMode() && fSubmenu->IsLabelFromMarked() &&
      item != nullptr) {
    SetLabel(item->Label());
  } else {
    SetLabel(fSubmenu->Name());
  }
}

bool BMenuItem::_IsActivated() const {
  // NewGUI: not for a disabled item with a submenu (ADR-117)
  return IsSelected() && IsEnabled();
}

void BMenuItem::_DrawMarkSymbol(look::DrawContext& context) {
  // NewGUI: the look draws it in the item's left margin (18.16; Haiku's
  // check mark by default)
  float leftMargin;
  fSuper->GetItemMargins(&leftMargin, nullptr, nullptr, nullptr);
  // as Frame(): fBounds holds Haiku's inclusive coordinates
  const gfx::Rect margin{fBounds.x0, fBounds.y0, fBounds.x0 + leftMargin,
                         fBounds.y1 + 1};
  const gfx::Color color = compat::ToColor(
      compat::tint_color(compat::ToRgbColor(HighColor(context)), kMarkTint));
  look::ControlStateFlags flags;
  if (!IsEnabled()) {
    flags |= look::ControlState::disabled;
  }
  if (IsSelected()) {
    flags |= look::ControlState::activated;
  }
  fSuper->Look().draw_menu_item_mark(context, margin, color, flags);
}

void BMenuItem::_DrawShortcutSymbol(look::DrawContext& context, bool submenus) {
  const text::TextSystem& text = context.text;
  // the menu's font size (Haiku: the menu's GetFont())
  const float fontSize = context.font != nullptr
                             ? context.font->size()
                             : text.font_size(text::FontRole::plain);
  const BRect bounds(Inclusive(fBounds));

  const gfx::Point content = ContentLocation();
  BPoint where(content.x, content.y);

  // Start from the right and walk our way back
  where.x = bounds.right - fontSize;

  // Leave space for the submenu arrow if any item in the menu has a submenu
  if (submenus) {
    where.x -= bounds.Height() / 2;
  }

  const float ascent = fSuper->fAscent;
  std::string symbol;
  if ((fShortcut <= kSpace && kUTF8ControlMap[fShortcut] != nullptr) ||
      fShortcut == kDelete) {
    // ASCII control character
    symbol =
        fShortcut == kDelete ? kDeleteShortcutUTF8 : kUTF8ControlMap[fShortcut];
  } else if (fShortcut >= kSpace && fShortcut < kDelete) {
    // ASCII printable character
    symbol = std::string(1, static_cast<char>(fShortcut));
  } else if (fShortcut < kSpace) {
    symbol = " ";
  } else {
    // convert Unicode code point to UTF-8 character string
    symbol = ToUTF8(fShortcut);
  }

  const text::ShapedText shaped =
      detail::ViewText::Shape(context.font, text, symbol);
  shaped.draw(context.canvas, {where.x, where.y + ascent},
              gfx::Paint{.color = HighColor(context)});

  where.y += (bounds.Height() - 11) / 2 - 1;
  where.x -= 4;

  // TODO: It would be nice to draw these taking into account the text (low)
  // color.
  // NewGUI: the symbols of the keys that are Command and Control (Alt and
  // Ctrl as in Haiku's default keymap, BApplication::SetCommandKey()).
  compat::CompatView view(context);
  const auto drawSymbol = [&](MenuSymbol key) {
    where.x -= MenuSymbolWidth(key) + 1;
    view.DrawBitmap(MenuSymbolImage(key), where);
  };
  if (fModifiers.Has(BModifier::Command)) {
    drawSymbol(CommandSymbol());
  }

  if (fModifiers.Has(BModifier::Control)) {
    drawSymbol(ControlSymbol());
  }

  if (fModifiers.Has(BModifier::Option)) {
    drawSymbol(MenuSymbol::Option);
  }

  if (fModifiers.Has(BModifier::Shift)) {
    drawSymbol(MenuSymbol::Shift);
  }
}

void BMenuItem::_DrawSubmenuSymbol(look::DrawContext& context) {
  const BRect bounds(Inclusive(fBounds));
  float symbolSize = std::round(bounds.Height() * 2 / 3);
  BRect rect(bounds);
  rect.left = rect.right - symbolSize;

  // 14px by default, scaled with font size up to right margin - padding
  BRect symbolRect(0, 0, symbolSize, symbolSize);
  symbolRect.OffsetTo(
      BPoint(rect.left, bounds.top + (bounds.Height() - symbolSize) / 2));

  gfx::Rect frame = FromBRect(symbolRect);
  fSuper->Look().draw_arrow_shape(context, frame, HighColor(context),
                                  look::ArrowDirection::right, {}, kMarkTint);
}

// #pragma mark - BSeparatorItem

BSeparatorItem::BSeparatorItem() : BMenuItem("", nullptr) {
  BMenuItem::SetEnabled(false);
}

BSeparatorItem::~BSeparatorItem() {}

void BSeparatorItem::SetEnabled(bool /* enable*/) {
  // Don't do anything - we don't want to get enabled ever
}

void BSeparatorItem::GetContentSize(float* _width, float* _height) {
  if (Menu() != nullptr && Menu()->Layout() == BMenuLayout::InRow) {
    if (_width != nullptr) {
      *_width = 2.0;
    }
    if (_height != nullptr) {
      *_height = 2.0;
    }
  } else {
    if (_width != nullptr) {
      *_width = 2.0;
    }
    if (_height != nullptr) {
      // the menu's font size, as Haiku's
      text::Font font = text::Font::plain();
      if (Menu() != nullptr) {
        Menu()->GetFont(&font);
      }
      const float height = std::floor((font.size() * 0.8f) / 2) * 2;
      *_height = std::max(4.0f, height);
    }
  }
}

void BSeparatorItem::Draw(look::DrawContext& context) {
  BMenu* menu = Menu();
  if (menu == nullptr) {
    return;
  }

  compat::CompatView view(context);
  const gfx::Rect frame = Frame();
  BRect rect(frame.x0, frame.y0, frame.x1 - 1, frame.y1 - 1);
  const compat::rgb_color lowColor = compat::ToRgbColor(LowColor(context));

  if (menu->Layout() == BMenuLayout::InRow) {
    const float startLeft = rect.left + (std::floor(rect.Width())) / 2;
    view.SetHighColor(compat::tint_color(lowColor, compat::B_DARKEN_1_TINT));
    view.StrokeLine(BPoint(startLeft, rect.top + 1.0f),
                    BPoint(startLeft, rect.bottom - 1.0f));
    view.SetHighColor(compat::tint_color(lowColor, compat::B_LIGHTEN_2_TINT));
    view.StrokeLine(BPoint(startLeft + 1.0f, rect.top + 1.0f),
                    BPoint(startLeft + 1.0f, rect.bottom - 1.0f));
  } else {
    const float startTop = rect.top + (std::floor(rect.Height())) / 2;
    view.SetHighColor(compat::tint_color(lowColor, compat::B_DARKEN_1_TINT));
    view.StrokeLine(BPoint(rect.left + 1.0f, startTop),
                    BPoint(rect.right - 1.0f, startTop));
    view.SetHighColor(compat::tint_color(lowColor, compat::B_LIGHTEN_2_TINT));
    view.StrokeLine(BPoint(rect.left + 1.0f, startTop + 1.0f),
                    BPoint(rect.right - 1.0f, startTop + 1.0f));
  }
}

}  // namespace ngui
