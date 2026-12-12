/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::layout {
class AbstractLayout;
class LayoutContext;
}  // namespace ngui::layout

namespace ngui::layout::details {
class ViewLayoutItem;
}  // namespace ngui::layout::details

namespace ngui::widgets {
class GroupBox;
class ScrollBar;
class ScrollView;
class ToolTip;
}  // namespace ngui::widgets

namespace ngui {

class Cursor;
class Message;
class Window;

/*! What a view asks of its window (Haiku's B_WILL_DRAW ...). */
enum class ViewFlag : std::uint32_t {
  will_draw = 1u << 0,    /*!< B_WILL_DRAW: draw() is called. */
  pulse_needed = 1u << 1, /*!< B_PULSE_NEEDED: pulse() is called. */
  navigable_jump =
      1u << 2, /*!< B_NAVIGABLE_JUMP: a group in keyboard navigation. */
  frame_events =
      1u << 3, /*!< B_FRAME_EVENTS: frame_moved() and frame_resized(). */
  navigable = 1u << 4, /*!< B_NAVIGABLE: may get the focus with Tab. */
  draw_on_children =
      1u << 5, /*!< B_DRAW_ON_CHILDREN: draw_after_children() is called. */
  full_update_on_resize =
      1u << 6, /*!< B_FULL_UPDATE_ON_RESIZE: kept for ported code; a
                    view is always recorded whole (11.4). */
  input_method_aware = 1u << 7, /*!< B_INPUT_METHOD_AWARE */
  supports_layout = 1u << 8,    /*!< B_SUPPORTS_LAYOUT: a new size lays out its
                                    children instead of moving them by their
                                    resizing modes. */
  invalidate_after_layout = 1u << 9, /*!< B_INVALIDATE_AFTER_LAYOUT: invalidated
                                        after each layout. */
  scroll_view_aware = 1u << 10 /*!< B_SCROLL_VIEW_AWARE: sets up the scroll bars
                                  of its ScrollView itself. */
};
LIBNGUI_FLAG_ENUM(ViewFlag)

/*! A set of ViewFlag. */
using ViewFlags = Flags<ViewFlag>;

/*! How a side of a view follows its parent when the parent is resized
    (Haiku's B_FOLLOW_* resizing modes, for views without a layout). */
enum class HorizontalFollow : std::uint8_t {
  left,       /*!< B_FOLLOW_LEFT: the left distance stays. */
  right,      /*!< B_FOLLOW_RIGHT: the right distance stays. */
  left_right, /*!< B_FOLLOW_LEFT_RIGHT: both stay; the view grows. */
  center      /*!< B_FOLLOW_H_CENTER: it moves by half the change. */
};

/*! The vertical counterpart of HorizontalFollow. */
enum class VerticalFollow : std::uint8_t {
  top,        /*!< B_FOLLOW_TOP */
  bottom,     /*!< B_FOLLOW_BOTTOM */
  top_bottom, /*!< B_FOLLOW_TOP_BOTTOM */
  center      /*!< B_FOLLOW_V_CENTER */
};

/*! A resizing mode: one rule per direction. */
struct ResizingMode {
  HorizontalFollow horizontal = HorizontalFollow::left;
  /*!< The horizontal rule. */
  VerticalFollow vertical = VerticalFollow::top;
  /*!< The vertical rule. */

