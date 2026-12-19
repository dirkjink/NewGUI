/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// GroupBox beyond container_test and group_surface_test: changing the
// border, boxes used as separators, boxes without a border, boxes with a
// layout of their own, resizing to the preferred size.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// The borders and frames of the group frames a look was asked to draw.
struct GroupSeen {
  std::vector<look::BorderFlags> borders;
  std::vector<gfx::Rect> frames;
};
GroupSeen& seen() {
  static GroupSeen value;
  return value;
}

// The stub look recording the group frames into seen.
class GroupRecordingLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "group box recording",
            .display_name = "Group box recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  void draw_group_frame(look::DrawContext& /*unused*/, gfx::Rect& rect,
                        const gfx::Color& /*unused*/,
                        look::BorderFlags borders) const override {
    seen().borders.push_back(borders);
    seen().frames.push_back(rect);
  }
};

void use_recording_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("group box recording",
               [] { return std::make_shared<const GroupRecordingLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("group box recording").has_value());
}

// \a view recorded anew; its dump.
std::string record(View& view) {
  view.invalidate();
  seen() = {};
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  return gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

// A view for a layout with explicit sizes: minimum 50 × 20, preferred
// 80 × 30, maximum 200 × 100.
std::unique_ptr<View> sized_child(std::string_view name = "child") {
  auto child = std::make_unique<View>(name);
  child->set_explicit_min_size({50, 20});
  child->set_explicit_preferred_size({80, 30});
  child->set_explicit_max_size({200, 100});
  return child;
}

TEST(GroupBoxTest, ThinBoxesAreSeparators) {
  // What is tested: Recorded with a look that records group frames: a
  //   fancy box 100 × 2, a fancy box 2 × 100, a fancy box 100 × 50; plain
  //   boxes 100 × 1 and 100 × 50; a box 100 × 50 without a border.
  // Success criteria: Fancy, the look draws a top border for the
  //   horizontal separator, a left border for the vertical one, all
  //   borders for the box. Plain, the separator is one line, the box four.
  //   Without a border nothing is drawn. (Haiku's inclusive rectangles:
  //   a fancy separator is 1 high or wide there, 2 pixels.)
  // Why it matters: Haiku programs use thin BBoxes as separator lines.
  //
  // Given
  Window window({0, 0, 300, 300}, "boxes");
  use_recording_look(window);
  const auto add = [&window](gfx::Rect frame, BorderStyle border) {
    return dynamic_cast<widgets::GroupBox*>(
        window.add_child(std::make_unique<widgets::GroupBox>(
            frame, "", follow_left_top, ViewFlag::will_draw, border)));
  };
  auto* fancy_line = add({0, 0, 100, 2}, BorderStyle::fancy);
  auto* fancy_column = add({0, 0, 2, 100}, BorderStyle::fancy);
  auto* fancy_box = add({0, 0, 100, 50}, BorderStyle::fancy);
  auto* plain_line = add({0, 0, 100, 1}, BorderStyle::plain);
  auto* plain_box = add({0, 0, 100, 50}, BorderStyle::plain);
  auto* bare = add({0, 0, 100, 50}, BorderStyle::none);

  // When
  (void)record(*fancy_line);
  const GroupSeen line = seen();
  (void)record(*fancy_column);
  const GroupSeen column = seen();
  (void)record(*fancy_box);
  const GroupSeen box = seen();
  const std::string plain_line_drawn = record(*plain_line);
  const std::string plain_box_drawn = record(*plain_box);
  const std::string bare_drawn = record(*bare);

  // Then
  ASSERT_EQ(line.borders.size(), 1U);
  EXPECT_EQ(line.borders[0], look::BorderFlags(look::Border::top));
  ASSERT_EQ(column.borders.size(), 1U);
  EXPECT_EQ(column.borders[0], look::BorderFlags(look::Border::left));
  ASSERT_EQ(box.borders.size(), 1U);
  EXPECT_EQ(box.borders[0], look::all_borders);
  EXPECT_NE(plain_line_drawn, plain_box_drawn);
  EXPECT_EQ(bare_drawn.find("Line"), std::string::npos);
  EXPECT_NE(plain_line_drawn.find("Line"), std::string::npos);
}

TEST(GroupBoxTest, ANewBorderChangesTheInsets) {
  // What is tested: A box around a child for a layout (minimum 50 × 20)
  //   made with the child: set to the fancy border it has; to no border;
  //   to plain; its border; its accessible info into nothing; with a label
  //   view set, then nothing.
  // Success criteria: The same border changes nothing. Without a border
  //   the box adds nothing to the child's sizes and the inner frame is the
  //   bounds; plain adds 1 on each side. Setting a label view gives back
  //   nothing, setting no label view gives that one back (API consistency
  //   finding 49; Haiku deleted it) and leaves the box without one.
  // Why it matters: Haiku's BBox::SetBorder() changes the room its child
  //   gets.
  //
  // Given
  widgets::GroupBox box(BorderStyle::fancy, sized_child());
  box.resize_to(100, 60);

  // When
  box.set_border(BorderStyle::fancy);
  const gfx::Size fancy = box.min_size();
  box.set_border(BorderStyle::none);
  const gfx::Size none = box.min_size();
  const gfx::Rect none_inner = box.inner_frame();
  box.set_border(BorderStyle::plain);
  const gfx::Size plain = box.min_size();
  const BorderStyle border = box.border();
  box.get_accessible_info(nullptr);
  const bool nothing_before =
      box.set_label(std::make_unique<View>("label")) == nullptr;
  const std::unique_ptr<View> label = box.set_label(std::unique_ptr<View>());

  // Then
  EXPECT_TRUE(nothing_before);
  ASSERT_NE(label, nullptr);
  EXPECT_EQ(label->name(), "label");
  EXPECT_EQ(label->parent(), nullptr);
  EXPECT_EQ(fancy, (gfx::Size{56, 26}));
  EXPECT_EQ(none, (gfx::Size{50, 20}));
  EXPECT_EQ(none_inner, (gfx::Rect{0, 0, 100, 60}));
  EXPECT_EQ(plain, (gfx::Size{52, 22}));
  EXPECT_EQ(border, BorderStyle::plain);
  EXPECT_EQ(box.label_view(), nullptr);
  EXPECT_EQ(box.count_children(), 1);
}

TEST(GroupBoxTest, ALayoutOfItsOwnDecidesTheSizes) {
  // What is tested: A box in a window with the label view a check box and
  //   a vertical group layout of its own holding two children for a layout
  //   (each minimum 50 × 20, preferred 80 × 30, maximum 200 × 100): its
  //   sizes and alignment; laid out at 200 × 120.
  // Success criteria: The sizes and the alignment are the layout's; the
  //   minimum is at least as wide as the label view needs. Laid out, the
  //   label view sits at (10, 0) at its preferred size and the layout
  //   places both children.
  // Why it matters: Haiku's layout-aware BBox hands its children to a
  //   layout but keeps placing the label itself.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "boxes");
  auto* box = dynamic_cast<widgets::GroupBox*>(
      window.add_child(std::make_unique<widgets::GroupBox>("box")));
  (void)box->set_label(
      std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr));
  box->set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical));
  (void)box->add_child(sized_child("first"));
  (void)box->add_child(sized_child("second"));

  // When
  const gfx::Size min = box->min_size();
  const gfx::Size max = box->max_size();
  const gfx::Size preferred = box->preferred_size();
  const layout::Alignment alignment = box->layout_alignment();
  layout::Layout* layout = box->get_layout();
  const gfx::Size layout_min = layout->min_size();
  const gfx::Size layout_max = layout->max_size();
  const gfx::Size layout_preferred = layout->preferred_size();
  const layout::Alignment layout_alignment = layout->alignment();
  box->resize_to(200, 120);
  box->layout(true);
  View* label = box->label_view();
  const gfx::Size label_size = label->preferred_size();
  const gfx::Rect second = box->find_view("second")->frame();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(min.h, layout_min.h);
  EXPECT_GE(min.w, layout_min.w);
  EXPECT_EQ(max, layout_max);
  EXPECT_EQ(preferred, layout_preferred);
  EXPECT_EQ(alignment.horizontal, layout_alignment.horizontal);
  EXPECT_EQ(alignment.vertical, layout_alignment.vertical);
  EXPECT_EQ(label->frame(),
            (gfx::Rect{10, 0, 10 + label_size.w, label_size.h}));
  EXPECT_GT(second.y0, 20);
  EXPECT_EQ(layout->count_items(), 2);
}

