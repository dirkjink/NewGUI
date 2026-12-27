// SPDX-FileCopyrightText: 2001-2022 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief GroupBox: a frame around a group of views.

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/view.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {

/// A frame around a group of views (Haiku's BBox), with a label string or a
/// label view (for instance a check box) in its top border. With one child and
/// no layout of its own, it sizes itself to the child plus its border and label
/// and places the child inside; a box one pixel high or wide is a separator
/// line.
///
/// Differences to Haiku: children and the label view are owned
/// (std::unique_ptr); the label view is never an item of the box's layout
/// (Haiku removed it from the layout during every layout pass and put it back
/// at the end, so it still counted for the layout's size). Sizes are pixel
/// counts, one more than Haiku's.
class LIBNGUI_EXPORT GroupBox : public View {
 public:
  /// A box at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param resizing_mode How it follows its parent's size.
  /// \param flags What it asks of its window; will_draw and frame_events are
  /// always added.
  /// \param border The border style.
  explicit GroupBox(gfx::Rect frame, std::string_view name = {},
                    ResizingMode resizing_mode = follow_left_top,
                    ViewFlags flags = ViewFlag::will_draw |
                                      ViewFlag::frame_events |
                                      ViewFlag::navigable_jump,
                    BorderStyle border = BorderStyle::fancy);
  /// A box for a layout around \a child.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param flags What it asks of its window; will_draw and frame_events are
  /// always added.
  /// \param border The border style.
  /// \param child The view inside the box, taken over; nullptr for none.
  explicit GroupBox(std::string_view name,
                    ViewFlags flags = ViewFlag::will_draw |
                                      ViewFlag::frame_events |
                                      ViewFlag::navigable_jump,
                    BorderStyle border = BorderStyle::fancy,
                    std::unique_ptr<View> child = nullptr);
  /// An unnamed box for a layout around \a child.
  /// \param border The border style.
  /// \param child The view inside the box, taken over; nullptr for none.
  explicit GroupBox(BorderStyle border, std::unique_ptr<View> child = nullptr);
  /// Destroys the box, its label view and children.
  ~GroupBox() override;
  GroupBox(const GroupBox&) = delete;
  GroupBox& operator=(const GroupBox&) = delete;
  GroupBox(GroupBox&&) = delete;
  GroupBox& operator=(GroupBox&&) = delete;

  /// Plain, fancy or no border.
  /// \param border BorderStyle::plain, BorderStyle::fancy or BorderStyle::none.
  virtual void set_border(BorderStyle border);
  /// The border style.
  /// \return BorderStyle::plain, BorderStyle::fancy or BorderStyle::none.
  [[nodiscard]] BorderStyle border() const;

  /// How far the top border is below the top: half the height of the label; on
  /// a surface (18.11) the whole height, the label above it, or 0 if the look
  /// puts the label inside.
  /// \return The offset in logical pixels; 0 without a label.
  [[nodiscard]] float top_border_offset();
  /// The bounds without the border and the label.
  /// \return The inner frame, in the box's own coordinates.
  [[nodiscard]] gfx::Rect inner_frame();

  /// A label string (bold, or as the look wants); empty for none. Removes a
  /// label view and destroys it; set_label(nullptr) gives it back first.
  /// \param string The label, UTF-8; empty for none. It is copied before the
  /// old label goes, so it may be a part of label() or belong to the label
  /// view.
  void set_label(std::string_view string);
  /// A label view in the top border, or where the look puts labels (18.11), at
  /// its preferred size; nullptr for none.
  /// Removes a label string.
  /// \param view_label The label view, taken over; nullptr removes the label.
  /// \return The previous label view, now the caller's (NewGUI: Haiku deleted
  /// it); nullptr if there was none.
  [[nodiscard]] std::unique_ptr<View> set_label(
      std::unique_ptr<View> view_label);
  /// The label string, empty if there is none.
  /// \return The label string, UTF-8; empty if there is none or a label view.
  [[nodiscard]] const std::string& label() const;
  /// The label view, or nullptr. It is a child and may also leave as one,
  /// with remove_child() or remove_self(): the box then has no label.
  /// \return The label view, owned by the box, valid until set_label()
  /// replaces it or it is taken out as a child; nullptr if there is none.
  [[nodiscard]] View* label_view();
  /// As above, for a box that is only read (ADR-162).
  /// \return The label view, owned by the box, valid until set_label()
  /// replaces it or it is taken out as a child; nullptr if there is none.
  [[nodiscard]] const View* label_view() const;

  /// The border, interrupted by the label.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Takes its parent's view color.
  void attached_to_window() override;
  /// msg_look_changed: the look may put the label elsewhere (18.11).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Draws the border anew.
  /// \param width The new width, in logical pixels.
  /// \param height The new height, in logical pixels.
  void frame_resized(float width, float height) override;

  /// Grows to its preferred size, never shrinks.
  void resize_to_preferred() override;
  /// The preferred size.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;

  /// Its layout's, or the child's plus border and label; at least as wide as
  /// the label.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// Its layout's, or the child's plus border and label.
  /// \return The maximum size, in logical pixels.
  gfx::Size max_size() override;
  /// Its layout's, or the child's plus border and label.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Centered, or full width and height if the child wants them.
  /// \return The alignment within the space a layout gives it.
  layout::Alignment layout_alignment() override;

  /// Sets a layout for its children; the label view stays out of it.
  /// \param layout The new layout, taken over; nullptr removes the layout.
  /// \return The new layout, owned by the box; nullptr if \a layout was
  /// nullptr.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout) override;
  /// As View's; a label view that left through remove_child() or
  /// remove_self() is noticed here and is the label no longer.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void invalidate_layout(bool descendants = false) override;

  // Accessibility

  /// Role group, its label as name.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  /// Drops the cached sizes.
  /// \param descendants Whether the descendants' layouts are invalidated too.
  void layout_invalidated(bool descendants) override;
  /// Places the label view and lays out the child or the layout.
  void do_layout() override;

 private:
  struct LayoutData {
    gfx::Rect label_box{};  // label string or label view; for a
                            // string without its descent
    float inset_left = 0;   // insets of border and label
    float inset_top = 0;
    float inset_right = 0;
    float inset_bottom = 0;
    float label_height = 0;     // pixel count, 0 without label
    bool surface = false;       // the look fills the box (18.11)
    bool label_inside = false;  // the label lies in the frame (18.11)
    gfx::Size min{};
    gfx::Size max{};
    gfx::Size preferred{};
    layout::Alignment alignment;
    bool valid = false;
  };

  void init_object();
  void draw_plain(look::DrawContext& context, gfx::Rect label_box);
  void draw_fancy(look::DrawContext& context, gfx::Rect label_box);
  [[nodiscard]] std::unique_ptr<View> clear_label();

  [[nodiscard]] View* content_child();
  // Puts the label inside the frame if the look wants it there
  // (group_label_insets()); the room it keeps to the right edge.
  float put_label_inside(float label_height);
  void validate_layout_data();
  void place_label_view();
  [[nodiscard]] std::optional<gfx::Color> child_surface(
      const View& child, const look::Palette& palette) const override;

  std::string label_;
  View* label_view_ = nullptr;
  BorderStyle style_;
  LayoutData layout_data_;
};

}  // namespace ngui::widgets
