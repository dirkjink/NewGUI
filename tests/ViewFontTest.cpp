/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */


// A view's font (Haiku's BView::SetFont(), GetFont(), SetFontSize(),
// GetFontHeight(), StringWidth()) and the controls that measure and draw in
// it.


#include <memory>
#include <string>

#include <gtest/gtest.h>

#include <ngui/Box.h>
#include <ngui/Button.h>
#include <ngui/CheckBox.h>
#include <ngui/Font.h>
#include <ngui/ListView.h>
#include <ngui/Menu.h>
#include <ngui/MenuItem.h>
#include <ngui/Palette.h>
#include <ngui/RadioButton.h>
#include <ngui/SeparatorView.h>
#include <ngui/Slider.h>
#include <ngui/Spinner.h>
#include <ngui/StatusBar.h>
#include <ngui/StringItem.h>
#include <ngui/StringView.h>
#include <ngui/TextControl.h>
#include <ngui/TextSystem.h>
#include <ngui/View.h>
#include <ngui/gfx/Dump.h>

#include "support/FixedTextSystem.h"


namespace {


using namespace ngui;
using ngui::test::FixedTextSystem;


// The sizes of the glyph runs \a view records, as the dump writes them
// ("size=12 ").
std::string
GlyphSizes(BView& view, const TextSystem& text)
{
	const gfx::Caps caps;
	const DrawEnvironment environment{caps, Palette::Default(), text, 1};
	view.Invalidate();
	const std::string dump = gfx::DumpText(*view.RecordTree(environment));
	std::string sizes;
	for (std::size_t at = dump.find(" size="); at != std::string::npos;
			at = dump.find(" size=", at + 1)) {
		sizes += dump.substr(at + 6, dump.find(' ', at + 6) - at - 6) + " ";
	}
	return sizes;
}


TEST(ViewFontTest, AViewHasThePlainFontUntilItSetsOne)
{
	// What is tested: A new view's GetFont(), StringWidth() and
	// GetFontHeight(); then SetFontSize(24).
	// Success criteria: The font is BFont::Plain(); the width and height are
	// the plain role's. With size 24 the font is 24 and the width twice the
	// plain one (12), the height scaled likewise.
	// Why it matters: Views follow the look's plain font until the program
	// sets one (as decided for this block); Haiku's code measures with the
	// view's font.
	//
	// Given
	const FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BView view({0, 0, 100, 20}, "view", kFollowLeftTop, BViewFlags());
	BFont font;
	FontHeight plainHeight;
	FontHeight largeHeight;

	// When
	view.GetFont(&font);
	const float plainWidth = view.StringWidth("abc");
	view.GetFontHeight(&plainHeight);
	view.SetFontSize(24);
	BFont large;
	view.GetFont(&large);
	const float largeWidth = view.StringWidth("abc");
	view.GetFontHeight(&largeHeight);
	TextSystem::SetDefault(nullptr);

	// Then
	EXPECT_EQ(font, BFont::Plain());
	EXPECT_EQ(plainWidth, text.StringWidth("abc", FontRole::Plain));
	EXPECT_EQ(plainHeight.ascent, text.Height(FontRole::Plain).ascent);
	EXPECT_EQ(large.Size(), 24);
	EXPECT_FLOAT_EQ(largeWidth, 2 * plainWidth);
	EXPECT_FLOAT_EQ(largeHeight.ascent, 2 * plainHeight.ascent);
}


TEST(ViewFontTest, ControlsMeasureAndDrawInTheirFont)
{
	// What is tested: A string view, a button, a check box and a radio
	// button labelled "Label", their preferred sizes and recorded glyph runs
	// before and after SetFontSize(24); SetFont() with only the size of
	// another font.
	// Success criteria: Each grows in width and height; their text (the
	// string view's own, the look's label of the others) is drawn at 24
	// instead of 12. SetFont() with BFontMode::Size takes only the size.
	// Why it matters: Haiku's controls show and measure their label in the
	// view's font; a label in a larger font must not be cut off.
	//
	// Given
	const FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BStringView string({0, 0, 100, 20}, "string", "Label");
	BButton button({0, 0, 100, 20}, "button", "Label", nullptr);
	BCheckBox check({0, 0, 100, 20}, "check", "Label", nullptr);
	BRadioButton radio({0, 0, 100, 20}, "radio", "Label", nullptr);
	BView* views[] = {&string, &button, &check, &radio};
	const auto preferred = [](BView& view) {
		float width = 0;
		float height = 0;
		view.GetPreferredSize(&width, &height);
		return gfx::Size{width, height};
	};
	gfx::Size before[4];
	std::string sizesBefore[4];
	for (int i = 0; i < 4; i++) {
		before[i] = preferred(*views[i]);
		sizesBefore[i] = GlyphSizes(*views[i], text);
	}

	// When
	for (BView* view : views)
		view->SetFontSize(24);
	gfx::Size after[4];
	std::string sizesAfter[4];
	for (int i = 0; i < 4; i++) {
		after[i] = preferred(*views[i]);
		sizesAfter[i] = GlyphSizes(*views[i], text);
	}
	BFont other = BFont::Fixed();
	other.SetSize(18);
	string.SetFont(other, BFontMode::Size);
	BFont onlySize;
	string.GetFont(&onlySize);
	TextSystem::SetDefault(nullptr);

	// Then
	for (int i = 0; i < 4; i++) {
		SCOPED_TRACE(views[i]->Name());
		EXPECT_GT(after[i].w, before[i].w);
		EXPECT_GT(after[i].h, before[i].h);
		EXPECT_EQ(sizesBefore[i], "12 ");
		EXPECT_EQ(sizesAfter[i], "24 ");
	}
	EXPECT_EQ(onlySize.Size(), 18);
	EXPECT_FALSE(onlySize.IsFixed());
}


TEST(ViewFontTest, TheOtherControlsMeasureInTheirFont)
{
	// What is tested: A status bar, a text control, a slider, a spinner (each
	// labelled "Label"), a box and a separator (labelled "Title"): their
	// fonts before, their preferred sizes (PreferredSize(), as a layout
	// asks) and the sizes of the glyph runs
	// the box and the separator record, before and after SetFontSize(24).
	// Success criteria: The box and the separator have the bold font
	// (Haiku's be_bold_font), the others the plain one. Each grows in width
	// or height with the larger font; the box's and separator's titles are
	// drawn at 24 instead of 12.
	// Why it matters: Haiku's controls lay out their labels in the view's
	// font; a larger font must give a larger control.
	//
	// Given
	const FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BStatusBar status({0, 0, 100, 20}, "status", "Label");
	BTextControl field({0, 0, 100, 20}, "field", "Label", "text", nullptr);
	BSlider slider({0, 0, 100, 20}, "slider", "Label", nullptr, 0, 10);
	BSpinner spinner({0, 0, 100, 20}, "spinner", "Label", nullptr);
	BBox box({0, 0, 100, 60}, "box");
	box.SetLabel("Title");
	BSeparatorView separator("separator", "Title");
	separator.ResizeToPreferred();
	BView* views[] = {&status, &field, &slider, &spinner, &box, &separator};
	// the size the layout asks for (the spinner measures only there)
	const auto preferred = [](BView& view) {
		return view.PreferredSize();
	};
	BFont boxFont;
	box.GetFont(&boxFont);
	BFont separatorFont;
	separator.GetFont(&separatorFont);
	BFont statusFont;
	status.GetFont(&statusFont);
	gfx::Size before[6];
	for (int i = 0; i < 6; i++)
		before[i] = preferred(*views[i]);
	const std::string boxBefore = GlyphSizes(box, text);
	const std::string separatorBefore = GlyphSizes(separator, text);

	// When
	for (BView* view : views)
		view->SetFontSize(24);
	gfx::Size after[6];
	for (int i = 0; i < 6; i++)
		after[i] = preferred(*views[i]);
	const std::string boxAfter = GlyphSizes(box, text);
	const std::string separatorAfter = GlyphSizes(separator, text);
	TextSystem::SetDefault(nullptr);

	// Then
	EXPECT_EQ(boxFont, BFont::Bold());
	EXPECT_EQ(separatorFont, BFont::Bold());
	EXPECT_EQ(statusFont, BFont::Plain());
	for (int i = 0; i < 6; i++) {
		SCOPED_TRACE(views[i]->Name());
		EXPECT_TRUE(after[i].w > before[i].w || after[i].h > before[i].h);
	}
	EXPECT_EQ(boxBefore, "12 ");
	EXPECT_EQ(boxAfter, "24 ");
	EXPECT_EQ(separatorBefore, "12 ");
	EXPECT_EQ(separatorAfter, "24 ");
}


TEST(ViewFontTest, ListsAndMenusMeasureTheirItemsInTheirFont)
{
	// What is tested: A list view with two string items (at size 12 first,
	// so that they are measured outside a window) and a menu with two
	// items: the first item's height, the menu's preferred size and the
	// sizes of the glyph runs both record, before and after SetFontSize(24).
	// Success criteria: The list's item and the menu grow with the font;
	// their items are drawn at 24 instead of 12.
	// Why it matters: Haiku's list items measure with their list's font
	// (BListItem::Update(owner, font)) and menu items with their menu's; a
	// larger font must not cut them off.
	//
	// Given
	const FixedTextSystem text;
	TextSystem::SetDefault(&text);
	BListView list({0, 0, 100, 60}, "list");
	(void)list.AddItem(std::make_unique<BStringItem>("One"));
	(void)list.AddItem(std::make_unique<BStringItem>("Two"));
	BMenu menu("menu");
	(void)menu.AddItem(std::make_unique<BMenuItem>("Open", nullptr));
	(void)menu.AddItem(std::make_unique<BMenuItem>("Save", nullptr));
	const auto menuSize = [&menu] {
		float width = 0;
		float height = 0;
		menu.GetPreferredSize(&width, &height);
		return gfx::Size{width, height};
	};
	// outside a window the list measures its items only when its font is
	// set; at the plain size first
	list.SetFontSize(12);
	const float itemBefore = list.ItemAt(0)->Height();
	const gfx::Size menuBefore = menuSize();
	menu.ResizeToPreferred();
	const std::string listGlyphsBefore = GlyphSizes(list, text);
	const std::string menuGlyphsBefore = GlyphSizes(menu, text);

	// When
	list.SetFontSize(24);
	menu.SetFontSize(24);
	const float itemAfter = list.ItemAt(0)->Height();
	const gfx::Size menuAfter = menuSize();
	menu.ResizeToPreferred();
	const std::string listGlyphsAfter = GlyphSizes(list, text);
	const std::string menuGlyphsAfter = GlyphSizes(menu, text);
	TextSystem::SetDefault(nullptr);

	// Then
	EXPECT_GT(itemAfter, itemBefore);
	EXPECT_GT(menuAfter.w, menuBefore.w);
	EXPECT_GT(menuAfter.h, menuBefore.h);
	EXPECT_EQ(listGlyphsBefore, "12 12 ");
	EXPECT_EQ(listGlyphsAfter, "24 24 ");
	EXPECT_EQ(menuGlyphsBefore, "12 12 ");
	EXPECT_EQ(menuGlyphsAfter, "24 24 ");
}


} // namespace
