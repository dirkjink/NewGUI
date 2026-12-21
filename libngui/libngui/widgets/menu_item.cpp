/*
 * Copyright 2001-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuItem.cpp and SeparatorItem.cpp
 * (commit b1d497bb69), without archiving and BeOS compatibility. NewGUI:
 * - bounds_ is Haiku's inclusive rectangle; frame() gives it half-open.
 * - Drawing goes to the DrawContext; the colors Haiku set as the menu's low
 *   and high color are low_color() and high_color().
 * - The trigger index is a byte offset into the UTF-8 label (Haiku: a
 *   character index from set_trigger(), a byte offset from the menu's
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

#include <libngui/clock.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

using compat::from_rect;
using compat::Point;
using compat::Rect;

namespace {

constexpr float mark_tint = 0.75F;

// map control key shortcuts to drawable Unicode characters
// cf. http://unicode.org/charts/PDF/U2190.pdf
constexpr std::array<const char*, 33> utf8_control_map = {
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

constexpr const char* delete_shortcut_utf8 =
    "\xe2\x8c\xa6"; /* B_DELETE U+2326 */

constexpr std::uint32_t space_key = 0x20;
constexpr std::uint32_t delete_key = 0x7f;

Rect inclusive(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1, rect.y1};
}

// UTF-8 of the code point \a c.
std::string to_utf8(std::uint32_t c) {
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
std::size_t utf8_length(unsigned char lead) {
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

MenuItem::MenuItem(std::string_view label, std::unique_ptr<Message> message,
                   std::uint32_t shortcut, ModifierFlags modifiers)
    : label_(label), shortcut_(shortcut) {
  set_message(std::move(message));

  modifiers_ = (shortcut_ != 0 ? modifiers : ModifierFlags());
}

MenuItem::MenuItem(std::unique_ptr<Menu> menu,
                   std::unique_ptr<Message> message) {
  set_message(std::move(message));
  init_menu_data(std::move(menu));
}

std::uint64_t MenuItem::next_serial() {
  static std::atomic<std::uint64_t> next = 1;
  return next.fetch_add(1, std::memory_order_relaxed);
}

MenuItem::~MenuItem() {
  // NewGUI: the menu owns its items, so an item is destroyed after it was
  // taken out (Haiku removed it here). A submenu that is shown is in its
  // popup; hiding it gives it back.
  if (submenu_ != nullptr && owned_submenu_ == nullptr) {
    submenu_->hide_menu();
  }
  // NewGUI: an item destroyed while installed takes its shortcut along.
  if (shortcut_ != 0 && window_ != nullptr) {
    (void)window_->remove_shortcut(shortcut_, modifiers_);
  }
}

void MenuItem::set_label(std::string_view string) {
  label_ = string;

  if (super_ != nullptr) {
    super_->invalidate_layout();
    super_->invalidate();
  }
}

void MenuItem::set_enabled(bool enable) {
  if (enabled_ == enable) {
    return;
  }

  enabled_ = enable;

  if (submenu_ != nullptr) {
    submenu_->set_enabled(enable);
  }

  if (super_ != nullptr) {
    super_->invalidate();
  }
}

void MenuItem::set_marked(bool mark) {
  mark_ = mark;

  if (mark && super_ != nullptr) {
    super_->item_marked(this);
  }

  if (super_ != nullptr) {
    super_->invalidate();
  }
}

void MenuItem::set_trigger(char trigger) {
  user_trigger_ = trigger;

  // try uppercase letters first
  std::size_t pos = label_.find(
      static_cast<char>(std::toupper(static_cast<unsigned char>(trigger))));
  trigger =
      static_cast<char>(std::tolower(static_cast<unsigned char>(trigger)));

  if (pos == std::string::npos) {
    // take lowercase, too
    pos = label_.find(trigger);
  }

  if (pos != std::string::npos && trigger != 0) {
    // NewGUI: a byte offset
    trigger_index_ = static_cast<std::int32_t>(pos);
    trigger_ = static_cast<unsigned char>(trigger);
  } else {
    trigger_ = 0;
    trigger_index_ = -1;
  }

  if (super_ != nullptr) {
    super_->invalidate_layout();
  }
}

void MenuItem::set_shortcut(std::uint32_t shortcut, ModifierFlags modifiers) {
  if (shortcut_ != 0 && window_ != nullptr) {
    (void)window_->remove_shortcut(shortcut_, modifiers_);
  }

  if (shortcut != 0 && window_ != nullptr) {
    ngui::details::WidgetWindowAccess::add_item_shortcut(*window_, &shortcut,
                                                         &modifiers, this);
  }

  shortcut_ = shortcut;
  modifiers_ = (shortcut_ != 0 ? modifiers : ModifierFlags());

  if (super_ != nullptr) {
    super_->invalidate_layout();
    super_->invalidate();
  }
}

const std::string& MenuItem::label() const { return label_; }

bool MenuItem::is_enabled() const {
  if (submenu_ != nullptr) {
    return submenu_->is_enabled();
  }

  if (!enabled_) {
    return false;
  }

  return super_ != nullptr ? super_->is_enabled() : true;
}

bool MenuItem::is_marked() const { return mark_; }

char MenuItem::trigger() const { return user_trigger_; }

std::uint32_t MenuItem::shortcut(ModifierFlags* modifiers) const {
  if (modifiers != nullptr) {
    *modifiers = modifiers_;
  }

  return shortcut_;
}

Menu* MenuItem::submenu() const { return submenu_; }

Menu* MenuItem::menu() const { return super_; }

gfx::Rect MenuItem::frame() const { return from_rect(inclusive(bounds_)); }

void MenuItem::get_content_size(float* width, float* height) {
  // the menu's font metrics, which the sizes below use
  super_->cache_font_info();

  // in the menu's font (View::set_font())
  cached_width_ = ngui::details::ViewText::width(
      super_->own_font(), text::TextSystem::get_default(), label_);

  if (width != nullptr) {
    *width = std::ceil(cached_width_);
  }
  if (height != nullptr) {
    *height = super_->font_height_;
  }
}

std::string MenuItem::truncate_label(float max_width) {
  std::string shown = ngui::details::ViewText::truncate(
      super_->own_font(), text::TextSystem::get_default(), label_, max_width,
      text::TruncationMode::middle);
  text::TextSystem::report_truncation(label_, shown);
  return shown;
}

void MenuItem::draw_content(look::DrawContext& context) {
  super_->cache_font_info();

  const gfx::Point location = content_location();
  Point line_start(location.x, location.y + super_->ascent_);

  float label_width = 0.0F;
  float label_height = 0.0F;
  get_content_size(&label_width, &label_height);

  const gfx::Insets& padding = super_->pad_;
  const float max_content_width = super_->max_content_width();
  // NewGUI: Haiku's Frame().width() is the pixel count - 1
  const float frame_width =
      max_content_width > 0
          ? max_content_width
          : super_->frame().width() - 1 - padding.left - padding.right;

  const gfx::Color high = high_color(context);
  const text::TextSystem& text = context.text;
  const std::string label = std::round(frame_width) >= std::round(label_width)
                                ? label_
                                : truncate_label(frame_width);
  const text::ShapedText shaped =
      ngui::details::ViewText::shape(context.font, text, label);
  shaped.draw(context.canvas, {line_start.x, line_start.y},
              gfx::Paint{.color = high});

  if (super_->are_triggers_enabled() && trigger_index_ != -1 &&
      static_cast<std::size_t>(trigger_index_) < label_.size()) {
    // NewGUI: the widths of the label up to and of the trigger
    const auto index = static_cast<std::size_t>(trigger_index_);
    line_start.x += ngui::details::ViewText::width(
        context.font, text, std::string_view(label_).substr(0, index));
    line_start.x--;
    line_start.y++;

    Point line_end(line_start);
    line_end.x += ngui::details::ViewText::width(
        context.font, text,
        std::string_view(label_).substr(
            index, utf8_length(static_cast<unsigned char>(label_[index]))));

    compat::CompatView view(context);
    view.set_high_color(compat::to_rgb_color(high));
    view.stroke_line(line_start, line_end);
  }
}

void MenuItem::draw(look::DrawContext& context) {
  if (is_activated()) {
    // fill in the background
    gfx::Rect frame(this->frame());
    super_->look().draw_menu_item_background(context, frame, low_color(context),
                                             look::ControlState::activated);
  }

  // draw content
  draw_content(context);

  // draw extra symbols
  const MenuLayout layout = super_->layout();
  if (layout != MenuLayout::in_row) {
    if (is_marked()) {
      draw_mark_symbol(context);
    }
  }

  if (layout == MenuLayout::in_column) {
    if (shortcut_ != 0) {
      draw_shortcut_symbol(context, super_->has_submenus_);
    }
    if (submenu() != nullptr) {
      draw_submenu_symbol(context);
    }
  }
}

void MenuItem::highlight(bool /* highlight*/) { super_->invalidate(); }

bool MenuItem::is_selected() const { return selected_; }

gfx::Point MenuItem::content_location() const {
  const gfx::Insets& padding = super_->pad_;

  return {bounds_.x0 + padding.left, bounds_.y0 + padding.top};
}

gfx::Color MenuItem::low_color(const look::DrawContext& context) const {
  return is_activated()
             ? context.palette.get(look::ColorRole::menu_selected_background)
             : context.palette.get(look::ColorRole::menu_background);
}

gfx::Color MenuItem::high_color(const look::DrawContext& context) const {
  const bool is_enabled = this->is_enabled();
  const bool is_selected = this->is_selected();

  if (is_enabled && is_selected) {
    return context.palette.get(look::ColorRole::menu_selected_item_text);
  }
  if (is_enabled) {
    return context.palette.get(look::ColorRole::menu_item_text);
  }

  // Haiku: a tint of the menu's low color, which is low_color() here
  const compat::RgbColor bg_color = compat::to_rgb_color(low_color(context));
  if (bg_color.red + bg_color.green + bg_color.blue > 128 * 3) {
    return compat::to_color(
        compat::tint_color(bg_color, look::disabled_label_tint));
  }
  return compat::to_color(compat::tint_color(bg_color, look::lighten2_tint));
}

std::expected<void, Error> MenuItem::invoke(const Message* message) {
  if (!is_enabled()) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }

  if (super_ != nullptr && super_->is_radio_mode()) {
    set_marked(true);
  }

  // NewGUI: no watching (Haiku: InvokeKind(), SendNotices())
  if (message == nullptr) {
    message = this->message();
  }
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }

  Message clone = *message;
  (void)clone.add_int32("index",
                        super_ != nullptr ? super_->index_of(this) : -1);
  (void)clone.add_int64("when", Clock::get_default().now().count());
  (void)clone.add_pointer("source", this);

  return Invoker::invoke(&clone);
}

