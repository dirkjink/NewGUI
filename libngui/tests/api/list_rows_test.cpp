// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The rows of lists by the look (specification 18.17): a look that draws the
// selected rows itself (ControlLook::list_rows_by_look(),
// draw_list_row(), list_item_text_color()), by the kind of list, and the
// latches of outline lists (draw_list_latch()), for
// ListView, OutlineListView and ColumnListView; the rows' height and text
// inset and the column titles by the look (interface version 14); and the
// defaults, which draw as Haiku.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// A row background or a latch the look drew.
struct Row {
  gfx::Rect rect;
  look::ControlStateFlags flags;
  look::ListKind kind;
};
struct Latch {
  gfx::Rect rect;
  bool expanded;
  look::ControlStateFlags flags;
};
std::vector<Row>& drawn_rows() {
  static std::vector<Row> value;
  return value;
}
std::vector<Latch>& drawn_latches() {
  static std::vector<Latch> value;
  return value;
}
std::vector<look::ControlStateFlags>& text_colors() {
  static std::vector<look::ControlStateFlags> value;
  return value;
}

// The color a RowsLook gives the text of a selected row with the focus.
constexpr gfx::Color focused_text{1, 0, 0, 1};

// What a SidebarLook was asked.
std::vector<look::ListKind>& text_kinds() {
  static std::vector<look::ListKind> value;
  return value;
}
std::vector<look::ListKind>& latch_kinds() {
  static std::vector<look::ListKind> value;
  return value;
}
std::vector<gfx::Color>& latch_bases() {
  static std::vector<gfx::Color> value;
  return value;
}

// The background a SidebarLook gives a sidebar, green.
constexpr gfx::Color sidebar_background{0, 1, 0, 1};

// A RowsLook that gives sidebars a green background and records the kinds
// of list it is asked the text color and latch of into text_kinds and
// latch_kinds, the latch's base into latch_bases.
class SidebarLook;

// A look that draws the selected rows and the latches itself; it records
// them into drawn_rows, drawn_latches and text_colors and fills a row with a
// rounded rectangle of radius 3.
class RowsLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "rows",
            .display_name = "Rows",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool list_rows_by_look() const override { return true; }

  void draw_list_row(look::DrawContext& context, gfx::Rect row,
                     const gfx::Color& /*base*/, look::ControlStateFlags flags,
                     look::ListKind kind) const override {
    drawn_rows().push_back({.rect = row, .flags = flags, .kind = kind});
    if (flags.has(look::ControlState::activated)) {
      context.canvas.fill_rrect({.rect = row, .radii = gfx::Radii::uniform(3)},
                                {.color = {0, 0, 1, 1}});
    }
  }

  gfx::Color list_item_text_color(const look::Palette& palette,
                                  look::ControlStateFlags flags,
                                  look::ListKind /*kind*/) const override {
    text_colors().push_back(flags);
    if (flags.has(look::ControlState::activated) &&
        flags.has(look::ControlState::focused)) {
      return focused_text;
    }
    return palette.get(look::ColorRole::list_item_text);
  }

  void draw_list_latch(look::DrawContext& /*context*/, gfx::Rect rect,
                       const gfx::Color& /*base*/, bool expanded,
                       look::ControlStateFlags flags,
                       look::ListKind /*kind*/) const override {
    drawn_latches().push_back(
        {.rect = rect, .expanded = expanded, .flags = flags});
  }
};

