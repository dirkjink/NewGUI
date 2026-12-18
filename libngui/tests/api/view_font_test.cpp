/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A view's font (Haiku's BView::SetFont(), GetFont(), SetFontSize(),
// GetFontHeight(), StringWidth()) and the controls that measure and draw in
// it.

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// The sizes of the glyph runs \a view records, as the dump writes them
// ("size=12 ").
std::string glyph_sizes(View& view, const text::TextSystem& text) {
  const gfx::extension::Caps caps;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::get_default(),
                                    .text = text,
                                    .scale = 1};
  view.invalidate();
  const std::string dump = gfx::dump_text(*view.record_tree(environment));
  std::string sizes;
  for (std::size_t at = dump.find(" size="); at != std::string::npos;
       at = dump.find(" size=", at + 1)) {
    sizes += dump.substr(at + 6, dump.find(' ', at + 6) - at - 6) + " ";
  }
  return sizes;
}

TEST(ViewFontTest, AViewHasThePlainFontUntilItSetsOne) {
  // What is tested: A new view's get_font(), string_width() and
  // get_font_height(); then set_font_size(24).
  // Success criteria: The font is Font::plain(); the width and height are
  // the plain role's. With size 24 the font is 24 and the width twice the
  // plain one (12), the height scaled likewise.
  // Why it matters: Views follow the look's plain font until the program
  // sets one (as decided for this block); Haiku's code measures with the
  // view's font.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  View view({0, 0, 100, 20}, "view", follow_left_top, ViewFlags());
  text::Font font;
  text::FontHeight plain_height{};
  text::FontHeight large_height{};

  // When
  view.get_font(&font);
  const float plain_width = view.string_width("abc");
  view.get_font_height(&plain_height);
  view.set_font_size(24);
  text::Font large;
  view.get_font(&large);
  const float large_width = view.string_width("abc");
  view.get_font_height(&large_height);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(font, text::Font::plain());
  EXPECT_EQ(plain_width, text.string_width("abc", text::FontRole::plain));
  EXPECT_EQ(plain_height.ascent, text.height(text::FontRole::plain).ascent);
  EXPECT_EQ(large.size(), 24);
  EXPECT_FLOAT_EQ(large_width, 2 * plain_width);
  EXPECT_FLOAT_EQ(large_height.ascent, 2 * plain_height.ascent);
}

TEST(ViewFontTest, ControlsMeasureAndDrawInTheirFont) {
  // What is tested: A string view, a button, a check box and a radio
  // button labeled "Label", their preferred sizes and recorded glyph runs
  // before and after set_font_size(24); set_font() with only the size of
  // another font.
  // Success criteria: Each grows in width and height; their text (the
  // string view's own, the look's label of the others) is drawn at 24
  // instead of 12. set_font() with FontMode::size takes only the size.
  // Why it matters: Haiku's controls show and measure their label in the
  // view's font; a label in a larger font must not be cut off.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Label string({0, 0, 100, 20}, "string", "Label");
  widgets::Button button({0, 0, 100, 20}, "button", "Label", nullptr);
  widgets::CheckBox check({0, 0, 100, 20}, "check", "Label", nullptr);
  widgets::RadioButton radio({0, 0, 100, 20}, "radio", "Label", nullptr);
  auto views = std::to_array<View*>({&string, &button, &check, &radio});
  const auto preferred = [](View& view) {
    float width = 0;
    float height = 0;
    view.get_preferred_size(&width, &height);
    return gfx::Size{width, height};
  };
  std::array<gfx::Size, 4> before{};
  std::array<std::string, 4> sizes_before{};
  for (std::size_t i = 0; i < 4; i++) {
    before.at(i) = preferred(*views.at(i));
    sizes_before.at(i) = glyph_sizes(*views.at(i), text);
  }

  // When
  for (View* view : views) {
    view->set_font_size(24);
  }
  std::array<gfx::Size, 4> after{};
  std::array<std::string, 4> sizes_after{};
  for (std::size_t i = 0; i < 4; i++) {
    after.at(i) = preferred(*views.at(i));
    sizes_after.at(i) = glyph_sizes(*views.at(i), text);
  }
  text::Font other = text::Font::fixed();
  other.set_size(18);
  string.set_font(other, text::FontMode::size);
  text::Font only_size;
  string.get_font(&only_size);
  text::TextSystem::set_default(nullptr);

  // Then
  for (std::size_t i = 0; i < 4; i++) {
    SCOPED_TRACE(views.at(i)->name());
    EXPECT_GT(after.at(i).w, before.at(i).w);
    EXPECT_GT(after.at(i).h, before.at(i).h);
    EXPECT_EQ(sizes_before.at(i), "12 ");
    EXPECT_EQ(sizes_after.at(i), "24 ");
  }
  EXPECT_EQ(only_size.size(), 18);
  EXPECT_FALSE(only_size.is_fixed());
}

