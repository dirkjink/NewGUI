/*
 * Copyright 2007-2020, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <functional>
#include <optional>
#include <string>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/Error.hpp>
#include <libngui/Export.hpp>
#include <libngui/Font.hpp>
#include <libngui/InterfaceDefs.hpp>
#include <libngui/TextLayout.hpp>
#include <libngui/View.hpp>
#include <libngui/gfx/Region.hpp>


namespace ngui {


class BBitmap;
class BClipboard;
class BHandler;
class BMessageRunner;
class TextStyleBuffer;
struct TextStyleRunEntry;


/*!	A run of styled text (Haiku's text_run): from \a offset on, in \a font
	and \a color. */
struct BTextRun {
			int32				offset = 0;	/*!< Where it begins, relative to the start
												of the text it styles. */
			BFont				font;		/*!< Its font. */
			gfx::Color			color;		/*!< Its color. */
};


/*!	The runs of a text (Haiku's text_run_array), sorted by offset. */
using BTextRunArray = std::vector<BTextRun>;


/*!	What BTextView::Undo() would undo (Haiku's undo_state). */
enum class BUndoState : std::uint8_t {
	Unavailable,	/*!< B_UNDO_UNAVAILABLE: nothing. */
	Typing,			/*!< B_UNDO_TYPING */
	Cut,			/*!< B_UNDO_CUT */
	Paste,			/*!< B_UNDO_PASTE */
	Clear,			/*!< B_UNDO_CLEAR */
	Drop			/*!< B_UNDO_DROP */
};


