/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The containers with the bundled fonts, drawn by the Skia backend:
// boxes, scroll, split and tab views, menus, menu bars and menu fields,
// against their snapshots.
//
// The tests keep the suite TextSkiaTest of text_skia_test.cpp: their
// snapshots in libngui/tests/snapshots/ carry it in their names.

#include "rendered.hpp"
#include "skia/record_tree.hpp"
#include "support/fake_platform.hpp"
#include "support/look_variants.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/separator.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#if LIBNGUI_TEST_WITH_SVG
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#endif

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(TextSkiaTest, BoxesMatchTheirSnapshots) {
  // What is tested: GroupBox::draw() of a fancy box 140 × 60 with the label
  // "Options" ("BoxFancy"), a plain box 140 × 60 ("BoxPlain") and a fancy
  // box 140 × 2, a horizontal separator ("BoxSeparator"), each on its
  // view color; with the bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's group
  // frame starting half the label height down, interrupted by the bold
  // label at x 10; the plain light and shadow lines; one etched line.
  // Why it matters: Boxes frame most groups of controls; the label gap
  // is clipped out of the frame (Canvas::clip_out_rect()).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const char* kind : {"Fancy", "Plain", "Separator"}) {
      const std::string_view name = kind;
      widgets::GroupBox box(
          name, ViewFlag::will_draw,
          name == "Plain" ? BorderStyle::plain : BorderStyle::fancy);
      if (name == "Fancy") {
        box.set_label("Options");
      }
      const gfx::Size size{140, name == "Separator" ? 2.0F : 60.0F};
      box.resize_to(size.w, size.h);
      const gfx::extension::Caps caps;
      Canvas canvas({0, 0, size.w, size.h});
      look::DrawContext context{.canvas = canvas,
                                .caps = caps,
                                .palette = scheme_palette(),
                                .text = *text,
                                .scale = 1};
      // the view color, as the window fills it
      const std::optional<gfx::Color> view_color = box.view_color();
      if (!view_color.has_value()) {
        FAIL() << kind << " has no view color";
      }
      canvas.fill_rect({0, 0, size.w, size.h},
                       gfx::Paint{.color = *view_color});
      box.draw(context);
      const DisplayListRef list = canvas.finish();

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("Box") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, ScrollViewsMatchTheirSnapshots) {
  // What is tested: A scroll view with both bars and a fancy border
  // around a target of 120 × 80, the vertical bar at 300 of 0 .. 1000 with
  // a proportion of 0.3 ("ScrollView"); and one with a plain border and
  // only a horizontal bar at 0 ("ScrollViewPlain"); recorded with their
  // children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's frame
  // around target and bars, arrows at both ends of each bar, the thumbs
  // where the values put them, the corner between the bars.
  // Why it matters: The scroll bar draws itself from Haiku's geometry
  // with the look's pieces; both must fit (21.3).
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const char* kind : {"", "Plain"}) {
      const bool plain = std::string_view(kind) == "Plain";
      widgets::ScrollView scroll_view(
          "scroll",
          std::make_unique<View>(gfx::Rect{0, 0, 120, 80}, "target",
                                 follow_left_top, ViewFlag::will_draw),
          follow_left_top, {}, true, !plain,
          plain ? BorderStyle::plain : BorderStyle::fancy);
      scroll_view.target()->set_view_color(
          gfx::Color::from_rgba8(255, 255, 255));
      if (!plain) {
        widgets::ScrollBar* vertical =
            scroll_view.scroll_bar(layout::Orientation::vertical);
        vertical->set_proportion(0.3F);
        vertical->set_value(300);
      }
      scroll_view.move_to({0, 0});
      const DisplayListRef list = record_tree(scroll_view, *text);

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("ScrollView") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, SplitViewsMatchTheirSnapshots) {
  // What is tested: A horizontal split view 160 × 60 with two white panes
  // ("SplitView") and a vertical one 80 × 100 whose splitter is being
  // dragged ("SplitViewVertical"), laid out and recorded with their
  // children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's splitter
  // with its grip between the panes, pressed while dragged; the spacing
  // on both sides in the view color.
  // Why it matters: The splitter is drawn by the look in the frame the
  // split layout gives it; both must fit.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const char* kind : {"", "Vertical"}) {
      const bool vertical = std::string_view(kind) == "Vertical";
      Window window({0, 0, 300, 200}, "split");
      auto* split = dynamic_cast<layout::SplitView*>(
          window.add_child(std::make_unique<layout::SplitView>(
              vertical ? layout::Orientation::vertical
                       : layout::Orientation::horizontal)));
      for (const char* name : {"first", "second"}) {
        auto pane = std::make_unique<View>(name);
        pane->set_view_color(gfx::Color::from_rgba8(255, 255, 255));
        split->add_view(std::move(pane), 1.0F);
      }
      split->resize_to(vertical ? 80.0F : 160.0F, vertical ? 100.0F : 60.0F);
      split->layout(true);
      if (vertical) {
        split->mouse_down({40, 50});
      }
      const DisplayListRef list = record_tree(*split, *text);

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("SplitView") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

// The tab view of TabViewsMatchTheirSnapshots of \a kind ("", "Bottom",
// "BottomSecond", "Left", "Right") in a window, laid out and recorded with
// its children.
DisplayListRef tab_view(std::string_view kind, const text::TextSystem& text) {
  const bool bottom = kind.starts_with("Bottom");
  const bool left = kind == "Left";
  const bool side = left || kind == "Right";
  Window window({0, 0, 400, 300}, "tabs");
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>(
          "tabs", bottom || side ? ButtonWidth::from_label
                                 : ButtonWidth::from_widest)));
  if (bottom) {
    tabs->set_tab_side(widgets::TabSide::bottom);
    tabs->set_border(BorderStyle::plain);
  }
  if (side) {
    tabs->set_tab_side(left ? widgets::TabSide::left : widgets::TabSide::right);
  }
  for (const char* name : {"General", "Advanced", "About"}) {
    tabs->add_tab(std::make_unique<View>(name));
  }
  tabs->select(kind == "Bottom" ? 0 : 1);
  if (side) {
    tabs->resize_to(160, 260);
  } else {
    tabs->resize_to(260, 110);
  }
  tabs->layout(true);
  return record_tree(*tabs, text);
}

