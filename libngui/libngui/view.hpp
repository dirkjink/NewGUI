// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief View: a rectangle of a window that draws itself and handles input.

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
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

namespace ngui::details {
struct WindowPictures;
}  // namespace ngui::details

namespace ngui {

class Cursor;
class Message;
class Window;

/// What a view asks of its window (Haiku's B_WILL_DRAW ...).
enum class ViewFlag : std::uint32_t {
  will_draw = 1U << 0,     ///< B_WILL_DRAW: draw() is called.
  pulse_needed = 1U << 1,  ///< B_PULSE_NEEDED: pulse() is called.
  navigable_jump =
      1U << 2,  ///< B_NAVIGABLE_JUMP: a group in keyboard navigation.
  frame_events =
      1U << 3,          ///< B_FRAME_EVENTS: frame_moved() and frame_resized().
  navigable = 1U << 4,  ///< B_NAVIGABLE: may get the focus with Tab.
  draw_on_children =
      1U << 5,  ///< B_DRAW_ON_CHILDREN: draw_after_children() is called.
  /// B_FULL_UPDATE_ON_RESIZE: kept for ported code; a view is always recorded
  /// whole (11.4).
  full_update_on_resize = 1U << 6,
  input_method_aware = 1U << 7,  ///< B_INPUT_METHOD_AWARE
  /// B_SUPPORTS_LAYOUT: its children do not follow their resizing modes; in a
  /// window a new size lays them out instead, outside a window they stay where
  /// they are until layout() is called.
  supports_layout = 1U << 8,
  /// B_INVALIDATE_AFTER_LAYOUT: invalidated after each layout.
  invalidate_after_layout = 1U << 9,
  /// B_SCROLL_VIEW_AWARE: sets up the scroll bars of its ScrollView itself.
  scroll_view_aware = 1U << 10
};
LIBNGUI_FLAG_ENUM(ViewFlag)

/// A set of ViewFlag.
using ViewFlags = Flags<ViewFlag>;

/// How a side of a view follows its parent when the parent is resized (Haiku's
/// B_FOLLOW_* resizing modes, for views without a layout).
enum class HorizontalFollow : std::uint8_t {
  left,        ///< B_FOLLOW_LEFT: the left distance stays.
  right,       ///< B_FOLLOW_RIGHT: the right distance stays.
  left_right,  ///< B_FOLLOW_LEFT_RIGHT: both stay; the view grows.
  center       ///< B_FOLLOW_H_CENTER: it moves by half the change.
};

/// The vertical counterpart of HorizontalFollow.
enum class VerticalFollow : std::uint8_t {
  top,         ///< B_FOLLOW_TOP
  bottom,      ///< B_FOLLOW_BOTTOM
  top_bottom,  ///< B_FOLLOW_TOP_BOTTOM
  center       ///< B_FOLLOW_V_CENTER
};

/// A resizing mode: one rule per direction.
struct ResizingMode {
  /// The horizontal rule.
  HorizontalFollow horizontal = HorizontalFollow::left;
  /// The vertical rule.
  VerticalFollow vertical = VerticalFollow::top;

  /// Both rules equal.
  /// \param other The resizing mode to compare with.
  /// \return Whether both the horizontal and the vertical rule are equal.
  constexpr bool operator==(const ResizingMode& other) const = default;
};

/// B_FOLLOW_LEFT_TOP, the default.
inline constexpr ResizingMode follow_left_top = {};

/// B_FOLLOW_ALL: the view grows with its parent.
inline constexpr ResizingMode follow_all = {
    .horizontal = HorizontalFollow::left_right,
    .vertical = VerticalFollow::top_bottom};

/// The view color a View is made with: opaque white, as in Haiku. The layout
/// builders take a view of this color for one that was never given a color
/// (they give it the panel color); View::has_default_colors() tells the two
/// apart.
inline constexpr gfx::Color default_view_color{1, 1, 1, 1};

/// Where the mouse is relative to a view in mouse_moved() (Haiku's
/// B_ENTERED_VIEW ...).
enum class MouseTransit : std::uint8_t {
  entered,  ///< B_ENTERED_VIEW: it just came in.
  inside,   ///< B_INSIDE_VIEW: it moved inside.
  exited,   ///< B_EXITED_VIEW: it just left.
  outside   ///< B_OUTSIDE_VIEW: it moved outside, while the view tracks it.
};

/// Events a view asks for beyond those over it (Haiku's B_POINTER_EVENTS,
/// B_KEYBOARD_EVENTS).
enum class EventMask : std::uint32_t {
  /// All mouse events: until the buttons are up when asked for with
  /// View::set_mouse_event_mask(), while the view is in its window when asked
  /// for with View::set_event_mask().
  pointer = 1U << 0,
  keyboard = 1U << 1  ///< All key events, also without the focus.
};
LIBNGUI_FLAG_ENUM(EventMask)

/// A set of EventMask.
using EventMaskFlags = Flags<EventMask>;

/// What begin_rect_tracking()'s rectangle does while the mouse moves (Haiku's
/// B_TRACK_WHOLE_RECT, B_TRACK_RECT_CORNER).
enum class RectTracking : std::uint8_t {
  whole_rect,  ///< It moves with the mouse.
  /// Its left top corner stays, the opposite one follows the mouse (a rubber
  /// band).
  corner
};

/// What a snapshot of a window or view shows (specification 19.1).
struct SnapshotOptions {
  /// The part in window (View::snapshot(): view) coordinates; none for all of
  /// it.
  std::optional<gfx::Rect> area;
  /// Device pixels per logical pixel; 0 for the window's.
  float scale = 0;
  /// The backend that renders, by name; empty for the window's (CPU raster).
  std::string backend;
  /// A snapshot or recording of the whole window (Window::snapshot(),
  /// Window::record()): with every popup that is open over it, its menus,
  /// tooltips, drag image and the views of Window::open_popup() (the cursor
  /// never). Without effect for a view's snapshot or recording.
  bool include_popups = false;
};

/// What views draw with besides their Canvas, given by the window for one frame
/// (specification 18.3, L1).
struct DrawEnvironment {
  // Made for one call and never assigned; references: never null.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  const gfx::extension::Caps& caps;  ///< Capabilities of the active backend.
  const look::Palette& palette;      ///< System colors.
  const text::TextSystem& text;      ///< Metrics and shaping.
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  float scale{};  ///< Device pixels per logical pixel.
  /// NewGUI (18.20): the window system draws the look's materials behind this
  /// surface (DrawContext::materials).
  bool materials = false;
};

/// How set_view_bitmap() repeats its bitmap (Haiku's bitmap_tiling).
enum class ViewBitmapTiling : std::uint8_t {
  none = 0,        ///< Once, at its destination.
  horizontal = 1,  ///< B_TILE_BITMAP_X: in a row across the view.
  vertical = 2,    ///< B_TILE_BITMAP_Y: in a column across the view.
  both = 3         ///< B_TILE_BITMAP: over the whole view.
};

/// Where the mouse is and which buttons are down, as View::mouse() gives it.
struct MouseState {
  gfx::Point location = {0, 0};  ///< The position, in the view's coordinates.
  MouseButtons buttons;          ///< The buttons held down.

