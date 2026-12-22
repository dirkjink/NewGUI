/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The lists of the test kit that every look's tests draw from
// (test::every_look_call() and its siblings).

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/test/look_calls.hpp>

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

namespace {

using namespace ngui;

TEST(LookCallsTest, EveryAddedMethodDrawsOnEveryLook) {
  // What is tested: test::every_added_look_call() of the BeOS, Haiku and flat
  //   look, every call in every state of test::look_states(), recorded on a
  //   canvas of 100 x 40; the names of both lists.
  // Success criteria: Every call returns and the canvas finishes; the 22
  //   added calls and the 28 of test::every_look_call() have names of their
  //   own.
  // Why it matters: Looks outside NewGUI (the macOS look) check, fuzz and
  //   compare every drawing method through these lists; the methods NewGUI
  //   added to Haiku's interface were missing from them, so a look's tests
  //   did not reach them, and a new interface version must add its methods
  //   here (the static_assert in the header).
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  for (const auto& look : {look::create_be_look(), look::create_haiku_look(),
                           look::create_flat_look()}) {
    std::set<std::string> names;
    for (const test::LookCall& call : test::every_look_call(*look)) {
      EXPECT_TRUE(names.insert(call.name).second) << call.name;
    }
    const std::vector<test::LookCall> added =
        test::every_added_look_call(*look);
    EXPECT_EQ(added.size(), 22U);
    for (const test::LookCall& call : added) {
      EXPECT_TRUE(names.insert(call.name).second) << call.name;
      for (const look::ControlStateFlags state : test::look_states()) {
        gfx::Canvas canvas({0, 0, 100, 40});
        look::DrawContext context{.canvas = canvas,
                                  .caps = caps,
                                  .palette = look::Palette::light(),
                                  .text = text,
                                  .scale = 1};
        gfx::Rect rect{0, 0, 100, 40};
        call.draw(context, rect, state);
        EXPECT_NE(canvas.finish(), nullptr)
            << look->info().id << " " << call.name;
      }
    }
    EXPECT_EQ(names.size(), 50U) << look->info().id;
  }
}

}  // namespace
