/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What menus draw, read from their display lists with the fixed text system
// (7 pixels a byte, a glyph per byte).

#include <libngui/widgets/menu.hpp>

#include <cstdint>
#include <memory>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;

std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t shortcut = 0,
                                        ModifierFlags modifiers = {}) {
  return std::make_unique<widgets::MenuItem>(
      label, std::make_unique<Message>(1), shortcut, modifiers);
}

// The display list of \a view, laid out in its window, as text.
std::string dump_of(View& view,
                    const look::Palette& palette = look::Palette::current()) {
  view.window()->layout(false);
  const gfx::extension::Caps caps;
  return gfx::dump_text(
      *view.record_tree({.caps = caps,
                         .palette = palette,
                         .text = text::TextSystem::get_default(),
                         .scale = 1}));
}

// The texts of the glyph runs in \a dump: a byte per glyph of the fixed
// text system.
std::vector<std::string> texts_of(const std::string& dump) {
  std::vector<std::string> texts;
  const std::regex run("DrawGlyphRun[^\n]* glyphs=([^\n]*)");
  const std::regex glyph("([0-9]+)@");
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), run);
       it != std::sregex_iterator(); ++it) {
    const std::string glyphs = (*it)[1];
    std::string text;
    for (auto g = std::sregex_iterator(glyphs.begin(), glyphs.end(), glyph);
         g != std::sregex_iterator(); ++g) {
      text += static_cast<char>(std::stoul((*g)[1]) & 0xffU);
    }
    texts.push_back(text);
  }
  return texts;
}

// Where the horizontal lines in \a dump start and how wide they are
// (underlined triggers).
std::vector<std::pair<float, float>> underlines_of(const std::string& dump) {
  std::vector<std::pair<float, float>> lines;
  const std::regex line(
      R"(line=\(([-0-9.]+) ([-0-9.]+)\)->\(([-0-9.]+) ([-0-9.]+)\))");
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), line);
       it != std::sregex_iterator(); ++it) {
    if ((*it)[2] == (*it)[4]) {
      const float start = std::stof((*it)[1]);
      lines.emplace_back(start, std::stof((*it)[3]) - start);
    }
  }
  return lines;
}

// The widths of the images in \a dump (the modifier symbols).
std::vector<float> images_of(const std::string& dump) {
  std::vector<float> widths;
  const std::regex image(R"(DrawImage[^\n]* src=\[0 0 ([0-9.]+) )");
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), image);
       it != std::sregex_iterator(); ++it) {
    widths.push_back(std::stof((*it)[1]));
  }
  return widths;
}

TEST(MenuDrawingTest, ShortcutsShowTheirKeysAndModifiers) {
  // What is tested: A column menu in a window with items whose shortcuts
  // are é (U+00E9), € (U+20AC), 😀 (U+1F600), Left (B_LEFT_ARROW),
  // Delete, Space, A with Shift and End (B_END) with Control and Option;
  // drawn.
  // Success criteria: Each label is drawn, then its key: the code points
  // in UTF-8 (2, 3 and 4 bytes), ←, ⌦ and ␣ for the keys that have a
  // symbol, the letter itself, and a space for End, which has none. Every
  // shortcut shows the Command symbol (17 pixels, Alt by default); A adds
  // Shift (24), End Control (22) and Option (17).
  // Why it matters: Haiku's menus show any key as a shortcut, also keys
  // beyond ASCII and those without a printable character.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "menus");
  auto* menu = dynamic_cast<widgets::Menu*>(
      window.add_child(std::make_unique<widgets::Menu>("Edit")));
  menu->add_item(item("e", 0xE9));
  menu->add_item(item("euro", 0x20AC));
  menu->add_item(item("smile", 0x1F600));
  menu->add_item(item("left", 0x1c));
  menu->add_item(item("delete", 0x7f));
  menu->add_item(item("space", ' '));
  menu->add_item(item("A", 'A', Modifier::shift));
  menu->add_item(item("end", 0x04, Modifier::control | Modifier::option));

  // When
  const std::string dump = dump_of(*menu);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(
      texts_of(dump),
      (std::vector<std::string>{
          "e", "\xc3\xa9", "euro", "\xe2\x82\xac", "smile", "\xf0\x9f\x98\x80",
          "left", "\xe2\x86\x90", "delete", "\xe2\x8c\xa6", "space",
          "\xe2\x90\xa3", "A", "A", "end", " "}));
  EXPECT_EQ(images_of(dump),
            (std::vector<float>{17, 17, 17, 17, 17, 17, 17, 24, 17, 22, 17}));
}