TEST(GroupBoxTest, ResizingToThePreferredSizeOnlyGrows) {
  // What is tested: A box at a frame 10 × 10 labeled "Options",
  //   resize_to_preferred(); its preferred size, also into nothing; a box
  //   300 × 200 resize_to_preferred(); a box in a parent with a view color
  //   of its own.
  // Success criteria: The small box grows to its preferred size (the
  //   label: 14 + 49, as a pixel count + 1, + 3 wide, the label's height + 1 +
  //   3 high); the large box keeps its size. A box in a parent with its own
  //   color takes it.
  // Why it matters: Haiku's BBox::ResizeToPreferred() never shrinks the
  //   box; boxes adopt their parent's colors.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 400}, "boxes");
  auto* small = dynamic_cast<widgets::GroupBox*>(window.add_child(
      std::make_unique<widgets::GroupBox>(gfx::Rect{0, 0, 10, 10}, "small")));
  small->set_label("Options");
  auto* large = dynamic_cast<widgets::GroupBox*>(window.add_child(
      std::make_unique<widgets::GroupBox>(gfx::Rect{0, 0, 300, 200}, "large")));
  large->set_label("Options");
  auto parent = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "parent",
                                       follow_left_top, ViewFlag::will_draw);
  const gfx::Color red{1, 0, 0, 1};
  parent->set_view_color(red);
  View* colored = window.add_child(std::move(parent));

  // When
  small->resize_to_preferred();
  small->get_preferred_size(nullptr, nullptr);
  float width = 0;
  float height = 0;
  small->get_preferred_size(&width, &height);
  large->resize_to_preferred();
  auto* inner = dynamic_cast<widgets::GroupBox*>(colored->add_child(
      std::make_unique<widgets::GroupBox>(gfx::Rect{0, 0, 50, 50}, "inner")));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(width, 14 + (7 * 7) + 1 + 3);
  EXPECT_EQ(height, 9 + 3 + 1 + 3);
  EXPECT_EQ(small->bounds().width(), width);
  EXPECT_EQ(small->bounds().height(), height);
  EXPECT_EQ(large->bounds(), (gfx::Rect{0, 0, 300, 200}));
  EXPECT_EQ(inner->view_color(), red);
}

