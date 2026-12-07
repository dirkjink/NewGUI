/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <libngui/Export.hpp>
#include <libngui/gfx/Canvas.hpp>
#include <libngui/gfx/DisplayList.hpp>
#include <libngui/gfx/Point.hpp>
#include <libngui/gfx/Rect.hpp>


namespace ngui {


class BBitmap;


/*!	A recorded drawing that can be drawn again (Haiku's BPicture), for
	instance one of the pictures of a BPictureButton. In NewGUI it is a
	gfx::DisplayList: recorded with a gfx::Canvas (vectors, text, images)
	or made from a BBitmap. A picture is a value: copies share the same
	immutable recording.

	Differences to Haiku: there is no BView::BeginPicture() and
	EndPicture() (views draw only in Draw(), through a Canvas): a picture
	is recorded on a Canvas of its own or made from a bitmap. The images it
	draws live as long as the picture (a DisplayList holds a reference to
	each), also when their bitmaps change or are gone. No Play() with
	callbacks, no archiving and flattening (gfx::DisplayList::Serialize()
	writes the recording without the pixels of its images).
*/
class NGUI_EXPORT BPicture {
public:
								BPicture();
									/*!< An empty picture: it draws nothing. */
	explicit					BPicture(gfx::DisplayListRef recording);
									/*!< The drawing of \a recording (gfx::Canvas::Finish());
										empty for nullptr. */
	explicit					BPicture(const BBitmap& bitmap);
									/*!< \a bitmap at 0, 0, one pixel per unit; empty for an
										invalid bitmap. */

			bool				IsValid() const;
									/*!< It has a drawing. */
			const gfx::DisplayListRef& DisplayList() const;
									/*!< The recording, nullptr for an empty picture. */
			gfx::Rect			Bounds() const;
									/*!< The bounds it was recorded in; empty for an empty
										picture. */

			void				Draw(gfx::Canvas& canvas, gfx::Point where = {0, 0}) const;
									/*!< Draws it with its origin at \a where (Haiku's
										BView::DrawPicture()). */

private:
			gfx::DisplayListRef	fRecording;
};


} // namespace ngui
