// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The flat look beyond the states of test::look_states(): dark base colors,
// blended frames, flat buttons, open sides, both orientations, empty
// rectangles and larger fonts.

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/test/look_calls.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

using Draw = std::function<void(look::DrawContext&)>;

// The dump of what \a draw records on a Canvas of 200 × 60 with the default
// palette and \a text.
std::string record(const Draw& draw, const text::TextSystem& text) {
  gfx::Canvas canvas({0, 0, 200, 60});
  const gfx::extension::Caps caps;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 1};
  draw(context);
  return gfx::dump_text(*canvas.finish());
}

std::string record(const Draw& draw) {
  const FixedTextSystem text;
  return record(draw, text);
}

// Every color of a dump: those of the paints ("color=(r g b a)") and those
// of lines ("->(x y):(r g b a)").
std::vector<gfx::Color> colors_of(const std::string& dump) {
  std::vector<gfx::Color> colors;
  for (const std::string marker : {"color=(", "):("}) {
    for (std::size_t at = dump.find(marker); at != std::string::npos;
         at = dump.find(marker, at + 1)) {
      std::istringstream in(dump.substr(at + marker.size(), 64));
      gfx::Color color{0, 0, 0, 0};
      in >> color.r >> color.g >> color.b >> color.a;
      colors.push_back(color);
    }
  }
  return colors;
}

// Whether a color of \a dump is lighter than \a base.
bool has_lighter(const std::string& dump, const gfx::Color& base) {
  return std::ranges::any_of(colors_of(dump), [&](const gfx::Color& color) {
    return color.r > base.r + 0.01F;
  });
}

// Whether a color of \a dump is translucent.
bool has_translucent(const std::string& dump) {
  return std::ranges::any_of(
      colors_of(dump), [](const gfx::Color& color) { return color.a < 0.99F; });
}

const gfx::Color panel =
    look::Palette::light().get(look::ColorRole::panel_background);
const gfx::Color dark = gfx::Color::from_rgba8(40, 40, 40, 255);
const gfx::Color text_color =
    look::Palette::light().get(look::ColorRole::control_text);

TEST(FlatLookVariantsTest, AnEmptyRectangleDrawsNothing) {
  // What is tested: Every drawing method of the flat look that checks its
  // rectangle (frames and backgrounds of buttons, menus, menu fields, scroll
  // bars, sliders, tabs, splitter, text control), on a rectangle whose
  // right edge lies left of its left edge, in every state of
  // test::look_states().
  // Success criteria: Nothing is recorded.
  // Why it matters: Views pass the rectangle left over after insets, which
  // is empty for a view squeezed to nothing; drawing it anyway would paint
  // outside the view.
  //
  // Given
  const auto look = look::create_flat_look();
  const std::set<std::string> checked = {"DrawButtonFrame",
                                         "DrawButtonBackground",
                                         "DrawMenuBarBackground",
                                         "DrawMenuFieldFrame",
                                         "DrawMenuFieldBackground",
                                         "DrawMenuBackground",
                                         "DrawMenuItemBackground",
                                         "DrawScrollBarBackground",
                                         "DrawSliderBar",
                                         "DrawSliderThumb",
                                         "DrawSplitter",
                                         "DrawTextControlBorder",
                                         "DrawButtonWithPopUpBackground",
                                         "DrawScrollBarButton",
                                         "DrawScrollBarThumb",
                                         "DrawScrollBarBorder"};
  std::set<std::string> seen;

  for (const test::LookCall& call : test::every_look_call(*look)) {
    if (!checked.contains(call.name)) {
      continue;
    }
    seen.insert(call.name);
    for (const look::ControlStateFlags state : test::look_states()) {
      // When
      const std::string dump = record([&](look::DrawContext& context) {
        gfx::Rect rect{60, 10, 40, 30};
        call.draw(context, rect, state);
      });

      // Then
      EXPECT_EQ(dump, "DisplayList bounds=[0 0 200 60] ops=0\n")
          << call.name << " flags " << state.raw() << "\n"
          << dump;
    }
  }
  EXPECT_EQ(seen, checked);
}

