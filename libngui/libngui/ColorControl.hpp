/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include <libngui/Control.hpp>
#include <libngui/Export.hpp>
#include <libngui/gfx/Color.hpp>


namespace ngui {


class BTextControl;


/*!	How many columns of cells a BColorControl has; the 256 cells fill the
	rows (Haiku's color_control_layout). */
enum class BColorControlLayout : std::uint8_t {
	Cells4x64 = 4,		/*!< B_CELLS_4x64 */
	Cells8x32 = 8,		/*!< B_CELLS_8x32 */
	Cells16x16 = 16,	/*!< B_CELLS_16x16 */
	Cells32x8 = 32,		/*!< B_CELLS_32x8 */
	Cells64x4 = 64		/*!< B_CELLS_64x4 */
};


/*!	The 256 colors of Haiku's system palette (B_CMAP8, kSystemPalette),
	as 8-bit components. */
struct NGUI_EXPORT BSystemPalette {
	/*!	The color of \a index. */
	static	gfx::Color			ColorForIndex(std::uint8_t index);
	/*!	The index of the palette color nearest to \a color, as Haiku's
		BScreen::IndexForColor(): the color reduced to 5 bits a component,
		then the closest by Haiku's perceptual distance. */
	static	std::uint8_t		IndexForColor(const gfx::Color& color);
};


/*!	A control that chooses a color (Haiku's BColorControl): four ramps
	(gray, red, green, blue) as wide as the cells of its layout, a
	selector on each of the last three, and text fields for the three
	components on the right. A click or drag on a ramp sets that
	component (on the gray ramp all three); with the focus, the up and down
	arrows choose a ramp and the left and right arrows step it (by 5 once a
	key repeats more than four times). A message dropped on it with a color
	field (BTypeCode::Color) sets the color.

	Its value is the color packed as Haiku's: red in the highest byte, then
	green and blue, the lowest byte 0.

	NewGUI addition: SetPaletteMode() shows the 256 colors of Haiku's
	system palette as a grid of cells instead (Haiku showed it only on an
	8-bit screen, which NewGUI never has); a click or drag chooses a cell,
	and a value is shown as the nearest palette color.

	Differences to Haiku: no offscreen bitmap (useOffscreen is gone; the
	DisplayList is the cache); the text fields are owned children; Space
	and Enter do not toggle the value as BControl::KeyDown() would (Haiku
	passed them on); sizes are pixel counts, one more than Haiku's. No
	archiving.
*/
class NGUI_EXPORT BColorControl : public BControl {
public:
								BColorControl(gfx::Point leftTop, BColorControlLayout layout,
									float cellSize, std::string_view name,
									std::unique_ptr<BMessage> message = nullptr);
									/*!< A control with its left top at \a leftTop, its
										cells \a cellSize pixels at the plain font's 12
										points (at least 6), sized to its preferred size. */
								~BColorControl() override;

	using BControl::SetLayout;
			void				SetValue(int32 value) override;
									/*!< The packed color; shown in the ramps (or the
										nearest palette cell) and the text fields. */
			void				SetValue(const gfx::Color& color);
									/*!< \a color, its components rounded to 8 bits. */
			gfx::Color			ValueAsColor() const;
									/*!< The value as a color, opaque. */

			void				SetEnabled(bool enabled) override;
									/*!< Also the text fields; disabled, the ramps are dimmed. */
			void				AttachedToWindow() override;
									/*!< Targets the text fields at the control. */
			void				MessageReceived(BMessage* message) override;
									/*!< A dropped color; a text field's Enter (the three
										numbers, each at most 255, invoke). */
			void				Draw(DrawContext& context) override;
									/*!< The frame, the ramps or the cells, the selectors. */
			void				MouseDown(gfx::Point where) override;
									/*!< Sets the component under it (or the cell) and
										invokes; tracks the mouse. */
			void				MouseMoved(gfx::Point where, BMouseTransit transit,
									const BMessage* dragMessage) override;
									/*!< While tracking: the same for the clicked ramp. */
			void				MouseUp(gfx::Point where) override;
									/*!< Ends the tracking. */
			void				KeyDown(std::string_view bytes) override;
									/*!< Chooses and steps a ramp (not in palette mode). */

	virtual	void				SetCellSize(float size);
									/*!< Cells of \a size at 12 points; resizes to the
										preferred size. */
			float				CellSize() const;
									/*!< The size of a cell. */
	virtual	void				SetLayout(BColorControlLayout layout);
									/*!< Columns and rows of cells; resizes. */
			BColorControlLayout	Layout() const;
									/*!< Columns and rows of cells. */
	using BControl::Layout;

			void				SetPaletteMode(bool palette);
									/*!< NewGUI: the system palette's cells (true) or the
										ramps (false, the default); resizes. */
			bool				IsPaletteMode() const;
									/*!< Whether it shows the palette. */

			void				GetPreferredSize(float* width, float* height) override;
									/*!< The frame of the cells and the text fields beside
										it. */
			void				ResizeToPreferred() override;
									/*!< Places the text fields and resizes. */
			void				MakeFocus(bool focused = true) override;
									/*!< Focuses the red ramp (not in palette mode). */

	// Accessibility
			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role ColorWell, the value "#rrggbb"; Focus and
										SetValue. */
			std::expected<void, Error> PerformAccessibleAction(AccessibleAction action,
									const BMessage& data) override;
									/*!< SetValue: "value" as "#rrggbb", which invokes;
										Focus. */

private:
			void				_InitData(BColorControlLayout layout, float size);
			void				_LayoutView();
			void				_DrawColorArea(DrawContext& context);
			void				_DrawSelectors(DrawContext& context);
			void				_DrawColorRamp(DrawContext& context, gfx::Rect rect,
									const std::array<std::uint8_t, 3>& baseColor,
									const std::array<std::uint8_t, 3>& compColor);
			gfx::Point			_SelectorPosition(const gfx::Rect& rampRect,
									std::uint8_t shade) const;
			gfx::Rect			_PaletteFrame() const;
			gfx::Rect			_PaletteSelectorFrame(std::uint8_t colorIndex) const;
			gfx::Rect			_RampFrame(std::uint8_t rampIndex) const;
			void				_SetCellSize(float size);
			float				_TextRectOffset();
			std::uint8_t		_Shade(gfx::Point where) const;
			void				_ChoosePaletteCell(gfx::Point where);

			gfx::Rect			fPaletteFrame = {0, 0, 0, 0};
									// empty until _LayoutView(); the constructor's
									// _TextRectOffset() reads it before (Haiku's BRect is
									// (0, 0, -1, -1) then)
			int16				fSelectedPaletteColorIndex = -1;
			float				fCellSize = 0;
			int32				fRows = 0;
			int32				fColumns = 0;
			bool				fPaletteMode = false;
			BTextControl*		fRedText = nullptr;
			BTextControl*		fGreenText = nullptr;
			BTextControl*		fBlueText = nullptr;
			int16				fFocusedRamp = -1;
			int16				fClickedRamp = -1;
};


} // namespace ngui
