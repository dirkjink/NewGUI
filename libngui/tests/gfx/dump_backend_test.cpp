/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/paint.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/canvas.hpp>

#include "support/scoped_environment.hpp"

namespace {

using namespace ngui::gfx;

TEST(DumpBackendTest, FramesBecomeText) {
  // What is tested: A frame on an offscreen DumpSurface with two rendered
  // lists, then a second frame after resize_surface().
  // Success criteria: The surface's text is the last finished frame: a
  // frame line with size, scale and clear color, then each list with its
  // offset; the second frame shows the new size.
  // Why it matters: The dump backend is how tests look at a whole frame
  // without a GPU (specification 15); it runs through the same Backend
  // interface as Skia will.
  //
  // Given
  DumpBackend backend;
  const extension::SurfaceRef surface =
      backend.create_offscreen_surface({200, 100}, 2);
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  const DisplayListRef list = canvas.finish();

  // When
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.render(*list, {0, 0});
  backend.render(*list, {12.5F, 0});
  backend.end_frame(*surface);
  const std::string first = dynamic_cast<DumpSurface&>(*surface).text();
  backend.resize_surface(*surface, {300, 100}, 1.5F);
  backend.begin_frame(*surface, {0, 0, 0, 1});
  backend.end_frame(*surface);

  // Then
  EXPECT_EQ(first,
            "frame device=[200 100] scale=2 clear=(1 1 1 1)\n"
            "render offset=(0 0)\n"
            "DisplayList bounds=[0 0 10 10] ops=1\n"
            "clip [0 0 10 10]\n"
            "FillRect rect=[0 0 10 10] color=(0 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n"
            "render offset=(12.5 0)\n"
            "DisplayList bounds=[0 0 10 10] ops=1\n"
            "clip [0 0 10 10]\n"
            "FillRect rect=[0 0 10 10] color=(0 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n");
  EXPECT_EQ(dynamic_cast<DumpSurface&>(*surface).text(),
            "frame device=[300 100] scale=1.5 clear=(0 0 0 1)\n");
  EXPECT_EQ(surface->logical_size(), (Size{200, 66.6666641F}));
  EXPECT_FALSE(surface->pixels().has_value());
}

TEST(DumpBackendTest, CoreProfileOnly) {
  // What is tested: capabilities(), window surfaces, invalid offscreen
  // sizes, image creation and add_font() of the dump backend.
  // Success criteria: Only the core profile; no window surfaces; empty or
  // non-finite sizes and non-positive scales give no surface; images get
  // distinct non-zero handles; add_font() is Backend's default, false: the
  // dump writes glyph runs as numbers and reads no font files.
  // Why it matters: The dump backend is the fallback that runs everywhere
  // (specification 15); it must report honestly what it does not do.
  //
  // Given
  DumpBackend backend;
  const std::array<std::uint8_t, 4> pixel = {1, 2, 3, 4};

  // When / Then
  EXPECT_EQ(backend.capabilities(), extension::Caps{});
  EXPECT_EQ(backend.create_offscreen_surface({0, 10}, 1), nullptr);
  EXPECT_EQ(backend.create_offscreen_surface({10, 10}, 0), nullptr);
  const ImageHandle a = backend.create_image(
      {.width = 1, .height = 1, .stride = 4, .bytes = pixel});
  const ImageHandle b = backend.create_image(
      {.width = 1, .height = 1, .stride = 4, .bytes = pixel});
  EXPECT_NE(a, 0U);
  EXPECT_NE(a, b);
  EXPECT_EQ(backend.create_image({0, 1, 4, pixel}), 0U);
  EXPECT_FALSE(backend.add_font(1, std::as_bytes(std::span(pixel))));
}

TEST(BackendRegistryTest, SelectsByNameAndPriority) {
  // What is tested: The default registry, registering backends with
  // priorities, create() by name and create_preferred() with a known, an
  // unknown and an empty preference.
  // Success criteria: "dump" is always there; names come highest priority
  // first; a preferred known backend wins, otherwise the highest priority;
  // unknown names give ErrorCode::not_found; names cannot be taken twice.
  // Why it matters: Choosing the backend is part of M11; a program must
  // start with the best backend built in and fall back to one that works.
  //
  // Given
  BackendRegistry registry;
  int created = 0;
  const auto factory = [&created] {
    created++;
    return std::make_unique<DumpBackend>();
  };

  // When
  registry.add("dump", 0, factory);
  registry.add("fast", 100, factory);
  registry.add("medium", 50, factory);

  // Then
  EXPECT_EQ(registry.names(),
            (std::vector<std::string>{"fast", "medium", "dump"}));
  EXPECT_FALSE(registry.add("fast", 1, factory));
  EXPECT_FALSE(registry.add("", 1, factory));
  EXPECT_TRUE(registry.create("medium").has_value());
  EXPECT_EQ(registry.create("missing").error().code,
            ngui::ErrorCode::not_found);
  EXPECT_TRUE(registry.create_preferred("dump").has_value());
  EXPECT_TRUE(registry.create_preferred("missing").has_value());
  EXPECT_TRUE(registry.create_preferred("").has_value());
  EXPECT_EQ(created, 4);
  const std::vector<std::string> defaults =
      BackendRegistry::get_default().names();
  EXPECT_NE(std::ranges::find(defaults, "dump"), defaults.end());
}

TEST(BackendRegistryTest, TheEnvironmentChoosesTheBackend) {
  // What is tested: create_preferred() without a preference while
  // NGUI_BACKEND names a registered backend, an unknown one, and with a
  // preference of its own.
  // Success criteria: The named backend is made; an unknown name falls
  // back to the highest priority; a preference passed in wins over the
  // variable.
  // Why it matters: As NGUI_PLATFORM for the platform, NGUI_BACKEND lets a
  // user start any program with Blend2D instead of Skia without changing
  // it (specification 14).
  //
  // Given
  BackendRegistry registry;
  std::vector<std::string> made;
  const auto factory = [&made](const std::string& name) {
    return [&made, name] {
      made.push_back(name);
      return std::make_unique<DumpBackend>();
    };
  };
  registry.add("fast", 100, factory("fast"));
  registry.add("other", 50, factory("other"));

  // When
  {
    const ngui::test::ScopedEnvironment variable("NGUI_BACKEND", "other");
    (void)registry.create_preferred({});
    (void)registry.create_preferred("fast");
  }
  {
    const ngui::test::ScopedEnvironment variable("NGUI_BACKEND", "missing");
    (void)registry.create_preferred({});
  }

  // Then
  EXPECT_EQ(made, (std::vector<std::string>{"other", "fast", "fast"}));
}

}  // namespace