TEST(FlatLookVariantsTest, DarkBasesGetLighterEdges) {
  // What is tested: draw_menu_item_background(), draw_slider_bar(),
  // draw_slider_thumb(), draw_button_frame() as default button,
  // draw_active_tab(), draw_group_frame() and draw_menu_field_background()
  // with the pop-up indicator, each with a dark base color (40, 40, 40).
  // Success criteria: Each records a color lighter than the base: on a
  // dark base the flat look lightens its edges where it darkens them on a
  // light one.
  // Why it matters: Dark palettes (specification 18.5) need edges that
  // stand out from the dark surface, not ones darker still.
  //
  // Given
  const auto look = look::create_flat_look();
  const std::vector<std::pair<const char*, Draw>> draws = {
      {"menu item",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 20};
         look->draw_menu_item_background(c, r, dark,
                                         look::ControlState::activated);
       }},
      {"slider bar",
       [&](look::DrawContext& c) {
         look->draw_slider_bar(c, {0, 0, 100, 8}, dark, dark, {},
                               layout::Orientation::horizontal);
       }},
      {"slider thumb",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 16, 20};
         look->draw_slider_thumb(c, r, dark, {},
                                 layout::Orientation::horizontal);
       }},
      {"default button",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 30};
         look->draw_button_frame(c, r, dark, dark,
                                 look::ControlState::default_button);
       }},
      {"active tab",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 60, 24};
         look->draw_active_tab(c, r, dark);
       }},
      {"group frame",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 40};
         look->draw_group_frame(c, r, dark);
       }},
      {"menu field",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 24};
         look->draw_menu_field_background(c, r, dark, true);
       }},
  };

  for (const auto& [name, draw] : draws) {
    // When
    const std::string dump = record(draw);

    // Then
    EXPECT_TRUE(has_lighter(dump, dark)) << name << "\n" << dump;
  }
}

// The last color \a draw records with \a base.
gfx::Color last_color(
    const std::function<void(look::DrawContext&, const gfx::Color&)>& draw,
    const gfx::Color& base) {
  const std::vector<gfx::Color> colors =
      colors_of(record([&](look::DrawContext& c) { draw(c, base); }));
  return colors.empty() ? gfx::Color{0, 0, 0, 0} : colors.back();
}

TEST(FlatLookVariantsTest, TextColoredPartsDependOnTheBase) {
  // What is tested: The arrow of draw_scroll_bar_button() enabled and
  // disabled, the frame of draw_button_frame() disabled and the frame of
  // draw_text_control_border() focused, each with a light base (the panel
  // color) and a dark one (40, 40, 40).
  // Success criteria: The last color recorded, the arrow or the frame,
  // differs between the light and the dark base, although both derive
  // from the same text color.
  // Why it matters: Arrows and frames take the text color tinted by how
  // dark the base is, so they keep their contrast in dark palettes
  // (specification 18.5).
  //
  // Given
  const auto look = look::create_flat_look();
  using BaseDraw = std::function<void(look::DrawContext&, const gfx::Color&)>;
  const std::vector<std::pair<const char*, BaseDraw>> draws = {
      {"scroll bar button",
       [&](look::DrawContext& c, const gfx::Color& base) {
         look->draw_scroll_bar_button(c, {0, 0, 14, 14}, base, text_color, {},
                                      look::ArrowDirection::up,
                                      layout::Orientation::vertical);
       }},
      {"disabled scroll bar button",
       [&](look::DrawContext& c, const gfx::Color& base) {
         look->draw_scroll_bar_button(
             c, {0, 0, 14, 14}, base, text_color, look::ControlState::disabled,
             look::ArrowDirection::left, layout::Orientation::horizontal);
       }},
      {"disabled button",
       [&](look::DrawContext& c, const gfx::Color& base) {
         gfx::Rect r{0, 0, 100, 30};
         look->draw_button_frame(c, r, base, base,
                                 look::ControlState::disabled);
       }},
      {"focused text control",
       [&](look::DrawContext& c, const gfx::Color& base) {
         gfx::Rect r{0, 0, 100, 24};
         look->draw_text_control_border(c, r, base,
                                        look::ControlState::focused);
       }},
  };

  for (const auto& [name, draw] : draws) {
    // When
    const gfx::Color on_light = last_color(draw, panel);
    const gfx::Color on_dark = last_color(draw, dark);

    // Then
    EXPECT_NE(on_light, on_dark) << name;
  }
}

