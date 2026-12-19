/*
 * Copyright 2006-2014, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Layout constants (unset and unlimited sizes, spacing, insets) and
/// LayoutUtils, which adds, composes and aligns sizes.

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>

#include <cstdint>
#include <string>

namespace ngui {
class View;
namespace look {
class ControlLook;
}
}  // namespace ngui

namespace ngui::text {
class TextSystem;
}  // namespace ngui::text

namespace ngui::layout {

/// A size that is not set, as Haiku's B_SIZE_UNSET.
inline constexpr float size_unset = -2;

/// A size without limit, as Haiku's B_SIZE_UNLIMITED: 2^30 pixels. Sums that
/// reach it stay at it.
inline constexpr float size_unlimited = static_cast<float>(1024 * 1024 * 1024);

/// A size whose width and height are both unset, as Haiku's BSize().
inline constexpr gfx::Size unset_size = {size_unset, size_unset};

// Spacing constants: spacings and insets that depend on the look and the
// font, as Haiku's B_USE_DEFAULT_SPACING ...; LayoutUtils::compose_spacing()
// resolves them. Layouts keep them as given and resolve them whenever they
// compute sizes, so that a new look or font changes the spacing with the
// next layout.
inline constexpr float use_default_spacing =
    -1002;                                        ///< The look's item spacing.
inline constexpr float use_item_spacing = -1003;  ///< The look's item spacing.
inline constexpr float use_item_insets =
    use_item_spacing;  ///< The item spacing.
inline constexpr float use_half_item_spacing =
    -1004;  ///< Half the item spacing.
/// Half the item spacing.
inline constexpr float use_half_item_insets = use_half_item_spacing;
inline constexpr float use_window_spacing = -1005;  ///< The item spacing.
/// The item spacing.
inline constexpr float use_window_insets = use_window_spacing;
inline constexpr float use_small_spacing =
    -1006;  ///< 0.7 times the item spacing.
/// 0.7 times the item spacing.
inline constexpr float use_small_insets = use_small_spacing;
inline constexpr float use_corner_spacing =
    -1007;  ///< 1.272 times the item spacing.
/// 1.272 times the item spacing.
inline constexpr float use_corner_insets = use_corner_spacing;
inline constexpr float use_big_spacing =
    -1008;  ///< 1.8 times the item spacing.
inline constexpr float use_big_insets =
    use_big_spacing;  ///< 1.8 times the item spacing.
/// A border: an eleventh of the item spacing, at least 1.
inline constexpr float use_border_spacing = -1009;
/// A border.
inline constexpr float use_border_insets = use_border_spacing;

class LayoutItem;

/// Size arithmetic of the layout engine (module G10), as Haiku's BLayoutUtils.
///
/// Sizes and distances are **pixel counts**, as the widths of gfx::Rect: a
/// minimum width of 80 is 80 pixels. Haiku counts one less (a width of 79 is 80
/// pixels, because its rectangles include their right edge) and adds or
/// subtracts 1 when it combines sizes; NewGUI's layout engine is ported without
/// these corrections, everything else follows Haiku.
class LIBNGUI_EXPORT LayoutUtils {
 public:
  /// \a a + \a b, at most size_unlimited.
  /// \param a The first size, in pixels.
  /// \param b The second size, in pixels.
  /// \return The sum; size_unlimited if it reaches size_unlimited.
  [[nodiscard]] static std::int32_t add_sizes_int32(std::int32_t a,
                                                    std::int32_t b);
  /// \a a + \a b + \a c, at most size_unlimited.
  /// \param a The first size, in pixels.
  /// \param b The second size, in pixels.
  /// \param c The third size, in pixels.
  /// \return The sum; size_unlimited if it reaches size_unlimited.
  [[nodiscard]] static std::int32_t add_sizes_int32(std::int32_t a,
                                                    std::int32_t b,
                                                    std::int32_t c);
  /// \a a + \a b, at most size_unlimited.
  /// \param a The first distance, in logical pixels.
  /// \param b The second distance, in logical pixels.
  /// \return The sum; size_unlimited if it reaches size_unlimited.
  [[nodiscard]] static float add_distances(float a, float b);
  /// \a a + \a b + \a c, at most size_unlimited.
  /// \param a The first distance, in logical pixels.
  /// \param b The second distance, in logical pixels.
  /// \param c The third distance, in logical pixels.
  /// \return The sum; size_unlimited if it reaches size_unlimited.
  [[nodiscard]] static float add_distances(float a, float b, float c);
  /// \a a - \a b, at least 0.
  /// \param a The size to subtract from, in pixels.
  /// \param b The size to subtract, in pixels.
  /// \return The difference; 0 if \a b is larger than \a a.
  [[nodiscard]] static std::int32_t subtract_sizes_int32(std::int32_t a,
                                                         std::int32_t b);
  /// \a a - \a b, at least 0.
  /// \param a The distance to subtract from, in logical pixels.
  /// \param b The distance to subtract, in logical pixels.
  /// \return The difference; 0 if \a b is larger than \a a.
  [[nodiscard]] static float subtract_distances(float a, float b);
  /// Raises \a max to \a min and puts \a preferred between them.
  /// \param min The minimum; stays as it is.
  /// \param max The maximum; raised to \a min if it is smaller.
  /// \param preferred The preferred size; clamped to \a min and \a max.
  static void fix_size_constraints(float& min, float& max, float& preferred);
  /// The same for width and height.
  /// \param min The minimum size; stays as it is.
  /// \param max The maximum size; each extent raised to that of \a min if it is
  /// smaller.
  /// \param preferred The preferred size; each extent clamped to those of
  /// \a min and \a max.
  static void fix_size_constraints(gfx::Size& min, gfx::Size& max,
                                   gfx::Size& preferred);

  /// Whether \a size is not size_unset (BSize::IsWidthSet()).
  /// \param size The extent to test.
  /// \return false if \a size is size_unset, true otherwise.
  [[nodiscard]] static bool is_set(float size);
  /// \a size, with its unset parts from \a layout_size.
  /// \param size The explicit size; its width or height may be size_unset.
  /// \param layout_size The size to take the unset extents from, e.g. the
  /// layout's.
  /// \return \a size with each size_unset extent replaced by that of
  /// \a layout_size.
  [[nodiscard]] static gfx::Size compose_size(gfx::Size size,
                                              gfx::Size layout_size);
  /// \a alignment, with its unset parts from \a layout_alignment.
  /// \param alignment The explicit alignment; either direction may be unset.
  /// \param layout_alignment The alignment to take the unset directions from.
  /// \return \a alignment with each unset direction replaced by that of
  /// \a layout_alignment.
  [[nodiscard]] static layout::Alignment compose_alignment(
      layout::Alignment alignment, layout::Alignment layout_alignment);
  /// Alignment::relative_horizontal(): 0 left, 1 right, 0.5 center; -1 unset,
  /// -2 full width.
  /// \param alignment The alignment whose horizontal part is used.
  /// \return 0 for left, 1 for right, 0.5 for center, -1 for unset, -2 for
  /// use_full_width.
  [[nodiscard]] static float relative_horizontal(layout::Alignment alignment);
  /// Alignment::relative_vertical(): 0 top, 1 bottom, 0.5 middle; -1 unset, -2
  /// full height.
  /// \param alignment The alignment whose vertical part is used.
  /// \return 0 for top, 1 for bottom, 0.5 for middle, -1 for unset, -2 for
  /// use_full_height.
  [[nodiscard]] static float relative_vertical(layout::Alignment alignment);

  /// \a frame reduced to \a max_size where it is larger and the alignment does
  /// not use the full extent, placed by \a alignment.
  /// \param frame The space available.
  /// \param max_size The largest size the result may have.
  /// \param alignment Where in \a frame a smaller result goes; use_full_width
  /// or use_full_height keeps the whole extent of \a frame on that axis.
  /// \return The rectangle within \a frame, its offsets rounded toward zero.
  [[nodiscard]] static gfx::Rect align_in_frame(gfx::Rect frame,
                                                gfx::Size max_size,
                                                layout::Alignment alignment);
  /// Moves and resizes \a view into \a frame by its maximum size and alignment,
  /// height for width included.
  /// \param view The view to place; must not be nullptr.
  /// \param frame The space available, in the view's parent's coordinates.
  static void align_in_frame(View* view, gfx::Rect frame);
  /// A rectangle of \a size placed on \a rect by \a alignment; it may be larger
  /// than \a rect.
  /// \param rect The rectangle to place on.
  /// \param size The size of the result.
  /// \param alignment Where on \a rect the result goes.
  /// \return A rectangle of \a size, offset from \a rect by the alignment, the
  /// offsets rounded toward zero.
  [[nodiscard]] static gfx::Rect align_on_rect(gfx::Rect rect, gfx::Size size,
                                               layout::Alignment alignment);
  /// \a spacing with the spacing constants resolved by the current look
  /// (LookRegistry, the BeOS look if none is selected) and
  /// TextSystem::get_default(), until windows have looks of their own (module
  /// M17b).
  /// \param spacing A spacing in logical pixels or one of the spacing constants
  /// (use_default_spacing ...).
  /// \return The spacing in logical pixels; \a spacing itself if it is no
  /// spacing constant.
  [[nodiscard]] static float compose_spacing(float spacing);
  /// \a spacing with the spacing constants resolved by \a look for \a text, as
  /// Haiku's BControlLook::ComposeSpacing(); other values stay.
  /// \param spacing A spacing in logical pixels or one of the spacing constants
  /// (use_default_spacing ...).
  /// \param look The look whose default item spacing the constants are based
  /// on.
  /// \param text The text system whose font the look measures with.
  /// \return The spacing in logical pixels; \a spacing itself if it is no
  /// spacing constant.
  [[nodiscard]] static float compose_spacing(float spacing,
                                             const look::ControlLook& look,
                                             const text::TextSystem& text);

  /// For debugging: \a view and its descendants, or its layout's items, with
  /// class, name, frame and minimum, maximum and preferred size, one level
  /// indented by four spaces further (Haiku's format).
  /// \param view The root of the dump; nullptr gives the line "<null view>".
  /// \return The dump, one line per entry, each ending in a newline.
  [[nodiscard]] static std::string get_layout_tree_dump(View* view);
  /// For debugging: \a item and, for a layout, its items, as
  /// get_layout_tree_dump() of a view.
  /// \param item The root of the dump; nullptr gives the line "<null item>".
  /// \return The dump, one line per entry, each ending in a newline.
  [[nodiscard]] static std::string get_layout_tree_dump(LayoutItem* item);

  /// \a rect moved into the frame (0, 0, \a frame_size) as far as it fits, left
  /// and top edges first; its size stays.
  /// \param rect The rectangle to move.
  /// \param frame_size The size of the frame, whose top left corner is at 0, 0.
  /// \return \a rect moved left and up so that its right and bottom edges are
  /// inside the frame, then right and down so that its left and top edges are
  /// at least at 0.
  [[nodiscard]] static gfx::Rect move_into_frame(gfx::Rect rect,
                                                 gfx::Size frame_size);
};

}  // namespace ngui::layout
