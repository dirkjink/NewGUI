/*
 * Copyright 2009-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/interface/LayoutBuilder.h (commit
 * b1d497bb69), the Group, Grid, Split, Cards, Menu and MenuItem builders.
 */
#pragma once


#include <cstdint>
#include <memory>
#include <string_view>

#include <libngui/CardLayout.hpp>
#include <libngui/CardView.hpp>
#include <libngui/GridLayout.hpp>
#include <libngui/GridView.hpp>
#include <libngui/GroupLayout.hpp>
#include <libngui/GroupView.hpp>
#include <libngui/Menu.hpp>
#include <libngui/MenuField.hpp>
#include <libngui/MenuItem.hpp>
#include <libngui/Palette.hpp>
#include <libngui/SpaceLayoutItem.hpp>
#include <libngui/SplitView.hpp>
#include <libngui/TextControl.hpp>
#include <libngui/View.hpp>
#include <libngui/Window.hpp>


// Documented in docs/api/ngui.dox.
namespace ngui::BLayoutBuilder {


template<typename ParentBuilder> class Base;
template<typename ParentBuilder = void*> class Group;
template<typename ParentBuilder = void*> class Grid;
template<typename ParentBuilder = void*> class Split;
template<typename ParentBuilder = void*> class Cards;
template<typename ParentBuilder = void*> class Menu;
template<typename ParentBuilder = void*> class MenuItem;


namespace internal {


// Haiku's AdoptSystemColors() for a view with the default (white) color.
inline void
AdoptPanelColor(BView* view)
{
	if (view->ViewColor() == gfx::Color{1, 1, 1, 1})
		view->SetViewUIColor(BColorWhich::PanelBackground);
}


} // namespace internal


/*!	What all builders share: the builder they came from.

	NewGUI: an add can fail; a grid refuses cells that are taken or out of
	range, and the layouts report that with nullptr. The view, item or
	layout that was not added is destroyed with the failed add, so the
	builders do not use it afterwards: they add nothing and go on. The
	builder that AddGroup(), AddGrid(), AddSplit() or AddCards() returns
	after a failed add has no layout: its Layout(), View() and the pointers
	from GetLayout() and GetView() are nullptr, everything added to it is
	discarded, and End() returns to the builder it came from as usual.
	Haiku's builders went on with the object that was not added. */
template<typename ParentBuilder>
class Base {
protected:
								Base() = default;
									/*!< A builder without parent. */

public:
			void				SetParent(ParentBuilder* parent)
									{ fParent = parent; }
									/*!< Conceptually private: set by the parent. */
			ParentBuilder&		End()
									{ return *fParent; }
									/*!< The builder this one came from. */

protected:
			ParentBuilder*		fParent = nullptr;
									/*!< The builder this one came from. */
};


/*!	Builds a BGroupLayout: a row or a column. */
template<typename ParentBuilder>
class Group : public Base<ParentBuilder> {
public:
	typedef Group<ParentBuilder>	ThisBuilder;	/*!< This builder. */
	typedef Group<ThisBuilder>		GroupBuilder;	/*!< For a nested group. */
	typedef Grid<ThisBuilder>		GridBuilder;	/*!< For a nested grid. */
	typedef Split<ThisBuilder>		SplitBuilder;	/*!< For a nested split view. */
	typedef Cards<ThisBuilder>		CardBuilder;	/*!< For nested cards. */

public:
								Group(BWindow* window,
									BOrientation orientation = BOrientation::Horizontal,
									float spacing = kUseDefaultSpacing)
									:
									fLayout(static_cast<BGroupLayout*>(window->SetLayout(
										std::make_unique<BGroupLayout>(orientation,
											spacing))))
									{}
									/*!< A group as the layout of \a window. */
								Group(BView* view,
									BOrientation orientation = BOrientation::Horizontal,
									float spacing = kUseDefaultSpacing)
									:
									fLayout(nullptr)
									{
										internal::AdoptPanelColor(view);
										fLayout = static_cast<BGroupLayout*>(view->SetLayout(
											std::make_unique<BGroupLayout>(orientation,
												spacing)));
									}
									/*!< A group as the layout of \a view. */
								Group(BGroupLayout* layout)
									:
									fLayout(layout)
									{}
									/*!< Builds on \a layout, which needs a target view;
										nullptr makes a builder without layout (see
										Base). */
								Group(BGroupView* view)
									:
									fLayout(view != nullptr ? view->GroupLayout() : nullptr)
									{}
									/*!< Builds on the layout of \a view; nullptr makes a
										builder without layout. */

			BGroupLayout*		Layout() const
									{ return fLayout; }
									/*!< The layout built; nullptr after a failed add. */
			BView*				View() const
									{ return fLayout != nullptr ? fLayout->Owner() : nullptr; }
									/*!< Its owner view; nullptr for a nested layout. */
			ThisBuilder&		GetLayout(BGroupLayout** _layout)
									{ *_layout = fLayout; return *this; }
									/*!< Stores Layout() in \a _layout. */
			ThisBuilder&		GetView(BView** _view)
									{ *_view = View(); return *this; }
									/*!< Stores View() in \a _view. */

