/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <string>
#include <string_view>

#include <libngui/Export.hpp>
#include <libngui/ListItem.hpp>


namespace ngui {


/*!	A list item that shows a line of text (Haiku's BStringItem). */
class NGUI_EXPORT BStringItem : public BListItem {
public:
	explicit					BStringItem(std::string_view text, uint32 outlineLevel = 0,
									bool expanded = true);
									/*!< An item showing \a text. */
								~BStringItem() override;
									/*!< Destroys the item. */

			void				DrawItem(BView* owner, DrawContext& context, gfx::Rect frame,
									const gfx::Color& textColor,
									bool complete = false) override;
									/*!< The text, on the selection color if selected,
										unless the look draws the list's rows
										(ControlLook::ListRowsByLook(), 18.17), the look's
										ListRowTextInset() from the left. */
	virtual	void				SetText(std::string_view text);
									/*!< The text it shows. */
			const std::string&	Text() const;
									/*!< The text. */
			void				Update(BView* owner, const TextSystem& text, const BFont* font)
									override;
									/*!< As wide as the text plus the look's
										ListRowTextInset(), a line and 4 pixels high, or
										higher by the look's ListRowHeight() with the text
										in the middle (18.17). */

protected:
			float				BaselineOffset() const;
									/*!< From its top to the text's baseline. */

private:
	static	float				_TextInset(const BView* owner, const TextSystem& text);

			std::string			fText;
			float				fBaselineOffset = 0;
};


} // namespace ngui