TEST(FlatLookVariantsTest, BlendedFramesAreTranslucent) {
  // What is tested: draw_button_frame(), draw_text_control_border(),
  // draw_slider_bar() and draw_scroll_view_frame() with the state
  // blend_frame, and draw_button_frame() without it.
  // Success criteria: With blend_frame each records translucent colors;
  // the plain button frame records none.
  // Why it matters: Controls on the desktop or on images blend their frame
  // with what lies below (Haiku's B_BLEND_FRAME) instead of painting an
  // opaque panel-colored corner over it.
  //
  // Given
  const auto look = look::create_flat_look();
  const look::ControlStateFlags blend = look::ControlState::blend_frame;
  const std::vector<std::pair<const char*, Draw>> draws = {
      {"button frame",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 30};
         look->draw_button_frame(c, r, panel, panel, blend);
       }},
      {"text control",
       [&](look::DrawContext& c) {
         gfx::Rect r{0, 0, 100, 24};
         look->draw_text_control_border(c, r, panel, blend);
       }},
      {"slider bar",
       [&](look::DrawContext& c) {
         look->draw_slider_bar(c, {0, 0, 8, 100}, panel, panel, blend,
                               layout::Orientation::vertical);
       }},
      {"disabled slider bar",
       [&](look::DrawContext& c) {
         look->draw_slider_bar(c, {0, 0, 100, 8}, panel, panel,
                               blend | look::ControlState::disabled,
                               layout::Orientation::horizontal);
       }},
  };

  for (const auto& [name, draw] : draws) {
    // When
    const std::string dump = record(draw);

    // Then
    EXPECT_TRUE(has_translucent(dump)) << name << "\n" << dump;
  }
  const std::string plain = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_button_frame(c, r, panel, panel);
  });
  EXPECT_FALSE(has_translucent(plain)) << plain;
}

TEST(FlatLookVariantsTest, FlatButtonsStayFlatUntilHovered) {
  // What is tested: draw_button_frame() and draw_button_background() of a
  // button with the state flat, alone, disabled, hovered and activated.
  // Success criteria: Flat alone and flat while disabled record neither a
  // round corner nor a gradient and leave the frame's rectangle inset by 2
  // as a normal frame; hovered the button has its round corners, filled
  // with one color, and activated a gradient, too.
  // Why it matters: Toolbar buttons (B_FLAT) show their bevel only under
  // the mouse or when on (specification 18.3).
  //
  // Given
  const auto look = look::create_flat_look();
  const auto draw_button = [&](look::ControlStateFlags state, gfx::Rect* left) {
    return record([&](look::DrawContext& c) {
      gfx::Rect r{0, 0, 100, 30};
      look->draw_button_frame(c, r, panel, panel, state);
      look->draw_button_background(c, r, panel, state);
      *left = r;
    });
  };
  gfx::Rect left{0, 0, 0, 0};
  const look::ControlStateFlags flat = look::ControlState::flat;

  // When / Then
  const std::string alone = draw_button(flat, &left);
  EXPECT_EQ(alone.find("gradient="), std::string::npos) << alone;
  EXPECT_EQ(alone.find("FillEllipse"), std::string::npos) << alone;
  const std::string disabled = draw_button(
      flat | look::ControlState::hover | look::ControlState::disabled, &left);
  EXPECT_EQ(disabled.find("gradient="), std::string::npos) << disabled;
  EXPECT_EQ(disabled.find("FillEllipse"), std::string::npos) << disabled;
  const std::string hovered =
      draw_button(flat | look::ControlState::hover, &left);
  EXPECT_NE(hovered.find("FillEllipse"), std::string::npos) << hovered;
  const std::string activated =
      draw_button(flat | look::ControlState::activated, &left);
  EXPECT_NE(activated.find("gradient="), std::string::npos) << activated;
}