			ThisBuilder&		Add(std::unique_ptr<BView> view)
									{
										if (fLayout != nullptr)
											fLayout->AddView(std::move(view));
										return *this;
									}
									/*!< Adds \a view. */
			ThisBuilder&		Add(std::unique_ptr<BView> view, float weight)
									{
										if (fLayout != nullptr)
											fLayout->AddView(std::move(view), weight);
										return *this;
									}
									/*!< Adds \a view with \a weight. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item)
									{
										if (fLayout != nullptr)
											fLayout->AddItem(std::move(item));
										return *this;
									}
									/*!< Adds \a item. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item, float weight)
									{
										if (fLayout != nullptr)
											fLayout->AddItem(std::move(item), weight);
										return *this;
									}
									/*!< Adds \a item with \a weight. */

			GroupBuilder		AddGroup(BOrientation orientation,
									float spacing = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddGroup(std::make_unique<BGroupLayout>(
											orientation, spacing), weight);
									}
									/*!< Adds a nested group and builds it. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupView> groupView,
									float weight = 1.0f)
									{
										BGroupView* view = groupView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(groupView), weight) == nullptr)
											view = nullptr;
										GroupBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupView and builds its layout. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupLayout> groupLayout,
									float weight = 1.0f)
									{
										GroupBuilder builder(static_cast<BGroupLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(groupLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupLayout nested and builds it. */

			GridBuilder			AddGrid(float horizontal = kUseDefaultSpacing,
									float vertical = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddGrid(std::make_unique<BGridLayout>(
											horizontal, vertical), weight);
									}
									/*!< Adds a nested grid and builds it. */
			GridBuilder			AddGrid(std::unique_ptr<BGridLayout> gridLayout,
									float weight = 1.0f)
									{
										GridBuilder builder(static_cast<BGridLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(gridLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridLayout nested and builds it. */
			GridBuilder			AddGrid(std::unique_ptr<BGridView> gridView,
									float weight = 1.0f)
									{
										BGridView* view = gridView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(gridView), weight) == nullptr)
											view = nullptr;
										GridBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridView and builds its layout. */

			SplitBuilder		AddSplit(BOrientation orientation,
									float spacing = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddSplit(std::make_unique<BSplitView>(
											orientation, spacing), weight);
									}
									/*!< Adds a split view and builds it. */
			SplitBuilder		AddSplit(std::unique_ptr<BSplitView> splitView,
									float weight = 1.0f)
									{
										BSplitView* view = splitView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(splitView), weight) == nullptr)
											view = nullptr;
										SplitBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a splitView and builds it. */

			CardBuilder			AddCards(float weight = 1.0f)
									{
										return AddCards(std::make_unique<BCardView>(),
											weight);
									}
									/*!< Adds a card view and builds its layout. */
			CardBuilder			AddCards(std::unique_ptr<BCardLayout> cardLayout,
									float weight = 1.0f)
									{
										CardBuilder builder(static_cast<BCardLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(cardLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardLayout nested and builds it (Haiku
										added its owner, which it does not have). */
			CardBuilder			AddCards(std::unique_ptr<BCardView> cardView,
									float weight = 1.0f)
									{
										BCardView* view = cardView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(cardView), weight) == nullptr)
											view = nullptr;
										CardBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardView and builds its layout. */

			ThisBuilder&		AddGlue(float weight = 1.0f)
									{
										if (fLayout != nullptr)
											fLayout->AddItem(BSpaceLayoutItem::CreateGlue(),
												weight);
										return *this;
									}
									/*!< Adds glue with \a weight. */
			ThisBuilder&		AddStrut(float size)
									{
										if (fLayout == nullptr)
											return *this;
										if (fLayout->Orientation() == BOrientation::Horizontal)
											fLayout->AddItem(
												BSpaceLayoutItem::CreateHorizontalStrut(size));
										else
											fLayout->AddItem(
												BSpaceLayoutItem::CreateVerticalStrut(size));
										return *this;
									}
									/*!< Adds a strut of \a size along the group. */

			ThisBuilder&		SetInsets(float left, float top, float right,
									float bottom)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(left, top, right, bottom);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float horizontal, float vertical)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(horizontal, vertical);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float insets)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(insets);
										return *this;
									}
									/*!< Sets the insets. */

