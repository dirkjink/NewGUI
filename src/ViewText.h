/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


// Text in a view's font (BView::SetFont(); the controls pass
// BView::_OwnFont()): without a font of its own the plain role, as before,
// so that a view without SetFont() measures and draws exactly as the look
// does.


#include <string>
#include <string_view>

#include <ngui/Font.h>
#include <ngui/TextSystem.h>


namespace ngui::detail {


struct ViewText {
	static FontHeight Height(const BFont* font, const TextSystem& text)
	{
		return font != nullptr ? text.Height(font->Spec()) : text.Height(FontRole::Plain);
	}

	static float Width(const BFont* font, const TextSystem& text, std::string_view string)
	{
		return font != nullptr ? text.StringWidth(string, font->Spec())
			: text.StringWidth(string, FontRole::Plain);
	}

	static std::string Truncate(const BFont* font, const TextSystem& text,
		std::string_view string, float width, TruncationMode mode)
	{
		return font != nullptr ? text.Truncate(string, width, mode, font->Spec())
			: text.Truncate(string, width, mode, FontRole::Plain);
	}

	static ShapedText Shape(const BFont* font, const TextSystem& text, std::string_view string)
	{
		return font != nullptr ? text.Shape(string, font->Spec())
			: text.Shape(string, FontRole::Plain);
	}
};


} // namespace ngui::detail