TEST(TextSkiaTest, TabViewsMatchTheirSnapshots) {
  // What is tested: A tab view 260 × 110 for a layout with the tabs
  // "General", "Advanced" and "About", the second selected ("TabView");
  // and one with the tabs at the bottom, as wide as their labels, and a
  // plain border ("TabViewBottom"), there with the second tab selected
  // too ("TabViewBottomSecond"); 160 × 260 ones with the tabs on the
  // left and on the right, as long as their labels ("TabViewLeft",
  // "TabViewRight"); with the bundled font, laid out and recorded with
  // their children, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's tabs
  // with the selected one in front and joined to the box, the labels
  // centered, the frame around the page; on the left the labels read
  // from bottom to top, on the right from top to bottom, each within its
  // tab (as Haiku turned them).
  // Why it matters: The tab view combines the look's tab methods with
  // Haiku's tab geometry.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());

    for (const char* kind : {"", "Bottom", "BottomSecond", "Left", "Right"}) {
      const DisplayListRef list = tab_view(kind, *text);

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("TabView") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, MenusMatchTheirSnapshots) {
  // What is tested: A column menu with "New" (Command+N), "Save as"
  // (Command+Shift+S), "Autosave" marked, "Revert" disabled, a separator,
  // a submenu "Recent" and "Quit" (Command+Q) ("MenuColumn"); and a row
  // with "File", "Edit" and "Help" with the triggers shown ("MenuRow");
  // with the bundled font, laid out and drawn, rendered by Skia at
  // scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the look's menu
  // background, the labels after the left margin, Haiku's check mark,
  // the disabled label lighter, the shortcut characters right aligned
  // with Haiku's "Alt" and "Shift" key symbols, the etched separator, the
  // submenu arrow; in the row the first letters underlined.
  // Why it matters: Menus draw most of their content themselves, from
  // Haiku's geometry and symbols.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const auto item = [](std::string_view label, std::uint32_t shortcut = 0,
                         ModifierFlags modifiers = {}) {
      return std::make_unique<widgets::MenuItem>(
          label, std::make_unique<Message>(1), shortcut, modifiers);
    };

    for (const char* kind : {"Column", "Row"}) {
      const bool row = std::string_view(kind) == "Row";
      widgets::Menu menu("menu", row ? widgets::MenuLayout::in_row
                                     : widgets::MenuLayout::in_column);
      if (row) {
        menu.add_item(item("File"));
        menu.add_item(item("Edit"));
        menu.add_item(item("Help"));
        menu.set_triggers_enabled(true);
      } else {
        menu.add_item(item("New", 'N', Modifier::command));
        menu.add_item(
            item("Save as", 'S', Modifier::command | Modifier::shift));
        menu.add_item(item("Autosave"));
        menu.item_at(2)->set_marked(true);
        menu.add_item(item("Revert"));
        menu.item_at(3)->set_enabled(false);
        menu.add_separator_item();
        auto recent = std::make_unique<widgets::Menu>("Recent");
        recent->add_item(item("a.txt"));
        menu.add_item(std::move(recent));
        menu.add_item(item("Quit", 'Q', Modifier::command));
      }
      menu.layout(true);
      const DisplayListRef list = record_tree(menu, *text);

      for (const float scale : {1.0F, 2.0F}) {
        // When
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);

        // Then
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, std::string("Menu") + kind,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, NarrowMenuBarsMatchTheirSnapshot) {
  // What is tested: A menu bar 150 pixels wide in a window with the menus
  // "File", "Edit", "View" and "Help" ("MenuBarOverflow"), with the
  // bundled font, recorded, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: "File", "Edit"
  // and "View" as in a wide bar, then "»" for "Help", which does not fit;
  // the rest of the bar empty.
  // Why it matters: NewGUI's overflow item keeps the menus of a narrow
  // bar reachable (Haiku cut them off); it must look like the other
  // titles.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    Window window({0, 0, 400, 100}, "menus");
    auto* bar = dynamic_cast<widgets::MenuBar*>(
        window.add_child(std::make_unique<widgets::MenuBar>("bar")));
    for (const char* name : {"File", "Edit", "View", "Help"}) {
      auto menu = std::make_unique<widgets::Menu>(name);
      menu->add_item(std::make_unique<widgets::MenuItem>(
          "Item", std::make_unique<Message>(1)));
      bar->add_item(std::move(menu));
    }
    bar->resize_to(150, 20);
    const DisplayListRef list = record_tree(*bar, *text);
    ASSERT_NE(bar->overflow_item(), nullptr);
    EXPECT_EQ(bar->overflow_item()->submenu()->count_items(), 1);

    for (const float scale : {1.0F, 2.0F}) {
      // When
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);

      // Then
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "MenuBarOverflow",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, OpenMenusMatchTheirSnapshots) {
  // What is tested: A window with a menu bar "File" (New, Open, Recent >
  // a.txt, Quit) and "Edit": the mouse pressed on "File" and moved onto
  // "Recent"; the bar ("MenuBarOpen") and the File menu's popup
  // ("MenuPopup") recorded, with the bundled font, rendered by Skia at
  // scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the bar with
  // "File" highlighted; the popup with Haiku's one pixel border, the menu
  // background and "Recent" highlighted with its submenu arrow.
  // Why it matters: The tracking selects items, and the selection is
  // drawn by the look in the bar and in the popups.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const auto item = [](std::string_view label) {
      return std::make_unique<widgets::MenuItem>(label,
                                                 std::make_unique<Message>(1));
    };
    Window window({0, 0, 300, 200}, "menus");
    auto* bar = dynamic_cast<widgets::MenuBar*>(window.add_child(
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar")));
    auto file = std::make_unique<widgets::Menu>("File");
    file->add_item(item("New"));
    file->add_item(item("Open"));
    auto recent = std::make_unique<widgets::Menu>("Recent");
    recent->add_item(item("a.txt"));
    file->add_item(std::move(recent));
    file->add_item(item("Quit"));
    bar->add_item(std::move(file));
    bar->add_item(std::make_unique<widgets::Menu>("Edit"));
    window.layout(false);
    const auto mouse = [&](std::uint32_t what, gfx::Point where) {
      Message message(what);
      (void)message.add_point("where", where);
      (void)message.add_int32("buttons", 1);
      window.dispatch_message(&message, &window);
    };

    // When
    mouse(msg_mouse_down, {10, 8});
    const gfx::Point recent_on_screen = bar->submenu_at(0)->convert_to_screen(
        {20, bar->submenu_at(0)->item_at(2)->frame().y0 + 5});
    mouse(msg_mouse_moved, recent_on_screen);
    ASSERT_EQ(window.count_popups(), 2);
    const DisplayListRef bar_list = record_tree(*bar, *text);
    const DisplayListRef popup_list = record_tree(*window.popup_at(0), *text);

    // Then
    for (const auto& [name, list] : {std::pair{"MenuBarOpen", bar_list},
                                     std::pair{"MenuPopup", popup_list}}) {
      for (const float scale : {1.0F, 2.0F}) {
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, name, variant_options(variant, scale, Tolerance::text()));
      }
    }
    mouse(msg_mouse_up, {290, 190});
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, MenuFieldsMatchTheirSnapshots) {
  // What is tested: Menu fields "Size:" at a frame of 180 × 24 with a
  // fixed bar showing "Medium": as is ("MenuField"), disabled
  // ("MenuFieldDisabled") and with its menu open after a click
  // ("MenuFieldOpen"); each recorded with its bar on the panel
  // background, with the bundled font, rendered by Skia at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: the label left
  // of the divider; the bar in its sunken frame of the look with "Medium" and
  // the pop-up marker at its right; disabled, all of it dimmed; open, the
  // label on the menu selection color and "Medium" highlighted.
  // Why it matters: The menu field is drawn by the field, its bar and the
  // look together; all three must fit.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const auto menu = [] {
      auto pop_up = std::make_unique<widgets::PopUpMenu>("size");
      for (const char* label : {"Small", "Medium", "Large"}) {
        pop_up->add_item(std::make_unique<widgets::MenuItem>(
            label, std::make_unique<Message>(1)));
      }
      pop_up->item_at(1)->set_marked(true);
      return pop_up;
    };
    Window window({0, 0, 300, 200}, "fields");
    std::array<widgets::MenuField*, 3> fields{};
    for (std::size_t i = 0; i < fields.size(); i++) {
      const float top = 10 + (40 * static_cast<float>(i));
      fields.at(i) = dynamic_cast<widgets::MenuField*>(
          window.add_child(std::make_unique<widgets::MenuField>(
              gfx::Rect{10, top, 190, top + 24}, "field", "Size:", menu(),
              true)));
      fields.at(i)->set_divider(40);
    }
    fields[1]->set_enabled(false);
    window.layout(false);
    Message down(msg_mouse_down);
    (void)down.add_point("where", gfx::Point{120, 100});
    (void)down.add_int32("buttons", 1);
    window.dispatch_message(&down, &window);
    ASSERT_TRUE(fields[2]->menu_bar()->is_tracking());

    // When / Then
    const std::array<const char*, 3> names = {"MenuField", "MenuFieldDisabled",
                                              "MenuFieldOpen"};
    for (std::size_t i = 0; i < fields.size(); i++) {
      const gfx::Rect bounds = fields.at(i)->bounds();
      Canvas canvas({0, 0, bounds.width(), bounds.height()});
      canvas.fill_rect({0, 0, bounds.width(), bounds.height()},
                       gfx::Paint{.color = scheme_palette().get(
                                      look::ColorRole::panel_background)});
      canvas.draw_list(record_tree(*fields.at(i), *text), {0, 0});
      const DisplayListRef list = canvas.finish();
      for (const float scale : {1.0F, 2.0F}) {
        SkiaBackend backend;
        for (const text::FontFile& font : text->fonts()) {
          ASSERT_TRUE(backend.add_font(font.id, font.data));
        }
        const auto image = render_to_image(backend, *list, scale);
        ASSERT_TRUE(image.has_value()) << image.error().message;
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            *image, names.at(i),
            variant_options(variant, scale, Tolerance::text()));
      }
    }
    Message up(msg_mouse_up);
    (void)up.add_point("where", gfx::Point{290, 190});
    (void)up.add_int32("buttons", 0);
    window.dispatch_message(&up, &window);
    window.dispatch_message(&down, &window);
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, MenuFieldFormMatchesItsSnapshot) {
  // What is tested: A view of 240 × 60 in a window, with a grid (spacing
  // 5, insets 5) built with add_menu_field(): "Size:" showing "Medium" and
  // "Orientation:" showing "Portrait"; laid out and recorded with its
  // children ("MenuFieldForm"), with the bundled font, rendered by Skia
  // at scale 1 and 2.
  // Success criteria: Within the text tolerance of 21.2: both labels in
  // the first column, both menu bars beginning at the same x in the
  // second and reaching to the right inset.
  // Why it matters: The field draws its label in the label item's frame
  // and its bar where the bar item put it; a form must line up.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    const auto menu = [](std::initializer_list<const char*> labels,
                         int marked) {
      auto pop_up = std::make_unique<widgets::PopUpMenu>("menu");
      for (const char* label : labels) {
        pop_up->add_item(std::make_unique<widgets::MenuItem>(
            label, std::make_unique<Message>(1)));
      }
      pop_up->item_at(marked)->set_marked(true);
      return pop_up;
    };
    Window window({0, 0, 300, 100}, "form");
    View& form = *window.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 240, 60}, "form",
                               follow_left_top, ViewFlag::will_draw));
    layout::builder::Grid<>(&form, 5, 5)
        .set_insets(5)
        .add_menu_field(
            std::make_unique<widgets::MenuField>(
                "size", "Size:", menu({"Small", "Medium", "Large"}, 1)),
            0, 0)
        .add_menu_field(std::make_unique<widgets::MenuField>(
                            "orientation",
                            "Orientation:", menu({"Portrait", "Landscape"}, 0)),
                        0, 1);
    form.layout(false);

    // When
    const DisplayListRef list = record_tree(form, *text);

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *list, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "MenuFieldForm",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