  constexpr bool operator==(const ResizingMode& other) const = default;
  /*!< Both rules equal. */
};

/*! B_FOLLOW_LEFT_TOP, the default. */
inline constexpr ResizingMode follow_left_top = {};

/*! B_FOLLOW_ALL: the view grows with its parent. */
inline constexpr ResizingMode follow_all = {HorizontalFollow::left_right,
                                            VerticalFollow::top_bottom};

/*! Where the mouse is relative to a view in mouse_moved() (Haiku's
    B_ENTERED_VIEW ...). */
enum class MouseTransit : std::uint8_t {
  entered, /*!< B_ENTERED_VIEW: it just came in. */
  inside,  /*!< B_INSIDE_VIEW: it moved inside. */
  exited,  /*!< B_EXITED_VIEW: it just left. */
  outside  /*!< B_OUTSIDE_VIEW: it moved outside, while the view tracks it. */
};

/*! Events a view asks for beyond those over it (Haiku's B_POINTER_EVENTS,
    B_KEYBOARD_EVENTS). */
enum class EventMask : std::uint32_t {
  pointer = 1u << 0, /*!< All mouse events until the buttons are up. */
  keyboard = 1u << 1 /*!< All key events, also without the focus. */
};
LIBNGUI_FLAG_ENUM(EventMask)

/*! A set of EventMask. */
using EventMaskFlags = Flags<EventMask>;

/*! What begin_rect_tracking()'s rectangle does while the mouse moves
    (Haiku's B_TRACK_WHOLE_RECT, B_TRACK_RECT_CORNER). */
enum class RectTracking : std::uint8_t {
  whole_rect, /*!< It moves with the mouse. */
  corner      /*!< Its left top corner stays, the opposite one follows the
                   mouse (a rubber band). */
};

/*! What a snapshot of a window or view shows (specification 19.1). */
struct SnapshotOptions {
  std::optional<gfx::Rect> area;
  /*!< The part in window (View::snapshot(): view)
       coordinates; none for all of it. */
  float scale = 0;     /*!< Device pixels per logical pixel; 0 for
                            the window's. */
  std::string backend; /*!< The backend that renders, by name; empty
                            for the window's (CPU raster). */
  bool include_popups = false;
  /*!< Window::snapshot(): with the window's open menus
       and tooltips over it (the cursor never). */
};

/*! What views draw with besides their Canvas, given by the window for one
    frame (specification 18.3, L1). */
struct DrawEnvironment {
  const gfx::extension::Caps& caps; /*!< Capabilities of the active backend. */
  const look::Palette& palette;     /*!< System colors. */
  const text::TextSystem& text;     /*!< Metrics and shaping. */
  float scale;                      /*!< Device pixels per logical pixel. */
  bool materials = false;
  /*!< NewGUI (18.20): the window system draws the
       look's materials behind this surface
       (DrawContext::materials). */
};

/*! How set_view_bitmap() repeats its bitmap (Haiku's bitmap_tiling). */
enum class ViewBitmapTiling : std::uint8_t {
  none = 0,       /*!< Once, at its destination. */
  horizontal = 1, /*!< B_TILE_BITMAP_X: in a row across the view. */
  vertical = 2,   /*!< B_TILE_BITMAP_Y: in a column across the view. */
  both = 3        /*!< B_TILE_BITMAP: over the whole view. */
};

/*! A rectangle in a window that draws and handles events (module G8), as
    Haiku's BView: views form a tree, each placed by its frame in its
    parent's coordinates.

    Drawing (specification 11.4, R2): a view draws only through the Canvas
    of the DrawContext its draw() gets. Each view keeps the DisplayList it
    recorded last; invalidate() drops only that list. The window's list is
    put together from the views' lists for every frame, each child placed
    with DrawList() and clipped to its frame.

    Differences to Haiku:
    - Rectangles are half-open (specification 4.1): a view of frame
      {0, 0, 100, 50} is 100 × 50 pixels.
    - Ownership is explicit: add_child() takes the child as std::unique_ptr,
      remove_child() gives it back; a view destroys its children.
    - draw() gets a DrawContext instead of an update rectangle and draws on
      its Canvas; there is no BView drawing state (high color, pen ...).
    - frame_moved() and frame_resized() are called when the frame changes,
      not later through messages. When a layout places the view, a hook
      may add or remove items of that layout; the layout then lays out
      anew, up to three times (a hook that keeps changing the items
      leaves the rest of them where they were).
    - Positions are given to the mouse hooks; buttons, modifiers and clicks
      are in window()->current_message() as in Haiku. key_down() gets the
      typed text as std::string_view.
    - Layout (module G10) as in Haiku: SetLayout() gives the view a layout
      that places its children; min_size(), max_size(), preferred_size() and
      layout_alignment() tell layouts how large it may be. Sizes are pixel
      counts (layout::LayoutUtils). A view that has a layout lays it out when
   its size changes and, in a window, before each frame in which a layout was
   invalidated.
*/
class LIBNGUI_EXPORT View : public Handler {
 public:
  View(gfx::Rect frame, std::string_view name,
       ResizingMode mode = follow_left_top,
       ViewFlags flags = ViewFlag::will_draw);
  /*!< A view at \a frame in its future parent. */
  explicit View(std::string_view name, ViewFlags flags = ViewFlag::will_draw);
  /*!< A view for a layout, with an empty frame;
       supports_layout is added to \a flags. */
  ~View() override;
  /*!< Destroys its children; a parent must remove it
       first (remove_child()). */