  /// Both equal.
  /// \param other The state to compare with.
  /// \return true if position and buttons are equal.
  constexpr bool operator==(const MouseState& other) const = default;
};

/// A rectangle in a window that draws and handles events, as
/// Haiku's BView: views form a tree, each placed by its frame in its parent's
/// coordinates.
///
/// Drawing (specification 11.4, R2): a view draws only through the Canvas of
/// the DrawContext its draw() gets. Each view keeps the DisplayList it recorded
/// last; invalidate() drops only that list. The window's list is put together
/// from the views' lists for every frame, each child placed with
/// Canvas::draw_list() and clipped to its frame.
///
/// Threads (\ref threads): a view in a window is used on the window's thread,
/// and a view in no window belongs to the thread that uses it; a tree is put
/// together on one thread and goes to the window's thread with its window.
/// That holds for every member of View and for the hooks, which run on that
/// thread. View has no member with the exception "from any thread": another
/// thread sends a message (Messenger). A member that takes a second view
/// (adopt_view_colors()) needs both views on the calling thread. View does
/// not check the thread; a call from another thread is a data race. A member
/// that says "on the window's thread" repeats this rule where a call from
/// elsewhere is likely, and adds nothing to it.
///
/// Ownership (\ref ownership): a view owns its children, its layout, its
/// cursor and its font. A pointer to one of them that a member returns is
/// valid until the call that removes or replaces the object, which that
/// member names, and at the latest until the view is destroyed.
///
/// Hooks and the tree: a hook that the tree is walked with
/// (attached_to_window(), all_attached(), detached_from_window(),
/// all_detached(), draw(), draw_after_children(), frame_moved(),
/// frame_resized(), layout_invalidated(), do_layout(), layout_changed(), and
/// in a window pulse(), window_activated() and message_received() for the
/// messages every view of the window hears) may add, remove and destroy
/// views, its own view included. The walk goes on with
/// the views that are still there: a view that such a hook destroyed is not
/// touched again, one that it took out gets no further hook of that walk
/// (but all_detached(), if it was leaving its window), and a child added to
/// a view whose children are being drawn or laid out is not visited before
/// the next frame. ADR-150 records this promise, for these hooks and for the
/// hooks of events.
///
/// Differences to Haiku:
/// - Rectangles are half-open (specification 4.1): a view of frame
///   {0, 0, 100, 50} is 100 × 50 pixels.
/// - Ownership is explicit: add_child() takes the child as std::unique_ptr,
///   remove_child() gives it back; a view destroys its children.
/// - draw() gets a DrawContext instead of an update rectangle and draws on
///   its Canvas; there is no BView drawing state (high color, pen ...).
/// - frame_moved() and frame_resized() are called when the frame changes,
///   not later through messages. A change of both (a layout that places the
///   view, the resizing mode, the scripting property "Frame") applies
///   position and size first and then calls frame_moved(), then
///   frame_resized(). When a layout places the view, a hook
///   may add or remove items of that layout; the layout then lays out
///   anew, up to three times (a hook that keeps changing the items
///   leaves the rest of them where they were). When it changes a size that
///   the running layout has read already, one more pass follows; what the
///   hooks change in that one waits for the next layout.
/// - Positions are given to the mouse hooks; buttons, modifiers and clicks
///   are in window()->current_message() as in Haiku. key_down() gets the
///   typed text as std::string_view.
/// - Layout as in Haiku: set_layout() gives the view a layout
///   that places its children; min_size(), max_size(), preferred_size() and
///   layout_alignment() tell layouts how large it may be. Sizes are pixel
///   counts (layout::LayoutUtils). In a window, a view that has a layout lays
///   it out when its size changes and before each frame in which a layout
///   was invalidated; outside a window it is laid out only when layout() is
///   called.
/// - Without a window, one rule per kind of call (ADR-138): a question answers
///   as for a view that is not shown (is_focus(), is_printing() false); an
///   action without a result does nothing (make_focus(), drag_message(),
///   set_mouse_event_mask(), delayed_invalidate()); an action with a result
///   fails with ErrorCode::invalid_argument (snapshot(), record()).
class LIBNGUI_EXPORT View : public Handler {
 public:
  /// A view at \a frame in its future parent.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  View(gfx::Rect frame, std::string_view name,
       ResizingMode mode = follow_left_top,
       ViewFlags flags = ViewFlag::will_draw);
  /// A view for a layout, with an empty frame; supports_layout is added to
  /// \a flags.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param flags What it asks of its window (flags()).
  explicit View(std::string_view name, ViewFlags flags = ViewFlag::will_draw);
  /// Destroys its children; a parent must remove it first (remove_child()).
  ~View() override;
  View(const View&) = delete;
  View& operator=(const View&) = delete;
  View(View&&) = delete;
  View& operator=(View&&) = delete;

  // The tree

  /// Adds \a child, owned, before \a before (at the end if nullptr); returns
  /// it. nullptr if \a child is nullptr or \a before is not a child. A child
  /// that is refused is destroyed, not handed back (ADR-138, \ref ownership):
  /// a pointer the caller kept to it is dangling then, so test the result
  /// before using such a pointer. In a window the attach hooks of \a child
  /// run before this returns; nullptr also if one of them took the child out
  /// again, which then belongs to whoever took it. The call ends with
  /// layout_invalidated(): nullptr as well if that hook destroyed this view or
  /// took the child out.
  /// \param child The view to add, taken over; destroyed when \a before is
  /// not a child.
  /// \param before The child to insert it before; nullptr appends it.
  /// \return The added view, owned by this view until remove_child() gives it
  /// back or this view is destroyed; nullptr when the call was refused or a
  /// hook took the child out again or destroyed this view.
  View* add_child(std::unique_ptr<View> child, View* before = nullptr);
  /// Adds \a child to its layout (Layout::add_item()); nullptr if it has none
  /// or the layout refuses the item. An item that is refused is destroyed, not
  /// handed back (ADR-138, \ref ownership).
  /// \param child The layout item to add, taken over by the layout; destroyed
  /// without a layout or when the layout refuses it.
  /// \return The added item, owned by the layout; nullptr without a layout or
  /// if the layout refuses it.
  layout::LayoutItem* add_child(std::unique_ptr<layout::LayoutItem> child);
  /// Takes \a child out and gives it back; nullptr if it is not a child. Its
  /// items in layouts of this view are removed and destroyed.
  ///
  /// A widget that was given the child for a role goes on without it: the
  /// target of a ScrollView, the label view of a GroupBox or a Separator
  /// (they learn of it in invalidate_layout(), which this call ends with).
  /// The parts a widget builds itself and hands out through an accessor
  /// (such as the scroll bars of a ScrollView, the text view of a TextField
  /// or a spinner, the text fields of a ColorControl, the views of a
  /// ColumnListView, the menu bar of a MenuField) must stay its children:
  /// the widget goes on using them, and taking one out is a programming
  /// error it does not check.
  /// \param child The child to remove.
  /// \return The removed view, now owned by the caller; nullptr if \a child is
  /// not a child, or is none any more after its detach hooks ran.
  [[nodiscard]] std::unique_ptr<View> remove_child(View* child);
  /// remove_child() on the parent, with what it says about children a widget
  /// was given and parts it built.
  /// \return This view, now owned by the caller; nullptr without a parent.
  [[nodiscard]] std::unique_ptr<View> remove_self();
  /// The parent, nullptr for a root.
  /// \return The parent, not owned by the caller; nullptr for a root.
  [[nodiscard]] View* parent();
  /// As above, for a view that is only read (ADR-162).
  /// \return The parent, not owned by the caller; nullptr for a root.
  [[nodiscard]] const View* parent() const;
  /// The direct children.
  /// \return The number of direct children.
  [[nodiscard]] std::int32_t count_children() const;
  /// Child \a index, nullptr outside.
  /// \param index The position among the direct children, from 0.
  /// \return The child, still owned by this view; nullptr if \a index is
  /// negative or not less than count_children().
  [[nodiscard]] View* child_at(std::int32_t index);
  /// As above, for a view that is only read (ADR-162).
  /// \param index The position among the direct children, from 0.
  /// \return The child, still owned by this view; nullptr if \a index is
  /// negative or not less than count_children().
  [[nodiscard]] const View* child_at(std::int32_t index) const;
  /// The next child of the parent, nullptr if none.
  /// \return The sibling after this view; nullptr for the last child or
  /// without a parent.
  [[nodiscard]] View* next_sibling();
  /// As above, for a view that is only read (ADR-162).
  /// \return The sibling after this view; nullptr for the last child or
  /// without a parent.
  [[nodiscard]] const View* next_sibling() const;
  /// The previous child of the parent, nullptr if none.
  /// \return The sibling before this view; nullptr for the first child or
  /// without a parent.
  [[nodiscard]] View* previous_sibling();
  /// As above, for a view that is only read (ADR-162).
  /// \return The sibling before this view; nullptr for the first child or
  /// without a parent.
  [[nodiscard]] const View* previous_sibling() const;
  /// The first view called \a name in the subtree, this view included, depth
  /// first.
  /// \param name The name to look for (Handler::name()), compared exactly.
  /// \return The view found, not owned by the caller; nullptr if none.
  [[nodiscard]] View* find_view(std::string_view name);
  /// As above, for a view that is only read (ADR-162).
  /// \param name The name to look for (Handler::name()), compared exactly.
  /// \return The view found, not owned by the caller; nullptr if none.
  [[nodiscard]] const View* find_view(std::string_view name) const;
  /// The window it is in, nullptr if none.
  /// \return The window, not owned by the view; nullptr if it is in none.
  [[nodiscard]] Window* window() const;