TEST(TextSkiaTest, ScrollingMenuMatchesItsSnapshot) {
  // What is tested: On a fake screen of 300 × 160, a pop-up menu of 20
  // items, kept open, opened at (40, 20) from a view of a window; the
  // mouse moved onto the lower scroller; the popup recorded, with the
  // bundled font, rendered by Skia at scale 1 and 2
  // ("MenuPopupScrolling").
  // Success criteria: Within the text tolerance of 21.2: the popup as
  // high as the screen (its border one pixel beyond), Haiku's scrollers
  // above and below the items on the darkened menu background, both
  // arrows black as both can scroll; the items scrolled by one item.
  // Why it matters: The scrollers are drawn from Haiku's geometry; the
  // menu between them shows the part it is scrolled to.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);
    const auto text = std::move(*text::FontTextSystem::create_bundled());
    text::TextSystem::set_default(text.get());
    auto platform = std::make_unique<test::FakePlatform>();
    platform->screens = {
        {.frame = {0, 0, 300, 160}, .scale = 1, .primary = true}};
    Application app("application/x-vnd.ngui-scrolling-menu-snapshot");
    app.set_pulse_rate(Clock::Time::zero());
    ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
    std::thread runner([&] { (void)app.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    ASSERT_NE(platform::extension::current(), nullptr);

    // A view that opens the long menu where the mouse is pressed.
    class OpeningView : public View {
     public:
      OpeningView()
          : View({0, 0, 300, 160}, "opening", {}, {}),
            menu_(std::make_unique<widgets::PopUpMenu>("long", false, false)) {
        for (int i = 0; i < 20; i++) {
          menu_->add_item(std::make_unique<widgets::MenuItem>(
              "Item " + std::to_string(i), std::make_unique<Message>(1)));
        }
      }

      void mouse_down(gfx::Point where) override {
        (void)menu_->go(convert_to_screen(where), {.keep_open = true});
      }

     private:
      std::unique_ptr<widgets::PopUpMenu> menu_;
    };

    DisplayListRef recorded;
    {
      Window window({0, 0, 300, 160}, "menus");
      window.add_child(std::make_unique<OpeningView>());
      const auto mouse = [&](std::uint32_t what, gfx::Point where,
                             std::int32_t buttons) {
        Message message(what);
        (void)message.add_point("where", where);
        (void)message.add_int32("buttons", buttons);
        window.dispatch_message(&message, &window);
      };

      // When
      mouse(msg_mouse_down, {40, 20}, 1);
      mouse(msg_mouse_up, {40, 20}, 0);
      mouse(msg_mouse_moved, {60, 155}, 0);
      ASSERT_EQ(window.count_popups(), 1);
      recorded = record_tree(*window.popup_at(0), *text);
      Message escape(msg_key_down);
      (void)escape.add_string("bytes", std::string(1, keys::escape));
      window.dispatch_message(&escape, &window);
    }
    (void)app_messenger().send_message(msg_quit_requested);
    runner.join();

    // Then
    for (const float scale : {1.0F, 2.0F}) {
      SkiaBackend backend;
      for (const text::FontFile& font : text->fonts()) {
        ASSERT_TRUE(backend.add_font(font.id, font.data));
      }
      const auto image = render_to_image(backend, *recorded, scale);
      ASSERT_TRUE(image.has_value()) << image.error().message;
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          *image, "MenuPopupScrolling",
          variant_options(variant, scale, Tolerance::text()));
    }
    text::TextSystem::set_default(nullptr);
  }
}

}  // namespace