  // The tree

  View* add_child(std::unique_ptr<View> child, View* before = nullptr);
  /*!< Adds \a child, owned, before \a before (at the end
       if nullptr); returns it. nullptr if \a child is
       nullptr or \a before is not a child. */
  layout::LayoutItem* add_child(std::unique_ptr<layout::LayoutItem> child);
  /*!< Adds \a child to its layout (Layout::add_item());
       nullptr if it has none. */
  std::unique_ptr<View> remove_child(View* child);
  /*!< Takes \a child out and gives it back; nullptr if it
       is not a child. Its items in layouts of this view
       are removed and destroyed. */
  std::unique_ptr<View> remove_self();
  /*!< remove_child() on the parent. */
  View* parent() const;
  /*!< The parent, nullptr for a root. */
  std::int32_t count_children() const;
  /*!< The direct children. */
  View* child_at(std::int32_t index) const;
  /*!< Child \a index, nullptr outside. */
  View* next_sibling() const;
  /*!< The next child of the parent, nullptr if none. */
  View* previous_sibling() const;
  /*!< The previous child of the parent, nullptr if none. */
  View* find_view(std::string_view name) const;
  /*!< The first view called \a name in the subtree, this
       view included, depth first. */
  Window* window() const;
  /*!< The window it is in, nullptr if none. */

  // Geometry

  gfx::Rect frame() const;
  /*!< Its rectangle in the parent's coordinates. */
  gfx::Rect bounds() const;
  /*!< Its rectangle in its own coordinates: the size of
       the frame at the scroll position. */
  gfx::Point left_top() const;
  /*!< The left top corner of bounds(): the scroll
       position. */
  void move_by(float dx, float dy);
  /*!< Moves the frame. */
  void move_to(gfx::Point where);
  /*!< Moves the frame's left top corner to \a where. */
  void resize_by(float dw, float dh);
  /*!< Changes the size; children follow their resizing
       modes. */
  void resize_to(float width, float height);
  /*!< Sets the size. */
  void scroll_by(float dx, float dy);
  /*!< Moves the content: bounds() moves, frame() stays. */
  void scroll_to(gfx::Point where);
  /*!< Sets the left top corner of bounds(), rounded to
       whole pixels and kept within the ranges of its
       scroll bars; they follow. */
  widgets::ScrollBar* scroll_bar(layout::Orientation direction) const;
  /*!< The scroll bar that scrolls it in \a direction, or
       nullptr. */
  virtual void targeted_by_scroll_view(widgets::ScrollView* scroll_view);
  /*!< Hook: it became the target of \a scroll_view
       (nullptr: no longer). */

  gfx::Point convert_to_parent(gfx::Point point) const;
  /*!< From its coordinates to the parent's. */
  gfx::Point convert_from_parent(gfx::Point point) const;
  /*!< From the parent's coordinates to its own. */
  gfx::Rect convert_to_parent(const gfx::Rect& rect) const;
  /*!< From its coordinates to the parent's. */
  gfx::Rect convert_from_parent(const gfx::Rect& rect) const;
  /*!< From the parent's coordinates to its own. */
  gfx::Point convert_to_window(gfx::Point point) const;
  /*!< From its coordinates to the window's content area,
       the coordinates of the window's root view; in a
       popup (Window::open_popup()) to the popup's. */
  gfx::Point convert_from_window(gfx::Point point) const;
  /*!< From the window's content area to its coordinates. */
  gfx::Rect convert_to_window(const gfx::Rect& rect) const;
  /*!< From its coordinates to the window's content area. */
  gfx::Point convert_to_screen(gfx::Point point) const;
  /*!< From its coordinates to the desktop's. */
  gfx::Point convert_from_screen(gfx::Point point) const;
  /*!< From the desktop's coordinates to its own. */

  ResizingMode resizing_mode() const;
  /*!< How it follows its parent's size. */
  void set_resizing_mode(ResizingMode mode);
  /*!< Changes that. */
  ViewFlags flags() const;
  /*!< Its flags. */
  void set_flags(ViewFlags flags);
  /*!< Changes them. */

  // Visibility

  void show();
  /*!< Undoes one hide(). */
  void hide();
  /*!< Hides it and its subtree; nested, as in Haiku. */
  bool is_hidden() const;
  /*!< Hidden itself or through a parent. */
  bool is_printing() const;
  /*!< Whether it is being drawn for a print job
       (PrintJob::draw_view()), so that draw() can leave
       out what belongs on the screen only, e.g. the focus
       mark. */