  // Geometry

  /// Its rectangle in the parent's coordinates.
  /// \return The frame, in the parent's coordinates.
  [[nodiscard]] gfx::Rect frame() const;
  /// Its rectangle in its own coordinates: the size of the frame at the scroll
  /// position.
  /// \return The bounds, in its own coordinates; the left top corner is the
  /// scroll position.
  [[nodiscard]] gfx::Rect bounds() const;
  /// The left top corner of bounds(): the scroll position.
  /// \return The scroll position, in its own coordinates.
  [[nodiscard]] gfx::Point left_top() const;
  /// Moves the frame. A coordinate of the frame that would be no finite number
  /// (NaN or infinite) keeps its value, the other one moves (ADR-138).
  /// \param dx Horizontal distance, in the parent's coordinates.
  /// \param dy Vertical distance, in the parent's coordinates.
  void move_by(float dx, float dy);
  /// Moves the frame's left top corner to \a where; a coordinate that is no
  /// finite number keeps its value, as with move_by().
  /// \param where The new left top corner, in the parent's coordinates.
  void move_to(gfx::Point where);
  /// Changes the size. Children follow their resizing modes; with
  /// ViewFlag::supports_layout they do not, and in a window the view is laid
  /// out instead. The size stops at 0: a view never has a negative width or
  /// height. A width or height that would be no finite number (NaN or
  /// infinite) keeps its value (ADR-138).
  /// \param dw Change of the width, in logical pixels; negative shrinks.
  /// \param dh Change of the height, in logical pixels; negative shrinks.
  void resize_by(float dw, float dh);
  /// Sets the size as resize_by() does: a negative width or height is 0, one
  /// that is no finite number keeps its value.
  /// \param width The new width of the frame, in logical pixels.
  /// \param height The new height of the frame, in logical pixels.
  void resize_to(float width, float height);
  /// Moves the content: bounds() moves, frame() stays. A coordinate that would
  /// be no finite number keeps its value, as with scroll_to().
  /// \param dx Horizontal distance the scroll position moves, in logical
  /// pixels.
  /// \param dy Vertical distance the scroll position moves, in logical pixels.
  void scroll_by(float dx, float dy);
  /// Sets the left top corner of bounds(), rounded to whole pixels and kept
  /// within the ranges of its scroll bars; they follow. A coordinate that is no
  /// finite number (NaN or infinite) keeps its value (ADR-138).
  /// \param where The new scroll position, in its own coordinates.
  void scroll_to(gfx::Point where);
  /// The scroll bar that scrolls it in \a direction, or nullptr.
  /// \param direction Which bar: the horizontal or the vertical one.
  /// \return The scroll bar, not owned by the view; nullptr if none targets
  /// it.
  [[nodiscard]] widgets::ScrollBar* scroll_bar(layout::Orientation direction);
  /// As above, for a view that is only read (ADR-162).
  /// \param direction Which bar: the horizontal or the vertical one.
  /// \return The scroll bar, not owned by the view; nullptr if none targets
  /// it.
  [[nodiscard]] const widgets::ScrollBar* scroll_bar(
      layout::Orientation direction) const;
  /// Hook: it became the target of \a scroll_view (nullptr: no longer).
  /// \param scroll_view The scroll view it is now the target of, not owned;
  /// nullptr when it no longer is one.
  virtual void targeted_by_scroll_view(widgets::ScrollView* scroll_view);

  /// From its coordinates to the parent's.
  /// \param point A point in its own coordinates.
  /// \return The point in the parent's coordinates.
  [[nodiscard]] gfx::Point convert_to_parent(gfx::Point point) const;
  /// From the parent's coordinates to its own.
  /// \param point A point in the parent's coordinates.
  /// \return The point in its own coordinates.
  [[nodiscard]] gfx::Point convert_from_parent(gfx::Point point) const;
  /// From its coordinates to the parent's.
  /// \param rect A rectangle in its own coordinates.
  /// \return The rectangle in the parent's coordinates.
  [[nodiscard]] gfx::Rect convert_to_parent(const gfx::Rect& rect) const;
  /// From the parent's coordinates to its own.
  /// \param rect A rectangle in the parent's coordinates.
  /// \return The rectangle in its own coordinates.
  [[nodiscard]] gfx::Rect convert_from_parent(const gfx::Rect& rect) const;
  /// From its coordinates to the window's content area, the coordinates of the
  /// window's root view; in a popup (Window::open_popup()) to the popup's.
  /// \param point A point in its own coordinates.
  /// \return The point in the coordinates of the window's content area (or
  /// the popup's); without a window, in those of its root view.
  [[nodiscard]] gfx::Point convert_to_window(gfx::Point point) const;
  /// From the window's content area to its coordinates.
  /// \param point A point in the coordinates of the window's content area (or
  /// the popup's); without a window, in those of its root view.
  /// \return The point in its own coordinates.
  [[nodiscard]] gfx::Point convert_from_window(gfx::Point point) const;
  /// From its coordinates to the window's content area.
  /// \param rect A rectangle in its own coordinates.
  /// \return The rectangle in the coordinates of the window's content area (or
  /// the popup's).
  [[nodiscard]] gfx::Rect convert_to_window(const gfx::Rect& rect) const;
  /// From the window's content area to its coordinates (NewGUI: as Window has
  /// it).
  /// \param rect A rectangle in the coordinates of the window's content area
  /// (or the popup's); without a window, in those of its root view.
  /// \return The rectangle in its own coordinates.
  [[nodiscard]] gfx::Rect convert_from_window(const gfx::Rect& rect) const;
  /// From its coordinates to the desktop's.
  /// \param point A point in its own coordinates.
  /// \return The point in screen coordinates; without a window, in the
  /// coordinates of its root view.
  [[nodiscard]] gfx::Point convert_to_screen(gfx::Point point) const;
  /// From the desktop's coordinates to its own.
  /// \param point A point in screen coordinates; without a window, in the
  /// coordinates of its root view.
  /// \return The point in its own coordinates.
  [[nodiscard]] gfx::Point convert_from_screen(gfx::Point point) const;
  /// From its coordinates to the desktop's (NewGUI: as Window has it).
  /// \param rect A rectangle in its own coordinates.
  /// \return The rectangle in screen coordinates; without a window, in the
  /// coordinates of its root view.
  [[nodiscard]] gfx::Rect convert_to_screen(const gfx::Rect& rect) const;
  /// From the desktop's coordinates to its own (NewGUI, as above).
  /// \param rect A rectangle in screen coordinates; without a window, in the
  /// coordinates of its root view.
  /// \return The rectangle in its own coordinates.
  [[nodiscard]] gfx::Rect convert_from_screen(const gfx::Rect& rect) const;