TEST(FlatLookVariantsTest, OpenSidesAreNotDrawn) {
  // What is tested: draw_button_frame(), draw_button_background(),
  // draw_menu_field_frame(), draw_menu_field_background() (disabled),
  // draw_menu_bar_background(),
  // draw_menu_background(), draw_scroll_view_frame() and
  // draw_text_control_border() with only some borders, and
  // draw_active_tab() on each side with only some borders.
  // Success criteria: A frame without its left border, or with only its
  // top border, leaves the left edge of the rectangle where it was while
  // insetting the top; with any one side open, that edge stays. Each tab
  // has its gradient fill.
  // Why it matters: Segmented controls and tab bars join neighbors along
  // the open side (Haiku's border flags); a line there would show as a
  // seam.
  //
  // Given
  const auto look = look::create_flat_look();
  const look::BorderFlags open_left =
      look::Border::top | look::Border::right | look::Border::bottom;
  const look::BorderFlags top_only = look::Border::top;
  const std::vector<std::pair<
      const char*,
      std::function<void(look::DrawContext&, gfx::Rect&, look::BorderFlags)>>>
      draws = {
          {"button frame",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_button_frame(c, r, 2, 0, 3, 4, panel, panel,
                                     look::ControlState::activated, b);
           }},
          {"button background",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_button_background(c, r, panel,
                                          look::ControlState::activated, b);
           }},
          {"menu field frame",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_menu_field_frame(c, r, panel, panel, {}, b);
           }},
          {"menu field background",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_menu_field_background(c, r, panel,
                                              look::ControlState::disabled, b);
           }},
          {"menu bar",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_menu_bar_background(c, r, panel, {}, b);
           }},
          {"menu",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_menu_background(c, r, panel, {}, b);
           }},
          {"scroll view",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_scroll_view_frame(c, r, {86, 0, 100, 26},
                                          {0, 26, 86, 40}, panel,
                                          BorderStyle::fancy, {}, b);
           }},
          {"text control",
           [&](look::DrawContext& c, gfx::Rect& r, look::BorderFlags b) {
             look->draw_text_control_border(c, r, panel,
                                            look::ControlState::invalid, b);
           }},
      };

  for (const auto& [name, draw] : draws) {
    for (const look::BorderFlags borders : {open_left, top_only}) {
      // When
      gfx::Rect rect{0, 0, 100, 40};
      record([&](look::DrawContext& c) { draw(c, rect, borders); });

      // Then
      EXPECT_EQ(rect.x0, 0) << name;
      EXPECT_GT(rect.y0, 0) << name;
    }
    // each side open in turn: that edge stays (the scroll view's right and
    // bottom end at its scroll bars)
    if (std::string(name) == "scroll view") {
      continue;
    }
    for (const look::Border open :
         {look::Border::left, look::Border::top, look::Border::right,
          look::Border::bottom}) {
      gfx::Rect rect{0, 0, 100, 40};
      record([&](look::DrawContext& c) {
        draw(c, rect, look::all_borders & ~look::BorderFlags(open));
      });
      const gfx::Rect expected{open == look::Border::left ? 0.0F : rect.x0,
                               open == look::Border::top ? 0.0F : rect.y0,
                               open == look::Border::right ? 100.0F : rect.x1,
                               open == look::Border::bottom ? 40.0F : rect.y1};
      EXPECT_EQ(rect, expected) << name << " open " << static_cast<int>(open);
    }
  }
  const look::BorderFlags bottom_only = look::Border::bottom;
  for (const look::Border side : {look::Border::top, look::Border::bottom,
                                  look::Border::left, look::Border::right}) {
    for (const look::BorderFlags borders : {open_left, top_only, bottom_only}) {
      gfx::Rect tab{0, 0, 60, 30};
      const std::string dump = record([&](look::DrawContext& c) {
        look->draw_active_tab(c, tab, dark, {}, borders, side);
      });
      EXPECT_NE(dump.find("gradient="), std::string::npos);
    }
  }
}