class SidebarLook : public RowsLook {
 public:
  look::LookInfo info() const override {
    return {.id = "sidebar",
            .display_name = "Sidebar",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<gfx::Color> list_background(
      const look::Palette& /*palette*/, look::ListKind kind) const override {
    if (kind == look::ListKind::sidebar_list ||
        kind == look::ListKind::sidebar_outline) {
      return sidebar_background;
    }
    return std::nullopt;
  }

  gfx::Color list_item_text_color(const look::Palette& palette,
                                  look::ControlStateFlags flags,
                                  look::ListKind kind) const override {
    text_kinds().push_back(kind);
    return RowsLook::list_item_text_color(palette, flags, kind);
  }

  void draw_list_latch(look::DrawContext& context, gfx::Rect rect,
                       const gfx::Color& base, bool expanded,
                       look::ControlStateFlags flags,
                       look::ListKind kind) const override {
    latch_kinds().push_back(kind);
    latch_bases().push_back(base);
    RowsLook::draw_list_latch(context, rect, base, expanded, flags, kind);
  }
};

// A RowsLook that places an outline row's latch 20 + 30 per level in, 2
// below the row's top, 10 x 12, and the item from 50 + 30 per level; it
// records the kinds it is asked for into layout_kinds.
std::vector<look::ListKind>& layout_kinds() {
  static std::vector<look::ListKind> value;
  return value;
}
class LayoutLook : public RowsLook {
 public:
  look::LookInfo info() const override {
    return {.id = "layout",
            .display_name = "Layout",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::OutlineRowLayout outline_row(const text::TextSystem& /*text*/,
                                     gfx::Rect row, std::int32_t level,
                                     look::ListKind kind) const override {
    layout_kinds().push_back(kind);
    const float in = 30.0F * static_cast<float>(level);
    return {
        .latch = {row.x0 + 20 + in, row.y0 + 2, row.x0 + 30 + in, row.y0 + 14},
        .content_left = row.x0 + 50 + in};
  }
};

// A string item that records the left edge of the frame it is drawn in.
class EdgeItem : public widgets::StringItem {
 public:
  using widgets::StringItem::StringItem;

  void draw_item(View* owner, look::DrawContext& context, gfx::Rect frame,
                 const gfx::Color& text_color, bool complete) override {
    left = frame.x0;
    widgets::StringItem::draw_item(owner, context, frame, text_color, complete);
  }

  float left = -1;
};

// An outline list whose latch rectangles the test can ask for.
class Outline : public widgets::OutlineListView {
 public:
  using widgets::OutlineListView::latch_rect;
  using widgets::OutlineListView::OutlineListView;
};

// What a MetricsLook was asked or drew.
struct TitleBackground {
  gfx::Rect rect;
  look::ControlStateFlags flags;
};
struct Separator {
  gfx::Rect rect;
  layout::Orientation orientation;
};
struct Indicator {
  gfx::Rect rect;
  bool ascending;
  bool primary;
};
std::vector<look::ListKind>& inset_kinds() {
  static std::vector<look::ListKind> value;
  return value;
}
std::vector<TitleBackground>& title_backgrounds() {
  static std::vector<TitleBackground> value;
  return value;
}
std::vector<Separator>& separators() {
  static std::vector<Separator> value;
  return value;
}
std::vector<Indicator>& indicators() {
  static std::vector<Indicator> value;
  return value;
}

// A look with rows at least 30 high, their text 20 from the left (7 in an
// outline list), titles at least 40 high and the sort indicator 10 square,
// 5 from the right and 2 from the top; it records what it is asked into
// inset_kinds, title_backgrounds, separators and indicators, and wants the
// sorted title bold.
class MetricsLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "metrics",
            .display_name = "Metrics",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  float list_row_height(float height) const override {
    return std::max(height, 30.0F);
  }

  float list_row_text_inset(const text::TextSystem& /*text*/,
                            look::ListKind kind) const override {
    inset_kinds().push_back(kind);
    return kind == look::ListKind::outline ? 7.0F : 20.0F;
  }

  float column_title_height(float height) const override {
    return std::max(height, 40.0F);
  }

  void draw_column_title_background(
      look::DrawContext& /*context*/, gfx::Rect rect,
      const gfx::Color& /*base*/,
      look::ControlStateFlags flags) const override {
    title_backgrounds().push_back({.rect = rect, .flags = flags});
  }

  void draw_column_title_separator(
      look::DrawContext& /*context*/, gfx::Rect rect,
      const gfx::Color& /*line*/, const gfx::Color& /*light*/,
      layout::Orientation orientation) const override {
    separators().push_back({.rect = rect, .orientation = orientation});
  }

  gfx::Rect sort_indicator_frame(gfx::Rect title) const override {
    return {title.x1 - 15, title.y0 + 2, title.x1 - 5, title.y0 + 12};
  }

  void draw_sort_indicator(look::DrawContext& /*context*/, gfx::Rect rect,
                           const gfx::Color& /*base*/, bool ascending,
                           bool primary) const override {
    indicators().push_back(
        {.rect = rect, .ascending = ascending, .primary = primary});
  }

  bool bold_sorted_column_title() const override { return true; }
};

// A string column that records the face of the font it draws its title in.
class FaceColumn : public widgets::StringColumn {
 public:
  using widgets::StringColumn::StringColumn;

  void draw_title(View* owner, look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override {
    bold = context.font != nullptr &&
           context.font->face().has(text::FontFace::bold);
    widgets::StringColumn::draw_title(owner, context, rect, text_color);
  }

  bool bold = false;
};

// \a window in the look \a id, made by \a make.
template <typename Look>
void use_look(Window& window, const char* id) {
  (void)look::LookRegistry::get_default().add(
      id, [] { return std::make_shared<const Look>(); });
  ASSERT_TRUE(window.set_control_look(id).has_value());
}

// \a window in the look "rows".
void use_rows_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("rows", [] { return std::make_shared<const RowsLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("rows").has_value());
}

// \a window activated, as the platform tells it.
void activate(Window& window) {
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
}

// \a view recorded anew, as a dump.
std::string record_of(View& view) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  view.invalidate();
  drawn_rows().clear();
  drawn_latches().clear();
  text_colors().clear();
  return gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

TEST(ListRowsTest, AListLetsTheLookDrawItsSelectedRows) {
  // What is tested: A ListView of 200 x 100 with the items "a", "b" and
  //   "c", "b" selected, in a window whose look draws the rows; recorded
  //   without the focus, then with it in the active window.
  // Success criteria: The look draws the background of each row across the
  //   list's width, as of a ListKind::list, "b"'s with
  //   ControlState::activated, the others without;
  //   with the focus all with ControlState::focused. "b" does not fill its
  //   own frame; its text has the look's color for a selected row with the
  //   focus, red, only with the focus.
  // Why it matters: macOS shows a selected row inset and rounded, in the
  //   accent with the focus and gray without; only the list knows the whole
  //   row and its focus.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 200}, "list");
  use_rows_look(window);
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 200, 100}, "list")));
  for (const char* name : {"a", "b", "c"}) {
    (void)list->add_item(std::make_unique<widgets::StringItem>(name));
  }
  list->select(1);
  const gfx::Rect b_row = list->item_frame(1);

  // When
  const std::string unfocused = record_of(*list);
  const std::vector<Row> rows = drawn_rows();
  const std::vector<look::ControlStateFlags> colors = text_colors();
  activate(window);
  list->make_focus(true);
  const std::string focused = record_of(*list);