  /// How it follows its parent's size.
  /// \return Its resizing mode.
  [[nodiscard]] ResizingMode resizing_mode() const;
  /// Changes that.
  /// \param mode The new resizing mode, used when the parent is next resized.
  void set_resizing_mode(ResizingMode mode);
  /// Its flags.
  /// \return What it asks of its window.
  [[nodiscard]] ViewFlags flags() const;
  /// Changes them.
  /// \param flags The new flags; all of them replace the old ones.
  void set_flags(ViewFlags flags);

  // Visibility

  /// Undoes one hide(). NewGUI: on a view that is not hidden it does nothing;
  /// Haiku counted on, so that the next hide() did not hide it.
  void show();
  /// Hides it and its subtree; nested, as in Haiku.
  void hide();
  /// Hidden itself or through a parent. NewGUI: the window does not count; a
  /// view in a hidden window is not hidden (Haiku's IsHidden() asked the
  /// window). Window::is_hidden() tells about the window.
  /// \return Whether it or one of its parents is hidden.
  [[nodiscard]] bool is_hidden() const;
  /// Whether it is being drawn for a print job (PrintJob::draw_view()), so that
  /// draw() can leave out what belongs on the screen only, e.g. the focus mark.
  /// \return true while its window draws for a print job; false otherwise and
  /// without a window.
  [[nodiscard]] bool is_printing() const;

  // Drawing

  /// The look to draw and measure with: its window's look of this cycle
  /// (Window::look()), or LookRegistry::default_look() outside a window. The
  /// reference is for the measurement or the drawing at hand: ask again
  /// instead of keeping it.
  /// \return The look, not owned by the caller. In a window it is valid as
  /// Window::look() says: until the window's next layout or drawing cycle or
  /// until the window's look changes. Outside a window it is valid until the
  /// next call of look() on this thread by any view outside a window, also
  /// when the current look is replaced meanwhile.
  [[nodiscard]] const look::ControlLook& look() const;

  /// Draws the view in its own coordinates (bounds()) on context.canvas;
  /// nothing by default.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  virtual void draw(look::DrawContext& context);
  /// With draw_on_children: draws over the children.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only; in its own coordinates.
  virtual void draw_after_children(look::DrawContext& context);
  /// Drops its DisplayList; the next frame records it again. Called in its own
  /// draw(), it has no effect on the list being recorded: a view that wants to
  /// be drawn again and again asks for it later, e.g. in pulse().
  void invalidate();
  /// It has a recorded DisplayList.
  /// \return Whether a DisplayList is recorded; false after invalidate() until
  /// the next frame.
  [[nodiscard]] bool is_valid() const;
  /// Haiku's SetFont(): the parts of \a font that \a mode names (family and
  /// style, size, face, spacing, false bold) become the view's font, in which
  /// it and the look measure and draw its text. Until then the view has the
  /// font of its role (font_role(): the look's plain font; the bold one for a
  /// box and a separator, which draw their label in it) and follows it when
  /// the look or the system's fonts change.
  /// \param font The font to take the parts from.
  /// \param mode Which parts of \a font to take; all by default.
  virtual void set_font(const text::Font& font,
                        text::FontModeFlags mode = text::font_all);
  /// Its font: as set_font() set it, else the font of its role (font_role():
  /// the plain one; the bold one for a box and a separator). NewGUI: returned;
  /// Haiku's GetFont() writes it into an out-parameter.
  /// \return The font, a copy.
  [[nodiscard]] text::Font font() const;
  /// set_font() of only the size.
  /// \param size The new font size, in logical pixels.
  void set_font_size(float size);
  /// The ascent, descent and leading of its font (NewGUI: returned, as
  /// font()).
  /// \return The metrics, in logical pixels.
  [[nodiscard]] text::FontHeight font_height() const;
  /// The width of \a string in its font.
  /// \param string The text to measure, UTF-8.
  /// \return The width, in logical pixels.
  [[nodiscard]] float string_width(std::string_view string) const;

  /// The background filled before draw(); std::nullopt for none
  /// (B_TRANSPARENT_COLOR). default_view_color (white) by default.
  /// \param color The background color; std::nullopt for a transparent
  /// background. Replaces a UI color set before. Its components are clamped
  /// to `[0, 1]` (gfx::Color::normalized()); a color with a component that is
  /// not a number changes nothing.
  void set_view_color(std::optional<gfx::Color> color);
  /// The background, std::nullopt if transparent; a UI color in the colors of
  /// the frame being drawn (or the application's).
  /// \return The background color, with a UI color resolved and tinted;
  /// std::nullopt if transparent.
  [[nodiscard]] std::optional<gfx::Color> view_color() const;
  /// Haiku's SetViewUIColor(): the background is the palette's color \a which,
  /// tinted (tint_color()), and follows the application's colors when they
  /// change (msg_colors_updated).
  /// \param which The palette's color role for the background.
  /// \param tint The tint applied to it (tint_color()); look::no_tint keeps
  /// the color as it is. A tint that is not a number changes nothing.
  void set_view_color(look::ColorRole which, float tint = look::no_tint);
  /// The UI color of the background and its tint, std::nullopt if it is none
  /// (set_view_color()).
  /// \param tint Receives the tint of the UI color, look::no_tint when the
  /// result is std::nullopt; may be nullptr.
  /// \return The color role of the background; std::nullopt if the
  /// background is a fixed color or transparent.
  [[nodiscard]] std::optional<look::ColorRole> view_color_role(
      float* tint = nullptr) const;
  /// Haiku's AdoptViewColors(): the background of \a view, its UI color if it
  /// has one. Nothing for nullptr. \a view is read during the call, so both
  /// views belong to the calling thread: two views in windows are in the same
  /// window.
  /// \param view The view to take the background from, not kept; may be
  /// nullptr.
  void adopt_view_colors(const View* view);
  /// The background was never set (white, as made).
  /// \return true if no set_view_color() was called, false otherwise.
  [[nodiscard]] bool has_default_colors() const;
  /// The background is the UI color of panels without a tint (Haiku also asks
  /// for the panel's text and background as high and low color, which views do
  /// not keep here).
  /// \return Whether the background is the panel background's UI color,
  /// untinted.
  [[nodiscard]] bool has_system_colors() const;
  /// Haiku's SetViewBitmap(): the part \a source of a copy of \a bitmap, scaled
  /// to \a destination (its own coordinates), drawn over the background before
  /// draw(), repeated as \a tiling says. \a destination follows the view's size
  /// as a child's frame with \a follow would. At most 65,536 tiles: a smaller
  /// tile stops there. Nothing for empty rectangles. Always drawn anew: the
  /// copy is not compared with the bitmap shown, which would cost as much as
  /// drawing it (it changes no layout).
  /// \param bitmap The bitmap; the view keeps a copy.
  /// \param source The part of \a bitmap to show, in the bitmap's pixels.
  /// \param destination Where \a source is drawn, in its own coordinates.
  /// \param follow How \a destination follows the view's size.
  /// \param tiling How the bitmap repeats across the view.
  void set_view_bitmap(const gfx::Bitmap& bitmap, gfx::Rect source,
                       gfx::Rect destination,
                       ResizingMode follow = follow_left_top,
                       ViewBitmapTiling tiling = ViewBitmapTiling::both);
  /// As above with all of \a bitmap at its own size, at the view's left top.
  /// \param bitmap The bitmap; the view keeps a copy.
  /// \param follow How the bitmap's destination follows the view's size.
  /// \param tiling How the bitmap repeats across the view.
  void set_view_bitmap(const gfx::Bitmap& bitmap,
                       ResizingMode follow = follow_left_top,
                       ViewBitmapTiling tiling = ViewBitmapTiling::both);
  /// No bitmap behind the view any more.
  void clear_view_bitmap();
  /// Haiku's AdoptParentColors(): the parent's background, its UI color if it
  /// has one. Nothing without a parent.
  void adopt_parent_colors();