void MenuItem::install(Window* window) {
  if (submenu_ != nullptr) {
    submenu_->install(window);
  }

  window_ = window;

  std::uint32_t shortcut = shortcut_;
  ModifierFlags modifiers = modifiers_;

  if (shortcut != 0 && window_ != nullptr) {
    ngui::details::WidgetWindowAccess::add_item_shortcut(*window_, &shortcut,
                                                         &modifiers, this);
  }

  shortcut_ = shortcut;
  modifiers_ = (shortcut_ != 0 ? modifiers : ModifierFlags());

  if (!messenger().is_valid() && window_ != nullptr) {
    (void)set_target(window_);  // the window is attached: never fails
  }
}

void MenuItem::uninstall() {
  if (submenu_ != nullptr) {
    submenu_->uninstall();
  }

  if (window_ != nullptr && messenger() == Messenger(window_)) {
    set_target(Messenger());
  }

  if (shortcut_ != 0 && window_ != nullptr) {
    (void)window_->remove_shortcut(shortcut_, modifiers_);
  }

  window_ = nullptr;
}

void MenuItem::set_super(Menu* super) {
  if (submenu_ != nullptr) {
    submenu_->super_ = super;
  }

  super_ = super;
}

void MenuItem::select(bool selected) {
  if (selected_ == selected) {
    return;
  }

  // NewGUI: a disabled item with a submenu is not selected either (Haiku
  // selected it and opened its submenu, ADR-117); deselecting always
  // works, also for an item disabled while selected
  if (is_enabled() || !selected) {
    selected_ = selected;
    highlight(selected);
  }
}