  // Drawing

  const look::ControlLook& look() const;
  /*!< The look to draw and measure with: its window's look
       of this cycle (Window::look()), or
       LookRegistry::default_look() outside a window. */

  virtual void draw(look::DrawContext& context);
  /*!< Draws the view in its own coordinates (bounds()) on
       context.canvas; nothing by default. */
  virtual void draw_after_children(look::DrawContext& context);
  /*!< With draw_on_children: draws over the children. */
  void invalidate();
  /*!< Drops its DisplayList; the next frame records it
       again. */
  bool is_valid() const;
  /*!< It has a recorded DisplayList. */
  virtual void set_font(const text::Font& font,
                        text::FontModeFlags mode = text::font_all);
  /*!< Haiku's SetFont(): the parts of \a font that \a mode
       names (family and style, size, face, spacing, false
       bold) become the view's font, in which it and the
       look measure and draw its text. Until then the view
       has the look's plain font and follows it when the
       look or the system's fonts change. */
  void get_font(text::Font* font) const;
  /*!< Its font: as set_font() set it, else the plain one. */
  void set_font_size(float size);
  /*!< set_font() of only the size. */
  void get_font_height(text::FontHeight* height) const;
  /*!< The ascent, descent and leading of its font. */
  float string_width(std::string_view string) const;
  /*!< The width of \a string in its font. */

  void set_view_color(std::optional<gfx::Color> color);
  /*!< The background filled before draw(); std::nullopt
       for none (B_TRANSPARENT_COLOR). White by default. */
  std::optional<gfx::Color> view_color() const;
  /*!< The background, std::nullopt if transparent; a UI
       color in the colors of the frame being drawn (or
       the application's). */
  void set_view_color(look::ColorRole which, float tint = look::no_tint);
  /*!< Haiku's SetViewUIColor(): the background is the
       palette's color \a which, tinted (tint_color()), and
       follows the application's colors when they change
       (msg_colors_updated). */
  std::optional<look::ColorRole> view_color_role(float* tint = nullptr) const;
  /*!< The UI color of the background and its tint,
       std::nullopt if it is none (set_view_color()). */
  void adopt_view_colors(const View* view);
  /*!< Haiku's AdoptViewColors(): the background of
       \a view, its UI color if it has one. Nothing for
       nullptr. On the thread of both views' windows. */
  bool has_default_colors() const;
  /*!< The background was never set (white, as made). */
  bool has_system_colors() const;
  /*!< The background is the UI color of panels without a
       tint (Haiku also asks for the panel's text and
       background as high and low color, which views do not
       keep here). */
  void set_view_bitmap(const gfx::Bitmap& bitmap, gfx::Rect source,
                       gfx::Rect destination,
                       ResizingMode follow = follow_left_top,
                       ViewBitmapTiling tiling = ViewBitmapTiling::both);
  /*!< Haiku's SetViewBitmap(): the part \a source of a copy
       of \a bitmap, scaled to \a destination (its own
       coordinates), drawn over the background before
       draw(), repeated as \a tiling says. \a destination
       follows the view's size as a child's frame with
       \a follow would. At most 65,536 tiles: a smaller tile
       stops there. Nothing for empty rectangles. */
  void set_view_bitmap(const gfx::Bitmap& bitmap,
                       ResizingMode follow = follow_left_top,
                       ViewBitmapTiling tiling = ViewBitmapTiling::both);
  /*!< As above with all of \a bitmap at its own size, at
       the view's left top. */
  void clear_view_bitmap();
  /*!< No bitmap behind the view any more. */
  void adopt_parent_colors();
  /*!< Haiku's AdoptParentColors(): the parent's
       background, its UI color if it has one. Nothing
       without a parent. */

  gfx::DisplayListRef record_tree(const DrawEnvironment& environment);
  /*!< The DisplayList of the view and its visible subtree
       in its own coordinates: its own list (recorded if it
       was invalidated) with the children's placed in. Used
       by the window for every frame. */
  std::expected<gfx::Bitmap, Error> snapshot(
      const SnapshotOptions& options = {});
  /*!< The view and its children rendered anew into a
       bitmap (B_RGBA32), as the window's backend draws
       them (specification 19.1, level a): its bounds, or
       \a options' area in its coordinates, after pending
       layout and drawing. On the window's thread only;
       invalid_argument without a window. */
  std::expected<gfx::DisplayListRef, Error> record(
      const SnapshotOptions& options = {});
  /*!< The view and its children recorded anew as a
       DisplayList, for an export (gfx::export_svg(),
       gfx::export_pdf(), printing; specification 19): its
       bounds, or \a options' area in its coordinates,
       which become the list's bounds(), on the panel
       background, after pending layout and drawing. On
       the window's thread only; invalid_argument without a
       window. */

