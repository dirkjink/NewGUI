/*
 * Copyright 2006-2014, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string>

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/support_defs.hpp>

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

/*! A size that is not set, as Haiku's B_SIZE_UNSET. */
inline constexpr float size_unset = -2;

/*! A size without limit, as Haiku's B_SIZE_UNLIMITED: 2^30 pixels. Sums
    that reach it stay at it. */
inline constexpr float size_unlimited = static_cast<float>(1024 * 1024 * 1024);

/*! A size whose width and height are both unset, as Haiku's BSize(). */
inline constexpr gfx::Size unset_size = {size_unset, size_unset};

// Spacing constants: spacings and insets that depend on the look and the
// font, as Haiku's B_USE_DEFAULT_SPACING ...; LayoutUtils::compose_spacing()
// resolves them. Layouts keep them as given and resolve them whenever they
// compute sizes, so that a new look or font changes the spacing with the
// next layout.
inline constexpr float use_default_spacing =
    -1002; /*!< The look's item spacing. */
inline constexpr float use_item_spacing =
    -1003; /*!< The look's item spacing. */
inline constexpr float use_item_insets =
    use_item_spacing; /*!< The item spacing. */
inline constexpr float use_half_item_spacing =
    -1004; /*!< Half the item spacing. */
inline constexpr float use_half_item_insets = use_half_item_spacing;
/*!< Half the item spacing. */
inline constexpr float use_window_spacing = -1005; /*!< The item spacing. */
inline constexpr float use_window_insets = use_window_spacing;
/*!< The item spacing. */
inline constexpr float use_small_spacing =
    -1006; /*!< 0.7 times the item spacing. */
inline constexpr float use_small_insets = use_small_spacing;
/*!< 0.7 times the item spacing. */
inline constexpr float use_corner_spacing =
    -1007; /*!< 1.272 times the item spacing. */
inline constexpr float use_corner_insets = use_corner_spacing;
/*!< 1.272 times the item spacing. */
inline constexpr float use_big_spacing =
    -1008; /*!< 1.8 times the item spacing. */
inline constexpr float use_big_insets =
    use_big_spacing; /*!< 1.8 times the item spacing. */
inline constexpr float use_border_spacing =
    -1009; /*!< A border: an eleventh of the item
                spacing, at least 1. */
inline constexpr float use_border_insets = use_border_spacing;
/*!< A border. */

class LayoutItem;

/*! Size arithmetic of the layout engine (module G10), as Haiku's
    BLayoutUtils.

    Sizes and distances are **pixel counts**, as the widths of gfx::Rect: a
    minimum width of 80 is 80 pixels. Haiku counts one less (a width of 79
    is 80 pixels, because its rectangles include their right edge) and adds
    or subtracts 1 when it combines sizes; NewGUI's layout engine is ported
    without these corrections, everything else follows Haiku.
*/
class NGUI_EXPORT LayoutUtils {
 public:
  static std::int32_t add_sizes_int32(std::int32_t a, std::int32_t b);
  /*!< \a a + \a b, at most size_unlimited. */
  static std::int32_t add_sizes_int32(std::int32_t a, std::int32_t b,
                                      std::int32_t c);
  /*!< \a a + \a b + \a c, at most size_unlimited. */
  static float add_distances(float a, float b);
  /*!< \a a + \a b, at most size_unlimited. */
  static float add_distances(float a, float b, float c);
  /*!< \a a + \a b + \a c, at most size_unlimited. */
  static std::int32_t subtract_sizes_int32(std::int32_t a, std::int32_t b);
  /*!< \a a - \a b, at least 0. */
  static float subtract_distances(float a, float b);
  /*!< \a a - \a b, at least 0. */
  static void fix_size_constraints(float& min, float& max, float& preferred);
  /*!< Raises \a max to \a min and puts \a preferred
       between them. */
  static void fix_size_constraints(gfx::Size& min, gfx::Size& max,
                                   gfx::Size& preferred);
  /*!< The same for width and height. */

  static bool is_set(float size);
  /*!< Whether \a size is not size_unset (BSize::IsWidthSet()). */
  static gfx::Size compose_size(gfx::Size size, gfx::Size layout_size);
  /*!< \a size, with its unset parts from \a layout_size. */
  static layout::Alignment compose_alignment(
      layout::Alignment alignment, layout::Alignment layout_alignment);
  /*!< \a alignment, with its unset parts from
       \a layout_alignment. */
  static float relative_horizontal(layout::Alignment alignment);
  /*!< Alignment::relative_horizontal(): 0 left, 1 right,
       0.5 center; -1 unset, -2 full width. */
  static float relative_vertical(layout::Alignment alignment);
  /*!< Alignment::relative_vertical(): 0 top, 1 bottom,
       0.5 middle; -1 unset, -2 full height. */

  static gfx::Rect align_in_frame(gfx::Rect frame, gfx::Size max_size,
                                  layout::Alignment alignment);
  /*!< \a frame reduced to \a max_size where it is larger
       and the alignment does not use the full extent,
       placed by \a alignment. */
  static void align_in_frame(View* view, gfx::Rect frame);
  /*!< Moves and resizes \a view into \a frame by its
       maximum size and alignment, height for width
       included. */
  static gfx::Rect align_on_rect(gfx::Rect rect, gfx::Size size,
                                 layout::Alignment alignment);
  /*!< A rectangle of \a size placed on \a rect by
       \a alignment; it may be larger than \a rect. */
  static float compose_spacing(float spacing);
  /*!< \a spacing with the spacing constants resolved by
       the current look (LookRegistry, the BeOS look if
       none is selected) and TextSystem::get_default(), until
       windows have looks of their own (module M17b). */
  static float compose_spacing(float spacing, const look::ControlLook& look,
                               const text::TextSystem& text);
  /*!< \a spacing with the spacing constants resolved by
       \a look for \a text, as Haiku's
       BControlLook::ComposeSpacing(); other values stay. */

  static std::string get_layout_tree_dump(View* view);
  /*!< For debugging: \a view and its descendants, or its
       layout's items, with class, name, frame and minimum,
       maximum and preferred size, one level indented by
       four spaces further (Haiku's format). */
  static std::string get_layout_tree_dump(LayoutItem* item);
  /*!< For debugging: \a item and, for a layout, its
       items, as get_layout_tree_dump() of a view. */

  static gfx::Rect move_into_frame(gfx::Rect rect, gfx::Size frame_size);
  /*!< \a rect moved into the frame (0, 0, \a frame_size)
       as far as it fits, left and top edges first; its
       size stays. */
};

}  // namespace ngui::layout