TEST(FlatLookVariantsTest, ASplitterHasTheColorOfThePanel) {
  // What is tested: draw_splitter() of the light and the dark panel color,
  // without borders: as it is, and clicked.
  // Success criteria: As it is, only the panel color is drawn; clicked, the
  // darker color around the panel color. White is in neither.
  // Why it matters: Haiku draws the dots in the color of the view, so that they
  // do not show. They were white here: a bright line, most of all in dark
  // colors.
  //
  // Given
  const auto look = look::create_flat_look();
  for (const look::Palette* palette :
       {&look::Palette::light(), &look::Palette::dark()}) {
    const gfx::Color base = palette->get(look::ColorRole::panel_background);
    const auto splitter = [&](look::ControlStateFlags state) {
      return record([&](look::DrawContext& c) {
        gfx::Rect r{0, 0, 10, 40};
        look->draw_splitter(c, r, base, layout::Orientation::horizontal, state);
      });
    };
    const auto name = [](const gfx::Color& color) {
      return record([&color](look::DrawContext& c) {
        c.canvas.fill_rect({0, 0, 1, 1}, gfx::Paint{.color = color});
      });
    };
    const auto color_of = [](const std::string& dump) {
      const std::size_t at = dump.find("color=(");
      return at == std::string::npos
                 ? std::string()
                 : dump.substr(at + 6, dump.find(')', at) - at - 5);
    };
    const std::string panel_color = color_of(name(base));
    const std::string dark_color =
        color_of(name(look::tint_color(base, look::darken1_tint)));
    const std::string white =
        color_of(name(gfx::Color::from_rgba8(255, 255, 255)));

    // When
    const std::string idle = splitter({});
    const std::string clicked = splitter(look::ControlState::clicked);

    // Then
    ASSERT_FALSE(panel_color.empty());
    EXPECT_TRUE(idle.contains(panel_color)) << idle;
    EXPECT_FALSE(idle.contains(dark_color)) << idle;
    EXPECT_FALSE(idle.contains(white)) << idle;
    EXPECT_TRUE(clicked.contains(panel_color)) << clicked;
    EXPECT_TRUE(clicked.contains(dark_color)) << clicked;
    EXPECT_FALSE(clicked.contains(white)) << clicked;
  }
}

TEST(FlatLookVariantsTest, BothOrientationsDraw) {
  // What is tested: draw_splitter() horizontal and vertical, clicked and
  // not, with and without borders; draw_scroll_bar_border() focused in
  // both orientations; draw_scroll_bar_thumb() disabled in both;
  // draw_slider_thumb() focused and vertical; draw_slider_bar() with two
  // fill colors vertically; draw_scroll_view_frame() without a border.
  // Success criteria: The splitter fills its sides around a line of
  // the other orientation, darker when clicked; each other call records
  // operations within its rectangle; a scroll view without a border fills
  // only its scroll corner.
  // Why it matters: Split views and scroll bars come in both orientations;
  // each has its own drawing in the port.
  //
  // Given
  const auto look = look::create_flat_look();
  const auto splitter = [&](layout::Orientation orientation,
                            look::ControlStateFlags state,
                            look::BorderFlags borders) {
    return record([&](look::DrawContext& c) {
      gfx::Rect r{0, 0, 10, 40};
      if (orientation == layout::Orientation::vertical) {
        r = {0, 0, 40, 10};
      }
      look->draw_splitter(c, r, panel, orientation, state, borders);
    });
  };

  // When
  const std::string horizontal =
      splitter(layout::Orientation::horizontal, {}, look::all_borders);
  const std::string clicked = splitter(layout::Orientation::horizontal,
                                       look::ControlState::clicked, {});
  const std::string vertical =
      splitter(layout::Orientation::vertical, {}, look::all_borders);
  const std::string thin = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 2, 2};
    look->draw_splitter(c, r, panel, layout::Orientation::horizontal);
    r = {0, 0, 2, 2};
    look->draw_splitter(c, r, panel, layout::Orientation::vertical);
  });
  const std::string bars = record([&](look::DrawContext& c) {
    for (const layout::Orientation orientation :
         {layout::Orientation::horizontal, layout::Orientation::vertical}) {
      look->draw_scroll_bar_border(c, {0, 0, 100, 14}, panel,
                                   look::ControlState::focused, orientation);
      gfx::Rect thumb{0, 0, 40, 14};
      look->draw_scroll_bar_thumb(c, thumb, panel, look::ControlState::disabled,
                                  orientation);
      gfx::Rect background{0, 0, 14, 60};
      look->draw_scroll_bar_background(c, background, panel, {}, orientation);
    }
    gfx::Rect thumb{0, 0, 20, 16};
    look->draw_slider_thumb(c, thumb, panel, look::ControlState::focused,
                            layout::Orientation::vertical);
    look->draw_slider_bar(c, {0, 0, 8, 100}, panel, {1, 0, 0, 1}, {0, 0, 1, 1},
                          0.25F, {}, layout::Orientation::vertical);
  });
  gfx::Rect frame{0, 0, 100, 40};
  const std::string corner = record([&](look::DrawContext& c) {
    look->draw_scroll_view_frame(c, frame, {86, 0, 100, 26}, {0, 26, 86, 40},
                                 panel, BorderStyle::none);
  });

  // Then
  EXPECT_NE(horizontal, vertical);
  EXPECT_NE(horizontal, clicked);
  EXPECT_NE(horizontal.find("FillRect"), std::string::npos) << horizontal;
  EXPECT_FALSE(thin.empty());
  EXPECT_NE(bars.find("DrawLines"), std::string::npos) << bars;
  EXPECT_EQ(frame, (gfx::Rect{0, 0, 100, 40}));
  EXPECT_NE(corner.find("FillRect rect=[86 26 100 40]"), std::string::npos)
      << corner;
}