  // Drag & drop (module P4)

  void drag_message(const Message& message, gfx::Rect drag_rect,
                    Handler* reply_to = nullptr);
  /*!< Starts dragging a copy of \a message, shown as the
       part \a dragRect of the view (its coordinates) under
       the mouse; usually from mouse_down() or mouse_moved()
       with a button down. Until the button goes up, the
       views the mouse passes in the application's windows
       get mouse_moved() with the message; then the view
       under the mouse gets it, was_dropped(), drop_point() on
       the screen with the offset of the mouse in the
       image. Replies go to \a replyTo (this view if
       nullptr). NewGUI: Haiku showed the rectangle's
       outline, NewGUI shows its contents. On the window's
       thread; nothing without a window. */
  void drag_message(const Message& message, std::unique_ptr<gfx::Bitmap> image,
                    gfx::Point offset, Handler* reply_to = nullptr);
  /*!< The same, shown as \a image with the mouse at
       \a offset in it (nullptr: no image). */

  // Events

  virtual void make_focus(bool focus = true);
  /*!< Takes (or gives up) the keyboard focus of its
       window; the view that had it gets make_focus(false)
       first, as in Haiku. */
  bool is_focus() const;
  /*!< It has the focus. */
  void set_mouse_event_mask(EventMaskFlags mask);
  /*!< In mouse_down(): \a mask sends it all mouse events
       (Pointer), all key events too (Keyboard), until the
       buttons are up, as Haiku's. */
  void set_event_mask(EventMaskFlags mask);
  /*!< As Haiku's SetEventMask(): while it is in a window,
       it gets all mouse events (Pointer) or all key events
       (Keyboard) besides the view they are for, also
       outside it and without the focus; empty to stop.
       Not while menus are open, nor keys the window took
       (shortcuts, navigation). Haiku's options
       (B_LOCK_WINDOW_FOCUS …) have no counterpart. */
  EventMaskFlags event_mask() const;
  /*!< What set_event_mask() asked for. */
  void get_mouse(gfx::Point* location, std::uint32_t* buttons) const;
  /*!< Where the mouse is, in its coordinates, and its
       buttons, as the window's events last told; (0, 0)
       and none outside a window. Haiku could also look
       into the message queue; here it is the state of the
       events handled so far. */
  void delayed_invalidate(Clock::Time delay);
  /*!< invalidate() after \a delay (Haiku's
       delayed_invalidate(); the whole view, as its list is
       recorded whole), by Clock::get_default(). Nothing
       outside a window. */
  void begin_rect_tracking(gfx::Rect start_rect,
                           RectTracking style = RectTracking::whole_rect);
  /*!< Shows a dotted rectangle at \a startRect (its
       coordinates) over the window that follows the mouse
       as \a style says, until end_rect_tracking() (Haiku's
       rubber band of the app_server). One per window: a
       new one replaces it. */
  void end_rect_tracking();
  /*!< Takes the rectangle away. */

  // Cursor (module P2)

  void set_view_cursor(const Cursor& cursor);
  /*!< The cursor shown while the mouse is over this view
       (not over its children, as in Haiku); an invalid
       cursor is ignored. */
  void clear_view_cursor();
  /*!< NewGUI: the application's cursor over this view
       again. */
  const Cursor* view_cursor() const;
  /*!< NewGUI: the cursor of set_view_cursor(), or
       nullptr. */

  // Accessibility (toolkit scope 11.3, ngui/Accessibility.h)