  // Then
  ASSERT_EQ(rows.size(), 3U);
  EXPECT_EQ(rows[1].kind, look::ListKind::list);
  EXPECT_EQ(rows[1].rect, b_row);
  EXPECT_TRUE(rows[1].flags.has(look::ControlState::activated));
  EXPECT_FALSE(rows[0].flags.has(look::ControlState::activated));
  EXPECT_FALSE(rows[1].flags.has(look::ControlState::focused));
  ASSERT_EQ(colors.size(), 3U);
  EXPECT_TRUE(colors[1].has(look::ControlState::activated));
  EXPECT_EQ(unfocused.find(std::format("FillRect rect=[{} {} {} {}]", b_row.x0,
                                       b_row.y0, b_row.x1, b_row.y1)),
            std::string::npos)
      << unfocused;
  ASSERT_EQ(drawn_rows().size(), 3U);
  EXPECT_TRUE(drawn_rows()[1].flags.has(look::ControlState::focused));
  EXPECT_TRUE(drawn_rows()[0].flags.has(look::ControlState::focused));
  EXPECT_NE(focused.find("color=(1 0 0 1)"), std::string::npos) << focused;
  EXPECT_EQ(unfocused.find("color=(1 0 0 1)"), std::string::npos) << unfocused;
}

TEST(ListRowsTest, ASidebarIsAKindOfListOfItsOwn) {
  // What is tested: A ListView with "a" and "b", "b" selected, and a
  //   OutlineListView with "o" and its child "o1", both marked as
  //   sidebars (set_sidebar(true)), in a window whose look gives sidebars a
  //   green background; recorded once; then the list unmarked and recorded
  //   again.
  // Success criteria: Marked, the list is of ListKind::sidebar_list, the
  //   outline list of sidebar_outline (look_kind(), is_sidebar()); the look
  //   draws their rows, colors their text and draws the latch as of these
  //   kinds, the latch on the green; the list fills its whole area green
  //   before its rows. Unmarked, the list is of ListKind::list again and
  //   fills nothing green. Not marked by default.
  // Why it matters: macOS draws its source list (a window's sidebar) with
  //   a tinted background, an inset and rounded selection, its text and
  //   latches in other colors than in a table or an outline view; only the
  //   application knows a list is one.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 300}, "sidebar");
  use_look<SidebarLook>(window, "sidebar");
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 200, 100}, "list")));
  for (const char* name : {"a", "b"}) {
    (void)list->add_item(std::make_unique<widgets::StringItem>(name));
  }
  list->select(1);
  auto* outline = dynamic_cast<Outline*>(window.add_child(
      std::make_unique<Outline>(gfx::Rect{0, 150, 200, 250}, "outline")));
  auto o = std::make_unique<widgets::StringItem>("o");
  widgets::ListItem* o_item = o.get();
  (void)outline->add_item(std::move(o));
  (void)outline->add_under(std::make_unique<widgets::StringItem>("o1", 1),
                           o_item);
  const bool marked_at_first = list->is_sidebar();

  // When
  list->set_sidebar(true);
  outline->set_sidebar(true);
  text_kinds().clear();
  const std::string list_dump = record_of(*list);
  const std::vector<Row> list_rows = drawn_rows();
  const std::vector<look::ListKind> list_text = text_kinds();
  text_kinds().clear();
  latch_kinds().clear();
  latch_bases().clear();
  (void)record_of(*outline);
  const std::vector<Row> outline_rows = drawn_rows();
  const std::vector<look::ListKind> outline_text = text_kinds();
  list->set_sidebar(false);
  const std::string plain_dump = record_of(*list);

  // Then
  EXPECT_FALSE(marked_at_first);
  EXPECT_FALSE(list->is_sidebar());
  EXPECT_TRUE(outline->is_sidebar());
  EXPECT_EQ(outline->look_kind(), look::ListKind::sidebar_outline);
  EXPECT_EQ(list->look_kind(), look::ListKind::list);
  ASSERT_EQ(list_rows.size(), 2U);
  EXPECT_EQ(list_rows[1].kind, look::ListKind::sidebar_list);
  EXPECT_EQ(list_text,
            (std::vector<look::ListKind>{look::ListKind::sidebar_list,
                                         look::ListKind::sidebar_list}));
  EXPECT_NE(list_dump.find("FillRect rect=[0 0 200 100] color=(0 1 0 1)"),
            std::string::npos)
      << list_dump;
  EXPECT_LT(list_dump.find("color=(0 1 0 1)"), list_dump.find("FillRRect"))
      << list_dump;
  ASSERT_EQ(outline_rows.size(), 2U);
  EXPECT_EQ(outline_rows[0].kind, look::ListKind::sidebar_outline);
  EXPECT_EQ(outline_text,
            (std::vector<look::ListKind>{look::ListKind::sidebar_outline,
                                         look::ListKind::sidebar_outline}));
  EXPECT_EQ(latch_kinds(),
            (std::vector<look::ListKind>{look::ListKind::sidebar_outline}));
  EXPECT_EQ(latch_bases(), (std::vector<gfx::Color>{sidebar_background}));
  EXPECT_EQ(plain_dump.find("color=(0 1 0 1)"), std::string::npos)
      << plain_dump;
  EXPECT_EQ(drawn_rows().size(), 2U);
  EXPECT_EQ(drawn_rows()[1].kind, look::ListKind::list);
}