  /// The DisplayList of the view and its visible subtree in its own
  /// coordinates: its own list (recorded if it was invalidated) with the
  /// children's placed in. Used by the window for every frame.
  /// \param environment The backend's capabilities, palette, text system and
  /// scale of the frame being drawn.
  /// \return The DisplayList of the view and its visible subtree, shared.
  gfx::DisplayListRef record_tree(const DrawEnvironment& environment);
  /// The view and its children rendered anew into a bitmap (B_RGBA32), as the
  /// window's backend draws them (specification 19.1, level a): its bounds, or
  /// \a options' area in its coordinates, after pending layout and drawing. On
  /// the window's thread; invalid_argument without a window.
  /// \param options The area (in its coordinates), scale and backend; by
  /// default its bounds at the window's scale and backend.
  /// \return The rendered bitmap, or the error of rendering it:
  /// ErrorCode::invalid_argument without a window, for an area that is empty
  /// or not finite, and for a view that left its window during the pending
  /// layout and drawing; the error of gfx::BackendRegistry for a backend it
  /// cannot make; ErrorCode::not_supported for a backend without offscreen
  /// surfaces or CPU pixels; ErrorCode::out_of_range for a bitmap too large.
  [[nodiscard]] std::expected<gfx::Bitmap, Error> snapshot(
      const SnapshotOptions& options = {});
  /// The view and its children recorded anew as a DisplayList, for an export
  /// (gfx::export_svg(), gfx::export_pdf(), printing; specification 19): its
  /// bounds, or \a options' area in its coordinates, which become the list's
  /// bounds(), on the panel background, after pending layout and drawing. On
  /// the window's thread; invalid_argument without a window.
  /// \param options The area to record, in its coordinates; by default its
  /// bounds.
  /// \return The recorded DisplayList, or the error of recording it:
  /// ErrorCode::invalid_argument in the cases of snapshot(); the error of
  /// gfx::BackendRegistry for a backend it cannot make.
  [[nodiscard]] std::expected<gfx::DisplayListRef, Error> record(
      const SnapshotOptions& options = {});

  // Drag & drop

  /// Starts dragging a copy of \a message, shown as the part \a drag_rect of
  /// the view (its coordinates) under the mouse; usually from mouse_down() or
  /// mouse_moved() with a button down. Until the button goes up, the views the
  /// mouse passes in the application's windows get mouse_moved() with the
  /// message; then the view under the mouse gets it, was_dropped(),
  /// drop_point() on the screen with the offset of the mouse in the image.
  /// Replies go to \a reply_to (this view if nullptr). NewGUI: Haiku showed the
  /// rectangle's outline, NewGUI shows its contents. That picture is taken
  /// after the pending layout and drawing, as by snapshot(); if one of their
  /// hooks takes the view out of the window, nothing is dragged. On the
  /// window's thread; nothing without a window.
  /// \param message The message to drag; a copy is taken.
  /// \param drag_rect The part of the view shown under the mouse, in its
  /// coordinates.
  /// \param reply_to The handler that gets the replies, not owned; nullptr for
  /// this view.
  void drag_message(const Message& message, gfx::Rect drag_rect,
                    Handler* reply_to = nullptr);
  /// The same, shown as \a image with the mouse at \a offset in it (nullptr: no
  /// image). Without a window nothing is dragged and \a image is destroyed
  /// (\ref ownership).
  /// \param message The message to drag; a copy is taken.
  /// \param image The image shown under the mouse, taken over; nullptr for
  /// none.
  /// \param offset Where the mouse is in \a image, in its pixels from its left
  /// top corner.
  /// \param reply_to The handler that gets the replies, not owned; nullptr for
  /// this view.
  void drag_message(const Message& message, std::unique_ptr<gfx::Bitmap> image,
                    gfx::Point offset, Handler* reply_to = nullptr);

  // Events

  /// Takes (or gives up) the keyboard focus of its window; the view that had it
  /// gets make_focus(false) first, as in Haiku. That call is a hook: it may
  /// remove and destroy views, this one included (ADR-150), which then does not
  /// get the focus. An override does not touch the view after its base's call
  /// unless it knows that the view is still there.
  /// \param focus true to take the focus, false to give it up.
  virtual void make_focus(bool focus = true);
  /// It has the focus.
  /// \return Whether it has the keyboard focus of its window.
  [[nodiscard]] bool is_focus() const;
  /// In mouse_down(): \a mask sends it all mouse events (EventMask::pointer),
  /// all key events too (EventMask::keyboard), until the buttons are up, as
  /// Haiku's SetMouseEventMask().
  /// \param mask The events to capture; nothing happens without a window.
  void set_mouse_event_mask(EventMaskFlags mask);
  /// As Haiku's SetEventMask(): while it is in a window, it gets all mouse
  /// events (EventMask::pointer) or all key events (EventMask::keyboard)
  /// besides the view they are for, also outside it and without the focus;
  /// empty to stop. Not while menus are open, nor keys the window took
  /// (shortcuts, navigation). Haiku's options (B_LOCK_WINDOW_FOCUS …) have no
  /// counterpart.
  /// \param mask The events to get besides its own; empty stops them. Replaces
  /// the mask set before.
  void set_event_mask(EventMaskFlags mask);
  /// What set_event_mask() asked for.
  /// \return The mask of the last set_event_mask(); empty by default.
  [[nodiscard]] EventMaskFlags event_mask() const;
  /// Where the mouse is, in its coordinates, and its buttons, as the window's
  /// events last told; (0, 0) and none outside a window. Haiku could also look
  /// into the message queue; here it is the state of the events handled so far
  /// (NewGUI: returned; Haiku's GetMouse() writes it into two out-parameters).
  /// \return The mouse position, in its coordinates, and the buttons held
  /// down.
  [[nodiscard]] MouseState mouse() const;
  /// invalidate() after \a delay (Haiku's DelayedInvalidate(); the whole view,
  /// as its list is recorded whole), by Clock::get_default(). Nothing outside a
  /// window.
  /// \param delay The time until invalidate(), in microseconds.
  void delayed_invalidate(Clock::Time delay);
  /// Shows a dotted rectangle at \a start_rect (its coordinates) over the
  /// window that follows the mouse as \a style says, until end_rect_tracking()
  /// (Haiku's rubber band of the app_server). One per window: a new one
  /// replaces it.
  /// \param start_rect The rectangle shown first, in its coordinates.
  /// \param style Whether the whole rectangle moves with the mouse or only its
  /// right bottom corner follows it.
  void begin_rect_tracking(gfx::Rect start_rect,
                           RectTracking style = RectTracking::whole_rect);
  /// Takes the rectangle away.
  void end_rect_tracking();

