/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


// The rows of lists by the look (specification 18.17): a look that draws the
// selected rows itself (ControlLook::ListRowsByLook(),
// DrawListRowBackground(), ListRowTextColor()), by the kind of list
// (DrawListRow()), and the latches of outline lists (DrawDisclosure()), for
// BListView, BOutlineListView and BColumnListView; and the defaults, which
// draw as Haiku.


#include <ngui/ListView.h>

#include <format>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <ngui/AppDefs.h>
#include <ngui/ColumnListView.h>
#include <ngui/ColumnTypes.h>
#include <ngui/LookRegistry.h>
#include <ngui/Message.h>
#include <ngui/OutlineListView.h>
#include <ngui/Palette.h>
#include <ngui/StringItem.h>
#include <ngui/Window.h>
#include <ngui/gfx/Canvas.h>
#include <ngui/gfx/Dump.h>

#include "look/StubLook.h"
#include "support/FixedTextSystem.h"


namespace {


using namespace ngui;
using namespace ngui::test;


// A row background or a latch the look drew.
struct Row {
	gfx::Rect			rect;
	ControlStateFlags	flags;
	ListKind			kind;
};
struct Latch {
	gfx::Rect			rect;
	bool				expanded;
	ControlStateFlags	flags;
};
std::vector<Row> gRows;
std::vector<Latch> gLatches;
std::vector<ControlStateFlags> gTextColors;


// The color a RowsLook gives the text of a selected row with the focus.
constexpr gfx::Color kFocusedText{1, 0, 0, 1};


// A look that draws the selected rows and the latches itself; it records
// them into gRows, gLatches and gTextColors and fills a row with a rounded
// rectangle of radius 3.
class RowsLook : public StubLook {
public:
	LookInfo Info() const override
	{
		return {"rows", "Rows", 1, ConformanceLevel::C1, {}};
	}

	bool ListRowsByLook() const override
	{
		return true;
	}

	void DrawListRow(DrawContext& context, gfx::Rect row, const gfx::Color&,
		ControlStateFlags flags, ListKind kind) const override
	{
		gRows.push_back({row, flags, kind});
		if (flags.Has(ControlState::Activated))
			context.canvas.FillRRect({row, gfx::Radii::Uniform(3)}, {.color = {0, 0, 1, 1}});
	}

	gfx::Color ListRowTextColor(const Palette& palette,
		ControlStateFlags flags) const override
	{
		gTextColors.push_back(flags);
		if (flags.Has(ControlState::Activated) && flags.Has(ControlState::Focused))
			return kFocusedText;
		return palette.Get(BColorWhich::ListItemText);
	}