			ThisBuilder&		SetExplicitMinSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMinSize(size);
										return *this;
									}
									/*!< Sets the explicit minimum. */
			ThisBuilder&		SetExplicitMaxSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMaxSize(size);
										return *this;
									}
									/*!< Sets the explicit maximum. */
			ThisBuilder&		SetExplicitPreferredSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitPreferredSize(size);
										return *this;
									}
									/*!< Sets the explicit preferred size. */
			ThisBuilder&		SetExplicitAlignment(BAlignment alignment)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitAlignment(alignment);
										return *this;
									}
									/*!< Sets the explicit alignment. */

								operator BGroupLayout*()
									{ return fLayout; }
									/*!< The layout built. */

private:
			BGroupLayout*		fLayout;
};


/*!	Builds a BGridLayout. */
template<typename ParentBuilder>
class Grid : public Base<ParentBuilder> {
public:
	typedef Grid<ParentBuilder>		ThisBuilder;	/*!< This builder. */
	typedef Group<ThisBuilder>		GroupBuilder;	/*!< For a nested group. */
	typedef Grid<ThisBuilder>		GridBuilder;	/*!< For a nested grid. */
	typedef Split<ThisBuilder>		SplitBuilder;	/*!< For a nested split view. */
	typedef Cards<ThisBuilder>		CardBuilder;	/*!< For nested cards. */

public:
								Grid(BWindow* window, float horizontal = kUseDefaultSpacing,
									float vertical = kUseDefaultSpacing)
									:
									fLayout(static_cast<BGridLayout*>(window->SetLayout(
										std::make_unique<BGridLayout>(horizontal,
											vertical))))
									{}
									/*!< A grid as the layout of \a window. */
								Grid(BView* view, float horizontal = kUseDefaultSpacing,
									float vertical = kUseDefaultSpacing)
									:
									fLayout(nullptr)
									{
										internal::AdoptPanelColor(view);
										fLayout = static_cast<BGridLayout*>(view->SetLayout(
											std::make_unique<BGridLayout>(horizontal,
												vertical)));
									}
									/*!< A grid as the layout of \a view. */
								Grid(BGridLayout* layout)
									:
									fLayout(layout)
									{}
									/*!< Builds on \a layout, which needs a target view;
										nullptr makes a builder without layout (see
										Base). */
								Grid(BGridView* view)
									:
									fLayout(view != nullptr ? view->GridLayout() : nullptr)
									{}
									/*!< Builds on the layout of \a view; nullptr makes a
										builder without layout. */

			BGridLayout*		Layout() const
									{ return fLayout; }
									/*!< The layout built; nullptr after a failed add. */
			BView*				View() const
									{ return fLayout != nullptr ? fLayout->Owner() : nullptr; }
									/*!< Its owner view; nullptr for a nested layout. */
			ThisBuilder&		GetLayout(BGridLayout** _layout)
									{ *_layout = fLayout; return *this; }
									/*!< Stores Layout() in \a _layout. */
			ThisBuilder&		GetView(BView** _view)
									{ *_view = View(); return *this; }
									/*!< Stores View() in \a _view. */

			ThisBuilder&		Add(std::unique_ptr<BView> view, int32 column, int32 row,
									int32 columnCount = 1, int32 rowCount = 1)
									{
										if (fLayout != nullptr) {
											fLayout->AddView(std::move(view), column, row,
												columnCount, rowCount);
										}
										return *this;
									}
									/*!< Adds \a view covering these cells. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item, int32 column,
									int32 row, int32 columnCount = 1, int32 rowCount = 1)
									{
										if (fLayout != nullptr) {
											fLayout->AddItem(std::move(item), column, row,
												columnCount, rowCount);
										}
										return *this;
									}
									/*!< Adds \a item covering these cells. */
			ThisBuilder&		AddMenuField(std::unique_ptr<BMenuField> menuField,
									int32 column, int32 row,
									BHorizontalAlignment labelAlignment
										= BHorizontalAlignment::Unset,
									int32 labelColumnCount = 1, int32 fieldColumnCount = 1,
									int32 rowCount = 1)
									{
										if (fLayout == nullptr)
											return *this;
										BMenuField* field = menuField.get();
										std::unique_ptr<BLayoutItem> item
											= field->CreateLabelLayoutItem();
										if (item == nullptr)
											return *this;
										item->SetExplicitAlignment({labelAlignment,
											BVerticalAlignment::Unset});
										(void)item->TakeView(std::move(menuField));
										// NewGUI: a failed add destroys the item and the
										// field it took along
										BLayoutItem* label = fLayout->AddItem(std::move(item),
											column, row, labelColumnCount, rowCount);
										if (label == nullptr)
											return *this;
										if (fLayout->AddItem(field->CreateMenuBarLayoutItem(),
												column + labelColumnCount, row,
												fieldColumnCount, rowCount) == nullptr) {
											(void)fLayout->RemoveItem(label);
										}
										return *this;
									}
									/*!< Adds \a menuField with its label in these
										columns and its menu bar in the next ones, so that
										fields in rows below line up. Adds nothing if the
										cells of either part are taken. */
			ThisBuilder&		AddTextControl(std::unique_ptr<BTextControl> textControl,
									int32 column, int32 row,
									BHorizontalAlignment labelAlignment
										= BHorizontalAlignment::Unset,
									int32 labelColumnCount = 1, int32 textColumnCount = 1,
									int32 rowCount = 1)
									{
										if (fLayout == nullptr)
											return *this;
										BTextControl* control = textControl.get();
										std::unique_ptr<BLayoutItem> item
											= control->CreateLabelLayoutItem();
										if (item == nullptr)
											return *this;
										item->SetExplicitAlignment({labelAlignment,
											BVerticalAlignment::Unset});
										(void)item->TakeView(std::move(textControl));
										// NewGUI: a failed add destroys the item and the
										// control it took along
										BLayoutItem* label = fLayout->AddItem(std::move(item),
											column, row, labelColumnCount, rowCount);
										if (label == nullptr)
											return *this;
										if (fLayout->AddItem(control->CreateTextViewLayoutItem(),
												column + labelColumnCount, row,
												textColumnCount, rowCount) == nullptr) {
											(void)fLayout->RemoveItem(label);
										}
										return *this;
									}
									/*!< Adds \a textControl with its label in these
										columns and its field in the next ones. Adds nothing
										if the cells of either part are taken. */

