/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The small value types of the core API and their accessors: what they
// compare, what they keep and what they answer when empty.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/mime_type.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <vector>

#include <gtest/gtest.h>

namespace {

using namespace ngui;

TEST(ValueTypesTest, AlignmentsAndModesCompareByEveryMember) {
  // What is tested: WindowAlignmentInfo compared with copies that differ
  // in one member at a time; ResizingMode, layout::Alignment and FieldInfo
  // compared with copies that differ in one part at a time.
  // Success criteria: Each value equals its copy and differs from every
  // copy with one member changed.
  // Why it matters: A window keeps its alignment only when it changed,
  // and layouts and messages compare these values; a member left out of
  // the comparison would hide a change.
  //
  // Given
  const WindowAlignmentInfo info{.mode = WindowAlignment::pixel,
                                 .h = 1,
                                 .h_offset = 2,
                                 .width = 3,
                                 .width_offset = 4,
                                 .v = 5,
                                 .v_offset = 6,
                                 .height = 7,
                                 .height_offset = 8};
  std::vector<WindowAlignmentInfo> changed(9, info);
  changed[0].mode = WindowAlignment::byte;
  changed[1].h = 9;
  changed[2].h_offset = 9;
  changed[3].width = 9;
  changed[4].width_offset = 9;
  changed[5].v = 9;
  changed[6].v_offset = 9;
  changed[7].height = 9;
  changed[8].height_offset = 9;
  const ResizingMode mode{.horizontal = HorizontalFollow::left,
                          .vertical = VerticalFollow::top};
  const layout::Alignment alignment{
      .horizontal = layout::HorizontalAlignment::left,
      .vertical = layout::VerticalAlignment::top};
  const FieldInfo field{.name = "a", .type = TypeCode::int32, .count = 1};

  // When
  std::vector<bool> equal;
  equal.reserve(changed.size());
  for (const WindowAlignmentInfo& each : changed) {
    equal.push_back(each == info);
  }

  // Then
  EXPECT_TRUE(info == WindowAlignmentInfo(info));
  EXPECT_EQ(equal, std::vector<bool>(9, false));
  EXPECT_TRUE(mode == ResizingMode(mode));
  EXPECT_FALSE(mode == (ResizingMode{.horizontal = HorizontalFollow::right,
                                     .vertical = VerticalFollow::top}));
  EXPECT_FALSE(mode == (ResizingMode{.horizontal = HorizontalFollow::left,
                                     .vertical = VerticalFollow::bottom}));
  EXPECT_TRUE(alignment == layout::Alignment(alignment));
  EXPECT_FALSE(
      alignment ==
      (layout::Alignment{.horizontal = layout::HorizontalAlignment::right,
                         .vertical = layout::VerticalAlignment::top}));
  EXPECT_FALSE(
      alignment ==
      (layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                         .vertical = layout::VerticalAlignment::bottom}));
  EXPECT_TRUE(field == FieldInfo(field));
  EXPECT_FALSE(field ==
               (FieldInfo{.name = "b", .type = TypeCode::int32, .count = 1}));
  EXPECT_FALSE(field ==
               (FieldInfo{.name = "a", .type = TypeCode::int64, .count = 1}));
  EXPECT_FALSE(field ==
               (FieldInfo{.name = "a", .type = TypeCode::int32, .count = 2}));
}

TEST(ValueTypesTest, FiltersTablesAndTypesTellWhatTheyWereGiven) {
  // What is tested: message_delivery() and message_source() of a filter
  // made for dropped messages from another process and of one made with
  // a command only; properties() of a PropertyInfo; scripting_result() of
  // a reply with an "error" beyond the error codes, of a
  // msg_message_not_understood without one and of an empty msg_reply;
  // MimeType::unset() after a valid type.
  // Success criteria: The filters give back their delivery and source,
  // "any" for the one with a command only; properties() is the table
  // given; an unknown error number and an empty reply are success, a
  // reply that was not understood is bad_script_syntax; after unset() the
  // type is empty and init_check() fails.
  // Why it matters: Ported code reads these back (Haiku's
  // MessageDelivery(), MessageSource(), Properties(), Unset()); a reply
  // with an error number of a newer peer must not be taken for another
  // error.
  //
  // Given
  const MessageFilter dropped(MessageDelivery::dropped, MessageSource::remote,
                              four_char_code("DROP"));
  const MessageFilter any(four_char_code("ANY "));
  const std::vector<PropertyInfoEntry> table = {
      {.name = "Value",
       .commands = {msg_get_property},
       .specifiers = {direct_specifier},
       .usage = "A value.",
       .extra_data = 0,
       .types = {TypeCode::int32}},
  };
  const PropertyInfo info(table);
  Message beyond(msg_reply);
  (void)beyond.add_int32("error", 1000);
  const Message not_understood(msg_message_not_understood);
  MimeType type("text/plain");

  // When
  type.unset();

  // Then
  EXPECT_EQ(dropped.message_delivery(), MessageDelivery::dropped);
  EXPECT_EQ(dropped.message_source(), MessageSource::remote);
  EXPECT_EQ(any.message_delivery(), MessageDelivery::any);
  EXPECT_EQ(any.message_source(), MessageSource::any);
  ASSERT_EQ(info.properties().size(), 1U);
  EXPECT_EQ(info.properties().front().name, "Value");
  EXPECT_TRUE(scripting_result(beyond).has_value());
  EXPECT_EQ(scripting_result(not_understood).error().code,
            ErrorCode::bad_script_syntax);
  EXPECT_TRUE(scripting_result(Message(msg_reply)).has_value());
  EXPECT_TRUE(type.type().empty());
  EXPECT_FALSE(type.init_check().has_value());
}

TEST(ValueTypesTest, AModalWindowIsADialogToAssistiveTechnology) {
  // What is tested: get_accessible_info() of a window with the modal_app
  // feel, of one with the normal feel, and with nullptr.
  // Success criteria: The modal window is a dialog with the modal state;
  // the normal one a window without it; both named by their titles;
  // nullptr is ignored.
  // Why it matters: A screen reader tells the user that a dialog waits
  // for an answer and keeps them in it.
  //
  // Given
  Window modal({0, 0, 100, 100}, "Question", WindowLook::modal, WindowFlags());
  modal.set_feel(WindowFeel::modal_app);
  const Window normal({0, 0, 100, 100}, "Document");
  accessibility::AccessibleInfo modal_info;
  accessibility::AccessibleInfo normal_info;

  // When
  modal.get_accessible_info(&modal_info);
  normal.get_accessible_info(&normal_info);
  normal.get_accessible_info(nullptr);

  // Then
  EXPECT_EQ(modal_info.role, accessibility::AccessibleRole::dialog);
  EXPECT_TRUE(modal_info.states.has(accessibility::AccessibleState::modal));
  EXPECT_EQ(modal_info.name, "Question");
  EXPECT_EQ(normal_info.role, accessibility::AccessibleRole::window);
  EXPECT_FALSE(normal_info.states.has(accessibility::AccessibleState::modal));
  EXPECT_EQ(normal_info.name, "Document");
}

}  // namespace