TEST(ListRowsTest, ASidebarLooksLikeAListInHaikusLook) {
  // What is tested: The base ControlLook's hooks of interface version 19,
  //   in a look that overrides none of them (the stub): list_background()
  //   for each kind of list, list_item_text_color() and draw_list_latch() for a
  //   sidebar.
  // Success criteria: No background of its own for any kind (the list's
  //   view color); the text color of a selected row is
  //   list_selected_item_text; the latch is drawn as that of a
  //   ListKind::outline.
  // Why it matters: A sidebar in Haiku's look, or in a look that knows
  //   nothing of sidebars, is drawn as any list (L8: new methods keep the
  //   behavior of the older ones by default).
  //
  // Given
  const StubLook look;
  const look::Palette palette = look::Palette::current();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const auto latch = [&](look::ListKind kind) {
    gfx::Canvas canvas({0, 0, 100, 100});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    look.draw_list_latch(context, {10, 10, 22, 22}, {1, 1, 1, 1}, true, {},
                         kind);
    return gfx::dump_text(*canvas.finish());
  };

  // When
  std::vector<bool> backgrounds;
  for (const look::ListKind kind :
       {look::ListKind::list, look::ListKind::outline, look::ListKind::columns,
        look::ListKind::sidebar_list, look::ListKind::sidebar_outline}) {
    backgrounds.push_back(look.list_background(palette, kind).has_value());
  }
  const gfx::Color selected = look.list_item_text_color(
      palette, look::ControlStateFlags(look::ControlState::activated),
      look::ListKind::sidebar_list);
  const std::string sidebar_latch = latch(look::ListKind::sidebar_outline);
  const std::string outline_latch = latch(look::ListKind::outline);

  // Then
  EXPECT_EQ(backgrounds, (std::vector<bool>(5, false)));
  EXPECT_EQ(selected, palette.get(look::ColorRole::list_selected_item_text));
  EXPECT_EQ(sidebar_latch, outline_latch);
  EXPECT_FALSE(sidebar_latch.empty());
}

TEST(ListRowsTest, TheLookPlacesAnOutlineRowsLatchAndItem) {
  // What is tested: A OutlineListView of 200 x 100 with "a" (expanded,
  //   with the child "a1") and "b", in a window whose look places the
  //   latch 20 + 30 per level in, 2 below the row's top, 10 x 12, and the
  //   item from 50 + 30 per level; recorded, then pressed in "a"'s latch;
  //   the same list marked as a sidebar.
  // Success criteria: latch_rect() of "a"'s row is the look's; the latch is
  //   drawn there; "a" and "b" are drawn from 50, "a1" from 80; the press
  //   collapses "a". The look is asked with ListKind::outline, as a sidebar
  //   with sidebar_outline.
  // Why it matters: macOS's outline views put the chevron 18 points in and
  //   indent each level by 13; Haiku's latch and indent follow the font's
  //   size and the item spacing.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 200}, "layout");
  use_look<LayoutLook>(window, "layout");
  auto* list = dynamic_cast<Outline*>(window.add_child(
      std::make_unique<Outline>(gfx::Rect{0, 0, 200, 100}, "outline")));
  auto a = std::make_unique<EdgeItem>("a");
  EdgeItem* a_item = a.get();
  (void)list->add_item(std::move(a));
  auto a1 = std::make_unique<EdgeItem>("a1", 1);
  const EdgeItem* a1_item = a1.get();
  (void)list->add_under(std::move(a1), a_item);
  auto b = std::make_unique<EdgeItem>("b");
  const EdgeItem* b_item = b.get();
  (void)list->add_item(std::move(b));
  const gfx::Rect a_row = list->item_frame(0);

  // When
  layout_kinds().clear();
  (void)record_of(*list);
  const std::vector<Latch> latches = drawn_latches();
  const std::vector<look::ListKind> kinds = layout_kinds();
  const gfx::Rect latch = list->latch_rect(a_row, 0);
  list->mouse_down({25, a_row.y0 + 8});
  const bool collapsed = !a_item->is_expanded();
  list->set_sidebar(true);
  layout_kinds().clear();
  (void)record_of(*list);

  // Then
  EXPECT_EQ(latch, (gfx::Rect{20, a_row.y0 + 2, 30, a_row.y0 + 14}));
  ASSERT_EQ(latches.size(), 1U);
  EXPECT_EQ(latches[0].rect, latch);
  EXPECT_EQ(a_item->left, 50);
  EXPECT_EQ(a1_item->left, 80);
  EXPECT_EQ(b_item->left, 50);
  EXPECT_TRUE(collapsed);
  ASSERT_FALSE(kinds.empty());
  EXPECT_EQ(kinds.front(), look::ListKind::outline);
  ASSERT_FALSE(layout_kinds().empty());
  EXPECT_EQ(layout_kinds().front(), look::ListKind::sidebar_outline);
}

TEST(ListRowsTest, AnOutlineRowIsLaidOutAsHaikusByDefault) {
  // What is tested: The base ControlLook's outline_row() (the stub's) for a
  //   row (0, 10, 200, 30) at levels 0 and 2, with fixed metrics (font
  //   size 12).
  // Success criteria: The latch is 13 square, level times
  //   default_item_spacing() in, (20 - 1) / 2 - 6 below the row's top; the
  //   item begins at the latch's right edge less 1.
  // Why it matters: Haiku's BOutlineListView::LatchRect() and DrawItem()
  //   place them so; a look that does not override outline_row() keeps that
  //   (L8).
  //
  // Given
  const StubLook look;
  const FixedTextSystem text;
  const float spacing = look.default_item_spacing(text);

  // When
  const look::OutlineRowLayout top =
      look.outline_row(text, {0, 10, 200, 30}, 0, look::ListKind::outline);
  const look::OutlineRowLayout deep = look.outline_row(
      text, {0, 10, 200, 30}, 2, look::ListKind::sidebar_outline);

  // Then
  EXPECT_EQ(top.latch, (gfx::Rect{0, 13.5F, 13, 26.5F}));
  EXPECT_EQ(top.content_left, 12);
  EXPECT_EQ(deep.latch,
            (gfx::Rect{2 * spacing, 13.5F, (2 * spacing) + 13, 26.5F}));
  EXPECT_EQ(deep.content_left, (2 * spacing) + 12);
}