TEST(ViewFontTest, TheOtherControlsMeasureInTheirFont) {
  // What is tested: A status bar, a text control, a slider, a spinner (each
  // labeled "Label"), a box and a separator (labeled "Title"): their
  // fonts before, their preferred sizes (preferred_size(), as a layout
  // asks) and the sizes of the glyph runs
  // the box and the separator record, before and after set_font_size(24).
  // Success criteria: The box and the separator have the bold font
  // (Haiku's be_bold_font), the others the plain one. Each grows in width
  // or height with the larger font; the box's and separator's titles are
  // drawn at 24 instead of 12.
  // Why it matters: Haiku's controls lay out their labels in the view's
  // font; a larger font must give a larger control.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::StatusBar status({0, 0, 100, 20}, "status", "Label");
  widgets::TextField field({0, 0, 100, 20}, "field", "Label", "text", nullptr);
  widgets::Slider slider({0, 0, 100, 20}, "slider", "Label", nullptr, 0, 10);
  widgets::Spinner spinner({0, 0, 100, 20}, "spinner", "Label", nullptr);
  widgets::GroupBox box({0, 0, 100, 60}, "box");
  box.set_label("Title");
  widgets::Separator separator("separator", "Title");
  separator.resize_to_preferred();
  auto views = std::to_array<View*>(
      {&status, &field, &slider, &spinner, &box, &separator});
  // the size the layout asks for (the spinner measures only there)
  const auto preferred = [](View& view) { return view.preferred_size(); };
  text::Font box_font;
  box.get_font(&box_font);
  text::Font separator_font;
  separator.get_font(&separator_font);
  text::Font status_font;
  status.get_font(&status_font);
  std::array<gfx::Size, 6> before{};
  for (std::size_t i = 0; i < 6; i++) {
    before.at(i) = preferred(*views.at(i));
  }
  const std::string box_before = glyph_sizes(box, text);
  const std::string separator_before = glyph_sizes(separator, text);

  // When
  for (View* view : views) {
    view->set_font_size(24);
  }
  std::array<gfx::Size, 6> after{};
  for (std::size_t i = 0; i < 6; i++) {
    after.at(i) = preferred(*views.at(i));
  }
  const std::string box_after = glyph_sizes(box, text);
  const std::string separator_after = glyph_sizes(separator, text);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(box_font, text::Font::bold());
  EXPECT_EQ(separator_font, text::Font::bold());
  EXPECT_EQ(status_font, text::Font::plain());
  for (std::size_t i = 0; i < 6; i++) {
    SCOPED_TRACE(views.at(i)->name());
    EXPECT_TRUE(after.at(i).w > before.at(i).w ||
                after.at(i).h > before.at(i).h);
  }
  EXPECT_EQ(box_before, "12 ");
  EXPECT_EQ(box_after, "24 ");
  EXPECT_EQ(separator_before, "12 ");
  EXPECT_EQ(separator_after, "24 ");
}

TEST(ViewFontTest, ListsAndMenusMeasureTheirItemsInTheirFont) {
  // What is tested: A list view with two string items (at size 12 first,
  // so that they are measured outside a window) and a menu with two
  // items: the first item's height, the menu's preferred size and the
  // sizes of the glyph runs both record, before and after set_font_size(24).
  // Success criteria: The list's item and the menu grow with the font;
  // their items are drawn at 24 instead of 12.
  // Why it matters: Haiku's list items measure with their list's font
  // (ListItem::update(owner, font)) and menu items with their menu's; a
  // larger font must not cut them off.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ListView list({0, 0, 100, 60}, "list");
  (void)list.add_item(std::make_unique<widgets::StringItem>("One"));
  (void)list.add_item(std::make_unique<widgets::StringItem>("Two"));
  widgets::Menu menu("menu");
  (void)menu.add_item(std::make_unique<widgets::MenuItem>("Open", nullptr));
  (void)menu.add_item(std::make_unique<widgets::MenuItem>("Save", nullptr));
  const auto menu_size = [&menu] {
    float width = 0;
    float height = 0;
    menu.get_preferred_size(&width, &height);
    return gfx::Size{width, height};
  };
  // outside a window the list measures its items only when its font is
  // set; at the plain size first
  list.set_font_size(12);
  const float item_before = list.item_at(0)->height();
  const gfx::Size menu_before = menu_size();
  menu.resize_to_preferred();
  const std::string list_glyphs_before = glyph_sizes(list, text);
  const std::string menu_glyphs_before = glyph_sizes(menu, text);

  // When
  list.set_font_size(24);
  menu.set_font_size(24);
  const float item_after = list.item_at(0)->height();
  const gfx::Size menu_after = menu_size();
  menu.resize_to_preferred();
  const std::string list_glyphs_after = glyph_sizes(list, text);
  const std::string menu_glyphs_after = glyph_sizes(menu, text);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_GT(item_after, item_before);
  EXPECT_GT(menu_after.w, menu_before.w);
  EXPECT_GT(menu_after.h, menu_before.h);
  EXPECT_EQ(list_glyphs_before, "12 12 ");
  EXPECT_EQ(list_glyphs_after, "24 24 ");
  EXPECT_EQ(menu_glyphs_before, "12 12 ");
  EXPECT_EQ(menu_glyphs_after, "24 24 ");
}