TEST(GroupBoxTest, ALabelMayBeSetFromItselfOrFromTheLabelViewsText) {
  // What is tested: A box labeled "Options": set_label() with its own
  //   label() and then with the part "tion" of it. A second box whose label
  //   view is a Label with the text "Network settings": set_label() with
  //   that view's text.
  // Success criteria: The first box is labeled "Options", then "tion"; the
  //   second is labeled "Network settings" and has no label view any more.
  // Why it matters: set_label() cleared the old label before it read its
  //   argument: a view of the box's own label then named a cleared string
  //   (the label lost its first byte), one of the label view's text a
  //   destroyed view.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::GroupBox box(gfx::Rect{0, 0, 200, 100}, "box");
  box.set_label("Options");
  widgets::GroupBox with_view(gfx::Rect{0, 0, 200, 100}, "with view");
  auto label = std::make_unique<widgets::Label>("label", "Network settings");
  const std::string_view label_text = label->text();
  (void)with_view.set_label(std::move(label));

  // When
  box.set_label(box.label());
  const std::string from_itself = box.label();
  box.set_label(std::string_view(box.label()).substr(2, 4));
  const std::string from_a_part = box.label();
  with_view.set_label(label_text);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(from_itself, "Options");
  EXPECT_EQ(from_a_part, "tion");
  EXPECT_EQ(with_view.label(), "Network settings");
  EXPECT_EQ(with_view.label_view(), nullptr);
}

TEST(GroupBoxTest, ALabelViewTakenOutAsAChildIsNoLongerTheLabel) {
  // What is tested: A box for a layout around a child, in a window, with a
  //   label view that is taken out with remove_self() and destroyed; the
  //   box then asked for its sizes, laid out and drawn; a second child
  //   added; then a label string set.
  // Success criteria: The box has no label view any more and sizes itself
  //   as a box without a label; the child added later is no label view
  //   either. The label string is taken.
  // Why it matters: remove_child() and remove_self() are open to every
  //   program and tell nobody. The box kept the pointer to the label view
  //   that had left and asked it for its size in the next layout (a
  //   use-after-free).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "boxes");
  auto* box = dynamic_cast<widgets::GroupBox*>(
      window.add_child(std::make_unique<widgets::GroupBox>(
          "box", ViewFlag::will_draw, BorderStyle::fancy, sized_child())));
  (void)box->set_label(
      std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr));
  box->resize_to(200, 120);
  box->layout(true);
  widgets::GroupBox plain_box(BorderStyle::fancy, sized_child());

  // When
  std::unique_ptr<View> taken = box->label_view()->remove_self();
  taken.reset();
  const View* label_view = box->label_view();
  const gfx::Size min = box->min_size();
  const float offset = box->top_border_offset();
  box->layout(true);
  (void)record(*box);
  View* later = box->add_child(
      std::make_unique<widgets::CheckBox>("later", "Later", nullptr));
  box->layout(true);
  const View* label_view_after_add = box->label_view();
  box->set_label("Options");
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(label_view, nullptr);
  EXPECT_EQ(min, plain_box.min_size());
  EXPECT_EQ(offset, 0);
  EXPECT_NE(later, nullptr);
  EXPECT_EQ(label_view_after_add, nullptr);
  EXPECT_EQ(box->label(), "Options");
}

}  // namespace