			GroupBuilder		AddGroup(BOrientation orientation, float spacing,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										return AddGroup(std::make_unique<BGroupLayout>(
											orientation, spacing), column, row, columnCount,
											rowCount);
									}
									/*!< Adds a nested group in these cells. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupView> groupView,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										BGroupView* view = groupView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(groupView), column, row,
												columnCount, rowCount) == nullptr) {
											view = nullptr;
										}
										GroupBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupView in these cells. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupLayout> groupLayout,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										GroupBuilder builder(static_cast<BGroupLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(groupLayout), column, row,
												columnCount, rowCount) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupLayout nested in these cells. */

			GridBuilder			AddGrid(float horizontalSpacing, float verticalSpacing,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										return AddGrid(std::make_unique<BGridLayout>(
											horizontalSpacing, verticalSpacing), column, row,
											columnCount, rowCount);
									}
									/*!< Adds a nested grid in these cells. */
			GridBuilder			AddGrid(std::unique_ptr<BGridLayout> gridLayout,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										GridBuilder builder(static_cast<BGridLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(gridLayout), column, row,
												columnCount, rowCount) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridLayout nested in these cells. */
			GridBuilder			AddGrid(std::unique_ptr<BGridView> gridView,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										BGridView* view = gridView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(gridView), column, row,
												columnCount, rowCount) == nullptr) {
											view = nullptr;
										}
										GridBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridView in these cells. */

			SplitBuilder		AddSplit(BOrientation orientation, float spacing,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										return AddSplit(std::make_unique<BSplitView>(
											orientation, spacing), column, row, columnCount,
											rowCount);
									}
									/*!< Adds a split view in these cells. */
			SplitBuilder		AddSplit(std::unique_ptr<BSplitView> splitView,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										BSplitView* view = splitView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(splitView), column, row,
												columnCount, rowCount) == nullptr) {
											view = nullptr;
										}
										SplitBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a splitView in these cells. */

			CardBuilder			AddCards(int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										return AddCards(std::make_unique<BCardView>(), column,
											row, columnCount, rowCount);
									}
									/*!< Adds a card view in these cells. */
			CardBuilder			AddCards(std::unique_ptr<BCardLayout> cardLayout,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										CardBuilder builder(static_cast<BCardLayout*>(
											fLayout != nullptr ? fLayout->AddItem(
												std::move(cardLayout), column, row,
												columnCount, rowCount) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardLayout nested in these cells. */
			CardBuilder			AddCards(std::unique_ptr<BCardView> cardView,
									int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										BCardView* view = cardView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(cardView), column, row,
												columnCount, rowCount) == nullptr) {
											view = nullptr;
										}
										CardBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardView in these cells. */

			ThisBuilder&		AddGlue(int32 column, int32 row, int32 columnCount = 1,
									int32 rowCount = 1)
									{
										if (fLayout != nullptr) {
											fLayout->AddItem(BSpaceLayoutItem::CreateGlue(),
												column, row, columnCount, rowCount);
										}
										return *this;
									}
									/*!< Adds glue in these cells. */

			ThisBuilder&		SetHorizontalSpacing(float spacing)
									{
										if (fLayout != nullptr)
											fLayout->SetHorizontalSpacing(spacing);
										return *this;
									}
									/*!< Sets the spacing between columns. */
			ThisBuilder&		SetVerticalSpacing(float spacing)
									{
										if (fLayout != nullptr)
											fLayout->SetVerticalSpacing(spacing);
										return *this;
									}
									/*!< Sets the spacing between rows. */
			ThisBuilder&		SetSpacing(float horizontal, float vertical)
									{
										if (fLayout != nullptr)
											fLayout->SetSpacing(horizontal, vertical);
										return *this;
									}
									/*!< Sets both spacings. */

			ThisBuilder&		SetColumnWeight(int32 column, float weight)
									{
										if (fLayout != nullptr)
											fLayout->SetColumnWeight(column, weight);
										return *this;
									}
									/*!< Sets the weight of \a column. */
			ThisBuilder&		SetRowWeight(int32 row, float weight)
									{
										if (fLayout != nullptr)
											fLayout->SetRowWeight(row, weight);
										return *this;
									}
									/*!< Sets the weight of \a row. */

			ThisBuilder&		SetInsets(float left, float top, float right,
									float bottom)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(left, top, right, bottom);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float horizontal, float vertical)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(horizontal, vertical);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float insets)
									{
										if (fLayout != nullptr)
											fLayout->SetInsets(insets);
										return *this;
									}
									/*!< Sets the insets. */

			ThisBuilder&		SetExplicitMinSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMinSize(size);
										return *this;
									}
									/*!< Sets the explicit minimum. */
			ThisBuilder&		SetExplicitMaxSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMaxSize(size);
										return *this;
									}
									/*!< Sets the explicit maximum. */
			ThisBuilder&		SetExplicitPreferredSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitPreferredSize(size);
										return *this;
									}
									/*!< Sets the explicit preferred size. */
			ThisBuilder&		SetExplicitAlignment(BAlignment alignment)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitAlignment(alignment);
										return *this;
									}
									/*!< Sets the explicit alignment. */

								operator BGridLayout*()
									{ return fLayout; }
									/*!< The layout built. */