void MenuItem::set_automatic_trigger(std::int32_t index,
                                     std::uint32_t trigger) {
  trigger_index_ = index;
  trigger_ = trigger;
}

void MenuItem::init_menu_data(std::unique_ptr<Menu> menu) {
  owned_submenu_ = std::move(menu);
  submenu_ = owned_submenu_.get();
  // NewGUI: without a submenu a plain item without a label
  if (submenu_ == nullptr) {
    return;
  }

  submenu_->superitem_ = this;

  MenuItem* item = submenu_->find_marked();

  if (submenu_->is_radio_mode() && submenu_->is_label_from_marked() &&
      item != nullptr) {
    MenuItem::set_label(item->label());
  } else {
    MenuItem::set_label(submenu_->name());
  }
}

bool MenuItem::is_activated() const {
  // NewGUI: not for a disabled item with a submenu (ADR-117)
  return is_selected() && is_enabled();
}

void MenuItem::draw_mark_symbol(look::DrawContext& context) {
  // NewGUI: the look draws it in the item's left margin (18.16; Haiku's
  // check mark by default)
  float left_margin = 0.0F;
  super_->get_item_margins(&left_margin, nullptr, nullptr, nullptr);
  // as frame(): bounds_ holds Haiku's inclusive coordinates
  const gfx::Rect margin{bounds_.x0, bounds_.y0, bounds_.x0 + left_margin,
                         bounds_.y1 + 1};
  const gfx::Color color = compat::to_color(
      compat::tint_color(compat::to_rgb_color(high_color(context)), mark_tint));
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }
  if (is_selected()) {
    flags |= look::ControlState::activated;
  }
  super_->look().draw_menu_item_mark(context, margin, color, flags);
}