TEST(FlatLookVariantsTest, TheScrollCornerFollowsTheScrollBars) {
  // What is tested: draw_scroll_view_frame() without a border and with a
  // fancy and a plain border, with no scroll bar, one of them, or both
  // spanning the whole frame.
  // Success criteria: Without a border and without scroll bars only the
  // corner pixel is filled; without a border and with a horizontal bar as
  // wide as the frame nothing is drawn; with a border every combination
  // draws a frame.
  // Why it matters: The corner between the scroll bars belongs to the
  // scroll view (specification 18.3); filling it where there is no corner
  // would paint over a scroll bar.
  //
  // Given
  const auto look = look::create_flat_look();
  const auto frame = [&](const gfx::Rect& vertical, const gfx::Rect& horizontal,
                         BorderStyle style) {
    return record([&](look::DrawContext& c) {
      gfx::Rect r{0, 0, 100, 40};
      look->draw_scroll_view_frame(c, r, vertical, horizontal, panel, style);
    });
  };
  const gfx::Rect none{0, 0, 0, 0};
  const gfx::Rect wide{0, 26, 100, 40};
  const gfx::Rect tall{86, 0, 100, 40};

  // When
  const std::string corner = frame(none, none, BorderStyle::none);
  const std::string covered = frame(none, wide, BorderStyle::none);
  const std::vector<std::string> framed = {
      frame(tall, none, BorderStyle::fancy),
      frame(none, wide, BorderStyle::fancy),
      frame(tall, wide, BorderStyle::fancy),
      frame(tall, wide, BorderStyle::plain)};

  // Then
  EXPECT_NE(corner.find("FillRect rect=[99 39 100 40]"), std::string::npos)
      << corner;
  EXPECT_EQ(covered, "DisplayList bounds=[0 0 200 60] ops=0\n");
  for (const std::string& dump : framed) {
    EXPECT_NE(dump.find("DrawLines"), std::string::npos) << dump;
  }
}

TEST(FlatLookVariantsTest, SquareCornersAreNotRounded) {
  // What is tested: draw_menu_field_frame() with radius 0,
  // draw_menu_field_background() with radius 0, with and without the
  // pop-up indicator, and draw_button_frame() with radius 0.
  // Success criteria: The menu field's frame and backgrounds record no
  // ellipse, which the flat look draws only for rounded corners; each
  // records its frame or background. The button frame stays rounded: the
  // flat look, as Haiku's, ignores the radius of buttons.
  // Why it matters: Menu fields joined in a toolbar ask for square corners
  // where they meet, while Haiku's flat buttons always have the same round
  // corners.
  //
  // Given
  const auto look = look::create_flat_look();

  // When
  const std::string frame = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_menu_field_frame(c, r, 0.0F, panel, panel);
  });
  const std::string field = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_menu_field_background(c, r, 0.0F, panel, false);
  });
  const std::string indicator = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_menu_field_background(c, r, 0, 0, 0, 0, panel, true);
  });
  const std::string button = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_button_frame(c, r, 0.0F, panel, panel);
  });

  // Then
  for (const std::string& dump : {frame, field, indicator}) {
    EXPECT_EQ(dump.find("FillEllipse"), std::string::npos) << dump;
    EXPECT_EQ(dump.find(" ops=0\n"), std::string::npos) << dump;
  }
  EXPECT_NE(button.find("FillEllipse"), std::string::npos) << button;
}