private:
			BGridLayout*		fLayout;
};


/*!	Builds a BSplitView: views and layouts with splitters between them. */
template<typename ParentBuilder>
class Split : public Base<ParentBuilder> {
public:
	typedef Split<ParentBuilder>	ThisBuilder;	/*!< This builder. */
	typedef Group<ThisBuilder>		GroupBuilder;	/*!< For a nested group. */
	typedef Grid<ThisBuilder>		GridBuilder;	/*!< For a nested grid. */
	typedef Split<ThisBuilder>		SplitBuilder;	/*!< For a nested split view. */
	typedef Cards<ThisBuilder>		CardBuilder;	/*!< For nested cards. */

public:
								Split(BSplitView* view)
									:
									fView(view)
									{}
									/*!< Builds on \a view. (Haiku's Split(orientation)
										made a view without an owner.) nullptr makes a
										builder without view, as after a failed add (see
										Base). */

			BSplitView*			View() const
									{ return fView; }
									/*!< The split view built; nullptr after a failed
										add. */
			ThisBuilder&		GetView(BView** _view)
									{ *_view = fView; return *this; }
									/*!< Stores View() in \a _view. */
			ThisBuilder&		GetSplitView(BSplitView** _view)
									{ *_view = fView; return *this; }
									/*!< Stores View() in \a _view. */

			ThisBuilder&		Add(std::unique_ptr<BView> view)
									{ return Add(std::move(view), 1.0f); }
									/*!< Adds \a view. */
			ThisBuilder&		Add(std::unique_ptr<BView> view, float weight)
									{
										if (fView != nullptr)
											fView->AddChild(std::move(view), weight);
										return *this;
									}
									/*!< Adds \a view with \a weight. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item)
									{ return Add(std::move(item), 1.0f); }
									/*!< Adds \a item. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item, float weight)
									{
										if (fView != nullptr)
											fView->AddChild(std::move(item), weight);
										return *this;
									}
									/*!< Adds \a item with \a weight. */

			GroupBuilder		AddGroup(BOrientation orientation,
									float spacing = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddGroup(std::make_unique<BGroupLayout>(
											orientation, spacing), weight);
									}
									/*!< Adds a nested group and builds it. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupView> groupView,
									float weight = 1.0f)
									{
										BGroupView* view = groupView.get();
										if (fView == nullptr || fView->AddChild(
												std::move(groupView), weight) == nullptr)
											view = nullptr;
										GroupBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupView and builds its layout. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupLayout> groupLayout,
									float weight = 1.0f)
									{
										GroupBuilder builder(static_cast<BGroupLayout*>(
											fView != nullptr ? fView->AddChild(
												std::move(groupLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupLayout nested and builds it. */