void MenuItem::draw_shortcut_symbol(look::DrawContext& context, bool submenus) {
  const text::TextSystem& text = context.text;
  // the menu's font size (Haiku: the menu's GetFont())
  const float font_size = context.font != nullptr
                              ? context.font->size()
                              : text.font_size(text::FontRole::plain);
  const Rect bounds(inclusive(bounds_));

  const gfx::Point content = content_location();
  Point where(content.x, content.y);

  // Start from the right and walk our way back
  where.x = bounds.right - font_size;

  // Leave space for the submenu arrow if any item in the menu has a submenu
  if (submenus) {
    where.x -= bounds.height() / 2;
  }

  const float ascent = super_->ascent_;
  std::string symbol;
  if ((shortcut_ <= space_key && utf8_control_map.at(shortcut_) != nullptr) ||
      shortcut_ == delete_key) {
    // ASCII control character
    symbol = shortcut_ == delete_key ? delete_shortcut_utf8
                                     : utf8_control_map.at(shortcut_);
  } else if (shortcut_ >= space_key && shortcut_ < delete_key) {
    // ASCII printable character
    symbol = std::string(1, static_cast<char>(shortcut_));
  } else if (shortcut_ < space_key) {
    symbol = " ";
  } else {
    // convert Unicode code point to UTF-8 character string
    symbol = to_utf8(shortcut_);
  }

  const text::ShapedText shaped =
      ngui::details::ViewText::shape(context.font, text, symbol);
  shaped.draw(context.canvas, {where.x, where.y + ascent},
              gfx::Paint{.color = high_color(context)});

  where.y += (bounds.height() - 11) / 2 - 1;
  where.x -= 4;

  // The symbols are images and do not follow the text color (as in Haiku).
  // NewGUI: the symbols of the keys that are Command and Control (Alt and
  // Ctrl as in Haiku's default keymap, Application::set_command_key()).
  compat::CompatView view(context);
  const auto draw_symbol = [&](details::MenuSymbol key) {
    where.x -= details::menu_symbol_width(key) + 1;
    view.draw_bitmap(details::menu_symbol_image(key), where);
  };
  if (modifiers_.has(Modifier::command)) {
    draw_symbol(details::command_symbol());
  }

  if (modifiers_.has(Modifier::control)) {
    draw_symbol(details::control_symbol());
  }

  if (modifiers_.has(Modifier::option)) {
    draw_symbol(details::MenuSymbol::option);
  }

  if (modifiers_.has(Modifier::shift)) {
    draw_symbol(details::MenuSymbol::shift);
  }
}