TEST(MenuDrawingTest, TriggersUnderlineWholeCharacters) {
  // What is tested: A menu with triggers enabled and the labels "ÄÖ",
  // "€€", "😀", the byte 0xFF, spaces of several kinds (U+0020, U+00A0,
  // U+2003, U+202F, U+205F, U+3000) before ".", a cut UTF-8 sequence, "Ä"
  // again and an empty label, chosen automatically; and "Paste", "Select"
  // and "Zoom" given the triggers a, S and q by set_trigger(); "@[`{:"
  // (ASCII next to the letters and digits) and Tab, CR, U+2000 and U+200A
  // before "#", chosen automatically; drawn.
  // Success criteria: Without an ASCII letter or digit, the first
  // character that is no space is the trigger, underlined over all its
  // bytes: 14, 21 and 28 pixels from the label's start (13.5), 7 for the
  // byte that starts no character. After the spaces "." is (at 118.5).
  // The cut sequence, the Ä already taken and the empty label get none.
  // set_trigger() takes the uppercase letter first, else the lowercase
  // one (Paste: "a" at 20.5, Select: "S"); a letter the label lacks gives
  // none. trigger() gives back what set_trigger() got. "@" is the
  // trigger of "@[`{:", "#" (at 69.5) after the other spaces.
  // Why it matters: Labels in any script get a trigger; the line must
  // cover the character, not a part of its bytes.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "menus");
  auto* menu = dynamic_cast<widgets::Menu*>(
      window.add_child(std::make_unique<widgets::Menu>("Edit")));
  menu->set_triggers_enabled(true);
  for (const char* label :
       {"\xc3\x84\xc3\x96", "\xe2\x82\xac\xe2\x82\xac", "\xf0\x9f\x98\x80",
        "\xff", " \xc2\xa0\xe2\x80\x83\xe2\x80\xaf\xe2\x81\x9f\xe3\x80\x80.",
        "\xe2\x82", "\xc3\x84", "", "Paste", "Select", "Zoom",
        "@[`{:", "\t\r\xe2\x80\x80\xe2\x80\x8a#"}) {
    menu->add_item(item(label));
  }

  // When
  menu->item_at(8)->set_trigger('a');
  menu->item_at(9)->set_trigger('S');
  menu->item_at(10)->set_trigger('q');
  const std::string dump = dump_of(*menu);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(underlines_of(dump),
            (std::vector<std::pair<float, float>>{{13.5F, 14.0F},
                                                  {13.5F, 21.0F},
                                                  {13.5F, 28.0F},
                                                  {13.5F, 7.0F},
                                                  {118.5F, 7.0F},
                                                  {20.5F, 7.0F},
                                                  {13.5F, 7.0F},
                                                  {13.5F, 7.0F},
                                                  {69.5F, 7.0F}}));
  EXPECT_EQ(menu->item_at(8)->trigger(), 'a');
  EXPECT_EQ(menu->item_at(9)->trigger(), 'S');
  EXPECT_EQ(menu->item_at(10)->trigger(), 'q');
}

// The colors of the glyph runs in \a dump.
std::vector<std::string> text_colors_of(const std::string& dump) {
  std::vector<std::string> colors;
  const std::regex run(R"(DrawGlyphRun[^\n]* color=(\([^)]*\)))");
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), run);
       it != std::sregex_iterator(); ++it) {
    colors.push_back((*it)[1]);
  }
  return colors;
}

// The color of the first fill in \a dump (the menu's background).
std::string background_of(const std::string& dump) {
  std::smatch match;
  const std::regex fill(R"(FillRect[^\n]* color=(\([^)]*\)))");
  return std::regex_search(dump, match, fill) ? std::string(match[1]) : "";
}

// The brightness of a dumped color "(r g b a)": r + g + b.
float brightness(const std::string& color) {
  std::smatch match;
  const std::regex rgb(R"(\(([-0-9.]+) ([-0-9.]+) ([-0-9.]+) )");
  if (!std::regex_search(color, match, rgb)) {
    return -1;
  }
  return std::stof(match[1]) + std::stof(match[2]) + std::stof(match[3]);
}