TEST(ListRowsTest, AnOutlineListsRowsIncludeItsLatches) {
  // What is tested: A OutlineListView of 200 x 100 with "a" (expanded,
  //   its child "a1" selected) and "b" (collapsed, with a child), in a
  //   window whose look draws rows and latches.
  // Success criteria: The look draws "a"'s latch expanded, "b"'s collapsed,
  //   each at latch_rect() of its row; "a1"'s row background, of a
  //   ListKind::outline, begins at the list's left edge, before the
  //   latches' column.
  // Why it matters: macOS's outline views draw the disclosure as a chevron
  //   and the selection under it, across the whole row.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 200}, "outline");
  use_rows_look(window);
  auto* list = dynamic_cast<Outline*>(window.add_child(
      std::make_unique<Outline>(gfx::Rect{0, 0, 200, 100}, "outline")));
  auto a = std::make_unique<widgets::StringItem>("a");
  widgets::ListItem* a_item = a.get();
  (void)list->add_item(std::move(a));
  (void)list->add_under(std::make_unique<widgets::StringItem>("a1", 1), a_item);
  auto b = std::make_unique<widgets::StringItem>("b");
  widgets::ListItem* b_item = b.get();
  (void)list->add_item(std::move(b));
  (void)list->add_under(std::make_unique<widgets::StringItem>("b1", 1), b_item);
  list->collapse(b_item);
  list->select(1);

  // When
  (void)record_of(*list);

  // Then
  ASSERT_EQ(drawn_latches().size(), 2U);
  EXPECT_TRUE(drawn_latches()[0].expanded);
  EXPECT_FALSE(drawn_latches()[1].expanded);
  EXPECT_EQ(drawn_latches()[0].rect, list->latch_rect(list->item_frame(0), 0));
  ASSERT_EQ(drawn_rows().size(), 3U);
  EXPECT_EQ(drawn_rows()[1].kind, look::ListKind::outline);
  EXPECT_TRUE(drawn_rows()[1].flags.has(look::ControlState::activated));
  EXPECT_EQ(drawn_rows()[1].rect.x0, 0);
  EXPECT_EQ(drawn_rows()[1].rect.x1, 200);
}

TEST(ListRowsTest, AColumnListLetsTheLookDrawItsRowsAndLatches) {
  // What is tested: A ColumnListView of 300 x 200 with a column "Name",
  //   the rows "a" (with the child "a1", collapsed) and "b", "b" selected,
  //   in a window whose look draws rows and latches; recorded without and
  //   with the focus in the active window.
  // Success criteria: The look draws the background of each shown row, of a
  //   ListKind::columns, "b" with ControlState::activated, with the focus
  //   also Focused; it draws
  //   "a"'s latch collapsed; the text color of "b" comes from the look.
  // Why it matters: A list with columns is a macOS table; its selection and
  //   disclosure follow the same look as the other lists.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "columns");
  use_rows_look(window);
  auto* list = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
          ViewFlag::navigable)));
  list->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  const auto row = [](std::string_view name) {
    auto made = std::make_unique<widgets::Row>();
    (void)made->set_field(std::make_unique<widgets::StringField>(name), 0);
    return made;
  };
  auto a = row("a");
  widgets::Row* a_row = a.get();
  ASSERT_TRUE(list->add_row(std::move(a)));
  ASSERT_TRUE(list->add_row(row("a1"), a_row));
  auto b = row("b");
  widgets::Row* b_row = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  list->add_to_selection(b_row);

  // When
  (void)record_of(*list);
  const std::vector<Row> rows = drawn_rows();
  const std::vector<Latch> latches = drawn_latches();
  const std::vector<look::ControlStateFlags> colors = text_colors();
  activate(window);
  list->make_focus(true);
  (void)record_of(*list);

  // Then
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[1].kind, look::ListKind::columns);
  EXPECT_FALSE(rows[0].flags.has(look::ControlState::activated));
  EXPECT_TRUE(rows[1].flags.has(look::ControlState::activated));
  EXPECT_FALSE(rows[1].flags.has(look::ControlState::focused));
  ASSERT_EQ(latches.size(), 1U);
  EXPECT_FALSE(latches[0].expanded);
  ASSERT_EQ(colors.size(), 2U);
  EXPECT_TRUE(colors[1].has(look::ControlState::activated));
  ASSERT_EQ(drawn_rows().size(), 2U);
  EXPECT_TRUE(drawn_rows()[1].flags.has(look::ControlState::focused));
}

TEST(ListRowsTest, ASelectedRowKnowsWhetherTheNextIsSelectedToo) {
  // What is tested: A ListView with the items "a" to "d", "b" and "c"
  //   selected (multiple selection), and a ColumnListView with the rows
  //   "a" to "c", "b" and "c" selected, in a window whose look draws the
  //   rows.
  // Success criteria: In both, "b" comes with ControlState::selected_below,
  //   "c" (the last selected) and the rows that are not selected without.
  // Why it matters: macOS joins adjacent selected rows (the upper one ends
  //   in a lighter line); the look sees one row at a time and needs to know
  //   whether the next continues the selection (18.17).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "joined");
  use_rows_look(window);
  auto* list = dynamic_cast<widgets::ListView*>(
      window.add_child(std::make_unique<widgets::ListView>(
          gfx::Rect{0, 0, 200, 100}, "list",
          widgets::ListViewType::multiple_selection)));
  for (const char* name : {"a", "b", "c", "d"}) {
    (void)list->add_item(std::make_unique<widgets::StringItem>(name));
  }
  list->select(1, 2);
  auto* columns = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 100, 300, 280}, "columns", follow_left_top,
          ViewFlag::navigable)));
  columns->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  columns->set_selection_mode(widgets::ListViewType::multiple_selection);
  std::vector<widgets::Row*> made;
  for (const char* name : {"a", "b", "c"}) {
    auto row = std::make_unique<widgets::Row>();
    (void)row->set_field(std::make_unique<widgets::StringField>(name), 0);
    made.push_back(row.get());
    ASSERT_TRUE(columns->add_row(std::move(row)));
  }
  columns->add_to_selection(made[1]);
  columns->add_to_selection(made[2]);

  // When
  (void)record_of(*list);
  const std::vector<Row> list_rows = drawn_rows();
  (void)record_of(*columns);
  const std::vector<Row> column_rows = drawn_rows();

  // Then
  ASSERT_EQ(list_rows.size(), 4U);
  EXPECT_FALSE(list_rows[0].flags.has(look::ControlState::selected_below));
  EXPECT_TRUE(list_rows[1].flags.has(look::ControlState::selected_below));
  EXPECT_FALSE(list_rows[2].flags.has(look::ControlState::selected_below));
  EXPECT_TRUE(list_rows[2].flags.has(look::ControlState::activated));
  EXPECT_FALSE(list_rows[3].flags.has(look::ControlState::selected_below));
  ASSERT_EQ(column_rows.size(), 3U);
  EXPECT_FALSE(column_rows[0].flags.has(look::ControlState::selected_below));
  EXPECT_TRUE(column_rows[1].flags.has(look::ControlState::selected_below));
  EXPECT_FALSE(column_rows[2].flags.has(look::ControlState::selected_below));
  EXPECT_TRUE(column_rows[2].flags.has(look::ControlState::activated));
}