  virtual void get_accessible_info(accessibility::AccessibleInfo* info) const;
  /*!< What it tells assistive technology. The view's
       own: role none (left out of the tree), the name and
       description set below (the description by default
       its text tooltip), focusable if it is navigable,
       and focus then. The toolkit's classes add their
       role, value, states and actions; a name set here
       wins over their label. */
  virtual std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data);
  /*!< Does \a action of assistive technology, on the
       window's thread: focus makes a navigable view the
       focus; the toolkit's classes do theirs (click as
       Space does). not_supported for an action it does
       not take, invalid_argument without the data
       set_value needs. */
  virtual void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const;
  /*!< Its parts that are no views (list items, tabs,
       menu items), as nodes below it, before its child
       views; none by default. */
  virtual std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data);
  /*!< Does \a action for its item \a index, on the
       window's thread; not_supported by default. */
  void set_live_region(accessibility::AccessibleLive live);
  /*!< Whether a screen reader announces changes of its
       name (a status line: polite; an error:
       assertive). off by default. */
  accessibility::AccessibleLive live_region() const;
  /*!< As set_live_region() set it. */
  void set_accessible_name(std::string_view name);
  /*!< Its name for assistive technology, for views
       without a label (an icon button, a text field with
       a label beside it); empty for the label. */
  const std::string& accessible_name() const;
  /*!< The name set, or empty. */
  void set_accessible_description(std::string_view description);
  /*!< More about it for assistive technology; empty
       for its text tooltip. */
  const std::string& accessible_description() const;
  /*!< The description set, or empty. */

  // Record & Replay (specification 20.8)

  void set_input_private(bool is_private);
  /*!< Whether what is typed into it, or into a view in
       it, is kept out of recordings (rule T5): its
       characters are recorded as bullets "\u2022" (and
       replayed so), its keys without their codes. For
       a credit card number, say; text views that hide
       typing (passwords) are private anyway. */
  bool is_input_private() const;
  /*!< Whether it is marked private for recordings. */

  // Tooltips (module W6b)

  void set_tool_tip(std::string_view text);
  /*!< A tooltip of \a text (TextToolTip), shown when
       the mouse rests over the view; an empty text
       removes it. A text tooltip it has takes the new
       text. */
  void set_tool_tip(std::shared_ptr<widgets::ToolTip> tip);
  /*!< Its tooltip, which views may share; nullptr
       removes it (and hides it). */
  std::shared_ptr<widgets::ToolTip> tool_tip() const;
  /*!< Its tooltip, or nullptr. */
  void show_tool_tip(std::shared_ptr<widgets::ToolTip> tip);
  /*!< Shows \a tip near the mouse, in a popup of its
       window; nothing for nullptr. From the window's
       thread. */
  void hide_tool_tip();
  /*!< Hides the tooltip shown for it, after the hide
       delay. NewGUI: only its own (Haiku hid any). */
  virtual bool get_tool_tip_at(gfx::Point point,
                               std::shared_ptr<widgets::ToolTip>* tip);
  /*!< Hook: the tooltip for \a point (its coordinates),
       false for none. By default tool_tip(). */

  // Layout (module G10)

  virtual layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout);
  /*!< Gives the view \a layout, which places its
       children (all of them are added to it); the old
       layout is destroyed. Returns the layout. */
  layout::Layout* get_layout() const;
  /*!< Its layout, or nullptr. */

  virtual gfx::Size min_size();
  /*!< The explicit minimum where set, else the layout's,
       else get_preferred_size(). */
  virtual gfx::Size max_size();
  /*!< The explicit maximum where set, else the layout's,
       else unlimited. */
  virtual gfx::Size preferred_size();
  /*!< The explicit preferred size where set, else the
       layout's, else get_preferred_size(). */
  virtual layout::Alignment layout_alignment();
  /*!< The explicit alignment where set, else the
       layout's, else centered. */
  virtual void get_preferred_size(float* width, float* height);
  /*!< The size it would like without a layout; its
       current size by default. Either may be nullptr. */
  virtual void resize_to_preferred();
  /*!< resize_to() get_preferred_size(). */

  void set_explicit_min_size(gfx::Size size);
  /*!< Overrides the set parts of min_size(). */
  void set_explicit_max_size(gfx::Size size);
  /*!< Overrides the set parts of max_size(). */
  void set_explicit_preferred_size(gfx::Size size);
  /*!< Overrides the set parts of preferred_size(). */
  void set_explicit_size(gfx::Size size);
  /*!< Sets all three. */
  void set_explicit_alignment(layout::Alignment alignment);
  /*!< Overrides the set parts of layout_alignment(). */
  gfx::Size explicit_min_size() const;
  /*!< The explicit minimum (unset_size by default). */
  gfx::Size explicit_max_size() const;
  /*!< The explicit maximum. */
  gfx::Size explicit_preferred_size() const;
  /*!< The explicit preferred size. */
  layout::Alignment explicit_alignment() const;
  /*!< The explicit alignment. */

  virtual bool has_height_for_width();
  /*!< Whether its height depends on its width; its
       layout's answer, false without one. */
  virtual void get_height_for_width(float width, float* min, float* max,
                                    float* preferred);
  /*!< The heights for \a width, from its layout. */

  virtual void invalidate_layout(bool descendants = false);
  /*!< Its sizes changed: the layouts it is in and its own
       must be computed again (with its descendants if
       \a descendants); its window lays out before the next
       frame. */
  void enable_layout_invalidation();
  /*!< Undoes one disable_layout_invalidation(). */
  void disable_layout_invalidation();
  /*!< Ignores invalidate_layout() until enabled again. */
  bool is_layout_invalidation_disabled() const;
  /*!< Whether invalidation is disabled. */
  bool is_layout_valid() const;
  /*!< Whether it is laid out. */
  void reset_layout_invalidation();
  /*!< Its sizes are known to be valid again. */
  layout::LayoutContext* layout_context() const;
  /*!< The layout pass running, or nullptr. */

  void layout(bool force);
  /*!< Lays out the view and its descendants where needed;
       with \a force all views, but a valid layout keeps
       its placement (as in Haiku). */
  void relayout();
  /*!< Lays it out again, now unless its parent is being
       laid out. */

  // Hooks

  virtual void attached_to_window();
  /*!< It came into a window; before its children. */
  virtual void all_attached();
  /*!< It and its subtree came into a window; after its
       children. */
  virtual void detached_from_window();
  /*!< It leaves a window; before its children. */
  virtual void all_detached();
  /*!< It and its subtree left the window. */
  virtual void frame_moved(gfx::Point new_position);
  /*!< With frame_events: the frame moved. */
  virtual void frame_resized(float new_width, float new_height);
  /*!< With frame_events: the frame changed its size. */
  virtual void mouse_down(gfx::Point where);
  /*!< A button went down over it, \a where in its
       coordinates. */
  virtual void mouse_up(gfx::Point where);
  /*!< A button went up. */
  virtual void mouse_moved(gfx::Point where, MouseTransit transit,
                           const Message* dragged);
  /*!< The mouse moved; while something is dragged over
       the view, \a dragged is the dragged message
       (drag_message()), or for files and text from another
       application a msg_simple_data message without its
       content, which comes with the drop; otherwise
       nullptr. */
  virtual void key_down(std::string_view bytes);
  /*!< A key went down while it had the focus; \a bytes is
       the text it types, possibly empty. By default Tab
       moves the focus (keyboard navigation). */
  virtual void key_up(std::string_view bytes);
  /*!< A key went up. */
  virtual bool context_menu_requested(gfx::Point where);
  /*!< NewGUI: the Menu key or Shift+F10 asks for a
       context menu: first the focus view, then its
       parents until one returns true. \a where is the
       middle of its bounds; a view shows its context menu
       there or where it fits better (a text view at its
       caret) and returns true. Nothing by default
       (false); unanswered, the key goes to the focus view
       as usual. */
  virtual void window_activated(bool active);
  /*!< Its window became active or inactive. */
  virtual void pulse();
  /*!< Called at the window's pulse rate
       (Window::set_pulse_rate()) while the view has
       ViewFlag::pulse_needed; nothing by default. */
  void message_received(Message* message) override;
  /*!< The mouse wheel (msg_mouse_wheel_changed) scrolls it with
       its scroll bars; without any, the message goes on
       to the next handler, its parent. A resting mouse
       (msg_mouse_idle) shows the tooltip of get_tool_tip_at();
       without one, the message goes to the parent.
       Scripting: gets and sets "Frame" and "Hidden", gets
       "Name", counts "View". */
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Its scripting properties "Frame", "Hidden", "Name"
       and the count of "View"; "View" by index, reverse
       index or name (find_view()) leads to that view. */
  std::expected<void, Error> get_supported_suites(Message* data) override;
  /*!< "suite/vnd.Be-view" and Handler's. */

 protected:
  const text::Font* own_font() const;
  /*!< The font set_font() gave it, nullptr without one
       (it then has its role's, font_role()): for the
       toolkit's controls, which measure as the look then
       does. */
  void set_font_role(text::FontRole role);
  /*!< The role of its font while it has none of its own:
       Plain by default, Bold for a box's and a separator's
       label (Haiku sets be_bold_font). */
  text::FontRole font_role() const;
  /*!< The role of set_font_role(). */
  bool scroll_with_mouse_wheel_delta(widgets::ScrollBar* bar, float delta);
  /*!< Moves \a scrollBar by \a delta wheel steps: three
       small steps each, a large one with Shift. False for
       no bar or no delta. */
  virtual void layout_invalidated(bool descendants);
  /*!< Hook: invalidate_layout() was called. */
  virtual void do_layout();
  /*!< Lays out its children: its layout's do_layout() by
       default. */
  virtual void layout_changed();
  /*!< Hook: it and its descendants were laid out. */

 private:
  friend class widgets::GroupBox;
  friend class widgets::ScrollBar;
  friend class Window;
  friend class layout::Layout;
  friend class layout::LayoutItem;
  friend class layout::AbstractLayout;
  friend class layout::details::ViewLayoutItem;

  View* attach_child(std::unique_ptr<View> child, View* before);
  const View* root() const;
  bool is_surface_root() const;
  void remove_layout_items_from_layout();
  void register_layout_item(layout::LayoutItem* item);
  void deregister_layout_item(layout::LayoutItem* item);
  void layout_tree(bool force, layout::LayoutContext* context);
  void invalidate_parent_layout();
  bool will_layout() const;
  int hide_level() const;
  void drop_layout();

  void parent_resized(float dw, float dh);
  static gfx::Rect followed(gfx::Rect frame, ResizingMode mode, float dw,
                            float dh);
  void draw_view_bitmap(gfx::Canvas& canvas) const;
  void attach(Window* window);
  void detach();
  void damage(const gfx::Rect& rect);
  gfx::DisplayListRef record_own(const DrawEnvironment& environment);
  gfx::DisplayListRef record_children_over(const DrawEnvironment& environment);
  virtual std::optional<gfx::Color> child_surface(
      const View& child, const look::Palette& palette) const;
  // the surface \a child lies on, in this view's
  // \a palette: a group's (GroupBox, BTabView), its panel
  // background; none by default
  look::Palette palette() const;
  // the colors this view is drawn in: the frame's, with
  // the surfaces of the groups around it

  gfx::Rect frame_;
  gfx::Point scroll_ = {0, 0};
  widgets::ScrollBar* ver_scroller_ = nullptr;
  widgets::ScrollBar* hor_scroller_ = nullptr;
  ResizingMode resizing_mode_;
  EventMaskFlags event_mask_;
  std::optional<text::Font> font_;
  text::FontRole font_role_ = text::FontRole::plain;
  // set_font(); none: the look's plain font
  ViewFlags flags_;
  std::optional<gfx::Color> view_color_;
  std::optional<look::ColorRole> view_ui_color_;
  float view_ui_tint_ = look::no_tint;
  bool colors_set_ = false;
  // set_view_color() or set_view_color() was called
  std::shared_ptr<const gfx::Bitmap> view_bitmap_;
  gfx::Rect bitmap_source_ = {0, 0, 0, 0};
  gfx::Rect bitmap_destination_ = {0, 0, 0, 0};
  ResizingMode bitmap_follow_;
  ViewBitmapTiling bitmap_tiling_ = ViewBitmapTiling::both;
  int hide_level_ = 0;
  View* parent_ = nullptr;
  Window* window_ = nullptr;
  std::vector<std::unique_ptr<View>> children_;
  gfx::DisplayListRef list_;
  gfx::DisplayListRef list_after_children_;
  std::shared_ptr<widgets::ToolTip> tool_tip_;
  bool input_private_ = false;
  std::string accessible_name_;
  accessibility::AccessibleLive live_region_ =
      accessibility::AccessibleLive::off;
  std::string accessible_description_;
  std::unique_ptr<Cursor> cursor_;

  // Layout, as Haiku's BView::LayoutData
  gfx::Size min_size_ = layout::unset_size;
  gfx::Size max_size_ = layout::unset_size;
  gfx::Size preferred_size_ = layout::unset_size;
  layout::Alignment alignment_;
  int layout_invalidation_disabled_ = 0;
  std::unique_ptr<layout::Layout> layout_;
  layout::LayoutContext* layout_context_ = nullptr;
  std::vector<layout::LayoutItem*> layout_items_;
  bool layout_valid_ = true;
  bool min_max_valid_ = true;
  bool layout_in_progress_ = false;
  bool needs_relayout_ = true;
};

}  // namespace ngui