TEST(MenuDrawingTest, DisabledItemsAreDimmedOnLightAndDarkMenus) {
  // What is tested: A menu with "Disabled" (shortcut D, marked, disabled)
  // and "Enabled", drawn with the current (light) palette, and a copy
  // drawn with a dark menu background (0.1 gray).
  // Success criteria: On the light menu the disabled label and its
  // shortcut are darker than the background but lighter than the
  // enabled label. On the dark menu the disabled label is lighter than the
  // background: a tint the other way.
  // Why it matters: Haiku dims disabled items towards the background, on
  // light and on dark menus alike, so they stay readable but look
  // inactive.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "menus");
  const auto make = [&window]() {
    auto* menu = dynamic_cast<widgets::Menu*>(
        window.add_child(std::make_unique<widgets::Menu>("Edit")));
    menu->add_item(item("Disabled", 'D'));
    menu->item_at(0)->set_enabled(false);
    menu->item_at(0)->set_marked(true);
    menu->add_item(item("Enabled"));
    return menu;
  };
  widgets::Menu* light_menu = make();
  widgets::Menu* dark_menu = make();
  look::Palette dark = look::Palette::current();
  dark.set(look::ColorRole::menu_background, gfx::Color{0.1F, 0.1F, 0.1F, 1});

  // When
  const std::string light_dump = dump_of(*light_menu);
  const std::string dark_dump = dump_of(*dark_menu, dark);
  text::TextSystem::set_default(nullptr);

  // Then
  const std::vector<std::string> light = text_colors_of(light_dump);
  ASSERT_EQ(light.size(), 3U);
  const float light_background = brightness(background_of(light_dump));
  EXPECT_LT(brightness(light[0]), light_background);
  EXPECT_GT(brightness(light[0]), brightness(light[2]));
  EXPECT_EQ(light[1], light[0]);
  const std::vector<std::string> dimmed = text_colors_of(dark_dump);
  ASSERT_EQ(dimmed.size(), 3U);
  EXPECT_GT(brightness(dimmed[0]), brightness(background_of(dark_dump)));
}

TEST(MenuDrawingTest, LabelsWiderThanTheLimitAreShortened) {
  // What is tested: A menu with "A very long label indeed" and a submenu
  // "Sub", its labels limited to 70 pixels by set_max_content_width();
  // drawn.
  // Success criteria: max_content_width() is 70. The long label is cut
  // to what fits in 70 pixels (10 bytes with the fixed text system's
  // truncation); "Sub" is drawn whole, with the submenu's arrow (a
  // filled triangle).
  // Why it matters: Menus of file names or window titles must not grow
  // wider than the screen (Haiku's SetMaxContentWidth()).
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "menus");
  auto* menu = dynamic_cast<widgets::Menu*>(
      window.add_child(std::make_unique<widgets::Menu>("Edit")));
  menu->add_item(item("A very long label indeed"));
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("x"));
  menu->add_item(std::move(sub));

  // When
  menu->set_max_content_width(70);
  const std::string dump = dump_of(*menu);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(menu->max_content_width(), 70);
  EXPECT_EQ(texts_of(dump), (std::vector<std::string>{"A very lon", "Sub"}));
  EXPECT_NE(dump.find("FillConvexPolygon"), std::string::npos);
}

TEST(MenuDrawingTest, ASeparatorInARowIsAnUprightLine) {
  // What is tested: A row menu "File", a separator, "Edit"; drawn.
  // Success criteria: Between the labels the separator draws two upright
  // lines side by side, a dark and a light one, from 1 below the top to 1
  // above the bottom of the row (16 high: 1.5 to 14.5).
  // Why it matters: Haiku's separators in a menu bar stand upright, in a
  // column they lie.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "menus");
  auto* row = dynamic_cast<widgets::Menu*>(window.add_child(
      std::make_unique<widgets::Menu>("Row", widgets::MenuLayout::in_row)));
  row->add_item(item("File"));
  row->add_separator_item();
  row->add_item(item("Edit"));

  // When
  const std::string dump = dump_of(*row);
  text::TextSystem::set_default(nullptr);

  // Then
  const std::regex upright(
      R"(line=\(([-0-9.]+) 1\.5\)->\(([-0-9.]+) 14\.5\):(\([^)]*\)))");
  std::vector<float> xs;
  std::vector<std::string> colors;
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), upright);
       it != std::sregex_iterator(); ++it) {
    EXPECT_EQ((*it)[1], (*it)[2]);
    xs.push_back(std::stof((*it)[1]));
    colors.push_back((*it)[3]);
  }
  ASSERT_EQ(xs.size(), 2U);
  EXPECT_EQ(xs[1], xs[0] + 1);
  EXPECT_LT(brightness(colors[0]), brightness(colors[1]));
  EXPECT_EQ(texts_of(dump), (std::vector<std::string>{"File", "Edit"}));
}

}  // namespace