TEST(ListRowsTest, TheDefaultsDrawAsHaiku) {
  // What is tested: The defaults of ControlLook (through StubLook):
  //   list_rows_by_look(); draw_list_row() of a row selected and not, and of a
  //   selected row of a column list;
  //   list_item_text_color() selected and not, with and without the focus;
  //   draw_list_latch() expanded and collapsed, pressed, on a light and a
  //   dark base, against draw_arrow_shape() as OutlineListView and
  //   ColumnListView called it.
  // Success criteria: The lists draw the rows themselves; a selected row is
  //   filled with list_selected_background, another not at all, for each
  //   kind of list; the text is
  //   list_selected_item_text when selected, else list_item_text, regardless of
  //   the focus; the latch is the arrow down or right, darkened by
  //   darken4_tint on light (darken_max_tint pressed), lightened by
  //   lighten2_tint on dark (lighten_max_tint pressed).
  // Why it matters: Haiku's looks and applications must draw their lists
  //   unchanged (L8).
  //
  // Given
  const StubLook look;
  const look::Palette palette = look::Palette::light();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const auto dump = [&](auto draw) {
    gfx::Canvas canvas({0, 0, 100, 100});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    draw(context);
    return gfx::dump_text(*canvas.finish());
  };
  const gfx::Color light{0.85F, 0.85F, 0.85F, 1};
  const gfx::Color dark{0.2F, 0.2F, 0.2F, 1};
  const auto latch = [&](const gfx::Color& base, bool expanded, bool pressed) {
    return dump([&](look::DrawContext& context) {
      look.draw_list_latch(
          context, {10, 10, 22, 22}, base, expanded,
          pressed ? look::ControlStateFlags(look::ControlState::clicked)
                  : look::ControlStateFlags{},
          look::ListKind::outline);
    });
  };
  const auto arrow = [&](const gfx::Color& base, look::ArrowDirection direction,
                         float tint) {
    return dump([&](look::DrawContext& context) {
      gfx::Rect rect{10, 10, 22, 22};
      look.draw_arrow_shape(context, rect, base, direction, {}, tint);
    });
  };

  // When
  const std::string selected = dump([&](look::DrawContext& context) {
    look.draw_list_row(context, {0, 0, 100, 20}, light,
                       look::ControlState::activated, look::ListKind::list);
  });
  const std::string plain = dump([&](look::DrawContext& context) {
    look.draw_list_row(context, {0, 0, 100, 20}, light,
                       look::ControlState::focused, look::ListKind::list);
  });
  const std::string of_columns = dump([&](look::DrawContext& context) {
    look.draw_list_row(context, {0, 0, 100, 20}, light,
                       look::ControlState::activated, look::ListKind::columns);
  });

  // Then
  EXPECT_FALSE(look.list_rows_by_look());
  EXPECT_NE(selected.find("FillRect rect=[0 0 100 20]"), std::string::npos)
      << selected;
  EXPECT_EQ(plain.find("Fill"), std::string::npos) << plain;
  EXPECT_EQ(of_columns, selected);
  EXPECT_EQ(look.list_item_text_color(palette, look::ControlState::activated,
                                      look::ListKind::list),
            palette.get(look::ColorRole::list_selected_item_text));
  EXPECT_EQ(
      look.list_item_text_color(
          palette, look::ControlState::activated | look::ControlState::focused,
          look::ListKind::list),
      palette.get(look::ColorRole::list_selected_item_text));
  EXPECT_EQ(look.list_item_text_color(palette, look::ControlState::focused,
                                      look::ListKind::list),
            palette.get(look::ColorRole::list_item_text));
  EXPECT_EQ(latch(light, true, false),
            arrow(light, look::ArrowDirection::down, look::darken4_tint));
  EXPECT_EQ(latch(light, false, false),
            arrow(light, look::ArrowDirection::right, look::darken4_tint));
  EXPECT_EQ(latch(light, false, true),
            arrow(light, look::ArrowDirection::right, look::darken_max_tint));
  EXPECT_EQ(latch(dark, true, false),
            arrow(dark, look::ArrowDirection::down, look::lighten2_tint));
  EXPECT_EQ(latch(dark, true, true),
            arrow(dark, look::ArrowDirection::down, look::lighten_max_tint));
}