  // Cursor

  /// The cursor shown while the mouse is over this view (not over its children,
  /// as in Haiku); an invalid cursor is ignored.
  /// \param cursor The cursor; the view keeps a copy. Ignored if it is not
  /// valid (Cursor::init_check()).
  void set_view_cursor(const Cursor& cursor);
  /// NewGUI: the application's cursor over this view again.
  void clear_view_cursor();
  /// NewGUI: the cursor of set_view_cursor(), or nullptr.
  /// \return The cursor, owned by the view; nullptr if none is set. Valid
  /// until the next set_view_cursor() with another cursor or
  /// clear_view_cursor(), which destroy it, and at the latest until the view
  /// is destroyed: copy the Cursor to keep it across such a call.
  [[nodiscard]] const Cursor* view_cursor() const;

  // Accessibility (the types are in ngui::accessibility)

  /// What it tells assistive technology. The view's own: role none (left out of
  /// the tree), the name and description set below (the description by default
  /// its text tooltip), focusable if it is navigable, and focus then. The
  /// toolkit's classes add their role, value, states and actions; a name set
  /// here wins over their label.
  /// \param info Receives the description; nothing happens for nullptr.
  virtual void get_accessible_info(accessibility::AccessibleInfo* info) const;
  /// Does \a action of assistive technology, on the window's thread: focus
  /// makes a navigable view the focus; the toolkit's classes do theirs (click
  /// as Space does). not_supported for an action it does not take,
  /// invalid_argument without the data set_value needs.
  /// \param action The action asked for.
  /// \param data What the action needs (the value for set_value); unused by
  /// the others.
  /// \return Nothing on success; ErrorCode::not_supported or
  /// ErrorCode::invalid_argument as above.
  [[nodiscard]] virtual std::expected<void, Error> perform_accessible_action(
      accessibility::AccessibleAction action, const Message& data);
  /// Its parts that are no views (list items, tabs, menu items), as nodes below
  /// it, before its child views; none by default.
  /// \param items Receives the items, in their order.
  virtual void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const;
  /// Does \a action for its item \a index, on the window's thread;
  /// not_supported by default.
  /// \param index The item's position in get_accessible_items(), from 0.
  /// \param action The action asked for.
  /// \param data What the action needs (the value for set_value).
  /// \return Nothing on success; ErrorCode::not_supported by default.
  [[nodiscard]] virtual std::expected<void, Error>
  perform_accessible_item_action(std::int32_t index,
                                 accessibility::AccessibleAction action,
                                 const Message& data);
  /// Whether a screen reader announces changes of its name (a status line:
  /// polite; an error: assertive). off by default.
  /// \param live How urgently changes are announced; off for not at all.
  void set_live_region(accessibility::AccessibleLive live);
  /// As set_live_region() set it.
  /// \return The live setting; off by default.
  [[nodiscard]] accessibility::AccessibleLive live_region() const;
  /// Its name for assistive technology, for views without a label (an icon
  /// button, a text field with a label beside it); empty for the label.
  /// \param name The name, UTF-8; empty to use its label.
  void set_accessible_name(std::string_view name);
  /// The name set, or empty.
  /// \return The name set with set_accessible_name(); empty if none.
  [[nodiscard]] const std::string& accessible_name() const;
  /// More about it for assistive technology; empty for its text tooltip.
  /// \param description The description, UTF-8; empty to use its text
  /// tooltip.
  void set_accessible_description(std::string_view description);
  /// The description set, or empty.
  /// \return The description set with set_accessible_description(); empty if
  /// none.
  [[nodiscard]] const std::string& accessible_description() const;

  // Record & Replay (specification 20.8)

  /// Whether what is typed into it, or into a view in it, is kept out of
  /// recordings (rule T5): its characters are recorded as bullets "\u2022" (and
  /// replayed so), its keys without their codes. For a credit card number, say;
  /// text views that hide typing (passwords) are private anyway. Keys it only
  /// hears (EventMask::keyboard) while another view has the focus are kept
  /// out as well.
  /// \param is_private true to keep its typing out of recordings, false to
  /// record it normally again.
  void set_input_private(bool is_private);
  /// Whether its typing is kept out of recordings.
  /// \return true after set_input_private(true), and for a text view that hides
  /// typing (TextView::hide_typing()); false by default.
  [[nodiscard]] virtual bool is_input_private() const;

  // Tooltips

  /// A tooltip of \a text (TextToolTip), shown when the mouse rests over the
  /// view; an empty text removes it. A text tooltip it has takes the new text.
  /// \param text The tooltip's text, UTF-8; empty removes the tooltip.
  void set_tool_tip(std::string_view text);
  /// Its tooltip, which views may share; nullptr removes it (and hides it).
  /// \param tip The tooltip, shared with the caller; nullptr removes it.
  void set_tool_tip(std::shared_ptr<widgets::ToolTip> tip);
  /// Its tooltip, or nullptr.
  /// \return The tooltip, shared; nullptr if it has none.
  [[nodiscard]] std::shared_ptr<widgets::ToolTip> tool_tip() const;
  /// Shows \a tip near the mouse, in a popup of its window; nothing for
  /// nullptr and without a window. On the window's thread.
  /// \param tip The tooltip to show, shared; nullptr shows nothing.
  void show_tool_tip(std::shared_ptr<widgets::ToolTip> tip);
  /// Hides the tooltip shown for it, after the hide delay. NewGUI: only its own
  /// (Haiku hid any).
  void hide_tool_tip();
  /// Hook: the tooltip for \a point (its coordinates), false for none. By
  /// default tool_tip(). The toolkit calls it with a pointer that is never
  /// nullptr, so an override need not check it.
  /// \param point The mouse position, in its coordinates.
  /// \param tip Receives the tooltip, nullptr if there is none. The pointer
  /// itself must not be nullptr: that is a programming error, which View's
  /// implementation asserts and ignores (it returns false, ADR-138).
  /// \return true if there is a tooltip for \a point, false otherwise.
  virtual bool get_tool_tip_at(gfx::Point point,
                               std::shared_ptr<widgets::ToolTip>* tip);

  // Layout

