/*
 * Copyright 2007-2020, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief TextView: editable, styled text.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/view.hpp>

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

namespace ngui {
class Clipboard;
class Handler;
class MessageRunner;
}  // namespace ngui

namespace ngui::gfx {
class Bitmap;
}  // namespace ngui::gfx

namespace ngui::widgets::details {
class TextInput;
class TextStyleBuffer;
struct TextStyleRunEntry;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class AbstractSpinner;

/// A run of styled text (Haiku's text_run): from its offset on, in its font
/// and color.
struct TextRun {
  /// Where it begins, relative to the start of the text it styles.
  std::int32_t offset = 0;
  text::Font font;     ///< Its font.
  gfx::Color color{};  ///< Its color.
};

/// The runs of a text (Haiku's text_run_array), sorted by offset.
using TextRunArray = std::vector<TextRun>;

/// What TextView::undo() would undo (Haiku's undo_state).
enum class UndoState : std::uint8_t {
  unavailable,  ///< B_UNDO_UNAVAILABLE: nothing.
  typing,       ///< B_UNDO_TYPING
  cut,          ///< B_UNDO_CUT
  paste,        ///< B_UNDO_PASTE
  clear,        ///< B_UNDO_CLEAR
  drop          ///< B_UNDO_DROP
};

/// A view that shows and edits text (Haiku's BTextView): lines
/// wrapped at its width (or not), a selection, a blinking caret, editing with
/// the keyboard (arrows, Home/End, Page Up/Down, Backspace, Delete, with Shift
/// to select and Command or Option to go by words or lines), selecting with the
/// mouse (double click: words, triple click: lines), scrolling with its scroll
/// bars. Offsets are byte offsets into the UTF-8 text; the caret moves by
/// graphemes.
///
/// Three units occur in this interface, and each place says which it means.
/// Bytes: offsets, lengths and max_bytes(). Code points (Unicode scalar
/// values): the characters disallow_char() names, the bullets of hide_typing()
/// and the cut of text that assistive technology sets. Graphemes
/// (user-perceived characters, UAX #29, which may be several code points): the
/// steps of the caret, what Backspace and Delete remove, the cut of
/// set_max_bytes() and the characters of the text runs for assistive
/// technology.
///
/// A stylable text view (set_stylable()) has a font and color per run of text
/// (set_font_and_color(), set_run_array()); otherwise one for all of it. Typed
/// and inserted text takes the style before it, or the one set_font_and_color()
/// gave the caret (Haiku's "null style"). Copying puts the runs on the
/// clipboard too ("application/x-vnd.Be-text_run_array", Haiku's flattened
/// format), pasting into a stylable view takes them; undoing restores them. The
/// text starts in the font given to the constructor or the view's
/// (View::set_font() afterwards does not change it, as Haiku's); the plain,
/// bold and fixed fonts follow the look.
///
/// Differences to Haiku: the text is laid out by TextLayout, again after each
/// change (Haiku: only the changed lines), and is kept in a std::string (Haiku:
/// a gap buffer). Text without a color of its own is drawn in the text color
/// (set_text_color(), by default the palette's), so that it follows the
/// palette; get_font_and_color() and run_array() report that color, and runs in
/// that color (set_run_array(), pasting) follow it too. The selection and the
/// caret are drawn by draw() (Haiku inverted them on the screen); the caret
/// blinks on a timer of its own (Haiku: Pulse()), so the default flags have no
/// ViewFlag::pulse_needed (Haiku's have B_PULSE_NEEDED) and its window does not
/// wake up for nothing; a subclass that wants pulse() sets the flag.
/// count_lines() counts the empty line after a final line break. Input methods
/// (msg_input_method_event) compose their text inline, on Haiku's colors; the
/// window's platform shows their candidates at the caret. Composed text is
/// typed text: the view shows of it what max_bytes() and disallow_char() let
/// in, also before it is confirmed. The secondary button opens Haiku's context
/// menu (undo, redo, cut, copy, paste, select all); while selecting, the view
/// scrolls towards the mouse when it is outside (Haiku: 40 steps a second, by
/// the distance to the border). Pressed in the selection and moved, the
/// selection is dragged (get_drag_parameters()); dropped into the same view it
/// moves, elsewhere it is copied, also to other applications (the MIME
/// fields); a drag that may be dropped shows a caret where it would go.
/// make_resizable() fits a container to the text.
class LIBNGUI_EXPORT TextView : public View {
 public:
  /// A text view at \a frame whose text goes into \a text_rect (its own
  /// coordinates).
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param text_rect Where the text goes, in the view's own coordinates.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw);
  /// As above; its text has \a initial_font (nullptr: the view's font) and
  /// \a initial_color (nullptr: the text color).
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param text_rect Where the text goes, in the view's own coordinates.
  /// \param initial_font The text's font, copied; nullptr for the view's font.
  /// \param initial_color The text's color, copied; nullptr for the text color.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  TextView(gfx::Rect frame, std::string_view name, gfx::Rect text_rect,
           const text::Font* initial_font, const gfx::Color* initial_color,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw);
  /// A text view for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param flags What it asks of its window (flags()).
  explicit TextView(std::string_view name,
                    ViewFlags flags = ViewFlag::will_draw);
  /// As above, with \a initial_font and \a initial_color as for the other
  /// constructor.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param initial_font The text's font, copied; nullptr for the view's font.
  /// \param initial_color The text's color, copied; nullptr for the text color.
  /// \param flags What it asks of its window (flags()).
  TextView(std::string_view name, const text::Font* initial_font,
           const gfx::Color* initial_color,
           ViewFlags flags = ViewFlag::will_draw);
  /// Destroys the view and its text.
  ~TextView() override;
  TextView(const TextView&) = delete;
  TextView& operator=(const TextView&) = delete;
  TextView(TextView&&) = delete;
  TextView& operator=(TextView&&) = delete;

  void attached_to_window() override;
  void detached_from_window() override;
  /// The text and, while the view is active (the focus of an active window),
  /// the selection and the caret: the selection on the look's selection color
  /// where the look has one (look::ControlLook::text_selection_background()),
  /// otherwise inverted.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Places the caret, selects words (double click) or lines (triple click),
  /// extends with Shift.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;
  void mouse_up(gfx::Point where) override;
  /// Extends the selection while the button is down.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, valid during the call; nullptr if
  /// nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  void window_activated(bool active) override;
  /// Edits the text and moves the caret.
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  /// NewGUI: the context menu below the caret (at \a where if the caret is out
  /// of sight).
  /// \param where The middle of its bounds, in its coordinates.
  /// \return Always true: it shows its context menu.
  bool context_menu_requested(gfx::Point where) override;
  void frame_resized(float new_width, float new_height) override;
  void make_focus(bool focus = true) override;
  /// msg_cut, msg_copy, msg_paste (the system clipboard), msg_undo,
  /// msg_select_all, msg_input_method_event, and the navigation shortcuts it
  /// installs while active; dropped messages it accepts.
  /// \param message The message to handle; not nullptr.
  void message_received(Message* message) override;
  /// Whether it takes a dropped message: editable, and text ("text/plain") in
  /// it.
  /// \param message The dropped or dragged message; may be nullptr.
  /// \return true if the view is editable and \a message has "text/plain",
  /// false otherwise (also for nullptr).
  [[nodiscard]] virtual bool accepts_drop(const Message* message);
  /// What dragging the selection drags (Haiku's GetDragParameters()): adds
  /// "be:originator" (this view), the text as "text/plain" and its runs as
  /// "application/x-vnd.Be-text_run_array" (both TypeCode::mime) to \a drag; no
  /// bitmap (the selection itself is shown) and no handler for replies (the
  /// view).
  /// \param drag The drag message to add to; nothing happens for nullptr.
  /// \param bitmap Receives nullptr (no bitmap); may be nullptr.
  /// \param point Where the mouse is in the bitmap; left as it is.
  /// \param handler Receives nullptr (the view gets the replies); may be
  /// nullptr.
  virtual void get_drag_parameters(Message* drag,
                                   std::unique_ptr<gfx::Bitmap>* bitmap,
                                   gfx::Point* point, Handler** handler);

  /// Replaces the text, styled by \a runs if stylable; the caret goes to 0.
  /// The call is not recorded for undo(), and it forgets the recorded step:
  /// undo_state() is UndoState::unavailable afterwards, since the step
  /// belonged to the text that is gone. (NewGUI: Haiku keeps the step and
  /// applies it to the new text.)
  /// \param text The new text, UTF-8; not limited by max_bytes().
  /// \param runs Its styles, offsets relative to its start; nullptr (or a view
  /// that is not stylable) for the null style.
  void set_text(std::string_view text, const TextRunArray* runs = nullptr);
  /// Inserts \a text at the selection's start.
  /// \param text The text to insert, UTF-8; nothing happens if it would exceed
  /// max_bytes().
  /// \param runs Its styles, offsets relative to its start; nullptr (or a view
  /// that is not stylable) for the null style.
  void insert(std::string_view text, const TextRunArray* runs = nullptr);
  /// Inserts \a text at \a offset.
  /// \param offset The byte offset to insert at; clamped to the text.
  /// \param text The text to insert, UTF-8; nothing happens if it would exceed
  /// max_bytes().
  /// \param runs Its styles, offsets relative to its start; nullptr (or a view
  /// that is not stylable) for the null style.
  void insert(std::int32_t offset, std::string_view text,
              const TextRunArray* runs = nullptr);
  /// Deletes the selection.
  void erase();
  /// Deletes the text from \a start_offset to \a end_offset; nothing if
  /// \a start_offset is after \a end_offset.
  /// \param start_offset The byte offset of the first byte to delete; clamped
  /// to the text.
  /// \param end_offset The byte offset after the last; clamped to the text.
  void erase(std::int32_t start_offset, std::int32_t end_offset);

  /// The text.
  /// \return The text, UTF-8; valid until the text changes.
  [[nodiscard]] std::string_view text() const;
  /// Its length in bytes.
  /// \return The number of bytes.
  [[nodiscard]] std::int32_t text_length() const;
  /// \a length bytes from \a offset.
  /// \param offset The byte offset of the first byte.
  /// \param length The number of bytes; cut at the end of the text.
  /// \return The bytes; empty if \a offset is outside the text or \a length is
  /// below 1.
  [[nodiscard]] std::string get_text(std::int32_t offset,
                                     std::int32_t length) const;
  /// The byte at \a offset, 0 outside the text.
  /// \param offset The byte offset.
  /// \return The byte; 0 outside the text.
  [[nodiscard]] std::uint8_t byte_at(std::int32_t offset) const;

  /// The number of lines.
  /// \return The number of lines, the empty line after a final line break
  /// included.
  [[nodiscard]] std::int32_t count_lines() const;
  /// The line of the selection's start.
  /// \return The line's index, from 0.
  [[nodiscard]] std::int32_t current_line() const;
  /// Puts the caret at the start of a line.
  /// \param index The line's index, from 0; below 0 the start of the text, past
  /// the last line its end.
  void go_to_line(std::int32_t index);

  /// Copies the selection to \a clipboard (through copy()) and deletes it.
  /// The selection is deleted only once the clipboard has it: if the
  /// clipboard cannot be written (Clipboard::commit() fails), the text stays
  /// and no step is recorded. Without a selection nothing happens: the
  /// clipboard keeps its content and the step undo() would take back stays.
  /// (NewGUI: Haiku deletes whatever became of the copy, and empties the
  /// clipboard for no selection.)
  /// \param clipboard The clipboard; not nullptr, which is a programming error
  /// (ADR-138): asserted, and in a release build nothing happens. Nothing
  /// happens either if the view is not editable.
  virtual void cut(Clipboard* clipboard);
  /// Puts the selection on \a clipboard as "text/plain". Without a selection
  /// nothing happens: the clipboard keeps its content. (NewGUI: Haiku empties
  /// it.)
  /// \param clipboard The clipboard; not nullptr, which is a programming error
  /// (ADR-138): asserted, and in a release build nothing happens. A stylable
  /// view adds the runs.
  virtual void copy(Clipboard* clipboard);
  /// Replaces the selection with the "text/plain" of \a clipboard, without
  /// the code points disallow_char() names.
  /// \param clipboard The clipboard; not nullptr, which is a programming error
  /// (ADR-138): asserted, and in a release build nothing happens. Nothing
  /// happens either if the view is not editable or the text would exceed
  /// max_bytes().
  virtual void paste(Clipboard* clipboard);
  /// Deletes the selection, to be undone as such; nothing happens without
  /// one.
  void clear();
  /// Whether \a clipboard has text to paste here.
  /// \param clipboard The clipboard; may be nullptr.
  /// \return true if the view is editable and \a clipboard has "text/plain",
  /// false otherwise.
  [[nodiscard]] virtual bool accepts_paste(Clipboard* clipboard);

  /// Undoes the last change, or redoes what was undone (undo_state() tells
  /// which). Nothing happens while undo_state() is UndoState::unavailable.
  /// Both put back what was there, where it was: also a text longer than
  /// max_bytes() (set_text()), and in a view that cannot be selected.
  /// The selection afterwards is Haiku's: undoing a paste or a drop selects
  /// the text that was selected before; undoing a cut, a deletion or typing
  /// leaves the caret at the start of what came back, nothing selected.
  /// \param clipboard The clipboard that redoing a cut puts the cut text on
  /// again; no other step reads or writes it (undoing a cut or a paste and
  /// redoing a paste leave it alone). May be nullptr unless the call redoes a
  /// cut (undo_state() gives UndoState::cut and a redo): there nullptr is a
  /// programming error (ADR-138), asserted, and in a release build nothing is
  /// redone and the step stays to be redone. It stays to be redone as well if
  /// the clipboard cannot be written, as cut() keeps the text then.
  virtual void undo(Clipboard* clipboard);
  /// What undo() would undo; \a is_redo tells whether it would redo.
  /// \param is_redo Receives whether undo() would redo, false while undoing is
  /// off; may be nullptr.
  /// \return What undo() would undo; unavailable if nothing, or if undoing is
  /// off.
  [[nodiscard]] UndoState undo_state(bool* is_redo) const;
  /// Whether changes can be undone (by default).
  /// \param undo true to record changes for undo(), false to stop and forget
  /// them.
  void set_does_undo(bool undo);
  /// Whether changes can be undone.
  /// \return true if changes are recorded for undo() (the default), false
  /// otherwise.
  [[nodiscard]] bool does_undo() const;
  /// Whether the text is shown as bullets "•", one per code point, for
  /// passwords (Haiku's password mode). Turning it on deletes the text (as
  /// Haiku) and what could undo it. While it is on, the text cannot be cut or
  /// copied by the shortcuts (msg_cut, msg_copy), its selection cannot be
  /// dragged (a press in it is a click), a double click selects all of it,
  /// scripting (TextField's "Value" and "Text") cannot read it and assistive
  /// technology gets no value; these are the ways the user or another program
  /// could take it out (ADR-067). The application's own calls are not
  /// limited: text() still has it, and copy() and cut() work.
  /// \param enabled true to show bullets, false to show the text.
  void hide_typing(bool enabled);
  /// Whether the text is shown as bullets.
  /// \return true if the text is shown as bullets, false otherwise.
  [[nodiscard]] bool is_typing_hidden() const;
  /// Whether its typing is kept out of recordings.
  /// \return true while typing is hidden, else as View::is_input_private().
  [[nodiscard]] bool is_input_private() const override;
  /// Selects the text between the offsets; equal offsets place the caret.
  /// \param start_offset The byte offset of the selection's start; clamped to
  /// the text.
  /// \param end_offset The byte offset of its end; clamped to the text. Nothing
  /// happens if it lies before \a start_offset or the view is not selectable.
  virtual void select(std::int32_t start_offset, std::int32_t end_offset);
  /// Selects all of the text.
  void select_all();
  /// The selection; 0, 0 if not selectable.
  /// \param start Receives the byte offset of the selection's start; may be
  /// nullptr.
  /// \param end Receives the byte offset of its end; may be nullptr.
  void get_selection(std::int32_t* start, std::int32_t* end) const;

  /// The document colors of the palette (a tint darker when not editable).
  void adopt_system_colors();
  /// The color of the text without a color of its own; std::nullopt for the
  /// palette's color of the role set_text_color(look::ColorRole) gave
  /// (document_text unless set). NewGUI: the text follows it as long as no
  /// set_font_and_color() gave it a color.
  /// \param color The color; std::nullopt to follow the palette's color again.
  void set_text_color(std::optional<gfx::Color> color);
  /// The color set by set_text_color().
  /// \return The color; std::nullopt if none is set and the text follows the
  /// palette.
  [[nodiscard]] std::optional<gfx::Color> text_color() const;
  /// NewGUI, as Haiku's SetHighUIColor(): the text without a color of its own
  /// is the palette's color \a which and follows the application's colors
  /// (B_DOCUMENT_TEXT_COLOR by default). draw() draws it in that color, and
  /// get_font_and_color() and run_array() report it; a color given with
  /// set_text_color(std::optional<gfx::Color>) before is dropped.
  /// \param which The palette's color the text takes.
  void set_text_color(look::ColorRole which);

  /// Styles the selection (or, without one, what is typed next); \a mode says
  /// which properties of \a font count, the color counts with all or none. Not
  /// stylable: all of the text.
  /// \param font The font to take the properties from; nullptr for the null
  /// style's font (that of the caret).
  /// \param mode Which properties of \a font to take: family and style, face
  /// and size; the others are ignored (NewGUI: a run has no spacing or false
  /// bold width of its own, unlike View::set_font()).
  /// \param color The new color, copied; nullptr for the null style's color. It
  /// counts only with all of \a mode or none.
  void set_font_and_color(const text::Font* font,
                          text::FontModeFlags mode = text::font_all,
                          const gfx::Color* color = nullptr);
  /// Styles the text between the offsets.
  /// \param start_offset The byte offset of the start; clamped to the text,
  /// ignored if not stylable.
  /// \param end_offset The byte offset of the end; clamped to the text, ignored
  /// if not stylable.
  /// \param font The font to take the properties from; nullptr for the null
  /// style's font (that of the caret).
  /// \param mode Which properties of \a font to take: family and style, face
  /// and size; the others are ignored (NewGUI: a run has no spacing or false
  /// bold width of its own, unlike View::set_font()).
  /// \param color The new color, copied; nullptr for the null style's color. It
  /// counts only with all of \a mode or none.
  void set_font_and_color(std::int32_t start_offset, std::int32_t end_offset,
                          const text::Font* font,
                          text::FontModeFlags mode = text::font_all,
                          const gfx::Color* color = nullptr);
  /// The style at \a offset.
  /// \param offset The byte offset.
  /// \param font Receives the font; may be nullptr.
  /// \param color Receives the color, the text color if the text has none of
  /// its own; may be nullptr.
  void get_font_and_color(std::int32_t offset, text::Font* font,
                          gfx::Color* color = nullptr) const;
  /// The style of the selection: \a mode keeps what all of it shares,
  /// \a same_color whether it has one color.
  /// \param font Receives the font of the selection; may be nullptr.
  /// \param mode Receives the properties all of the selection shares; may be
  /// nullptr.
  /// \param color Receives the color, the text color if the text has none of
  /// its own; may be nullptr.
  /// \param same_color Receives whether all of the selection has one color; may
  /// be nullptr.
  void get_font_and_color(text::Font* font, text::FontModeFlags* mode,
                          gfx::Color* color = nullptr,
                          bool* same_color = nullptr) const;
  /// Styles the text between the offsets by \a runs (offsets relative to
  /// \a start_offset). Not stylable: all of the text by the first run.
  /// \param start_offset The byte offset of the start; clamped to the text.
  /// \param end_offset The byte offset of the end; clamped to the text.
  /// \param runs The runs, sorted by offset; nothing happens for none in a view
  /// that is not stylable.
  void set_run_array(std::int32_t start_offset, std::int32_t end_offset,
                     const TextRunArray& runs);
  /// The runs between the offsets, relative to \a start_offset.
  /// \param start_offset The byte offset of the start; clamped to the text.
  /// \param end_offset The byte offset of the end; clamped to the text.
  /// \return The runs, sorted by offset, colors resolved to the text color
  /// where the text has none of its own.
  [[nodiscard]] TextRunArray run_array(std::int32_t start_offset,
                                       std::int32_t end_offset) const;
  /// Whether runs of the text can have their own style (not by default).
  /// \param stylable true to let runs have their own style, false for one style
  /// for all of the text.
  void set_stylable(bool stylable);
  /// Whether it is stylable.
  /// \return true if runs can have their own style, false otherwise.
  [[nodiscard]] bool is_stylable() const;

  /// \a runs in Haiku's flattened format ('Ali!', big endian), as on the
  /// clipboard.
  /// \param runs The runs to flatten.
  /// \return The bytes: a 12-byte header and 148 bytes per run; family and
  /// style names cut to 63 bytes.
  [[nodiscard]] static std::vector<std::byte> flatten_run_array(
      const TextRunArray& runs);
  /// The runs of flattened \a data; bad_data if it is not in that format.
  /// \param data The flattened bytes.
  /// \return The runs; ErrorCode::bad_data for a wrong header or data cut off.
  [[nodiscard]] static std::expected<TextRunArray, Error> unflatten_run_array(
      std::span<const std::byte> data);

  /// The line of \a offset.
  /// \param offset The byte offset; clamped to the text.
  /// \return The line's index, from 0.
  [[nodiscard]] std::int32_t line_at(std::int32_t offset) const;
  /// The line at \a point.
  /// \param point The point, in the view's coordinates; only its y counts.
  /// \return The line's index, from 0.
  [[nodiscard]] std::int32_t line_at(gfx::Point point) const;
  /// The top of the caret at \a offset.
  /// \param offset The byte offset; clamped to the text.
  /// \return The top of the caret, in the view's coordinates, rounded to whole
  /// pixels.
  [[nodiscard]] gfx::Point point_at(std::int32_t offset) const;
  /// The height of the caret at \a offset, its line's (NewGUI: Haiku's
  /// PointAt() gives it through an out-parameter).
  /// \param offset The byte offset; clamped to the text.
  /// \return The height, in logical pixels.
  [[nodiscard]] float caret_height(std::int32_t offset) const;
  /// The offset nearest to \a point.
  /// \param point The point, in the view's coordinates.
  /// \return The byte offset.
  [[nodiscard]] std::int32_t offset_at(gfx::Point point) const;
  /// The first offset of \a line.
  /// \param line The line's index, from 0.
  /// \return The byte offset; 0 for a negative \a line, text_length() past the
  /// last line.
  [[nodiscard]] std::int32_t offset_at(std::int32_t line) const;
  /// The word around \a offset, as a double click selects it.
  /// \param offset The byte offset.
  /// \param from_offset Receives the word's start, 0 for a negative \a offset
  /// and text_length() past the text; may be nullptr.
  /// \param to_offset Receives the word's end, likewise; may be nullptr.
  virtual void find_word(std::int32_t offset, std::int32_t* from_offset,
                         std::int32_t* to_offset);

  /// The width of a line without its line break.
  /// \param line_number The line's index, from 0.
  /// \return The width, in logical pixels; 0 for a line that does not exist.
  [[nodiscard]] float line_width(std::int32_t line_number = 0) const;
  /// The height of a line.
  /// \param line_number The line's index, from 0; clamped to the lines.
  /// \return The height, in logical pixels, rounded up; without text the height
  /// of the null style's font.
  [[nodiscard]] float line_height(std::int32_t line_number = 0) const;
  /// The height of lines \a start_line to \a end_line.
  /// \param start_line The first line's index, from 0; clamped to the lines.
  /// \param end_line The last line's index, included; clamped to the lines.
  /// \return The height, in logical pixels, rounded up.
  [[nodiscard]] float text_height(std::int32_t start_line,
                                  std::int32_t end_line) const;
  /// The area the text between the offsets takes, as the selection is drawn.
  /// \param start_offset The byte offset of the start; clamped to the text.
  /// \param end_offset The byte offset of the end; clamped to the text.
  /// \param out_region Receives the area, in the view's coordinates; empty for
  /// an empty range. Nothing happens for nullptr.
  void get_text_region(std::int32_t start_offset, std::int32_t end_offset,
                       gfx::Region* out_region) const;

  /// Scrolls so that \a offset is visible.
  /// \param offset The byte offset; clamped to the text.
  virtual void scroll_to_offset(std::int32_t offset);
  /// Scrolls to the selection's start.
  void scroll_to_selection();
  /// Redraws the text between the offsets (Haiku inverted it).
  /// \param start_offset The byte offset of the start; clamped to the text.
  /// \param end_offset The byte offset of the end; clamped to the text. Nothing
  /// happens for an empty range.
  void highlight(std::int32_t start_offset, std::int32_t end_offset);

  /// Where the text goes, kept as insets against the bounds: an inset that
  /// would be negative is 0, and a rectangle equal to the bounds of an
  /// editable or selectable view gets the default insets. Once set_insets()
  /// was called its insets stay, and the call places the text by them, not
  /// by \a rect (as in Haiku).
  /// \param rect The text rectangle, in the view's coordinates; without
  /// wrapping it reaches to the bounds' right and bottom edges.
  void set_text_rect(gfx::Rect rect);
  /// Where the text is.
  /// \return The text rectangle, in the view's coordinates.
  [[nodiscard]] gfx::Rect text_rect() const;
  /// The space between the bounds and the text. These insets stay: a later
  /// set_text_rect() no longer changes them.
  /// \param left The space left of the text, in logical pixels.
  /// \param top The space above the text, in logical pixels.
  /// \param right The space right of the text, in logical pixels.
  /// \param bottom The space below the text, in logical pixels.
  void set_insets(float left, float top, float right, float bottom);
  /// The space around the text (NewGUI: returned; Haiku's GetInsets() writes it
  /// into four out-parameters).
  /// \return The insets, in logical pixels.
  [[nodiscard]] gfx::Insets insets() const;

  /// The distance of tab stops (28 by default).
  /// \param width The distance, in logical pixels.
  void set_tab_width(float width);
  /// The distance of tab stops.
  /// \return The distance, in logical pixels.
  [[nodiscard]] float tab_width() const;
  /// Whether the text can be selected.
  /// \param selectable true to let the text be selected, false otherwise.
  void make_selectable(bool selectable = true);
  /// Whether the text can be selected.
  /// \return true if the text can be selected, false otherwise.
  [[nodiscard]] bool is_selectable() const;
  /// Whether the text can be changed. Making it read-only ends an input
  /// method's composition; the composed text stays, as when the view loses
  /// the focus.
  /// \param editable true to let the text be changed, false otherwise.
  void make_editable(bool editable = true);
  /// Whether the text can be changed.
  /// \return true if the text can be changed, false otherwise.
  [[nodiscard]] bool is_editable() const;
  /// Whether lines wrap at the text rectangle.
  /// \param wrap true to wrap lines at the text rectangle, false otherwise.
  void set_word_wrap(bool wrap);
  /// Whether lines wrap.
  /// \return true if lines wrap, false otherwise.
  [[nodiscard]] bool does_word_wrap() const;
  /// Whether a line may begin at the byte \a offset when the text wraps: by
  /// default as UAX #14 says. Asked at each caret position inside the text, not
  /// at line breaks, while the lines are laid out. Haiku asks whether a line
  /// may end after the character at \a offset, by its own character classes.
  /// \param offset The byte offset.
  /// \return true if a line may begin there, false otherwise (also outside the
  /// text).
  [[nodiscard]] virtual bool can_end_line(std::int32_t offset);
  /// With \a resize, \a resize_view (usually a parent of this view, laid out so
  /// that the view follows it) grows and shrinks to the width of the text,
  /// moved for a centered or right alignment, as Tracker's rename field; this
  /// turns wrapping off and makes the right inset the left one. Without, the
  /// view keeps its size. \a resize_view must outlive the setting.
  /// \param resize Whether \a resize_view follows the text's width.
  /// \param resize_view The view to resize, not owned; ignored without
  /// \a resize.
  void make_resizable(bool resize, View* resize_view = nullptr);
  /// Whether make_resizable() is on.
  /// \return true if make_resizable() is on, false otherwise.
  [[nodiscard]] bool is_resizable() const;
  /// The most bytes the text may have; longer text is cut. Typed text, a paste
  /// or a drop that would make it longer changes nothing (Haiku deleted the
  /// selection it replaced); text that assistive technology sets is cut to
  /// fit, at the start of a code point (ADR-006), and so is the text an input
  /// method composes, which is typed text too. set_text() is not limited by
  /// it, and neither are undo() and its redo, which put back what was there.
  /// \param max The most bytes; a longer text is cut at the start of a
  /// grapheme, so it may end up shorter than \a max.
  void set_max_bytes(std::int32_t max);
  /// The most bytes the text may have.
  /// \return The most bytes.
  [[nodiscard]] std::int32_t max_bytes() const;
  /// \a character cannot be entered by the user: the code point is dropped
  /// from what is typed, from the text an input method composes, from a paste,
  /// from a drop and from text that assistive technology sets, and the rest of
  /// that text goes in; not from set_text() or insert(). The text is compared
  /// code point by code point, not by bytes and not by graphemes: U+00E9 names
  /// the one code point "é", neither a byte of another character's UTF-8 nor
  /// an "e" followed by a combining accent. Bytes that are not well-formed
  /// UTF-8 name no code point and are never dropped. (Haiku compares single
  /// bytes.)
  /// \param character The code point, a Unicode scalar value (U+0000 to
  /// U+10FFFF without the surrogates U+D800 to U+DFFF). Any other value is
  /// outside the domain (ADR-138) and is ignored: nothing is disallowed.
  void disallow_char(std::uint32_t character);
  /// \a character can be entered again.
  /// \param character The code point, as given to disallow_char(); nothing
  /// happens for one that is not disallowed.
  void allow_char(std::uint32_t character);
  /// The code points from \a first to \a last cannot be entered by the user,
  /// as disallow_char() says for one. With allow_chars() this leaves a few
  /// characters of many: everything is disallowed, then the digits are
  /// allowed again. (NewGUI's own; Haiku has the single character only.)
  /// \param first The first code point of the range.
  /// \param last The last code point of the range, itself part of it. A
  /// range that ends before it starts names no code point, and neither does
  /// its part beyond U+10FFFF: nothing happens for them.
  void disallow_chars(std::uint32_t first, std::uint32_t last);
  /// The code points from \a first to \a last can be entered again.
  /// \param first The first code point of the range.
  /// \param last The last code point of the range, itself part of it;
  /// nothing happens for code points that are not disallowed.
  void allow_chars(std::uint32_t first, std::uint32_t last);
  /// How the lines are aligned: left, center or right.
  /// \param alignment left, center or right; other values are ignored.
  void set_alignment(layout::HorizontalAlignment alignment);
  /// The lines' alignment.
  /// \return left, center or right.
  [[nodiscard]] layout::HorizontalAlignment alignment() const;
  /// A new line starts with the white space of the one before.
  /// \param state Whether new lines are indented.
  void set_autoindent(bool state);
  /// Whether new lines are indented.
  /// \return true if new lines are indented, false otherwise.
  [[nodiscard]] bool does_autoindent() const;
  /// Kept for color_space() only: the view draws without an offscreen bitmap
  /// (Haiku: the color space of the one it draws into while being resized).
  /// \param colors The color space to report.
  void set_color_space(gfx::ColorSpace colors);
  /// As set; ColorSpace::rgb32 at first (Haiku: B_CMAP8, which NewGUI does not
  /// have).
  /// \return The color space set.
  [[nodiscard]] gfx::ColorSpace color_space() const;

  void resize_to_preferred() override;
  void get_preferred_size(float* width, float* height) override;
  /// With wrapping three lines' height wide and one line high, with the
  /// insets. Without wrapping the size of the text, which is the preferred
  /// size too: as wide as its widest line (at least three lines' height) and
  /// as high as all of its lines, with the insets.
  /// \return The minimum size, in logical pixels; the explicit minimum where
  /// set.
  gfx::Size min_size() override;
  /// Unlimited.
  /// \return The explicit maximum where set, otherwise layout::size_unlimited.
  gfx::Size max_size() override;
  gfx::Size preferred_size() override;
  /// True if not editable.
  /// \return true if not editable, otherwise View's answer.
  bool has_height_for_width() override;
  void get_height_for_width(float width, float* min, float* max,
                            float* preferred) override;

  // Accessibility

  /// Role multiline_text_input, password_input if it hides typing, label if it
  /// can be neither edited nor selected. A label gives its text as the name if
  /// it has none, and nothing else. The other two roles give the text as value
  /// (never a password), the selection in the text runs, read_only if not
  /// editable; set_text_selection if selectable; set_value and
  /// replace_selected_text if editable.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its text runs (get_accessible_text()), not for a label.
  /// \param items Receives the text runs; nothing happens for nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// set_value ("value") sets the text; set_text_selection selects between the
  /// positions; replace_selected_text replaces the selection by "value". Both
  /// edits count as typing (ADR-006): the code points disallow_char() names
  /// are dropped, the text is cut to max_bytes() at the start of a code point,
  /// the caret goes after the new text, and undo() takes the edit back.
  /// \param action The action asked for.
  /// \param data What the action needs: "value" (a string) for set_value and
  /// replace_selected_text, the positions for set_text_selection.
  /// \return Nothing on success; ErrorCode::invalid_argument without "value" or
  /// for a position that does not exist, ErrorCode::not_supported if the view
  /// cannot be edited or selected for the action; other actions as View's.
  [[nodiscard]] std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data) override;
  /// Its text as text runs, for its node or the node of a control it is part
  /// of: a run per line, or per 255 characters of a long one, with the line
  /// break at its end; an empty run for an empty last line. The characters are
  /// graphemes; one of more than 255 bytes is given in pieces of whole code
  /// points, since a character's length is one byte and the lengths of a run
  /// add up to the bytes of its value. A text that hides typing gives a bullet
  /// per code point and no words. Frames in its own coordinates. \a selection,
  /// if not nullptr, is its selection in them, the focus where the caret is.
  /// \param runs Receives the text runs; may be nullptr.
  /// \param selection Receives the selection in the runs; may be nullptr.
  void get_accessible_text(
      std::vector<accessibility::AccessibleItem>* runs,
      std::optional<accessibility::AccessibleTextSelection>* selection) const;
  /// The byte offset of \a position in its text runs,
  /// -1 if there is no such place.
  /// \param position The run and the character in it.
  /// \return The byte offset; -1 if there is no such place.
  [[nodiscard]] std::int32_t accessible_text_offset(
      accessibility::AccessibleTextPosition position) const;

 protected:
  /// Hook: puts \a text into the text at \a offset, styled by \a runs (or the
  /// null style); the selection follows. An override may change the text
  /// itself, also with set_text(); this holds for delete_text() and select()
  /// too. What the view was doing with the old text (an undo, an input
  /// method's composition) ends there.
  /// \param text The text to insert, UTF-8.
  /// \param offset The byte offset; clamped to the text.
  /// \param runs Its styles, offsets relative to its start; nullptr (or a view
  /// that is not stylable) for the null style.
  virtual void insert_text(std::string_view text, std::int32_t offset,
                           const TextRunArray* runs);
  /// Hook: takes the bytes out of the text; the selection follows: before the
  /// range it stays, after it it moves up, and the part of it inside the range
  /// goes.
  /// \param from_offset The byte offset of the first byte; clamped to the text.
  /// \param to_offset The byte offset after the last; clamped to the text.
  /// Nothing happens for an empty range.
  virtual void delete_text(std::int32_t from_offset, std::int32_t to_offset);

  void layout_invalidated(bool descendants) override;
  void do_layout() override;

 private:
  // code points from first to last, both included
  struct CodePointRange {
    std::uint32_t first = 0;
    std::uint32_t last = 0;
  };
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

  // The text an input method composes (Haiku's InlineInput), made with all
  // its members (on_input_method_event()). TrackState's restriction does not
  // apply to it: it is held by a std::unique_ptr, which needs no default
  // constructor inside TextView.
  struct InlineInput {
    std::int32_t offset;
    std::int32_t length;
    std::int32_t selection_offset;
    std::int32_t selection_length;
    bool active;
    std::vector<std::pair<std::int32_t, std::int32_t>> clauses;
  };

  enum class CharClass : std::uint8_t;
  class UndoBuffer;
  class CutUndoBuffer;
  class PasteUndoBuffer;
  class DropUndoBuffer;
  class ClearUndoBuffer;
  class TypingUndoBuffer;

  // TextField's text view asks is_composing() before it takes Enter and Tab,
  // the field of a spinner before it takes those and the keys that step.
  friend class details::TextInput;
  friend class AbstractSpinner;

  // What mouse_down() starts and mouse_moved() follows (Haiku's
  // TextTrackState). mouse_down() assigns one made with all its members.
  // Workaround (Clang 19 and 20 with libstdc++; C++ core issue 1397): no
  // default member initializers. With them the nested struct does not count
  // as default constructible while TextView is incomplete, and Clang then
  // rejects std::optional<TrackState>::emplace() (GCC accepts it). Whether
  // that is allowed is the open core issue, not a defect of one version; the
  // initializers can come back once every supported Clang compiles them.
  struct TrackState {
    std::int32_t click_offset;
    bool shift_down;
    std::int32_t anchor;
    std::int32_t sel_start;
    std::int32_t sel_end;
    // the mouse, on the screen
    gfx::Point where;
    // scrolls while the mouse stands outside
    std::unique_ptr<MessageRunner> runner;
    // pressed in the selection: moving drags it (Haiku: a valid
    // selectionRect)
    bool dragging;
    // where it was pressed, in the view
    gfx::Point pressed;
  };

  void init_object(gfx::Rect text_rect,
                   const text::Font* initial_font = nullptr,
                   const gfx::Color* initial_color = nullptr);
  void validate_layout_data();
  void reset_text_rect();
  void refresh_layout();
  [[nodiscard]] std::pair<std::int32_t, std::int32_t> lines_under(
      const gfx::Rect& rect) const;
  std::function<bool(std::size_t, bool)> line_breaks();
  bool refresh(std::optional<std::int32_t> scroll_to = std::nullopt);
  void on_look_changed();
  void on_input_method_event(Message* message);
  void on_remove_word(const Message& message);
  void on_track_ping();
  void on_caret_blink();
  void paste_text(const Message& clip, std::string_view pasted);
  // The handlers of keys take the modifiers of the event, or without them
  // those of the message being handled (details::current_modifiers()).
  void handle_backspace(std::optional<ModifierFlags> modifiers = std::nullopt);
  void handle_arrow_key(std::uint8_t arrow_key,
                        std::optional<ModifierFlags> modifiers = std::nullopt);
  void select_from_anchor(std::int32_t previous_caret, std::int32_t* sel_start,
                          std::int32_t* sel_end) const;
  void extend_selection_backward(std::int32_t last_click_offset,
                                 std::int32_t* sel_start,
                                 std::int32_t* sel_end) const;
  void extend_selection_forward(std::int32_t last_click_offset,
                                std::int32_t* sel_start,
                                std::int32_t* sel_end) const;
  void move_caret_left(ModifierFlags flags, std::int32_t* sel_start,
                       std::int32_t* sel_end);
  void move_caret_right(ModifierFlags flags, std::int32_t* sel_start,
                        std::int32_t* sel_end);
  void move_caret_up(ModifierFlags flags, std::int32_t* sel_start,
                     std::int32_t* sel_end);
  void move_caret_down(ModifierFlags flags, std::int32_t* sel_start,
                       std::int32_t* sel_end);
  void handle_delete(std::optional<ModifierFlags> modifiers = std::nullopt);
  void handle_page_key(std::uint8_t page_key,
                       std::optional<ModifierFlags> modifiers = std::nullopt);
  void move_caret_home(ModifierFlags flags, std::int32_t* sel_start,
                       std::int32_t* sel_end);
  void move_caret_end(ModifierFlags flags, std::int32_t* sel_start,
                      std::int32_t* sel_end);
  void move_page_up(bool shift_key_down, std::int32_t* sel_start,
                    std::int32_t* sel_end);
  void move_page_down(bool shift_key_down, std::int32_t* sel_start,
                      std::int32_t* sel_end);
  void handle_alpha_key(std::string_view bytes);
  void do_insert_text(std::string_view text, std::int32_t offset,
                      const TextRunArray* runs = nullptr, bool refresh = true);
  // Where replace_range() leaves the caret, collapsed.
  enum class CaretAfterEdit : std::uint8_t {
    at_start,      // at the start of the range (set_text())
    behind_text,   // behind the text put in (typing, paste)
    follows_text,  // where the text moved it (erase(), insert())
  };
  void replace_range(std::int32_t from, std::int32_t to, std::string_view text,
                     const TextRunArray* runs, CaretAfterEdit caret,
                     bool scroll, bool lay_out = true);
  [[nodiscard]] bool exceeds_max_bytes(std::int32_t removed_bytes,
                                       std::size_t inserted_bytes) const;
  [[nodiscard]] std::string fitting_max_bytes(std::string text,
                                              std::int32_t removed_bytes) const;
  void apply_style_range(std::int32_t from_offset, std::int32_t to_offset,
                         text::FontModeFlags mode = text::font_all,
                         const text::Font* font = nullptr,
                         const std::optional<gfx::Color>* color = nullptr,
                         bool sync_null_style = true);
  void apply_run_array(std::int32_t start_offset, std::int32_t end_offset,
                       const TextRunArray& runs);
  [[nodiscard]] std::vector<details::TextStyleRunEntry> style_runs(
      std::int32_t start_offset, std::int32_t end_offset) const;
  void set_style_runs(std::int32_t start_offset, std::int32_t end_offset,
                      const std::vector<details::TextStyleRunEntry>& runs);
  void insert_styled(std::int32_t offset, std::string_view text,
                     const std::vector<details::TextStyleRunEntry>& runs);
  [[nodiscard]] std::vector<text::TextStyleRun> layout_runs() const;
  [[nodiscard]] gfx::Color resolved_color(
      const std::optional<gfx::Color>& color) const;
  bool message_dropped(Message* message, gfx::Point where);
  [[nodiscard]] std::optional<TextRunArray> dropped_runs(
      const Message& message) const;
  [[nodiscard]] bool is_disallowed(std::uint32_t code_point) const;
  std::string filter_disallowed_chars(std::string_view text,
                                      TextRunArray* run_array = nullptr) const;
  [[nodiscard]] TextRunArray resolved_runs(
      const std::vector<details::TextStyleRunEntry>& runs) const;
  void restore_selection(std::int32_t start, std::int32_t end);
  TypingUndoBuffer* typing_undo();
  void handle_input_method_changed(Message* message);
  void type_confirmed_text(std::string_view string);
  void show_composed_text(const Message& message, const std::string& composed);
  [[nodiscard]] bool is_composing() const;
  void remove_inline_input();
  void cancel_input_method();
  void update_text_input_area();
  void show_caret();
  void hide_caret();
  void hide_selection();
  void invalidate_caret();
  void start_blinking();
  void stop_mouse_tracking();
  bool perform_mouse_up(gfx::Point where);
  bool perform_mouse_moved(gfx::Point where);
  void extend_tracking_by_lines(TrackState* tracking,
                                std::int32_t current_offset) const;
  void extend_tracking_by_words(TrackState* tracking,
                                std::int32_t current_offset);
  void perform_auto_scrolling();
  void show_context_menu(gfx::Point where);
  void track_mouse(gfx::Point where, const Message* message);
  void track_drag(gfx::Point where);
  void drag_caret(std::int32_t offset);
  void initiate_drag();
  [[nodiscard]] bool auto_resize();
  void update_scrollbars();
  void scroll_text_by(float horizontal, float vertical);
  void scroll_text_to(float x, float y);
  void activate();
  void deactivate();
  [[nodiscard]] CharClass char_classification(std::int32_t offset) const;
  // The start of the grapheme after the one at \a offset, and of the one
  // before \a offset; the ends of the text where there is none.
  [[nodiscard]] std::int32_t next_grapheme_start(std::int32_t offset) const;
  [[nodiscard]] std::int32_t previous_grapheme_start(std::int32_t offset) const;
  [[nodiscard]] std::int32_t previous_line_start(std::int32_t offset) const;
  [[nodiscard]] std::int32_t next_line_end(std::int32_t offset) const;
  [[nodiscard]] std::int32_t previous_word_boundary(std::int32_t offset) const;
  [[nodiscard]] std::int32_t next_word_boundary(std::int32_t offset) const;
  [[nodiscard]] std::int32_t previous_word_start(std::int32_t offset) const;
  [[nodiscard]] std::int32_t next_word_end(std::int32_t offset) const;
  [[nodiscard]] bool is_on_empty_last_line(std::int32_t offset) const;
  void update_insets(const gfx::Rect& rect);
  [[nodiscard]] float text_width() const;
  [[nodiscard]] float full_text_height() const;
  [[nodiscard]] static float uneditable_tint();
  [[nodiscard]] std::expected<void, Error> replace_accessible_text(
      accessibility::AccessibleAction action, const Message& data);
  [[nodiscard]] std::expected<void, Error> select_accessible_text(
      const Message& data);

  std::string text_;
  text::TextLayout layout_;
  gfx::Rect text_rect_ = {0, 0, 0, 0};
  std::int32_t sel_start_ = 0;
  std::int32_t sel_end_ = 0;
  bool caret_visible_ = false;
  // where a drop would go, or -1
  std::int32_t drag_offset_ = -1;
  std::int32_t caret_offset_ = 0;
  std::int32_t click_count_ = 0;
  std::optional<std::int64_t> click_time_;
  bool active_ = false;
  float tab_width_ = 28;
  bool selectable_ = true;
  bool editable_ = true;
  bool wrap_ = true;
  bool resizable_ = false;
  // resized with the text (make_resizable()); not owned
  View* container_view_ = nullptr;
  bool hide_typing_ = false;
  // UAX #14's answer, while the layout asks can_end_line()
  std::optional<bool> proposed_line_break_;
  std::int32_t max_bytes_ = INT32_MAX;
  // the code points disallow_char() and disallow_chars() named, as ranges.
  // Invariant: sorted, and apart from each other by at least one code point
  std::vector<CodePointRange> disallowed_chars_;
  layout::HorizontalAlignment alignment_ = layout::HorizontalAlignment::left;
  bool autoindent_ = false;
  gfx::ColorSpace color_space_ = gfx::ColorSpace::rgb32;
  std::optional<TrackState> tracking_mouse_;
  LayoutData layout_data_;
  std::int32_t last_click_offset_ = -1;
  std::unique_ptr<MessageRunner> caret_runner_;
  // Invariant: shared, so that undo() can keep the record while it replays
  std::shared_ptr<UndoBuffer> undo_;
  std::optional<gfx::Color> text_color_;
  look::ColorRole text_ui_color_ = look::ColorRole::document_text;
  std::unique_ptr<details::TextStyleBuffer> styles_;
  // the role fonts when it was made or the look last changed
  // (be_plain_font, be_bold_font, be_fixed_font)
  std::array<text::Font, 3> role_fonts_;
  bool stylable_ = false;
  // Invariant: copy() tells cut() that the clipboard did not take the text
  bool copy_failed_ = false;
  std::unique_ptr<InlineInput> inline_;
  std::vector<std::pair<std::uint32_t, ModifierFlags>> installed_shortcuts_;
};

}  // namespace ngui::widgets