	void DrawDisclosure(DrawContext&, gfx::Rect rect, const gfx::Color&, bool expanded,
		ControlStateFlags flags) const override
	{
		gLatches.push_back({rect, expanded, flags});
	}
};


// An outline list whose latch rectangles the test can ask for.
class Outline : public BOutlineListView {
public:
	using BOutlineListView::BOutlineListView;
	using BOutlineListView::LatchRect;
};


// \a window in the look "rows".
void
UseRowsLook(BWindow& window)
{
	static const bool registered = LookRegistry::Default().Register("rows",
		[] { return std::make_shared<const RowsLook>(); });
	(void)registered;
	ASSERT_TRUE(window.SetControlLook("rows").has_value());
}


// \a window activated, as the platform tells it.
void
Activate(BWindow& window)
{
	BMessage activated(kWindowActivated);
	(void)activated.AddBool("active", true);
	window.DispatchMessage(&activated, &window);
}


// \a view recorded anew, as a dump.
std::string
Recorded(BView& view)
{
	const FixedTextSystem text;
	const gfx::Caps caps;
	const Palette palette = Palette::Current();
	view.Invalidate();
	gRows.clear();
	gLatches.clear();
	gTextColors.clear();
	return gfx::DumpText(*view.RecordTree({caps, palette, text, 1}));
}


TEST(ListRowsTest, AListLetsTheLookDrawItsSelectedRows)
{
	// What is tested: A BListView of 200 x 100 with the items "a", "b" and
	//   "c", "b" selected, in a window whose look draws the rows; recorded
	//   without the focus, then with it in the active window.
	// Success criteria: The look draws the background of each row across the
	//   list's width, as of a ListKind::List, "b"'s with
	//   ControlState::Activated, the others without;
	//   with the focus all with ControlState::Focused. "b" does not fill its
	//   own frame; its text has the look's color for a selected row with the
	//   focus, red, only with the focus.
	// Why it matters: macOS shows a selected row inset and rounded, in the
	//   accent with the focus and grey without; only the list knows the whole
	//   row and its focus.
	//
	// Given
	FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BWindow window({0, 0, 300, 200}, "list");
	UseRowsLook(window);
	auto* list = static_cast<BListView*>(window.AddChild(
		std::make_unique<BListView>(gfx::Rect{0, 0, 200, 100}, "list")));
	for (const char* name : {"a", "b", "c"})
		(void)list->AddItem(std::make_unique<BStringItem>(name));
	(void)list->Select(1);
	const gfx::Rect bRow = list->ItemFrame(1);

	// When
	const std::string unfocused = Recorded(*list);
	const std::vector<Row> rows = gRows;
	const std::vector<ControlStateFlags> colors = gTextColors;
	Activate(window);
	list->MakeFocus(true);
	const std::string focused = Recorded(*list);

	// Then
	ASSERT_EQ(rows.size(), 3u);
	EXPECT_EQ(rows[1].kind, ListKind::List);
	EXPECT_EQ(rows[1].rect, bRow);
	EXPECT_TRUE(rows[1].flags.Has(ControlState::Activated));
	EXPECT_FALSE(rows[0].flags.Has(ControlState::Activated));
	EXPECT_FALSE(rows[1].flags.Has(ControlState::Focused));
	ASSERT_EQ(colors.size(), 3u);
	EXPECT_TRUE(colors[1].Has(ControlState::Activated));
	EXPECT_EQ(unfocused.find(std::format("FillRect rect=[{} {} {} {}]", bRow.x0, bRow.y0,
		bRow.x1, bRow.y1)), std::string::npos) << unfocused;
	ASSERT_EQ(gRows.size(), 3u);
	EXPECT_TRUE(gRows[1].flags.Has(ControlState::Focused));
	EXPECT_TRUE(gRows[0].flags.Has(ControlState::Focused));
	EXPECT_NE(focused.find("color=(1 0 0 1)"), std::string::npos) << focused;
	EXPECT_EQ(unfocused.find("color=(1 0 0 1)"), std::string::npos) << unfocused;

	TextSystem::SetDefault(nullptr);
}


TEST(ListRowsTest, AnOutlineListsRowsIncludeItsLatches)
{
	// What is tested: A BOutlineListView of 200 x 100 with "a" (expanded,
	//   its child "a1" selected) and "b" (collapsed, with a child), in a
	//   window whose look draws rows and latches.
	// Success criteria: The look draws "a"'s latch expanded, "b"'s collapsed,
	//   each at LatchRect() of its row; "a1"'s row background, of a
	//   ListKind::Outline, begins at the list's left edge, before the
	//   latches' column.
	// Why it matters: macOS's outline views draw the disclosure as a chevron
	//   and the selection under it, across the whole row.
	//
	// Given
	FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BWindow window({0, 0, 300, 200}, "outline");
	UseRowsLook(window);
	auto* list = static_cast<Outline*>(window.AddChild(
		std::make_unique<Outline>(gfx::Rect{0, 0, 200, 100}, "outline")));
	auto a = std::make_unique<BStringItem>("a");
	BListItem* aItem = a.get();
	(void)list->AddItem(std::move(a));
	(void)list->AddUnder(std::make_unique<BStringItem>("a1", 1), aItem);
	auto b = std::make_unique<BStringItem>("b");
	BListItem* bItem = b.get();
	(void)list->AddItem(std::move(b));
	(void)list->AddUnder(std::make_unique<BStringItem>("b1", 1), bItem);
	list->Collapse(bItem);
	(void)list->Select(1);

	// When
	(void)Recorded(*list);

	// Then
	ASSERT_EQ(gLatches.size(), 2u);
	EXPECT_TRUE(gLatches[0].expanded);
	EXPECT_FALSE(gLatches[1].expanded);
	EXPECT_EQ(gLatches[0].rect, list->LatchRect(list->ItemFrame(0), 0));
	ASSERT_EQ(gRows.size(), 3u);
	EXPECT_EQ(gRows[1].kind, ListKind::Outline);
	EXPECT_TRUE(gRows[1].flags.Has(ControlState::Activated));
	EXPECT_EQ(gRows[1].rect.x0, 0);
	EXPECT_EQ(gRows[1].rect.x1, 200);

	TextSystem::SetDefault(nullptr);
}


TEST(ListRowsTest, AColumnListLetsTheLookDrawItsRowsAndLatches)
{
	// What is tested: A BColumnListView of 300 x 200 with a column "Name",
	//   the rows "a" (with the child "a1", collapsed) and "b", "b" selected,
	//   in a window whose look draws rows and latches; recorded without and
	//   with the focus in the active window.
	// Success criteria: The look draws the background of each shown row, of a
	//   ListKind::Columns, "b" with ControlState::Activated, with the focus
	//   also Focused; it draws
	//   "a"'s latch collapsed; the text color of "b" comes from the look.
	// Why it matters: A list with columns is a macOS table; its selection and
	//   disclosure follow the same look as the other lists.
	//
	// Given
	FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BWindow window({0, 0, 400, 300}, "columns");
	UseRowsLook(window);
	auto* list = static_cast<BColumnListView*>(window.AddChild(
		std::make_unique<BColumnListView>(gfx::Rect{0, 0, 300, 200}, "list",
			kFollowLeftTop, BViewFlag::Navigable)));
	list->AddColumn(std::make_unique<BStringColumn>("Name", 100.0f, 20.0f, 400.0f), 0);
	auto row = [](std::string_view name) {
		auto made = std::make_unique<BRow>();
		made->SetField(std::make_unique<BStringField>(name), 0);
		return made;
	};
	auto a = row("a");
	BRow* aRow = a.get();
	ASSERT_TRUE(list->AddRow(std::move(a)));
	ASSERT_TRUE(list->AddRow(row("a1"), aRow));
	auto b = row("b");
	BRow* bRow = b.get();
	ASSERT_TRUE(list->AddRow(std::move(b)));
	list->AddToSelection(bRow);

	// When
	(void)Recorded(*list);
	const std::vector<Row> rows = gRows;
	const std::vector<Latch> latches = gLatches;
	const std::vector<ControlStateFlags> colors = gTextColors;
	Activate(window);
	list->MakeFocus(true);
	(void)Recorded(*list);

	// Then
	ASSERT_EQ(rows.size(), 2u);
	EXPECT_EQ(rows[1].kind, ListKind::Columns);
	EXPECT_FALSE(rows[0].flags.Has(ControlState::Activated));
	EXPECT_TRUE(rows[1].flags.Has(ControlState::Activated));
	EXPECT_FALSE(rows[1].flags.Has(ControlState::Focused));
	ASSERT_EQ(latches.size(), 1u);
	EXPECT_FALSE(latches[0].expanded);
	ASSERT_EQ(colors.size(), 2u);
	EXPECT_TRUE(colors[1].Has(ControlState::Activated));
	ASSERT_EQ(gRows.size(), 2u);
	EXPECT_TRUE(gRows[1].flags.Has(ControlState::Focused));

	TextSystem::SetDefault(nullptr);
}


TEST(ListRowsTest, TheDefaultsDrawAsHaiku)
{
	// What is tested: The defaults of ControlLook (through StubLook):
	//   ListRowsByLook(); DrawListRowBackground() of a row selected and not,
	//   and DrawListRow() of a selected row of a column list;
	//   ListRowTextColor() selected and not, with and without the focus;
	//   DrawDisclosure() expanded and collapsed, pressed, on a light and a
	//   dark base, against DrawArrowShape() as BOutlineListView and
	//   BColumnListView called it.
	// Success criteria: The lists draw the rows themselves; a selected row is
	//   filled with ListSelectedBackground, another not at all; DrawListRow()
	//   draws as DrawListRowBackground(); the text is
	//   ListSelectedItemText when selected, else ListItemText, regardless of
	//   the focus; the latch is the arrow down or right, darkened by
	//   kDarken4Tint on light (kDarkenMaxTint pressed), lightened by
	//   kLighten2Tint on dark (kLightenMaxTint pressed).
	// Why it matters: Haiku's looks and applications must draw their lists
	//   unchanged (L8).
	//
	// Given
	const StubLook look;
	const Palette palette = Palette::Default();
	const FixedTextSystem text;
	const gfx::Caps caps;
	const auto dump = [&](auto draw) {
		gfx::Canvas canvas({0, 0, 100, 100});
		DrawContext context{canvas, caps, palette, text, 1};
		draw(context);
		return gfx::DumpText(*canvas.Finish());
	};
	const gfx::Color light{0.85f, 0.85f, 0.85f, 1};
	const gfx::Color dark{0.2f, 0.2f, 0.2f, 1};
	const auto latch = [&](const gfx::Color& base, bool expanded, bool pressed) {
		return dump([&](DrawContext& context) {
			look.DrawDisclosure(context, {10, 10, 22, 22}, base, expanded,
				pressed ? ControlStateFlags(ControlState::Clicked) : ControlStateFlags{});
		});
	};
	const auto arrow = [&](const gfx::Color& base, ArrowDirection direction, float tint) {
		return dump([&](DrawContext& context) {
			gfx::Rect rect{10, 10, 22, 22};
			look.DrawArrowShape(context, rect, base, direction, {}, tint);
		});
	};

	// When
	const std::string selected = dump([&](DrawContext& context) {
		look.DrawListRowBackground(context, {0, 0, 100, 20}, light, ControlState::Activated);
	});
	const std::string plain = dump([&](DrawContext& context) {
		look.DrawListRowBackground(context, {0, 0, 100, 20}, light, ControlState::Focused);
	});
	const std::string ofColumns = dump([&](DrawContext& context) {
		look.DrawListRow(context, {0, 0, 100, 20}, light, ControlState::Activated,
			ListKind::Columns);
	});

	// Then
	EXPECT_FALSE(look.ListRowsByLook());
	EXPECT_NE(selected.find("FillRect rect=[0 0 100 20]"), std::string::npos) << selected;
	EXPECT_EQ(plain.find("Fill"), std::string::npos) << plain;
	EXPECT_EQ(ofColumns, selected);
	EXPECT_EQ(look.ListRowTextColor(palette, ControlState::Activated),
		palette.Get(BColorWhich::ListSelectedItemText));
	EXPECT_EQ(look.ListRowTextColor(palette,
		ControlState::Activated | ControlState::Focused),
		palette.Get(BColorWhich::ListSelectedItemText));
	EXPECT_EQ(look.ListRowTextColor(palette, ControlState::Focused),
		palette.Get(BColorWhich::ListItemText));
	EXPECT_EQ(latch(light, true, false), arrow(light, ArrowDirection::Down, kDarken4Tint));
	EXPECT_EQ(latch(light, false, false), arrow(light, ArrowDirection::Right, kDarken4Tint));
	EXPECT_EQ(latch(light, false, true), arrow(light, ArrowDirection::Right, kDarkenMaxTint));
	EXPECT_EQ(latch(dark, true, false), arrow(dark, ArrowDirection::Down, kLighten2Tint));
	EXPECT_EQ(latch(dark, true, true), arrow(dark, ArrowDirection::Down, kLightenMaxTint));
}


} // namespace