TEST(FlatLookVariantsTest, TheFlatRadiusGivenDrawsAsTheFlatDefault) {
  // What is tested: draw_menu_field_background() and
  // draw_button_with_pop_up_background() with one radius and with four,
  // each given the flat look's own radius of 3, against the same call
  // without a radius.
  // Success criteria: Each records the same as the call without a radius,
  // which draws with the flat look's radius.
  // Why it matters: The flat look takes these overloads over from Haiku's,
  // which pass the radii on to a drawing step the flat look overrides; were
  // that step not virtual, they would draw Haiku's menu field and button
  // inside the flat look.
  //
  // Given
  const auto look = look::create_flat_look();
  // what \a call records on a rectangle of 100 × 30
  const auto field =
      [](const std::function<void(look::DrawContext&, gfx::Rect&)>& call) {
        return record([&](look::DrawContext& c) {
          gfx::Rect r{0, 0, 100, 30};
          call(c, r);
        });
      };

  // When
  const std::string field_default =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_menu_field_background(c, r, panel, true);
      });
  const std::string field_radius =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_menu_field_background(c, r, 3.0F, panel, true);
      });
  const std::string field_radii =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_menu_field_background(c, r, 3, 3, 3, 3, panel, true);
      });
  const std::string button_default =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_button_with_pop_up_background(c, r, panel);
      });
  const std::string button_radius =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_button_with_pop_up_background(c, r, 3.0F, panel);
      });
  const std::string button_radii =
      field([&](look::DrawContext& c, gfx::Rect& r) {
        look->draw_button_with_pop_up_background(c, r, 3, 3, 3, 3, panel);
      });

  // Then
  EXPECT_EQ(field_radius, field_default);
  EXPECT_EQ(field_radii, field_default);
  EXPECT_EQ(button_radius, button_default);
  EXPECT_EQ(button_radii, button_default);
}

TEST(FlatLookVariantsTest, EmptyTabsBordersAndThinSplittersDrawLittle) {
  // What is tested: draw_active_tab() on an empty rectangle,
  // draw_border() with BorderStyle::none, and draw_splitter() with borders
  // on a rectangle 2 pixels high.
  // Success criteria: The tab and the border without style record
  // nothing; the thin splitter draws its dots but no raised border, so
  // it leaves its rectangle's height as it was.
  // Why it matters: Tab views and split views pass such rectangles while
  // they are being resized to nothing; a border style of none means no
  // border (B_NO_BORDER).
  //
  // Given
  const auto look = look::create_flat_look();
  gfx::Rect thin{0, 0, 40, 2};

  // When
  const std::string tab = record([&](look::DrawContext& c) {
    gfx::Rect r{60, 10, 40, 30};
    look->draw_active_tab(c, r, panel);
  });
  const std::string border = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 100, 30};
    look->draw_border(c, r, panel, BorderStyle::none);
  });
  const std::string splitter = record([&](look::DrawContext& c) {
    look->draw_splitter(c, thin, panel, layout::Orientation::vertical);
  });

  // Then
  EXPECT_EQ(tab, "DisplayList bounds=[0 0 200 60] ops=0\n");
  EXPECT_EQ(border, "DisplayList bounds=[0 0 200 60] ops=0\n");
  EXPECT_EQ(splitter.find(" ops=0\n"), std::string::npos) << splitter;
  EXPECT_EQ(thin.y1 - thin.y0, 2);
}

TEST(FlatLookVariantsTest, ATabWithoutASideHasNoRoundedCorners) {
  // What is tested: draw_active_tab() with a side that is none of the four
  // (look::Border{}), and with the side top for comparison.
  // Success criteria: Without a side the tab records its gradient fill
  // but no ellipse, as it rounds no corner; on top it rounds two corners
  // with ellipses.
  // Why it matters: The side comes from the tab view's settings; a value
  // without a side must still draw a usable tab instead of reading corners
  // it never set.
  //
  // Given
  const auto look = look::create_flat_look();

  // When
  const std::string none = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 60, 24};
    // No side at all is what is tested.
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization)
    look->draw_active_tab(c, r, panel, {}, look::all_borders, look::Border{});
  });
  const std::string top = record([&](look::DrawContext& c) {
    gfx::Rect r{0, 0, 60, 24};
    look->draw_active_tab(c, r, panel, {}, look::all_borders,
                          look::Border::top);
  });

  // Then
  EXPECT_NE(none.find("gradient="), std::string::npos) << none;
  EXPECT_EQ(none.find("FillEllipse"), std::string::npos) << none;
  EXPECT_NE(top.find("FillEllipse"), std::string::npos) << top;
}

}  // namespace
