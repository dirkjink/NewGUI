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
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/view.hpp>

namespace ngui {
class Clipboard;
class Handler;
class MessageRunner;
}  // namespace ngui

namespace ngui::gfx {
class Bitmap;
}  // namespace ngui::gfx

namespace ngui::widgets::details {
class TextStyleBuffer;
struct TextStyleRunEntry;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

/*! A run of styled text (Haiku's text_run): from \a offset on, in \a font
    and \a color. */
struct TextRun {
  std::int32_t offset = 0; /*!< Where it begins, relative to the start
                         of the text it styles. */
  text::Font font;         /*!< Its font. */
  gfx::Color color;        /*!< Its color. */
};

/*! The runs of a text (Haiku's text_run_array), sorted by offset. */
using TextRunArray = std::vector<TextRun>;

/*! What TextView::undo() would undo (Haiku's undo_state). */
enum class UndoState : std::uint8_t {
  unavailable, /*!< B_UNDO_UNAVAILABLE: nothing. */
  typing,      /*!< B_UNDO_TYPING */
  cut,         /*!< B_UNDO_CUT */
  paste,       /*!< B_UNDO_PASTE */
  clear,       /*!< B_UNDO_CLEAR */
  drop         /*!< B_UNDO_DROP */
};

/*! A view that shows and edits text (Haiku's BTextView, module W5): lines
    wrapped at its width (or not), a selection, a blinking caret, editing
    with the keyboard (arrows, Home/End, Page Up/Down, Backspace, Delete,
    with Shift to select and Command or Option to go by words or lines),
    selecting with the mouse (double click: words, triple click: lines),
    scrolling with its scroll bars. Offsets are byte offsets into the UTF-8
    text; the caret moves by graphemes.

    A stylable text view (set_stylable()) has a font and color per run of
    text (set_font_and_color(), set_run_array()); otherwise one for all of it.
    Typed and inserted text takes the style before it, or the one
    set_font_and_color() gave the caret (Haiku's "null style"). Copying puts
    the runs on the clipboard too ("application/x-vnd.Be-text_run_array",
    Haiku's flattened format), pasting into a stylable view takes them;
    undoing restores them. The text starts in the font given to the
    constructor or the view's (View::set_font() afterwards does not change
    it, as Haiku's); the plain, bold and fixed fonts follow the look.

    Differences to Haiku: the text is laid out by TextLayout, again after
    each change (Haiku: only the changed lines), and is kept in a
    std::string (Haiku: a gap buffer). Text without a color of its own is
    drawn in the text color (set_text_color(), by default the palette's), so
    that it follows the palette; get_font_and_color() and run_array() report
    that color, and runs in that color (set_run_array(), pasting) follow it
    too. The selection and the caret are drawn by draw() (Haiku
    inverted them on the screen); the caret blinks on a timer of its own
    (Haiku: pulse()), so the default flags have no ViewFlag::pulse_needed
    (Haiku's have B_PULSE_NEEDED) and its window does not wake up for
    nothing; a subclass that wants pulse() sets the flag. count_lines()
    counts the empty line after a final line break. Input methods
    (msg_input_method_event) compose their text inline, on Haiku's colors; the
    window's platform shows their candidates at the caret. The secondary
    button opens Haiku's context menu (undo, redo, cut, copy, paste,
    select all); while selecting, the view scrolls
    towards the mouse when it is outside (Haiku: 40 steps a second, by
    the distance to the border). Pressed in the selection and moved, the
    selection is dragged (get_drag_parameters()); dropped into the same view
    it moves, elsewhere it is copied, also to other applications (the
    MIME fields, module P4); a drag that may be dropped shows a caret
    where it would go. make_resizable() fits a container to the text.
*/
class LIBNGUI_EXPORT TextView : public View {
 public:
  TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw);
  /*!< A text view at \a frame whose text goes into
       \a text_rect (its own coordinates). */
  TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
           const text::Font* initial_font, const gfx::Color* initial_color,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw);
  /*!< As above; its text has \a initial_font (nullptr:
       the view's font) and \a initial_color (nullptr:
       the text color). */
  explicit TextView(std::string_view name,
                    ViewFlags flags = ViewFlag::will_draw);
  /*!< A text view for a layout. */
  TextView(std::string_view name, const text::Font* initial_font,
           const gfx::Color* initial_color,
           ViewFlags flags = ViewFlag::will_draw);
  /*!< As above, with \a initial_font and \a initial_color
       as for the other constructor. */
  ~TextView() override;
  /*!< Destroys the view and its text. */

  void attached_to_window() override;
  void detached_from_window() override;
  void draw(look::DrawContext& context) override;
  /*!< The text, the selection (inverted, while active)
       and the caret. */
  void mouse_down(gfx::Point where) override;
  /*!< Places the caret, selects words (double click) or
       lines (triple click), extends with Shift. */
  void mouse_up(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< Extends the selection while the button is down. */
  void window_activated(bool active) override;
  void key_down(std::string_view bytes) override;
  bool context_menu_requested(gfx::Point where) override;
  /*!< NewGUI: the context menu below the caret (at
       \a where if the caret is out of sight). */
  /*!< Edits the text and moves the caret. */
  void frame_resized(float new_width, float new_height) override;
  void make_focus(bool focus = true) override;
  void message_received(Message* message) override;
  /*!< msg_cut, msg_copy, msg_paste (the system clipboard),
       msg_undo, msg_select_all, msg_input_method_event, and the
       navigation shortcuts it installs while active;
       dropped messages it accepts. */
  virtual bool accepts_drop(const Message* message);
  /*!< Whether it takes a dropped message: editable, and
       text ("text/plain") in it. */
  virtual void get_drag_parameters(Message* drag,
                                   std::unique_ptr<gfx::Bitmap>* bitmap,
                                   gfx::Point* point, Handler** handler);
  /*!< What dragging the selection drags (Haiku's
       GetDragParameters()): adds "be:originator" (this
       view), the text as "text/plain" and its runs as
       "application/x-vnd.Be-text_run_array" (both
       TypeCode::mime) to \a drag; no bitmap (the
       selection itself is shown) and no handler for
       replies (the view). */

  void set_text(std::string_view text, const TextRunArray* runs = nullptr);
  /*!< Replaces the text, styled by \a runs if stylable;
       the caret goes to 0. */
  void insert(std::string_view text, const TextRunArray* runs = nullptr);
  /*!< Inserts \a text at the selection's start. */
  void insert(std::int32_t offset, std::string_view text,
              const TextRunArray* runs = nullptr);
  /*!< Inserts \a text at \a offset. */
  void erase();
  /*!< Deletes the selection. */
  void erase(std::int32_t start_offset, std::int32_t end_offset);
  /*!< Deletes the text from \a start_offset to
       \a end_offset; nothing if \a start_offset is after
       \a end_offset. */

  std::string_view text() const;
  /*!< The text. */
  std::int32_t text_length() const;
  /*!< Its length in bytes. */
  std::string get_text(std::int32_t offset, std::int32_t length) const;
  /*!< \a length bytes from \a offset. */
  std::uint8_t byte_at(std::int32_t offset) const;
  /*!< The byte at \a offset, 0 outside the text. */

  std::int32_t count_lines() const;
  /*!< The number of lines. */
  std::int32_t current_line() const;
  /*!< The line of the selection's start. */
  void go_to_line(std::int32_t line_number);
  /*!< Puts the caret at the start of a line. */

  virtual void cut(Clipboard* clipboard);
  /*!< Copies the selection to \a clipboard and deletes
       it. */
  virtual void copy(Clipboard* clipboard);
  /*!< Puts the selection on \a clipboard as
       "text/plain". */
  virtual void paste(Clipboard* clipboard);
  /*!< Replaces the selection with the "text/plain" of
       \a clipboard, without disallowed characters. */
  void clear();
  /*!< Deletes the selection, to be undone as such. */
  virtual bool accepts_paste(Clipboard* clipboard);
  /*!< Whether \a clipboard has text to paste here. */

  virtual void undo(Clipboard* clipboard);
  /*!< Undoes the last change, or redoes what was
       undone. */
  UndoState undo_state(bool* is_redo) const;
  /*!< What undo() would undo; \a is_redo tells whether it
       would redo. */
  void set_does_undo(bool undo);
  /*!< Whether changes can be undone (by default). */
  bool does_undo() const;
  /*!< Whether changes can be undone. */
  void hide_typing(bool enabled);
  /*!< Whether the text is shown as bullets "•", one per
       character, for passwords (Haiku's password mode).
       Turning it on deletes the text (as Haiku) and what
       could undo it. While it is on, the text cannot be
       cut or copied by the shortcuts (msg_cut, msg_copy), a
       double click selects all of it, and scripting
       (TextField's "Value" and "Text") cannot read
       it; text() still has it. */
  bool is_typing_hidden() const;
  /*!< Whether the text is shown as bullets. */
  virtual void select(std::int32_t start_offset, std::int32_t end_offset);
  /*!< Selects the text between the offsets; equal
       offsets place the caret. */
  void select_all();
  /*!< Selects all of the text. */
  void get_selection(std::int32_t* start, std::int32_t* end) const;
  /*!< The selection; 0, 0 if not selectable. */

  void adopt_system_colors();
  /*!< The document colors of the palette (a tint darker
       when not editable). */
  void set_text_color(std::optional<gfx::Color> color);
  /*!< The color of the text without a color of its own;
       std::nullopt for the palette's document text color.
       NewGUI: the text follows it as long as no
       set_font_and_color() gave it a color. */
  std::optional<gfx::Color> text_color() const;
  /*!< The color set by set_text_color(). */
  void set_text_color(look::ColorRole which);
  /*!< NewGUI, as Haiku's SetHighUIColor(): the text
       without a color of its own is the palette's color
       \a which and follows the application's colors
       (B_DOCUMENT_TEXT_COLOR by default). */

  void set_font_and_color(const text::Font* font,
                          text::FontModeFlags mode = text::font_all,
                          const gfx::Color* color = nullptr);
  /*!< Styles the selection (or, without one, what is
       typed next); \a mode says which properties of
       \a font count, the color counts with all or none.
       Not stylable: all of the text. */
  void set_font_and_color(std::int32_t start_offset, std::int32_t end_offset,
                          const text::Font* font,
                          text::FontModeFlags mode = text::font_all,
                          const gfx::Color* color = nullptr);
  /*!< Styles the text between the offsets. */
  void get_font_and_color(std::int32_t offset, text::Font* font,
                          gfx::Color* color = nullptr) const;
  /*!< The style at \a offset. */
  void get_font_and_color(text::Font* font, text::FontModeFlags* mode,
                          gfx::Color* color = nullptr,
                          bool* same_color = nullptr) const;
  /*!< The style of the selection: \a mode keeps what
       all of it shares, \a same_color whether it has one
       color. */
  void set_run_array(std::int32_t start_offset, std::int32_t end_offset,
                     const TextRunArray& runs);
  /*!< Styles the text between the offsets by \a runs
       (offsets relative to \a start_offset). Not
       stylable: all of the text by the first run. */
  TextRunArray run_array(std::int32_t start_offset,
                         std::int32_t end_offset) const;
  /*!< The runs between the offsets, relative to
       \a start_offset. */
  void set_stylable(bool stylable);
  /*!< Whether runs of the text can have their own
       style (not by default). */
  bool is_stylable() const;
  /*!< Whether it is stylable. */

  static std::vector<std::byte> flatten_run_array(const TextRunArray& runs);
  /*!< \a runs in Haiku's flattened format ('Ali!',
       big endian), as on the clipboard. */
  static std::expected<TextRunArray, Error> unflatten_run_array(
      std::span<const std::byte> data);
  /*!< The runs of flattened \a data; bad_data if it is
       not in that format. */

  std::int32_t line_at(std::int32_t offset) const;
  /*!< The line of \a offset. */
  std::int32_t line_at(gfx::Point point) const;
  /*!< The line at \a point. */
  gfx::Point point_at(std::int32_t offset, float* height = nullptr) const;
  /*!< The top of the caret at \a offset, and the line's
       height. */
  std::int32_t offset_at(gfx::Point point) const;
  /*!< The offset nearest to \a point. */
  std::int32_t offset_at(std::int32_t line) const;
  /*!< The first offset of \a line. */
  virtual void find_word(std::int32_t offset, std::int32_t* from_offset,
                         std::int32_t* to_offset);
  /*!< The word around \a offset, as a double click
       selects it. */

  float line_width(std::int32_t line_number = 0) const;
  /*!< The width of a line without its line break. */
  float line_height(std::int32_t line_number = 0) const;
  /*!< The height of a line. */
  float text_height(std::int32_t start_line, std::int32_t end_line) const;
  /*!< The height of lines \a start_line to \a end_line. */
  void get_text_region(std::int32_t start_offset, std::int32_t end_offset,
                       gfx::Region* out_region) const;
  /*!< The area the text between the offsets takes, as
       the selection is drawn. */

  virtual void scroll_to_offset(std::int32_t offset);
  /*!< Scrolls so that \a offset is visible. */
  void scroll_to_selection();
  /*!< Scrolls to the selection's start. */
  void highlight(std::int32_t start_offset, std::int32_t end_offset);
  /*!< Redraws the text between the offsets (Haiku
       inverted it). */

  void set_text_rect(gfx::Rect rect);
  /*!< Where the text goes; the insets follow. */
  gfx::Rect text_rect() const;
  /*!< Where the text is. */
  void set_insets(float left, float top, float right, float bottom);
  /*!< The space between the bounds and the text. */
  void get_insets(float* left, float* top, float* right, float* bottom) const;
  /*!< The insets; pointers may be nullptr. */

  void set_tab_width(float width);
  /*!< The distance of tab stops (28 by default). */
  float tab_width() const;
  /*!< The distance of tab stops. */
  void make_selectable(bool selectable = true);
  /*!< Whether the text can be selected. */
  bool is_selectable() const;
  /*!< Whether the text can be selected. */
  void make_editable(bool editable = true);
  /*!< Whether the text can be changed. */
  bool is_editable() const;
  /*!< Whether the text can be changed. */
  void set_word_wrap(bool wrap);
  /*!< Whether lines wrap at the text rectangle. */
  bool does_word_wrap() const;
  /*!< Whether lines wrap. */
  virtual bool can_end_line(std::int32_t offset);
  /*!< Whether a line may begin at the byte \a offset when
       the text wraps: by default as UAX #14 says. Asked at
       each caret position inside the text, not at line
       breaks, while the lines are laid out. Haiku asks
       whether a line may end after the character at
       \a offset, by its own character classes. */
  void make_resizable(bool resize, View* resize_view = nullptr);
  /*!< With \a resize, \a resize_view (usually a parent
       of this view, laid out so that the view follows it)
       grows and shrinks to the width of the text, moved
       for a centered or right alignment, as Tracker's
       rename field; this turns wrapping off and makes the
       right inset the left one. Without, the view keeps its
       size. \a resize_view must outlive the setting. */
  bool is_resizable() const;
  /*!< Whether make_resizable() is on. */
  void set_max_bytes(std::int32_t max);
  /*!< The most bytes the text may have; longer text is
       cut. A typed character, a paste or a drop that
       would make it longer changes nothing (Haiku
       deleted the selection it replaced); text that
       assistive technology sets is cut to fit, at the
       start of a character. set_text() is not limited by
       it. */
  std::int32_t max_bytes() const;
  /*!< The most bytes the text may have. */
  void disallow_char(std::uint32_t character);
  /*!< \a character cannot be typed: it is dropped from
       typing, a paste, a drop and text that assistive
       technology sets, not from set_text() or insert(). */
  void allow_char(std::uint32_t character);
  /*!< \a character can be typed again. */
  void set_alignment(layout::HorizontalAlignment alignment);
  /*!< Left, Center or Right. */
  layout::HorizontalAlignment alignment() const;
  /*!< The lines' alignment. */
  void set_autoindent(bool state);
  /*!< A new line starts with the white space of the
       one before. */
  bool does_autoindent() const;
  /*!< Whether new lines are indented. */
  void set_color_space(gfx::ColorSpace colors);
  /*!< Kept for color_space() only: the view draws without
       an offscreen bitmap (Haiku: the color space of the
       one it draws into while being resized). */
  gfx::ColorSpace color_space() const;
  /*!< As set; ColorSpace::rgb32 at first (Haiku: B_CMAP8,
       which NewGUI does not have). */

  void resize_to_preferred() override;
  void get_preferred_size(float* width, float* height) override;
  gfx::Size min_size() override;
  /*!< Three lines' height wide, one line high, with the
       insets; without wrapping as wide as the text. */
  gfx::Size max_size() override;
  /*!< Unlimited. */
  gfx::Size preferred_size() override;
  bool has_height_for_width() override;
  /*!< True if not editable. */
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role multiline_text_input, password_input if it hides
       typing, label if it can be neither edited nor
       selected; its text as value (never a password),
       its selection in its text runs, read_only;
       set_text_selection if selectable; set_value and
       replace_selected_text if editable. */
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< Its text runs (get_accessible_text()), not for a
       label. */
  std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;
  /*!< SetValue ("value") sets the text;
       set_text_selection selects between the positions;
       replace_selected_text replaces the selection by
       "value". Both edits count as typing: characters
       disallow_char() names are dropped, the text is cut
       to max_bytes() at the start of a character, the
       caret goes after the new text, and undo() takes
       the edit back. */
  void get_accessible_text(
      std::vector<accessibility::AccessibleItem>* runs,
      std::optional<accessibility::AccessibleTextSelection>* selection) const;
  /*!< Its text as text runs, for its node or the node of
       a control it is part of: a run per line, or per 255
       characters of a long one, with the line break at
       its end; an empty run for an empty last line. The
       characters are graphemes; a text that hides typing
       gives a bullet per character and no words. Frames
       in its own coordinates. \a selection, if not
       nullptr, is its selection in them, the focus
       where the caret is. */
  std::int32_t accessible_text_offset(
      accessibility::AccessibleTextPosition position) const;
  /*!< The byte offset of \a position in its text runs,
       -1 if there is no such place. */

 protected:
  virtual void insert_text(std::string_view text, std::int32_t offset,
                           const TextRunArray* runs);
  /*!< Hook: puts \a text into the text at \a offset,
       styled by \a runs (or the null style); the
       selection follows. */
  virtual void delete_text(std::int32_t from_offset, std::int32_t to_offset);
  /*!< Hook: takes the bytes out of the text; the
       selection follows. */

  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  struct LayoutData {
    float left_inset = 0;
    float top_inset = 0;
    float right_inset = 0;
    float bottom_inset = 0;
    bool overridden = false;
    gfx::Size min = {0, 0};
    gfx::Size preferred = {0, 0};
    bool valid = false;
  };

  // The text an input method composes (Haiku's InlineInput). No default
  // member initializers, see TrackState.
  struct InlineInput {
    std::int32_t offset;
    std::int32_t length;
    std::int32_t selection_offset;
    std::int32_t selection_length;
    bool active;
    std::vector<std::pair<std::int32_t, std::int32_t>> clauses;
  };

  class UndoBuffer;
  class CutUndoBuffer;
  class PasteUndoBuffer;
  class DropUndoBuffer;
  class ClearUndoBuffer;
  class TypingUndoBuffer;

  // What mouse_down() starts and mouse_moved() follows (Haiku's
  // TextTrackState). No default member initializers: Clang does not
  // count a nested class with them as constructible inside TextView.
  // No default member initializers: a nested class with them is not
  // default constructible for std::optional while TextView is incomplete
  // (Clang with libstdc++); it is made with all its members.
  struct TrackState {
    std::int32_t click_offset;
    bool shift_down;
    std::int32_t anchor;
    std::int32_t sel_start;
    std::int32_t sel_end;
    gfx::Point where;  // the mouse, on the screen
    std::unique_ptr<MessageRunner> runner;
    // scrolls while the mouse stands outside
    bool dragging;
    // pressed in the selection: moving drags it
    // (Haiku: a valid selectionRect)
    gfx::Point pressed;  // where, in the view
  };

  void init_object(gfx::Rect text_rect,
                   const text::Font* initial_font = nullptr,
                   const gfx::Color* initial_color = nullptr);
  void validate_layout_data();
  void reset_text_rect();
  void refresh_layout();
  std::pair<std::int32_t, std::int32_t> lines_under(
      const gfx::Rect& rect) const;
  std::function<bool(std::size_t, bool)> line_breaks();
  void refresh(std::optional<std::int32_t> scroll_to = std::nullopt);
  void handle_backspace(std::int32_t modifiers = -1);
  void handle_arrow_key(std::uint8_t arrow_key, std::int32_t modifiers = -1);
  void select_from_anchor(std::int32_t previous_caret, std::int32_t* sel_start,
                          std::int32_t* sel_end) const;
  void handle_delete(std::int32_t modifiers = -1);
  void handle_page_key(std::uint8_t page_key, std::int32_t modifiers = -1);
  void handle_alpha_key(std::string_view bytes);
  void do_insert_text(std::string_view text, std::int32_t offset,
                      const TextRunArray* runs = nullptr, bool refresh = true);
  bool exceeds_max_bytes(std::int32_t removed_bytes,
                         std::size_t inserted_bytes) const;
  void apply_style_range(std::int32_t from_offset, std::int32_t to_offset,
                         text::FontModeFlags mode = text::font_all,
                         const text::Font* font = nullptr,
                         const std::optional<gfx::Color>* color = nullptr,
                         bool sync_null_style = true);
  void apply_run_array(std::int32_t start_offset, std::int32_t end_offset,
                       const TextRunArray& runs);
  std::vector<details::TextStyleRunEntry> style_runs(
      std::int32_t start_offset, std::int32_t end_offset) const;
  void set_style_runs(std::int32_t start_offset, std::int32_t end_offset,
                      const std::vector<details::TextStyleRunEntry>& runs);
  void insert_styled(std::int32_t offset, std::string_view text,
                     const std::vector<details::TextStyleRunEntry>& runs);
  std::vector<text::TextStyleRun> layout_runs() const;
  gfx::Color resolved_color(const std::optional<gfx::Color>& color) const;
  bool message_dropped(Message* message, gfx::Point where);
  std::string filter_disallowed_chars(std::string_view text,
                                      TextRunArray* run_array = nullptr) const;
  TextRunArray resolved_runs(
      const std::vector<details::TextStyleRunEntry>& runs) const;
  TypingUndoBuffer* typing_undo();
  void handle_input_method_changed(Message* message);
  void remove_inline_input();
  void cancel_input_method();
  void update_text_input_area();
  void show_caret();
  void hide_caret();
  void invalidate_caret();
  void start_blinking();
  void stop_mouse_tracking();
  bool perform_mouse_up(gfx::Point where);
  bool perform_mouse_moved(gfx::Point where);
  void perform_auto_scrolling();
  void show_context_menu(gfx::Point where);
  void track_mouse(gfx::Point where, const Message* message);
  void track_drag(gfx::Point where);
  void drag_caret(std::int32_t offset);
  void initiate_drag();
  void auto_resize(bool redraw);
  void update_scrollbars();
  void scroll_text_by(float horizontal, float vertical);
  void scroll_text_to(float x, float y);
  void activate();
  void deactivate();
  std::int32_t current_modifiers() const;
  std::uint32_t char_classification(std::int32_t offset) const;
  std::int32_t next_initial_byte(std::int32_t offset) const;
  std::int32_t previous_initial_byte(std::int32_t offset) const;
  std::int32_t previous_line_start(std::int32_t offset);
  std::int32_t next_line_end(std::int32_t offset);
  std::int32_t previous_word_boundary(std::int32_t offset);
  std::int32_t next_word_boundary(std::int32_t offset);
  std::int32_t previous_word_start(std::int32_t offset);
  std::int32_t next_word_end(std::int32_t offset);
  bool is_on_empty_last_line(std::int32_t offset) const;
  void update_insets(const gfx::Rect& rect);
  float text_width() const;
  float full_text_height() const;
  float uneditable_tint() const;

  std::string text_;
  text::TextLayout layout_;
  gfx::Rect text_rect_ = {0, 0, 0, 0};
  std::int32_t sel_start_ = 0;
  std::int32_t sel_end_ = 0;
  bool caret_visible_ = false;
  std::int32_t drag_offset_ = -1;  // where a drop would go, or -1
  std::int32_t caret_offset_ = 0;
  std::int32_t click_count_ = 0;
  std::optional<std::int64_t> click_time_;
  bool active_ = false;
  float tab_width_ = 28;
  bool selectable_ = true;
  bool editable_ = true;
  bool wrap_ = true;
  bool resizable_ = false;
  View* container_view_ = nullptr;  // resized with the text
  bool hide_typing_ = false;
  std::optional<bool> proposed_line_break_;
  // UAX #14's answer, while the layout asks
  // can_end_line()
  std::int32_t max_bytes_ = INT32_MAX;
  std::vector<std::uint32_t> disallowed_chars_;
  layout::HorizontalAlignment alignment_ = layout::HorizontalAlignment::left;
  bool autoindent_ = false;
  gfx::ColorSpace color_space_ = gfx::ColorSpace::rgb32;
  std::optional<TrackState> tracking_mouse_;
  LayoutData layout_data_;
  std::int32_t last_click_offset_ = -1;
  std::unique_ptr<MessageRunner> caret_runner_;
  std::unique_ptr<UndoBuffer> undo_;
  std::optional<gfx::Color> text_color_;
  look::ColorRole text_ui_color_ = look::ColorRole::document_text;
  std::unique_ptr<details::TextStyleBuffer> styles_;
  // the role fonts when it was made or the look last changed
  // (be_plain_font, be_bold_font, be_fixed_font)
  std::array<text::Font, 3> role_fonts_;
  bool stylable_ = false;
  std::unique_ptr<InlineInput> inline_;
  std::vector<std::pair<std::uint32_t, ModifierFlags>> installed_shortcuts_;
};

}  // namespace ngui::widgets