			GridBuilder			AddGrid(float horizontal = kUseDefaultSpacing,
									float vertical = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddGrid(std::make_unique<BGridLayout>(
											horizontal, vertical), weight);
									}
									/*!< Adds a nested grid and builds it. */
			GridBuilder			AddGrid(std::unique_ptr<BGridView> gridView,
									float weight = 1.0f)
									{
										BGridView* view = gridView.get();
										if (fView == nullptr || fView->AddChild(
												std::move(gridView), weight) == nullptr)
											view = nullptr;
										GridBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridView and builds its layout. */
			GridBuilder			AddGrid(std::unique_ptr<BGridLayout> gridLayout,
									float weight = 1.0f)
									{
										GridBuilder builder(static_cast<BGridLayout*>(
											fView != nullptr ? fView->AddChild(
												std::move(gridLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridLayout nested and builds it. */

			SplitBuilder		AddSplit(BOrientation orientation,
									float spacing = kUseDefaultSpacing,
									float weight = 1.0f)
									{
										return AddSplit(std::make_unique<BSplitView>(
											orientation, spacing), weight);
									}
									/*!< Adds a nested split view and builds it. */
			SplitBuilder		AddSplit(std::unique_ptr<BSplitView> splitView,
									float weight = 1.0f)
									{
										BSplitView* view = splitView.get();
										if (fView == nullptr || fView->AddChild(
												std::move(splitView), weight) == nullptr)
											view = nullptr;
										SplitBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a splitView and builds it. */

			CardBuilder			AddCards(float weight = 1.0f)
									{
										return AddCards(std::make_unique<BCardView>(),
											weight);
									}
									/*!< Adds a card view and builds its layout. */
			CardBuilder			AddCards(std::unique_ptr<BCardLayout> cardLayout,
									float weight = 1.0f)
									{
										CardBuilder builder(static_cast<BCardLayout*>(
											fView != nullptr ? fView->AddChild(
												std::move(cardLayout), weight) : nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardLayout nested and builds it. */
			CardBuilder			AddCards(std::unique_ptr<BCardView> cardView,
									float weight = 1.0f)
									{
										BCardView* view = cardView.get();
										if (fView == nullptr || fView->AddChild(
												std::move(cardView), weight) == nullptr)
											view = nullptr;
										CardBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardView and builds its layout. */

			ThisBuilder&		SetCollapsible(bool collapsible)
									{
										if (fView != nullptr)
											fView->SetCollapsible(collapsible);
										return *this;
									}
									/*!< Whether all items may collapse. */
			ThisBuilder&		SetCollapsible(int32 index, bool collapsible)
									{
										if (fView != nullptr)
											fView->SetCollapsible(index, collapsible);
										return *this;
									}
									/*!< Whether item \a index may collapse. */
			ThisBuilder&		SetCollapsible(int32 first, int32 last, bool collapsible)
									{
										if (fView != nullptr)
											fView->SetCollapsible(first, last, collapsible);
										return *this;
									}
									/*!< Whether items \a first to \a last may collapse. */

			ThisBuilder&		SetInsets(float left, float top, float right,
									float bottom)
									{
										if (fView != nullptr)
											fView->SetInsets(left, top, right, bottom);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float horizontal, float vertical)
									{
										if (fView != nullptr)
											fView->SetInsets(horizontal, vertical);
										return *this;
									}
									/*!< Sets the insets. */
			ThisBuilder&		SetInsets(float insets)
									{
										if (fView != nullptr)
											fView->SetInsets(insets);
										return *this;
									}
									/*!< Sets the insets. */

								operator BSplitView*()
									{ return fView; }
									/*!< The split view built. */

private:
			BSplitView*			fView;
};


/*!	Builds a BCardLayout: pages of which one is shown. */
template<typename ParentBuilder>
class Cards : public Base<ParentBuilder> {
public:
	typedef Cards<ParentBuilder>	ThisBuilder;	/*!< This builder. */
	typedef Group<ThisBuilder>		GroupBuilder;	/*!< For a nested group. */
	typedef Grid<ThisBuilder>		GridBuilder;	/*!< For a nested grid. */
	typedef Split<ThisBuilder>		SplitBuilder;	/*!< For a nested split view. */
	typedef Cards<ThisBuilder>		CardBuilder;	/*!< For nested cards. */

public:
								Cards(BWindow* window)
									:
									fLayout(static_cast<BCardLayout*>(window->SetLayout(
										std::make_unique<BCardLayout>())))
									{}
									/*!< Cards as the layout of \a window. */
								Cards(BView* view)
									:
									fLayout(nullptr)
									{
										internal::AdoptPanelColor(view);
										fLayout = static_cast<BCardLayout*>(view->SetLayout(
											std::make_unique<BCardLayout>()));
									}
									/*!< Cards as the layout of \a view. */
								Cards(BCardLayout* layout)
									:
									fLayout(layout)
									{}
									/*!< Builds on \a layout, which needs a target view;
										nullptr makes a builder without layout (see
										Base). */
								Cards(BCardView* view)
									:
									fLayout(view != nullptr ? view->CardLayout() : nullptr)
									{}
									/*!< Builds on the layout of \a view; nullptr makes a
										builder without layout. */

			BCardLayout*		Layout() const
									{ return fLayout; }
									/*!< The layout built; nullptr after a failed add. */
			BView*				View() const
									{ return fLayout != nullptr ? fLayout->Owner() : nullptr; }
									/*!< Its owner view; nullptr for a nested layout. */
			ThisBuilder&		GetLayout(BCardLayout** _layout)
									{ *_layout = fLayout; return *this; }
									/*!< Stores Layout() in \a _layout. */
			ThisBuilder&		GetView(BView** _view)
									{ *_view = View(); return *this; }
									/*!< Stores View() in \a _view. */

			ThisBuilder&		Add(std::unique_ptr<BView> view)
									{
										if (fLayout != nullptr)
											fLayout->AddView(std::move(view));
										return *this;
									}
									/*!< Adds \a view as a page. */
			ThisBuilder&		Add(std::unique_ptr<BLayoutItem> item)
									{
										if (fLayout != nullptr)
											fLayout->AddItem(std::move(item));
										return *this;
									}
									/*!< Adds \a item as a page. */

			GroupBuilder		AddGroup(BOrientation orientation,
									float spacing = kUseDefaultSpacing)
									{
										return AddGroup(std::make_unique<BGroupLayout>(
											orientation, spacing));
									}
									/*!< Adds a nested group as a page. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupView> groupView)
									{
										BGroupView* view = groupView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(groupView)) == nullptr)
											view = nullptr;
										GroupBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupView as a page. */
			GroupBuilder		AddGroup(std::unique_ptr<BGroupLayout> groupLayout)
									{
										GroupBuilder builder(static_cast<BGroupLayout*>(
											fLayout != nullptr
												? fLayout->AddItem(std::move(groupLayout))
												: nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a groupLayout nested as a page. */

			GridBuilder			AddGrid(float horizontal = kUseDefaultSpacing,
									float vertical = kUseDefaultSpacing)
									{
										return AddGrid(std::make_unique<BGridLayout>(
											horizontal, vertical));
									}
									/*!< Adds a nested grid as a page. */
			GridBuilder			AddGrid(std::unique_ptr<BGridLayout> gridLayout)
									{
										GridBuilder builder(static_cast<BGridLayout*>(
											fLayout != nullptr
												? fLayout->AddItem(std::move(gridLayout))
												: nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridLayout nested as a page. */
			GridBuilder			AddGrid(std::unique_ptr<BGridView> gridView)
									{
										BGridView* view = gridView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(gridView)) == nullptr)
											view = nullptr;
										GridBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a gridView as a page. */

			SplitBuilder		AddSplit(BOrientation orientation,
									float spacing = kUseDefaultSpacing)
									{
										return AddSplit(std::make_unique<BSplitView>(
											orientation, spacing));
									}
									/*!< Adds a split view as a page. */
			SplitBuilder		AddSplit(std::unique_ptr<BSplitView> splitView)
									{
										BSplitView* view = splitView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(splitView)) == nullptr)
											view = nullptr;
										SplitBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a splitView as a page. */

			CardBuilder			AddCards()
									{ return AddCards(std::make_unique<BCardView>()); }
									/*!< Adds a card view as a page. */
			CardBuilder			AddCards(std::unique_ptr<BCardLayout> cardLayout)
									{
										CardBuilder builder(static_cast<BCardLayout*>(
											fLayout != nullptr
												? fLayout->AddItem(std::move(cardLayout))
												: nullptr));
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardLayout nested as a page. */
			CardBuilder			AddCards(std::unique_ptr<BCardView> cardView)
									{
										BCardView* view = cardView.get();
										if (fLayout == nullptr || fLayout->AddView(
												std::move(cardView)) == nullptr)
											view = nullptr;
										CardBuilder builder(view);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds \a cardView as a page. */

			ThisBuilder&		SetExplicitMinSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMinSize(size);
										return *this;
									}
									/*!< Sets the explicit minimum. */
			ThisBuilder&		SetExplicitMaxSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitMaxSize(size);
										return *this;
									}
									/*!< Sets the explicit maximum. */
			ThisBuilder&		SetExplicitPreferredSize(gfx::Size size)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitPreferredSize(size);
										return *this;
									}
									/*!< Sets the explicit preferred size. */
			ThisBuilder&		SetExplicitAlignment(BAlignment alignment)
									{
										if (fLayout != nullptr)
											fLayout->SetExplicitAlignment(alignment);
										return *this;
									}
									/*!< Sets the explicit alignment. */

			ThisBuilder&		SetVisibleItem(int32 index)
									{
										if (fLayout != nullptr)
											fLayout->SetVisibleItem(index);
										return *this;
									}
									/*!< Shows page \a index. */

								operator BCardLayout*()
									{ return fLayout; }
									/*!< The layout built. */

private:
			BCardLayout*		fLayout;
};


/*!	Fills a BMenu (or a BMenuBar) with items and submenus.

	NewGUI: as with the layouts (see Base), an add can fail: a menu laid
	out as a matrix refuses items without a frame, and destroys them. The
	item builder of a failed AddItem() has no item: its setters do
	nothing, GetItem() stores nullptr. The builder of a failed AddMenu()
	has no menu: GetMenu() stores nullptr, everything added to it is
	discarded, and End() returns as usual. Haiku's builder went on with
	the item or menu that was not added. */
template<typename ParentBuilder>
class Menu : public Base<ParentBuilder> {
public:
	typedef Menu<ParentBuilder>		ThisBuilder;	/*!< This builder. */
	typedef MenuItem<ParentBuilder>	ItemBuilder;	/*!< For the item just added. */
	typedef Menu<ThisBuilder>		MenuBuilder;	/*!< For a submenu. */

public:
								Menu(BMenu* menu)
									:
									fMenu(menu)
									{}
									/*!< Builds on \a menu; nullptr discards all adds. */

			ThisBuilder&		GetMenu(BMenu*& _menu)
									{ _menu = fMenu; return *this; }
									/*!< Stores the menu in \a _menu. */

			ItemBuilder			AddItem(std::unique_ptr<BMenuItem> item)
									{
										BMenuItem* added = item.get();
										if (fMenu == nullptr || !fMenu->AddItem(std::move(item)))
											added = nullptr;
										return ItemBuilder(this->fParent, fMenu, added);
									}
									/*!< Adds \a item. */
			ItemBuilder			AddItem(std::unique_ptr<BMenu> menu)
									{
										BMenuItem* added = fMenu != nullptr
												&& fMenu->AddItem(std::move(menu))
											? fMenu->ItemAt(fMenu->CountItems() - 1) : nullptr;
										return ItemBuilder(this->fParent, fMenu, added);
									}
									/*!< Adds an item for the submenu \a menu. */
			ItemBuilder			AddItem(std::string_view label,
									std::unique_ptr<BMessage> message, char shortcut = 0,
									BModifierFlags modifiers = {})
									{
										return AddItem(std::make_unique<BMenuItem>(label,
											std::move(message),
											static_cast<std::uint32_t>(
												static_cast<unsigned char>(shortcut)),
											modifiers));
									}
									/*!< Adds an item sending \a message, with an optional
										shortcut. */
			ItemBuilder			AddItem(std::string_view label, std::uint32_t messageWhat,
									char shortcut = 0, BModifierFlags modifiers = {})
									{
										return AddItem(label,
											std::make_unique<BMessage>(messageWhat), shortcut,
											modifiers);
									}
									/*!< Adds an item sending a message \a messageWhat. */

			MenuBuilder			AddMenu(std::unique_ptr<BMenu> menu)
									{
										// a refused submenu is destroyed: the builder
										// goes on without one
										BMenu* added = menu.get();
										if (fMenu == nullptr || !fMenu->AddItem(std::move(menu)))
											added = nullptr;
										MenuBuilder builder(added);
										builder.SetParent(this);
										return builder;
									}
									/*!< Adds the submenu \a menu and builds on it; End()
										comes back here. */
			MenuBuilder			AddMenu(std::string_view title,
									BMenuLayout layout = BMenuLayout::InColumn)
									{
										return AddMenu(std::make_unique<BMenu>(title, layout));
									}
									/*!< Adds a new submenu \a title and builds on it. */

			ThisBuilder&		AddSeparator()
									{
										if (fMenu != nullptr)
											(void)fMenu->AddSeparatorItem();
										return *this;
									}
									/*!< Adds a separator. */

private:
			BMenu*				fMenu;
};


/*!	The item a Menu builder just added: sets it up, then goes on adding to
	the same menu. */
template<typename ParentBuilder>
class MenuItem : public Menu<ParentBuilder> {
public:
	typedef MenuItem<ParentBuilder>	ThisBuilder;	/*!< This builder. */

public:
								MenuItem(ParentBuilder* parentBuilder, BMenu* menu,
									BMenuItem* item)
									:
									Menu<ParentBuilder>(menu),
									fMenuItem(item)
									{ this->SetParent(parentBuilder); }
									/*!< For \a item of \a menu. */

			ThisBuilder&		GetItem(BMenuItem*& _item)
									{ _item = fMenuItem; return *this; }
									/*!< Stores the item in \a _item. */

			ThisBuilder&		SetEnabled(bool enabled)
									{
										if (fMenuItem != nullptr)
											fMenuItem->SetEnabled(enabled);
										return *this;
									}
									/*!< Enables or disables the item. */
			ThisBuilder&		SetTarget(BMessenger target)
									{
										if (fMenuItem != nullptr)
											fMenuItem->SetTarget(std::move(target));
										return *this;
									}
									/*!< Where the item sends its message (Haiku: a
										handler and looper). */
			ThisBuilder&		SetMarked(bool marked)
									{
										if (fMenuItem != nullptr)
											fMenuItem->SetMarked(marked);
										return *this;
									}
									/*!< Marks the item. */

private:
			BMenuItem*			fMenuItem;
};


} // namespace ngui::BLayoutBuilder