void MenuItem::draw_submenu_symbol(look::DrawContext& context) {
  const Rect bounds(inclusive(bounds_));
  const float symbol_size = std::round(bounds.height() * 2 / 3);
  Rect rect(bounds);
  rect.left = rect.right - symbol_size;

  // 14px by default, scaled with font size up to right margin - padding
  Rect symbol_rect(0, 0, symbol_size, symbol_size);
  symbol_rect.offset_to(
      Point(rect.left, bounds.top + ((bounds.height() - symbol_size) / 2)));

  gfx::Rect frame = from_rect(symbol_rect);
  super_->look().draw_arrow_shape(context, frame, high_color(context),
                                  look::ArrowDirection::right, {}, mark_tint);
}

SeparatorItem::SeparatorItem() : MenuItem("", nullptr) {
  MenuItem::set_enabled(false);
}

void SeparatorItem::set_enabled(bool /* enable*/) {
  // Don't do anything - we don't want to get enabled ever
}

void SeparatorItem::get_content_size(float* width, float* height) {
  if (menu() != nullptr && menu()->layout() == MenuLayout::in_row) {
    if (width != nullptr) {
      *width = 2.0;
    }
    if (height != nullptr) {
      *height = 2.0;
    }
  } else {
    if (width != nullptr) {
      *width = 2.0;
    }
    if (height != nullptr) {
      // the menu's font size, as Haiku's
      text::Font font = text::Font::plain();
      if (menu() != nullptr) {
        font = menu()->font();
      }
      const float line_height = std::floor((font.size() * 0.8F) / 2) * 2;
      *height = std::max(4.0F, line_height);
    }
  }
}

void SeparatorItem::draw(look::DrawContext& context) {
  Menu* menu = this->menu();
  if (menu == nullptr) {
    return;
  }

  compat::CompatView view(context);
  const gfx::Rect frame = this->frame();
  const Rect rect(frame.x0, frame.y0, frame.x1 - 1, frame.y1 - 1);
  const compat::RgbColor low_color =
      compat::to_rgb_color(this->low_color(context));

  if (menu->layout() == MenuLayout::in_row) {
    const float start_left = rect.left + ((std::floor(rect.width())) / 2);
    view.set_high_color(compat::tint_color(low_color, look::darken1_tint));
    view.stroke_line(Point(start_left, rect.top + 1.0F),
                     Point(start_left, rect.bottom - 1.0F));
    view.set_high_color(compat::tint_color(low_color, look::lighten2_tint));
    view.stroke_line(Point(start_left + 1.0F, rect.top + 1.0F),
                     Point(start_left + 1.0F, rect.bottom - 1.0F));
  } else {
    const float start_top = rect.top + ((std::floor(rect.height())) / 2);
    view.set_high_color(compat::tint_color(low_color, look::darken1_tint));
    view.stroke_line(Point(rect.left + 1.0F, start_top),
                     Point(rect.right - 1.0F, start_top));
    view.set_high_color(compat::tint_color(low_color, look::lighten2_tint));
    view.stroke_line(Point(rect.left + 1.0F, start_top + 1.0F),
                     Point(rect.right - 1.0F, start_top + 1.0F));
  }
}

}  // namespace ngui::widgets