TEST(ViewFontTest, AColumnListViewHasARowAndAHeaderFont) {
  // What is tested: A column list view with a column "Name" and the rows
  // "One" and "Two": the sizes of the glyph runs, its preferred height and
  // the column's width after resize_column_to_preferred() (the rows are drawn
  // first, then the title); first with the
  // plain font, then with a row font of 24, then a header font of 24 too.
  // Success criteria: The rows are drawn at 24 after the row font is set,
  // the title still at 12; the column grows to the wider rows. After the
  // header font is set the title is drawn at 24 too, the titles are higher
  // and get_font() gives both fonts.
  // Why it matters: Haiku's column list view has its own fonts for the rows
  // and the titles (B_FONT_ROW, B_FONT_HEADER); larger text must fit.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ColumnListView list({0, 0, 300, 200}, "list", follow_left_top,
                               ViewFlag::will_draw);
  auto column =
      std::make_unique<widgets::StringColumn>("Name", 10.0F, 10.0F, 400.0F);
  widgets::Column* name = column.get();
  list.add_column(std::move(column), 0);
  for (const std::string_view string : {"One", "Two"}) {
    auto row = std::make_unique<widgets::Row>();
    (void)row->set_field(std::make_unique<widgets::StringField>(string), 0);
    ASSERT_TRUE(list.add_row(std::move(row)));
  }
  text::Font large = text::Font::plain();
  large.set_size(24);
  list.resize_column_to_preferred(0);
  const float width_plain = name->width();
  const std::string glyphs_plain = glyph_sizes(list, text);
  const float height_plain = list.preferred_size().h;

  // When
  list.set_font(widgets::ColumnListViewFont::row, large);
  list.resize_column_to_preferred(0);
  const float width_row = name->width();
  const std::string glyphs_row = glyph_sizes(list, text);
  list.set_font(widgets::ColumnListViewFont::header, large);
  const std::string glyphs_both = glyph_sizes(list, text);
  const float height_both = list.preferred_size().h;
  text::Font row;
  text::Font header;
  list.get_font(widgets::ColumnListViewFont::row, &row);
  list.get_font(widgets::ColumnListViewFont::header, &header);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(glyphs_plain, "12 12 12 ");
  EXPECT_EQ(glyphs_row, "24 24 12 ");
  EXPECT_EQ(glyphs_both, "24 24 24 ");
  EXPECT_GT(width_row, width_plain);
  EXPECT_GT(height_both, height_plain);
  EXPECT_EQ(row.size(), 24);
  EXPECT_EQ(header.size(), 24);
}

TEST(ViewFontTest, ATextViewStartsInItsInitialFont) {
  // What is tested: A text view constructed with a bold font of 24 and a
  // color, and one constructed without, both with the text "ab"; then
  // set_font() with size 30 on the second.
  // Success criteria: The first one's text has the bold font of 24 and the
  // color, its line is higher than the second one's; the second one's text
  // has the plain font, also after set_font() (as Haiku's).
  // Why it matters: Haiku's BTextView takes its first style from the
  // constructor's initialFont and initialColor or the view's font;
  // programs that pass them expect their text in it.
  //
  // Given
  const FixedTextSystem text;
  text::TextSystem::set_default(&text);
  text::Font large = text::Font::bold();
  large.set_size(24);
  const gfx::Color red{1, 0, 0, 1};
  widgets::TextView styled({0, 0, 200, 100}, "styled", {0, 0, 200, 100}, &large,
                           &red);
  widgets::TextView plain({0, 0, 200, 100}, "plain", {0, 0, 200, 100});

  // When
  styled.set_text("ab");
  plain.set_text("ab");
  text::Font plain_before;
  plain.get_font_and_color(0, &plain_before, nullptr);
  text::Font bigger = text::Font::plain();
  bigger.set_size(30);
  plain.set_font(bigger);
  text::Font styled_font;
  gfx::Color styled_color{};
  styled.get_font_and_color(0, &styled_font, &styled_color);
  text::Font plain_after;
  plain.get_font_and_color(0, &plain_after, nullptr);
  const float styled_line = styled.line_height(0);
  const float plain_line = plain.line_height(0);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(styled_font == large);
  EXPECT_EQ(styled_color, red);
  EXPECT_GT(styled_line, plain_line);
  EXPECT_TRUE(plain_before == text::Font::plain());
  EXPECT_TRUE(plain_after == text::Font::plain());
}

}  // namespace