TEST(ListRowsTest, TheLooksRowHeightAndTextInsetShapeTheItems) {
  // What is tested: A ListView with the string items "a" and "b" and a
  //   OutlineListView with "c", in a window whose look makes rows at
  //   least 30 high and begins their text 20 from the left (7 in an
  //   outline list); the fixed text system (ascent 9, descent 3,
  //   leading 1) makes an item 17 high, its baseline 12 below its top.
  // Success criteria: The items are 30 high; "a"'s text is drawn at
  //   (20, 18), its baseline 6 lower (half the 13 added, rounded down);
  //   the outline list asks for the inset of ListKind::outline.
  // Why it matters: macOS' rows are 24 points high with the text in the
  //   middle and inset from the selection; without the look's height the
  //   selection of a macOS look becomes a capsule around a line of text.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "metrics");
  use_look<MetricsLook>(window, "metrics");
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 200, 100}, "list")));
  auto* outline = dynamic_cast<widgets::OutlineListView*>(
      window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 100, 200, 200}, "outline")));
  inset_kinds().clear();

  // When
  ASSERT_TRUE(list->add_item(std::make_unique<widgets::StringItem>("a")));
  ASSERT_TRUE(list->add_item(std::make_unique<widgets::StringItem>("b")));
  ASSERT_TRUE(outline->add_item(std::make_unique<widgets::StringItem>("c")));
  const std::vector<look::ListKind> kinds = inset_kinds();
  const std::string recorded = record_of(*list);

  // Then
  EXPECT_EQ(list->item_at(0)->height(), 30.0F);
  EXPECT_EQ(list->item_at(1)->height(), 30.0F);
  EXPECT_EQ(outline->item_at(0)->height(), 30.0F);
  EXPECT_NE(recorded.find("origin=(20 18)"), std::string::npos) << recorded;
  ASSERT_FALSE(kinds.empty());
  EXPECT_EQ(kinds.front(), look::ListKind::list);
  EXPECT_EQ(kinds.back(), look::ListKind::outline);
}

// A look that leaves out the lines between the rows of column lists.
class NoDividersLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "no-dividers",
            .display_name = "No dividers",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool column_row_dividers() const override { return false; }
};

TEST(ListRowsTest, ALookMayLeaveOutTheRowDividers) {
  // What is tested: A ColumnListView with the rows "a" and "b" and red as
  //   its row divider color, its rows recorded in a window of the default
  //   look (column_row_dividers() true) and in one whose look leaves them out.
  // Success criteria: The default look draws a red line below each row
  //   (two); the other draws none.
  // Why it matters: macOS's tables have no lines between their rows;
  //   Haiku's column list draws one below each (18.17).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const auto dividers = [](bool leave_out) {
    Window window({0, 0, 400, 300}, "rows");
    if (leave_out) {
      use_look<NoDividersLook>(window, "no-dividers");
    }
    auto* list = dynamic_cast<widgets::ColumnListView*>(
        window.add_child(std::make_unique<widgets::ColumnListView>(
            gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
            ViewFlag::navigable)));
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
    list->set_color(widgets::ColumnListViewColor::row_divider,
                    gfx::Color{1, 0, 0, 1});
    for (const char* label : {"a", "b"}) {
      auto row = std::make_unique<widgets::Row>();
      (void)row->set_field(std::make_unique<widgets::StringField>(label), 0);
      (void)list->add_row(std::move(row));
    }
    const std::string dump = record_of(*list->scroll_view());
    int count = 0;
    for (std::size_t at = dump.find("color=(1 0 0 1)"); at != std::string::npos;
         at = dump.find("color=(1 0 0 1)", at + 1)) {
      count++;
    }
    return count;
  };

  // When
  const int drawn = dividers(false);
  const int left_out = dividers(true);

  // Then
  EXPECT_EQ(drawn, 2);
  EXPECT_EQ(left_out, 0);
}

TEST(ListRowsTest, AColumnListTakesTheLooksHeightsAndTitles) {
  // What is tested: A ColumnListView of 300 x 200 with the columns "Name"
  //   (sorted by first, ascending) and "Size", the rows "a" and "b", in a
  //   window whose look makes rows at least 30 and titles at least 40
  //   high, draws the titles' background, lines and sort indicator and
  //   wants the sorted title bold; the titles recorded.
  // Success criteria: "b" lies 30 below "a" and is 30 high; the titles are
  //   40 high; the look draws their background in all of them, a vertical
  //   line after each title and the horizontal one below them last, and
  //   one indicator, ascending and primary, where its sort_indicator_frame()
  //   puts it; "Name" is drawn bold, "Size" not.
  // Why it matters: macOS' table header is a plain bar, 28 points high,
  //   with short lines between the titles, a chevron for the sort order
  //   and the sorted title in a heavier weight; Haiku's are buttons.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "titles");
  use_look<MetricsLook>(window, "metrics");
  auto* list = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
          ViewFlag::navigable)));
  auto name_column =
      std::make_unique<FaceColumn>("Name", 100.0F, 20.0F, 400.0F);
  FaceColumn* name = name_column.get();
  auto size_column = std::make_unique<FaceColumn>("Size", 80.0F, 20.0F, 400.0F);
  const FaceColumn* size = size_column.get();
  list->add_column(std::move(name_column), 0);
  list->add_column(std::move(size_column), 1);
  list->set_sorting_enabled(true);
  list->set_sort_column(name, false, true);
  const auto row = [](std::string_view label) {
    auto made = std::make_unique<widgets::Row>();
    (void)made->set_field(std::make_unique<widgets::StringField>(label), 0);
    return made;
  };
  ASSERT_TRUE(list->add_row(row("a")));
  auto b = row("b");
  const widgets::Row* b_row = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  View* titles = list->find_view("titles");
  ASSERT_NE(titles, nullptr);

  // When
  gfx::Rect b_rect{};
  ASSERT_TRUE(list->get_row_rect(b_row, &b_rect));
  title_backgrounds().clear();
  separators().clear();
  indicators().clear();
  (void)record_of(*titles);

  // Then
  EXPECT_EQ(b_rect.y0, 30.0F);
  EXPECT_EQ(b_rect.height(), 30.0F);
  EXPECT_EQ(titles->bounds().height(), 40.0F);
  ASSERT_EQ(title_backgrounds().size(), 1U);
  EXPECT_EQ(title_backgrounds()[0].rect, titles->bounds());
  EXPECT_EQ(title_backgrounds()[0].flags, look::ControlStateFlags{});
  ASSERT_EQ(separators().size(), 3U);
  EXPECT_EQ(separators()[0].orientation, layout::Orientation::vertical);
  EXPECT_EQ(separators()[1].orientation, layout::Orientation::vertical);
  EXPECT_EQ(separators()[2].orientation, layout::Orientation::horizontal);
  EXPECT_EQ(separators()[2].rect, titles->bounds());
  ASSERT_EQ(indicators().size(), 1U);
  EXPECT_TRUE(indicators()[0].ascending);
  EXPECT_TRUE(indicators()[0].primary);
  EXPECT_EQ(indicators()[0].rect.x1, separators()[0].rect.x1 - 5);
  EXPECT_EQ(indicators()[0].rect.width(), 10.0F);
  EXPECT_TRUE(name->bold);
  EXPECT_FALSE(size->bold);
}