  /// Gives the view \a layout, which places its children (all of them are added
  /// to it). Returns the new layout, not the old one: the exception of ADR-138
  /// from the setters of an owned object (\ref ownership), which hand the old
  /// one back. The old layout is destroyed with its items; the views stay
  /// children. A pointer to the old layout (get_layout()) or to one of its
  /// items is dangling afterwards. The view's flags get
  /// ViewFlag::supports_layout, for nullptr too, and keep it, as in Haiku: its
  /// children no longer follow their resizing modes.
  /// \param layout The new layout, taken over; nullptr removes the layout.
  /// \return The new layout, owned by the view until the next set_layout()
  /// or until the view is destroyed; nullptr if \a layout was nullptr or if
  /// layout_invalidated(), which the call ends with, destroyed the view.
  virtual layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout);
  /// Its layout, or nullptr.
  /// \return The layout, owned by the view and valid until the next
  /// set_layout(), which destroys it; nullptr if it has none.
  [[nodiscard]] layout::Layout* get_layout();
  /// As above, for a view that is only read (ADR-162).
  /// \return The layout, owned by the view and valid until the next
  /// set_layout(), which destroys it; nullptr if it has none.
  [[nodiscard]] const layout::Layout* get_layout() const;

  /// The explicit minimum where set, else the layout's, else
  /// get_preferred_size().
  /// \return The minimum size, in logical pixels.
  virtual gfx::Size min_size();
  /// The explicit maximum where set, else the layout's, else unlimited.
  /// \return The maximum size, in logical pixels; layout::size_unlimited for
  /// no limit.
  virtual gfx::Size max_size();
  /// The explicit preferred size where set, else the layout's, else
  /// get_preferred_size().
  /// \return The preferred size, in logical pixels.
  virtual gfx::Size preferred_size();
  /// The explicit alignment where set, else the layout's, else centered.
  /// \return How layouts align it in a larger cell.
  virtual layout::Alignment layout_alignment();
  /// The size it would like without a layout; its current size by default.
  /// Either may be nullptr.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  virtual void get_preferred_size(float* width, float* height);
  /// resize_to() get_preferred_size(); with a layout, the preferred size
  /// within the minimum and maximum, as Window::resize_to_preferred()
  /// (NewGUI: Haiku took get_preferred_size() also then, the current size).
  virtual void resize_to_preferred();

  /// Overrides the set parts of min_size().
  /// \param size The minimum, in logical pixels; a width or
  /// height of layout::size_unset keeps the computed one.
  void set_explicit_min_size(gfx::Size size);
  /// Overrides the set parts of max_size().
  /// \param size The maximum, in logical pixels; a width or
  /// height of layout::size_unset keeps the computed one.
  void set_explicit_max_size(gfx::Size size);
  /// Overrides the set parts of preferred_size().
  /// \param size The preferred size, in logical pixels; a width or
  /// height of layout::size_unset keeps the computed one.
  void set_explicit_preferred_size(gfx::Size size);
  /// Sets all three.
  /// \param size The minimum, maximum and preferred size, in logical pixels; a
  /// width or height of layout::size_unset keeps the computed ones.
  void set_explicit_size(gfx::Size size);
  /// Overrides the set parts of layout_alignment().
  /// \param alignment The alignment; an unset part keeps the computed value.
  void set_explicit_alignment(layout::Alignment alignment);
  /// The explicit minimum (unset_size by default).
  /// \return The explicit minimum, in logical pixels; layout::size_unset where
  /// not set.
  [[nodiscard]] gfx::Size explicit_min_size() const;
  /// The explicit maximum.
  /// \return The explicit maximum, in logical pixels; layout::size_unset where
  /// not set.
  [[nodiscard]] gfx::Size explicit_max_size() const;
  /// The explicit preferred size.
  /// \return The explicit preferred size, in logical pixels;
  /// layout::size_unset where not set.
  [[nodiscard]] gfx::Size explicit_preferred_size() const;
  /// The explicit alignment.
  /// \return The explicit alignment; unset parts where not set.
  [[nodiscard]] layout::Alignment explicit_alignment() const;

  /// Whether its height depends on its width; its layout's answer, false
  /// without one.
  /// \return true if its layout's height depends on its width, false
  /// otherwise and without a layout.
  virtual bool has_height_for_width();
  /// The heights for \a width, from its layout. Without a layout nothing is
  /// written: the three outputs keep the values the caller gave them, so ask
  /// has_height_for_width() first or initialize them. Each pointer may be
  /// nullptr for a height that is not wanted; an override has to allow that.
  /// \param width The width to ask for, in logical pixels.
  /// \param min Receives the minimum height, in logical pixels; may be
  /// nullptr.
  /// \param max Receives the maximum height, in logical pixels; may be
  /// nullptr.
  /// \param preferred Receives the preferred height, in logical pixels; may be
  /// nullptr.
  virtual void get_height_for_width(float width, float* min, float* max,
                                    float* preferred);

  /// Its sizes changed: the layouts it is in and its own must be computed again
  /// (with its descendants if \a descendants); its window lays out before the
  /// next frame.
  /// \param descendants true to invalidate the layouts of all its descendants
  /// too.
  virtual void invalidate_layout(bool descendants = false);
  /// Undoes one disable_layout_invalidation().
  void enable_layout_invalidation();
  /// Ignores invalidate_layout() until enabled again.
  void disable_layout_invalidation();
  /// Whether invalidation is disabled.
  /// \return true while more disable_layout_invalidation() than
  /// enable_layout_invalidation() calls were made.
  [[nodiscard]] bool is_layout_invalidation_disabled() const;
  /// Whether it is laid out.
  /// \return true if it is laid out, false after invalidate_layout() until the
  /// next layout.
  [[nodiscard]] bool is_layout_valid() const;
  /// Its sizes are known to be valid again.
  void reset_layout_invalidation();
  /// The layout pass running, or nullptr.
  /// \return The context of the running layout pass, not owned; nullptr
  /// outside one.
  [[nodiscard]] layout::LayoutContext* layout_context() const;

  /// Lays out the view and its descendants where needed; with \a force all
  /// views, but a valid layout keeps its placement (as in Haiku). Once more if
  /// a hook changed a size that was read before.
  /// \param force true to lay out all views of the subtree, false only those
  /// that need it.
  void layout(bool force);
  /// Lays it out again, now unless its parent is being laid out.
  void relayout();

  // Hooks

  /// It came into a window; before its children.
  virtual void attached_to_window();
  /// It and its subtree came into a window; after its children.
  virtual void all_attached();
  /// It leaves a window; before its children.
  virtual void detached_from_window();
  /// It and its subtree left the window.
  virtual void all_detached();
  /// With frame_events: the frame moved.
  /// \param new_position The frame's new left top corner, in the parent's
  /// coordinates.
  virtual void frame_moved(gfx::Point new_position);
  /// With frame_events: the frame changed its size.
  /// \param new_width The frame's new width, in logical pixels.
  /// \param new_height The frame's new height, in logical pixels.
  virtual void frame_resized(float new_width, float new_height);
  /// A button went down over it, \a where in its coordinates.
  /// \param where The mouse position, in its coordinates.
  virtual void mouse_down(gfx::Point where);
  /// A button went up.
  /// \param where The mouse position, in its coordinates.
  virtual void mouse_up(gfx::Point where);
  /// The mouse moved; while something is dragged over the view, \a dragged is
  /// the dragged message (drag_message()), or for files and text from another
  /// application a msg_simple_data message without its content, which comes
  /// with the drop; otherwise nullptr.
  /// \param where The mouse position, in its coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param dragged The dragged message, owned by the toolkit and valid during
  /// the call; nullptr if nothing is dragged.
  virtual void mouse_moved(gfx::Point where, MouseTransit transit,
                           const Message* dragged);
  /// A key went down while it had the focus; \a bytes is the text it types,
  /// possibly empty. By default Tab moves the focus (keyboard navigation).
  /// \param bytes The typed text, UTF-8; possibly empty.
  virtual void key_down(std::string_view bytes);
  /// A key went up.
  /// \param bytes The text of the key, UTF-8; possibly empty.
  virtual void key_up(std::string_view bytes);
  /// NewGUI: the Menu key or Shift+F10 asks for a context menu: first the focus
  /// view, then its parents until one returns true. \a where is the middle of
  /// its bounds; a view shows its context menu there or where it fits better (a
  /// text view at its caret) and returns true. Nothing by default (false);
  /// unanswered, the key goes to the focus view as usual.
  /// \param where The middle of its bounds, in its coordinates.
  /// \return true if it showed a context menu, false to pass the request on.
  virtual bool context_menu_requested(gfx::Point where);
  /// Its window became active or inactive.
  /// \param active true if the window became active, false if inactive.
  virtual void window_activated(bool active);
  /// Called at the window's pulse rate (Window::set_pulse_rate()) while the
  /// view has ViewFlag::pulse_needed; nothing by default.
  virtual void pulse();
  /// The mouse wheel (msg_mouse_wheel_changed) scrolls it with its scroll bars;
  /// without any, the message goes on to the next handler, its parent. A
  /// resting mouse (msg_mouse_idle) shows the tooltip of get_tool_tip_at();
  /// without one, the message goes to the parent. Scripting: gets and sets
  /// "Frame" and "Hidden", gets "Name", counts "View".
  /// \param message The message to handle; owned by the looper.
  void message_received(Message* message) override;
  /// Its scripting properties "Frame", "Hidden", "Name" and the count of
  /// "View"; "View" by index, reverse index or name (find_view()) leads to that
  /// view.
  /// \param message The scripting message; its current specifier is popped
  /// when it leads to a child.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier.
  /// \param form The specifier's form (index, reverse index, name ...).
  /// \param property The property the specifier names.
  /// \return This view for its own properties, the child a "View" specifier
  /// names, Handler's answer for others; nullptr after replying an error
  /// (no view of that name: not_found; an index outside: out_of_range).
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-view" and Handler's.
  /// \param data The message to add the suites and property tables to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

 protected:
  /// The font set_font() gave it, nullptr without one (it then has its role's,
  /// font_role()): for the toolkit's controls, which measure as the look then
  /// does.
  /// \return The font, owned by the view; nullptr if set_font() was never
  /// called. Valid as long as the view lives: a later set_font() changes the
  /// object in place.
  [[nodiscard]] const text::Font* own_font() const;
  /// The role of its font while it has none of its own: text::FontRole::plain
  /// by default, text::FontRole::bold for a box's and a separator's label
  /// (Haiku sets be_bold_font).
  /// \param role The font role it uses without a font of its own.
  void set_font_role(text::FontRole role);
  /// The role of set_font_role().
  /// \return The font role; text::FontRole::plain by default.
  [[nodiscard]] text::FontRole font_role() const;
  /// Moves \a bar by \a delta wheel steps: three small steps each, a
  /// large one with Shift. False for no bar or no delta.
  /// \param bar The scroll bar to move; may be nullptr.
  /// \param delta The wheel steps; negative scrolls up or left.
  /// \return false for no bar or a delta of 0, true otherwise.
  [[nodiscard]] bool scroll_with_mouse_wheel_delta(widgets::ScrollBar* bar,
                                                   float delta) const;
  /// Hook: invalidate_layout() was called.
  /// \param descendants Whether the descendants' layouts are invalidated
  /// too.
  virtual void layout_invalidated(bool descendants);
  /// Lays out its children: its layout's do_layout() by default.
  virtual void do_layout();
  /// Hook: it and its descendants were laid out.
  virtual void layout_changed();

 private:
  friend class widgets::GroupBox;
  friend class widgets::ScrollBar;
  friend class Window;
  friend struct details::WindowPictures;
  friend class layout::Layout;
  friend class layout::LayoutItem;
  friend class layout::AbstractLayout;
  friend class layout::LayoutUtils;
  friend class layout::details::ViewLayoutItem;

  View* attach_child(std::unique_ptr<View> child, View* before);
  [[nodiscard]] const View* root() const;
  [[nodiscard]] bool is_surface_root() const;
  void remove_layout_items_from_layout();
  void register_layout_item(layout::LayoutItem* item);
  void deregister_layout_item(layout::LayoutItem* item);
  void layout_tree(bool force, layout::LayoutContext* context);
  void invalidate_parent_layout();
  [[nodiscard]] bool will_layout() const;
  [[nodiscard]] int hide_level() const;
  void drop_layout();
  bool reply_to_property(Message* message);
  [[nodiscard]] std::expected<void, Error> property_result(Message* message,
                                                           std::uint32_t asked,
                                                           Message& reply);
  void scroll_by_wheel(Message* message);

  // Moves the frame by \a dx, \a dy without calling frame_moved(); false if
  // it stays where it is.
  bool shift_frame(float dx, float dy);
  // Changes the size by \a dw, \a dh, down to 0 at most, and lets the
  // children follow or lays them out, without calling frame_resized(); false
  // if the size stays, or if a hook of the children or of the layout
  // destroyed the view.
  bool grow_frame(float dw, float dh);
  // Gives the view \a frame, in its parent's coordinates: position and size
  // first, then frame_moved() and frame_resized() for what changed. For the
  // callers that place a view (its parent's resizing, a layout, scripting):
  // they must not use the view, or a layout item of it, afterwards.
  void move_and_resize_to(gfx::Rect frame);
  void parent_resized(float dw, float dh);
  static gfx::Rect followed(gfx::Rect frame, ResizingMode mode, float dw,
                            float dh);
  void draw_view_bitmap(gfx::Canvas& canvas) const;
  void attach(Window* window);
  void detach();
  // Makes the window forget the view and its subtree, without their detach
  // hooks: for a view that is destroyed in one of its own detach hooks.
  void forget_window();
  void damage(const gfx::Rect& rect);
  gfx::DisplayListRef record_own(const DrawEnvironment& environment);
  gfx::DisplayListRef record_children_over(const DrawEnvironment& environment);
  // The surface \a child lies on, in this view's \a palette: a group's
  // (widgets::GroupBox, widgets::TabView), its panel background; none by
  // default.
  [[nodiscard]] virtual std::optional<gfx::Color> child_surface(
      const View& child, const look::Palette& palette) const;
  // The colors this view is drawn in: the frame's, with the surfaces of the
  // groups around it.
  [[nodiscard]] look::Palette palette() const;

  gfx::Rect frame_;
  gfx::Point scroll_ = {0, 0};
  widgets::ScrollBar* ver_scroller_ = nullptr;
  widgets::ScrollBar* hor_scroller_ = nullptr;
  ResizingMode resizing_mode_;
  EventMaskFlags event_mask_;
  // The font of set_font(); none: the font of font_role_.
  std::optional<text::Font> font_;
  // set_font_role(): the look's font it has while font_ is none.
  text::FontRole font_role_ = text::FontRole::plain;
  ViewFlags flags_;
  std::optional<gfx::Color> view_color_;
  std::optional<look::ColorRole> view_ui_color_;
  float view_ui_tint_ = look::no_tint;
  // One of the two set_view_color() was called (a color or a UI color), also
  // through adopt_view_colors(): has_default_colors() is false then.
  bool colors_set_ = false;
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
  // detach() runs: a detach hook that takes the view out of its parent does
  // not detach it a second time.
  bool detaching_ = false;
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