/*!	A view that shows and edits text (Haiku's BTextView, module W5): lines
	wrapped at its width (or not), a selection, a blinking caret, editing
	with the keyboard (arrows, Home/End, Page Up/Down, Backspace, Delete,
	with Shift to select and Command or Option to go by words or lines),
	selecting with the mouse (double click: words, triple click: lines),
	scrolling with its scroll bars. Offsets are byte offsets into the UTF-8
	text; the caret moves by graphemes.

	A stylable text view (SetStylable()) has a font and color per run of
	text (SetFontAndColor(), SetRunArray()); otherwise one for all of it.
	Typed and inserted text takes the style before it, or the one
	SetFontAndColor() gave the caret (Haiku's "null style"). Copying puts
	the runs on the clipboard too ("application/x-vnd.Be-text_run_array",
	Haiku's flattened format), pasting into a stylable view takes them;
	undoing restores them. The text starts in the font given to the
	constructor or the view's (BView::SetFont() afterwards does not change
	it, as Haiku's); the plain, bold and fixed fonts follow the look.

	Differences to Haiku: the text is laid out by TextLayout, again after
	each change (Haiku: only the changed lines), and is kept in a
	std::string (Haiku: a gap buffer). Text without a color of its own is
	drawn in the text color (SetTextColor(), by default the palette's), so
	that it follows the palette; GetFontAndColor() and RunArray() report
	that color, and runs in that color (SetRunArray(), pasting) follow it
	too. The selection and the caret are drawn by Draw() (Haiku
	inverted them on the screen); the caret blinks on a timer of its own
	(Haiku: Pulse()), so the default flags have no BViewFlag::PulseNeeded
	(Haiku's have B_PULSE_NEEDED) and its window does not wake up for
	nothing; a subclass that wants Pulse() sets the flag. CountLines()
	counts the empty line after a final line break. Input methods
	(kInputMethodEvent) compose their text inline, on Haiku's colors; the
	window's platform shows their candidates at the caret. The secondary
	button opens Haiku's context menu (undo, redo, cut, copy, paste,
	select all); while selecting, the view scrolls
	towards the mouse when it is outside (Haiku: 40 steps a second, by
	the distance to the border). Pressed in the selection and moved, the
	selection is dragged (GetDragParameters()); dropped into the same view
	it moves, elsewhere it is copied, also to other applications (the
	MIME fields, module P4); a drag that may be dropped shows a caret
	where it would go. MakeResizable() fits a container to the text.
*/
class NGUI_EXPORT BTextView : public BView {
public:
								BTextView(gfx::Rect frame, std::string_view name,
									gfx::Rect textRect,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A text view at \a frame whose text goes into
										\a textRect (its own coordinates). */
								BTextView(gfx::Rect frame, std::string_view name,
									gfx::Rect textRect, const BFont* initialFont,
									const gfx::Color* initialColor,
									BResizingMode resizingMode = kFollowLeftTop,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< As above; its text has \a initialFont (nullptr:
										the view's font) and \a initialColor (nullptr:
										the text color). */
	explicit					BTextView(std::string_view name,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< A text view for a layout. */
								BTextView(std::string_view name, const BFont* initialFont,
									const gfx::Color* initialColor,
									BViewFlags flags = BViewFlag::WillDraw);
									/*!< As above, with \a initialFont and \a initialColor
										as for the other constructor. */
								~BTextView() override;
									/*!< Destroys the view and its text. */

			void				AttachedToWindow() override;
			void				DetachedFromWindow() override;
			void				Draw(DrawContext& context) override;
									/*!< The text, the selection (inverted, while active)
										and the caret. */
			void				MouseDown(gfx::Point where) override;
									/*!< Places the caret, selects words (double click) or
										lines (triple click), extends with Shift. */
			void				MouseUp(gfx::Point where) override;
			void				MouseMoved(gfx::Point where, BMouseTransit transit,
									const BMessage* dragMessage) override;
									/*!< Extends the selection while the button is down. */
			void				WindowActivated(bool active) override;
			void				KeyDown(std::string_view bytes) override;
			bool				ContextMenuRequested(gfx::Point where) override;
									/*!< NewGUI: the context menu below the caret (at
										\a where if the caret is out of sight). */
									/*!< Edits the text and moves the caret. */
			void				FrameResized(float newWidth, float newHeight) override;
			void				MakeFocus(bool focus = true) override;
			void				MessageReceived(BMessage* message) override;
									/*!< kCut, kCopy, kPaste (the system clipboard),
										kUndo, kSelectAll, kInputMethodEvent, and the
										navigation shortcuts it installs while active;
										dropped messages it accepts. */
	virtual	bool				AcceptsDrop(const BMessage* message);
									/*!< Whether it takes a dropped message: editable, and
										text ("text/plain") in it. */
	virtual	void				GetDragParameters(BMessage* drag,
									std::unique_ptr<BBitmap>* bitmap, gfx::Point* point,
									BHandler** handler);
									/*!< What dragging the selection drags (Haiku's
										GetDragParameters()): adds "be:originator" (this
										view), the text as "text/plain" and its runs as
										"application/x-vnd.Be-text_run_array" (both
										BTypeCode::Mime) to \a drag; no bitmap (the
										selection itself is shown) and no handler for
										replies (the view). */

			void				SetText(std::string_view text,
									const BTextRunArray* runs = nullptr);
									/*!< Replaces the text, styled by \a runs if stylable;
										the caret goes to 0. */
			void				Insert(std::string_view text,
									const BTextRunArray* runs = nullptr);
									/*!< Inserts \a text at the selection's start. */
			void				Insert(int32 offset, std::string_view text,
									const BTextRunArray* runs = nullptr);
									/*!< Inserts \a text at \a offset. */
			void				Delete();
									/*!< Deletes the selection. */
			void				Delete(int32 startOffset, int32 endOffset);
									/*!< Deletes the text from \a startOffset to
										\a endOffset; nothing if \a startOffset is after
										\a endOffset. */

			std::string_view	Text() const;
									/*!< The text. */
			int32				TextLength() const;
									/*!< Its length in bytes. */
			std::string			GetText(int32 offset, int32 length) const;
									/*!< \a length bytes from \a offset. */
			uint8				ByteAt(int32 offset) const;
									/*!< The byte at \a offset, 0 outside the text. */

			int32				CountLines() const;
									/*!< The number of lines. */
			int32				CurrentLine() const;
									/*!< The line of the selection's start. */
			void				GoToLine(int32 lineNumber);
									/*!< Puts the caret at the start of a line. */

	virtual	void				Cut(BClipboard* clipboard);
									/*!< Copies the selection to \a clipboard and deletes
										it. */
	virtual	void				Copy(BClipboard* clipboard);
									/*!< Puts the selection on \a clipboard as
										"text/plain". */
	virtual	void				Paste(BClipboard* clipboard);
									/*!< Replaces the selection with the "text/plain" of
										\a clipboard, without disallowed characters. */
			void				Clear();
									/*!< Deletes the selection, to be undone as such. */
	virtual	bool				AcceptsPaste(BClipboard* clipboard);
									/*!< Whether \a clipboard has text to paste here. */

	virtual	void				Undo(BClipboard* clipboard);
									/*!< Undoes the last change, or redoes what was
										undone. */
			BUndoState			UndoState(bool* isRedo) const;
									/*!< What Undo() would undo; \a isRedo tells whether it
										would redo. */
			void				SetDoesUndo(bool undo);
									/*!< Whether changes can be undone (by default). */
			bool				DoesUndo() const;
									/*!< Whether changes can be undone. */
			void				HideTyping(bool enabled);
									/*!< Whether the text is shown as bullets "•", one per
										character, for passwords (Haiku's password mode).
										Turning it on deletes the text (as Haiku) and what
										could undo it. While it is on, the text cannot be
										cut or copied by the shortcuts (kCut, kCopy), a
										double click selects all of it, and scripting
										(BTextControl's "Value" and "Text") cannot read
										it; Text() still has it. */
			bool				IsTypingHidden() const;
									/*!< Whether the text is shown as bullets. */
	virtual	void				Select(int32 startOffset, int32 endOffset);
									/*!< Selects the text between the offsets; equal
										offsets place the caret. */
			void				SelectAll();
									/*!< Selects all of the text. */
			void				GetSelection(int32* start, int32* end) const;
									/*!< The selection; 0, 0 if not selectable. */

			void				AdoptSystemColors();
									/*!< The document colors of the palette (a tint darker
										when not editable). */
			void				SetTextColor(std::optional<gfx::Color> color);
									/*!< The color of the text without a color of its own;
										std::nullopt for the palette's document text color.
										NewGUI: the text follows it as long as no
										SetFontAndColor() gave it a color. */
			std::optional<gfx::Color> TextColor() const;
									/*!< The color set by SetTextColor(). */
			void				SetTextUIColor(BColorWhich which);
									/*!< NewGUI, as Haiku's SetHighUIColor(): the text
										without a color of its own is the palette's color
										\a which and follows the application's colors
										(B_DOCUMENT_TEXT_COLOR by default). */

			void				SetFontAndColor(const BFont* font,
									BFontModeFlags mode = kFontAll,
									const gfx::Color* color = nullptr);
									/*!< Styles the selection (or, without one, what is
										typed next); \a mode says which properties of
										\a font count, the color counts with all or none.
										Not stylable: all of the text. */
			void				SetFontAndColor(int32 startOffset, int32 endOffset,
									const BFont* font, BFontModeFlags mode = kFontAll,
									const gfx::Color* color = nullptr);
									/*!< Styles the text between the offsets. */
			void				GetFontAndColor(int32 offset, BFont* font,
									gfx::Color* color = nullptr) const;
									/*!< The style at \a offset. */
			void				GetFontAndColor(BFont* font, BFontModeFlags* mode,
									gfx::Color* color = nullptr,
									bool* sameColor = nullptr) const;
									/*!< The style of the selection: \a mode keeps what
										all of it shares, \a sameColor whether it has one
										color. */
			void				SetRunArray(int32 startOffset, int32 endOffset,
									const BTextRunArray& runs);
									/*!< Styles the text between the offsets by \a runs
										(offsets relative to \a startOffset). Not
										stylable: all of the text by the first run. */
			BTextRunArray		RunArray(int32 startOffset, int32 endOffset) const;
									/*!< The runs between the offsets, relative to
										\a startOffset. */
			void				SetStylable(bool stylable);
									/*!< Whether runs of the text can have their own
										style (not by default). */
			bool				IsStylable() const;
									/*!< Whether it is stylable. */

	static	std::vector<std::byte> FlattenRunArray(const BTextRunArray& runs);
									/*!< \a runs in Haiku's flattened format ('Ali!',
										big endian), as on the clipboard. */
	static	std::expected<BTextRunArray, Error> UnflattenRunArray(
									std::span<const std::byte> data);
									/*!< The runs of flattened \a data; BadData if it is
										not in that format. */

			int32				LineAt(int32 offset) const;
									/*!< The line of \a offset. */
			int32				LineAt(gfx::Point point) const;
									/*!< The line at \a point. */
			gfx::Point			PointAt(int32 offset, float* height = nullptr) const;
									/*!< The top of the caret at \a offset, and the line's
										height. */
			int32				OffsetAt(gfx::Point point) const;
									/*!< The offset nearest to \a point. */
			int32				OffsetAt(int32 line) const;
									/*!< The first offset of \a line. */
	virtual	void				FindWord(int32 offset, int32* fromOffset,
									int32* toOffset);
									/*!< The word around \a offset, as a double click
										selects it. */

			float				LineWidth(int32 lineNumber = 0) const;
									/*!< The width of a line without its line break. */
			float				LineHeight(int32 lineNumber = 0) const;
									/*!< The height of a line. */
			float				TextHeight(int32 startLine, int32 endLine) const;
									/*!< The height of lines \a startLine to \a endLine. */
			void				GetTextRegion(int32 startOffset, int32 endOffset,
									gfx::Region* outRegion) const;
									/*!< The area the text between the offsets takes, as
										the selection is drawn. */

	virtual	void				ScrollToOffset(int32 offset);
									/*!< Scrolls so that \a offset is visible. */
			void				ScrollToSelection();
									/*!< Scrolls to the selection's start. */
			void				Highlight(int32 startOffset, int32 endOffset);
									/*!< Redraws the text between the offsets (Haiku
										inverted it). */

			void				SetTextRect(gfx::Rect rect);
									/*!< Where the text goes; the insets follow. */
			gfx::Rect			TextRect() const;
									/*!< Where the text is. */
			void				SetInsets(float left, float top, float right,
									float bottom);
									/*!< The space between the bounds and the text. */
			void				GetInsets(float* left, float* top, float* right,
									float* bottom) const;
									/*!< The insets; pointers may be nullptr. */

			void				SetTabWidth(float width);
									/*!< The distance of tab stops (28 by default). */
			float				TabWidth() const;
									/*!< The distance of tab stops. */
			void				MakeSelectable(bool selectable = true);
									/*!< Whether the text can be selected. */
			bool				IsSelectable() const;
									/*!< Whether the text can be selected. */
			void				MakeEditable(bool editable = true);
									/*!< Whether the text can be changed. */
			bool				IsEditable() const;
									/*!< Whether the text can be changed. */
			void				SetWordWrap(bool wrap);
									/*!< Whether lines wrap at the text rectangle. */
			bool				DoesWordWrap() const;
									/*!< Whether lines wrap. */
	virtual	bool				CanEndLine(int32 offset);
									/*!< Whether a line may begin at the byte \a offset when
										the text wraps: by default as UAX #14 says. Asked at
										each caret position inside the text, not at line
										breaks, while the lines are laid out. Haiku asks
										whether a line may end after the character at
										\a offset, by its own character classes. */
			void				MakeResizable(bool resize, BView* resizeView = nullptr);
									/*!< With \a resize, \a resizeView (usually a parent
										of this view, laid out so that the view follows it)
										grows and shrinks to the width of the text, moved
										for a centered or right alignment, as Tracker's
										rename field; this turns wrapping off and makes the
										right inset the left one. Without, the view keeps its
										size. \a resizeView must outlive the setting. */
			bool				IsResizable() const;
									/*!< Whether MakeResizable() is on. */
			void				SetMaxBytes(int32 max);
									/*!< The most bytes the text may have; longer text is
										cut. A typed character, a paste or a drop that
										would make it longer changes nothing (Haiku
										deleted the selection it replaced); text that
										assistive technology sets is cut to fit, at the
										start of a character. SetText() is not limited by
										it. */
			int32				MaxBytes() const;
									/*!< The most bytes the text may have. */
			void				DisallowChar(uint32 character);
									/*!< \a character cannot be typed: it is dropped from
										typing, a paste, a drop and text that assistive
										technology sets, not from SetText() or Insert(). */
			void				AllowChar(uint32 character);
									/*!< \a character can be typed again. */
			void				SetAlignment(BHorizontalAlignment alignment);
									/*!< Left, Center or Right. */
			BHorizontalAlignment Alignment() const;
									/*!< The lines' alignment. */
			void				SetAutoindent(bool state);
									/*!< A new line starts with the white space of the
										one before. */
			bool				DoesAutoindent() const;
									/*!< Whether new lines are indented. */
			void				SetColorSpace(BColorSpace colors);
									/*!< Kept for ColorSpace() only: the view draws without
										an offscreen bitmap (Haiku: the color space of the
										one it draws into while being resized). */
			BColorSpace			ColorSpace() const;
									/*!< As set; BColorSpace::RGB32 at first (Haiku: B_CMAP8,
										which NewGUI does not have). */

			void				ResizeToPreferred() override;
			void				GetPreferredSize(float* width, float* height) override;
			gfx::Size			MinSize() override;
									/*!< Three lines' height wide, one line high, with the
										insets; without wrapping as wide as the text. */
			gfx::Size			MaxSize() override;
									/*!< Unlimited. */
			gfx::Size			PreferredSize() override;
			bool				HasHeightForWidth() override;
									/*!< True if not editable. */
			void				GetHeightForWidth(float width, float* min, float* max,
									float* preferred) override;

	// Accessibility

			void				GetAccessibleInfo(AccessibleInfo* info) const override;
									/*!< Role MultilineTextInput, PasswordInput if it hides
										typing, Label if it can be neither edited nor
										selected; its text as value (never a password),
										its selection in its text runs, ReadOnly;
										SetTextSelection if selectable; SetValue and
										ReplaceSelectedText if editable. */
			void				GetAccessibleItems(std::vector<AccessibleItem>* items)
									const override;
									/*!< Its text runs (GetAccessibleText()), not for a
										Label. */
			std::expected<void, Error> PerformAccessibleAction(AccessibleAction action,
									const BMessage& data) override;
									/*!< SetValue ("value") sets the text;
										SetTextSelection selects between the positions;
										ReplaceSelectedText replaces the selection by
										"value". Both edits count as typing: characters
										DisallowChar() names are dropped, the text is cut
										to MaxBytes() at the start of a character, the
										caret goes after the new text, and Undo() takes
										the edit back. */
			void				GetAccessibleText(std::vector<AccessibleItem>* runs,
									std::optional<AccessibleTextSelection>* selection)
									const;
									/*!< Its text as text runs, for its node or the node of
										a control it is part of: a run per line, or per 255
										characters of a long one, with the line break at
										its end; an empty run for an empty last line. The
										characters are graphemes; a text that hides typing
										gives a bullet per character and no words. Frames
										in its own coordinates. \a selection, if not
										nullptr, is its selection in them, the focus
										where the caret is. */
			int32				AccessibleTextOffset(AccessibleTextPosition position) const;
									/*!< The byte offset of \a position in its text runs,
										-1 if there is no such place. */

protected:
	virtual	void				InsertText(std::string_view text, int32 offset,
									const BTextRunArray* runs);
									/*!< Hook: puts \a text into the text at \a offset,
										styled by \a runs (or the null style); the
										selection follows. */
	virtual	void				DeleteText(int32 fromOffset, int32 toOffset);
									/*!< Hook: takes the bytes out of the text; the
										selection follows. */

			void				LayoutInvalidated(bool descendants) override;
			void				DoLayout() override;

private:
	struct LayoutData {
		float				leftInset = 0;
		float				topInset = 0;
		float				rightInset = 0;
		float				bottomInset = 0;
		bool				overridden = false;
		gfx::Size			min = {0, 0};
		gfx::Size			preferred = {0, 0};
		bool				valid = false;
	};

	// The text an input method composes (Haiku's InlineInput). No default
	// member initializers, see TrackState.
	struct InlineInput {
		int32				offset;
		int32				length;
		int32				selectionOffset;
		int32				selectionLength;
		bool				active;
		std::vector<std::pair<int32, int32>> clauses;
	};

			class UndoBuffer;
			class CutUndoBuffer;
			class PasteUndoBuffer;
			class DropUndoBuffer;
			class ClearUndoBuffer;
			class TypingUndoBuffer;

	// What MouseDown() starts and MouseMoved() follows (Haiku's
	// TextTrackState). No default member initializers: Clang does not
	// count a nested class with them as constructible inside BTextView.
	// No default member initializers: a nested class with them is not
	// default constructible for std::optional while BTextView is incomplete
	// (Clang with libstdc++); it is made with all its members.
	struct TrackState {
		int32				clickOffset;
		bool				shiftDown;
		int32				anchor;
		int32				selStart;
		int32				selEnd;
		gfx::Point			where;	// the mouse, on the screen
		std::unique_ptr<BMessageRunner> runner;
							// scrolls while the mouse stands outside
		bool				dragging;
							// pressed in the selection: moving drags it
							// (Haiku: a valid selectionRect)
		gfx::Point			pressed;	// where, in the view
	};

			void				_InitObject(gfx::Rect textRect,
									const BFont* initialFont = nullptr,
									const gfx::Color* initialColor = nullptr);
			void				_ValidateLayoutData();
			void				_ResetTextRect();
			void				_Relayout();
			std::pair<int32, int32> _LinesUnder(const gfx::Rect& rect) const;
			std::function<bool(std::size_t, bool)> _LineBreaks();
			void				_Refresh(std::optional<int32> scrollTo = std::nullopt);
			void				_HandleBackspace(int32 modifiers = -1);
			void				_HandleArrowKey(uint8 arrowKey, int32 modifiers = -1);
			void				_SelectFromAnchor(int32 previousCaret, int32* selStart,
									int32* selEnd) const;
			void				_HandleDelete(int32 modifiers = -1);
			void				_HandlePageKey(uint8 pageKey, int32 modifiers = -1);
			void				_HandleAlphaKey(std::string_view bytes);
			void				_DoInsertText(std::string_view text, int32 offset,
									const BTextRunArray* runs = nullptr,
									bool refresh = true);
			bool				_ExceedsMaxBytes(int32 removedBytes,
									std::size_t insertedBytes) const;
			void				_ApplyStyleRange(int32 fromOffset, int32 toOffset,
									BFontModeFlags mode = kFontAll,
									const BFont* font = nullptr,
									const std::optional<gfx::Color>* color = nullptr,
									bool syncNullStyle = true);
			void				_SetRunArray(int32 startOffset, int32 endOffset,
									const BTextRunArray& runs);
			std::vector<TextStyleRunEntry> _StyleRuns(int32 startOffset,
									int32 endOffset) const;
			void				_SetStyleRuns(int32 startOffset, int32 endOffset,
									const std::vector<TextStyleRunEntry>& runs);
			void				_InsertStyled(int32 offset, std::string_view text,
									const std::vector<TextStyleRunEntry>& runs);
			std::vector<TextStyleRun> _LayoutRuns() const;
			gfx::Color			_ResolvedColor(const std::optional<gfx::Color>& color) const;
			bool				_MessageDropped(BMessage* message, gfx::Point where);
			std::string			_FilterDisallowedChars(std::string_view text,
									BTextRunArray* runArray = nullptr) const;
			BTextRunArray		_ResolvedRuns(const std::vector<TextStyleRunEntry>& runs) const;
			TypingUndoBuffer*	_TypingUndo();
			void				_HandleInputMethodChanged(BMessage* message);
			void				_RemoveInlineInput();
			void				_CancelInputMethod();
			void				_UpdateTextInputArea();
			void				_ShowCaret();
			void				_HideCaret();
			void				_InvalidateCaret();
			void				_StartBlinking();
			void				_StopMouseTracking();
			bool				_PerformMouseUp(gfx::Point where);
			bool				_PerformMouseMoved(gfx::Point where);
			void				_PerformAutoScrolling();
			void				_ShowContextMenu(gfx::Point where);
			void				_TrackMouse(gfx::Point where, const BMessage* message);
			void				_TrackDrag(gfx::Point where);
			void				_DragCaret(int32 offset);
			void				_InitiateDrag();
			void				_AutoResize(bool redraw);
			void				_UpdateScrollbars();
			void				_ScrollBy(float horizontal, float vertical);
			void				_ScrollTo(float x, float y);
			void				_Activate();
			void				_Deactivate();
			int32				_CurrentModifiers() const;
			uint32				_CharClassification(int32 offset) const;
			int32				_NextInitialByte(int32 offset) const;
			int32				_PreviousInitialByte(int32 offset) const;
			int32				_PreviousLineStart(int32 offset);
			int32				_NextLineEnd(int32 offset);
			int32				_PreviousWordBoundary(int32 offset);
			int32				_NextWordBoundary(int32 offset);
			int32				_PreviousWordStart(int32 offset);
			int32				_NextWordEnd(int32 offset);
			bool				_IsOnEmptyLastLine(int32 offset) const;
			void				_UpdateInsets(const gfx::Rect& rect);
			float				_TextWidth() const;
			float				_TextHeight() const;
			float				_UneditableTint() const;

			std::string			fText;
			TextLayout			fLayout;
			gfx::Rect			fTextRect = {0, 0, 0, 0};
			int32				fSelStart = 0;
			int32				fSelEnd = 0;
			bool				fCaretVisible = false;
			int32				fDragOffset = -1;	// where a drop would go, or -1
			int32				fCaretOffset = 0;
			int32				fClickCount = 0;
			std::optional<std::int64_t> fClickTime;
			bool				fActive = false;
			float				fTabWidth = 28;
			bool				fSelectable = true;
			bool				fEditable = true;
			bool				fWrap = true;
			bool				fResizable = false;
			BView*				fContainerView = nullptr;	// resized with the text
			bool				fHideTyping = false;
			std::optional<bool>	fProposedLineBreak;
									// UAX #14's answer, while the layout asks
									// CanEndLine()
			int32				fMaxBytes = INT32_MAX;
			std::vector<uint32>	fDisallowedChars;
			BHorizontalAlignment fAlignment = BHorizontalAlignment::Left;
			bool				fAutoindent = false;
			BColorSpace			fColorSpace = BColorSpace::RGB32;
			std::optional<TrackState> fTrackingMouse;
			LayoutData			fLayoutData;
			int32				fLastClickOffset = -1;
			std::unique_ptr<BMessageRunner> fCaretRunner;
			std::unique_ptr<UndoBuffer> fUndo;
			std::optional<gfx::Color> fTextColor;
			BColorWhich			fTextUIColor = BColorWhich::DocumentText;
			std::unique_ptr<TextStyleBuffer> fStyles;
			// the role fonts when it was made or the look last changed
			// (be_plain_font, be_bold_font, be_fixed_font)
			std::array<BFont, 3> fRoleFonts;
			bool				fStylable = false;
			std::unique_ptr<InlineInput> fInline;
			std::vector<std::pair<uint32, BModifierFlags>> fInstalledShortcuts;
};


} // namespace ngui