TEST(ListRowsTest, TheMetricAndTitleDefaultsAreHaikus) {
  // What is tested: The defaults of interface version 14 (through
  //   StubLook): list_row_height(), list_row_text_inset(),
  //   column_title_height(), draw_column_title_background() plain and pressed,
  //   draw_column_title_separator() vertical and horizontal,
  //   sort_indicator_frame() in wide and narrow titles, draw_sort_indicator()
  //   and bold_sorted_column_title().
  // Success criteria: The heights are those asked; the inset is
  //   default_label_spacing(); the background is draw_button_background(); the
  //   vertical line is a dark and a light pixel column at the right edge
  //   above the last pixel row, the horizontal one the last pixel row in
  //   the dark color; the indicator is 7 pixels square, 4 from the right,
  //   centered, and missing in titles at most 15 wide; it is Haiku's arrow,
  //   darkened by darken4_tint for the first sort column, else
  //   darken2_tint; no title is bold.
  // Why it matters: Haiku's looks and applications must draw their lists
  //   unchanged (L8).
  //
  // Given
  const StubLook look;
  const look::Palette palette = look::Palette::light();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const auto dump = [&](auto draw) {
    gfx::Canvas canvas({0, 0, 120, 40});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    draw(context);
    return gfx::dump_text(*canvas.finish());
  };
  const gfx::Color base{0.85F, 0.85F, 0.85F, 1};
  const gfx::Color line{0.5F, 0.5F, 0.5F, 1};
  const gfx::Color light{1, 1, 1, 1};
  const gfx::Rect title{0, 0, 100, 20};

  // When
  const auto background = [&](look::ControlStateFlags flags) {
    return dump([&](look::DrawContext& context) {
      look.draw_column_title_background(context, title, base, flags);
    });
  };
  const auto button = [&](look::ControlStateFlags flags) {
    return dump([&](look::DrawContext& context) {
      gfx::Rect rect = title;
      static_cast<const look::ControlLook&>(look).draw_button_background(
          context, rect, base, flags);
    });
  };
  const auto separator = [&](layout::Orientation orientation) {
    return dump([&](look::DrawContext& context) {
      look.draw_column_title_separator(context, title, line, light,
                                       orientation);
    });
  };
  const std::string haikus_vertical = dump([&](look::DrawContext& context) {
    context.canvas.fill_rect({99, 0, 100, 19}, {.color = line});
    context.canvas.fill_rect({100, 0, 101, 19}, {.color = light});
  });
  const std::string haikus_horizontal = dump([&](look::DrawContext& context) {
    context.canvas.fill_rect({0, 19, 100, 20}, {.color = line});
  });
  const auto indicator = [&](bool ascending, bool primary) {
    return dump([&](look::DrawContext& context) {
      look.draw_sort_indicator(context, {89, 6, 96, 13}, base, ascending,
                               primary);
    });
  };
  const auto arrow = [&](look::ArrowDirection direction, float tint) {
    return dump([&](look::DrawContext& context) {
      gfx::Rect rect{89, 6, 96, 13};
      look.draw_arrow_shape(context, rect, base, direction, {}, tint);
    });
  };

  // Then
  EXPECT_EQ(look.list_row_height(17), 17.0F);
  EXPECT_EQ(look.list_row_text_inset(text, look::ListKind::list),
            look.default_label_spacing(text));
  EXPECT_EQ(look.list_row_text_inset(text, look::ListKind::outline),
            look.default_label_spacing(text));
  EXPECT_EQ(look.column_title_height(19), 19.0F);
  EXPECT_EQ(background({}), button({}));
  EXPECT_EQ(background(look::ControlState::clicked),
            button(look::ControlState::clicked));
  EXPECT_EQ(separator(layout::Orientation::vertical), haikus_vertical);
  EXPECT_EQ(separator(layout::Orientation::horizontal), haikus_horizontal);
  EXPECT_EQ(look.sort_indicator_frame(title), (gfx::Rect{89, 6, 96, 13}));
  EXPECT_TRUE(look.sort_indicator_frame({0, 0, 15, 20}).is_empty());
  EXPECT_FALSE(look.sort_indicator_frame({0, 0, 16, 20}).is_empty());
  EXPECT_EQ(indicator(true, true),
            arrow(look::ArrowDirection::up, look::darken4_tint));
  EXPECT_EQ(indicator(false, false),
            arrow(look::ArrowDirection::down, look::darken2_tint));
  EXPECT_FALSE(look.bold_sorted_column_title());
}

}  // namespace
