/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_environment.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/paint.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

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
  // unknown names give ErrorCode::not_found, also as a preference (API
  // consistency analysis 2026-12-16T15-02-14, finding 39); names cannot be
  // taken twice.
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
  (void)registry.add("dump", 0, factory);
  (void)registry.add("fast", 100, factory);
  (void)registry.add("medium", 50, factory);

  // Then
  EXPECT_EQ(registry.names(),
            (std::vector<std::string>{"fast", "medium", "dump"}));
  EXPECT_EQ(registry.add("fast", 1, factory).error().code,
            ngui::ErrorCode::already_exists);
  EXPECT_EQ(registry.add("", 1, factory).error().code,
            ngui::ErrorCode::invalid_argument);
  EXPECT_TRUE(registry.create("medium").has_value());
  EXPECT_EQ(registry.create("missing").error().code,
            ngui::ErrorCode::not_found);
  EXPECT_TRUE(registry.create_preferred("dump").has_value());
  EXPECT_EQ(registry.create_preferred("missing").error().code,
            ngui::ErrorCode::not_found);
  EXPECT_TRUE(registry.create_preferred("").has_value());
  EXPECT_EQ(created, 3);
  const std::vector<std::string> defaults =
      BackendRegistry::get_default().names();
  EXPECT_NE(std::ranges::find(defaults, "dump"), defaults.end());
}

TEST(BackendRegistryTest, TheEnvironmentChoosesTheBackend) {
  // What is tested: create_preferred() without a preference while
  // NGUI_BACKEND names a registered backend, an unknown one, and with a
  // preference of its own.
  // Success criteria: The named backend is made; an unknown name is
  // not_found, as for NGUI_PLATFORM (API consistency analysis
  // 2026-12-16T15-02-14, finding 39); a preference passed in wins over the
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
  (void)registry.add("fast", 100, factory("fast"));
  (void)registry.add("other", 50, factory("other"));

  // When
  {
    const ngui::test::ScopedEnvironment variable("NGUI_BACKEND", "other");
    (void)registry.create_preferred({});
    (void)registry.create_preferred("fast");
  }
  std::expected<std::unique_ptr<extension::Backend>, ngui::Error> missing;
  {
    const ngui::test::ScopedEnvironment variable("NGUI_BACKEND", "missing");
    missing = registry.create_preferred({});
  }

  // Then
  EXPECT_EQ(made, (std::vector<std::string>{"other", "fast"}));
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ngui::ErrorCode::not_found);
}

TEST(BackendRegistryTest, WithoutANameTheNextBackendIsTriedWhenOneFails) {
  // What is tested: create_preferred() without a name or NGUI_BACKEND in a
  // registry whose highest backend fails and whose next one works; then
  // in a registry whose only backend fails.
  // Success criteria: The first registry makes the next backend after
  // trying the failing one; the second is not_found with the factory's
  // message.
  // Why it matters: A GPU backend that cannot start must not leave a
  // program without a renderer while a CPU one is registered; the
  // platform registry already worked so (API consistency analysis
  // 2026-12-16T15-02-14, finding 39).
  //
  // Given
  const ngui::test::ScopedEnvironment variable("NGUI_BACKEND", "");
  BackendRegistry registry;
  std::vector<std::string> tried;
  (void)registry.add("gpu", 100, [&tried] {
    tried.emplace_back("gpu");
    return std::unique_ptr<extension::Backend>();
  });
  (void)registry.add("cpu", 50, [&tried] {
    tried.emplace_back("cpu");
    return std::make_unique<DumpBackend>();
  });
  BackendRegistry failing;
  (void)failing.add("gpu", 100,
                    [] { return std::unique_ptr<extension::Backend>(); });

  // When
  const auto made = registry.create_preferred();
  const auto none = failing.create_preferred();

  // Then
  EXPECT_TRUE(made.has_value());
  EXPECT_EQ(tried, (std::vector<std::string>{"gpu", "cpu"}));
  ASSERT_FALSE(none.has_value());
  EXPECT_EQ(none.error().code, ngui::ErrorCode::not_found);
  EXPECT_NE(none.error().message.find("gpu"), std::string::npos);
}

// A surface of no backend, as another backend's surface looks to this one.
class ForeignSurface : public extension::Surface {
 public:
  [[nodiscard]] Size device_size() const override { return {10, 10}; }
  [[nodiscard]] float scale() const override { return 1; }
  [[nodiscard]] extension::SurfaceKind kind() const override {
    return extension::SurfaceKind::cpu_raster;
  }
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override {
    return std::nullopt;
  }
};

TEST(DumpBackendTest, WindowSurfacesAndForeignSurfaces) {
  // What is tested: create_window_surface() for a CPU and a GPU surface,
  // offscreen surfaces of an infinite size or scale, resize_surface()
  // with a foreign surface, an empty or infinite size and a scale that is
  // not a number, 0 or infinite, frames begun on a foreign surface, ended on
  // another surface or not begun, release_image() and encode_png().
  // Success criteria: The CPU window surface has the window's size in
  // device pixels and is a cpu_raster; there is no GPU surface and no
  // infinite one; the invalid resizes change nothing; a frame on a
  // foreign surface renders nothing and ends nothing, ending a frame on
  // another surface keeps it open; releasing an image keeps the next
  // handle distinct; encoding a PNG is not supported (Backend's default).
  // Why it matters: The platform hands any surface back to the backend
  // it got it from; the fallback backend must stay consistent when it is
  // handed something else (specification 12).
  //
  // Given
  DumpBackend backend;
  const extension::NativeWindow window{.size = {100, 50}, .scale = 2};
  const float inf = std::numeric_limits<float>::infinity();
  ForeignSurface foreign;
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  const DisplayListRef list = canvas.finish();
  const std::array<std::uint8_t, 4> pixel = {1, 2, 3, 4};
  const extension::PixelData one{
      .width = 1, .height = 1, .stride = 4, .bytes = pixel};

  // When
  const extension::SurfaceRef surface =
      backend.create_window_surface(window, extension::SurfaceKind::cpu_raster);
  const extension::SurfaceRef gpu =
      backend.create_window_surface(window, extension::SurfaceKind::gpu);
  ASSERT_NE(surface, nullptr);
  backend.resize_surface(foreign, {20, 20}, 1);
  backend.resize_surface(*surface, {0, 20}, 1);
  backend.resize_surface(*surface, {20, 20},
                         std::numeric_limits<float>::quiet_NaN());
  backend.resize_surface(*surface, {inf, 20}, 1);
  backend.resize_surface(*surface, {20, 20}, 0);
  backend.resize_surface(*surface, {20, 20}, inf);
  const extension::SurfaceRef endless =
      backend.create_offscreen_surface({inf, 10}, 1);
  const extension::SurfaceRef endless_scale =
      backend.create_offscreen_surface({10, 10}, inf);
  backend.begin_frame(foreign, {1, 1, 1, 1});
  backend.render(*list, {0, 0});
  backend.end_frame(foreign);
  backend.begin_frame(*surface, {0, 0, 0, 1});
  backend.end_frame(foreign);
  backend.render(*list, {1, 2});
  backend.end_frame(*surface);
  backend.end_frame(*surface);
  const ImageHandle first = backend.create_image(one);
  backend.release_image(first);
  const ImageHandle second = backend.create_image(one);
  const auto png = backend.encode_png(one);

  // Then
  EXPECT_EQ(surface->device_size(), (Size{200, 100}));
  EXPECT_EQ(surface->scale(), 2.0F);
  EXPECT_EQ(surface->kind(), extension::SurfaceKind::cpu_raster);
  EXPECT_EQ(gpu, nullptr);
  EXPECT_EQ(endless, nullptr);
  EXPECT_EQ(endless_scale, nullptr);
  EXPECT_EQ(dynamic_cast<DumpSurface&>(*surface).text(),
            "frame device=[200 100] scale=2 clear=(0 0 0 1)\n"
            "render offset=(1 2)\n"
            "DisplayList bounds=[0 0 10 10] ops=1\n"
            "clip [0 0 10 10]\n"
            "FillRect rect=[0 0 10 10] color=(0 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n");
  EXPECT_NE(first, second);
  ASSERT_FALSE(png.has_value());
  EXPECT_EQ(png.error().code, ngui::ErrorCode::not_supported);
}

TEST(DumpBackendTest, ImagesNeedEveryRowOfPixels) {
  // What is tested: create_image() with pixel data of no width, of no
  // height, a stride shorter than a row, fewer bytes than one row, three
  // rows whose last one is cut short, and three rows whose last one has
  // just its pixels.
  // Success criteria: Only the last one gets a handle: PixelData::
  // is_valid() wants a positive extent, a stride of at least a row and
  // the full stride for every row but the last.
  // Why it matters: Backends copy the rows by the stride; pixel data
  // that is too short must be refused, not read beyond its end
  // (specification 9).
  //
  // Given
  DumpBackend backend;
  const std::array<std::uint8_t, 40> bytes{};
  const std::span<const std::uint8_t> all = bytes;

  // When / Then
  EXPECT_EQ(backend.create_image(
                {.width = 0, .height = 1, .stride = 8, .bytes = all}),
            0U);
  EXPECT_EQ(backend.create_image(
                {.width = 1, .height = 0, .stride = 8, .bytes = all}),
            0U);
  EXPECT_EQ(backend.create_image(
                {.width = 2, .height = 1, .stride = 4, .bytes = all}),
            0U);
  EXPECT_EQ(backend.create_image(
                {.width = 2, .height = 1, .stride = 8, .bytes = all.first(7)}),
            0U);
  EXPECT_EQ(
      backend.create_image(
          {.width = 2, .height = 3, .stride = 16, .bytes = all.first(39)}),
      0U);
  EXPECT_NE(
      backend.create_image(
          {.width = 2, .height = 3, .stride = 16, .bytes = all.first(40)}),
      0U);
}

TEST(DumpBackendTest, CapsAreEqualOnlyInEveryFlag) {
  // What is tested: Caps::operator== of the default capabilities against
  // capabilities that differ in one flag, for every flag.
  // Success criteria: Each differs from the default; each equals itself.
  // Why it matters: Programs and tests compare capabilities to decide
  // what a backend draws (specification 12); a flag left out of the
  // comparison would hide a missing feature.
  //
  // Given
  const auto flags = std::to_array<bool extension::Caps::*>(
      {&extension::Caps::core, &extension::Caps::gpu_surfaces,
       &extension::Caps::affine_transform, &extension::Caps::path_clip,
       &extension::Caps::bezier_paths, &extension::Caps::concave_polygons,
       &extension::Caps::radial_gradient, &extension::Caps::conic_gradient,
       &extension::Caps::blend_modes, &extension::Caps::offscreen_targets,
       &extension::Caps::blur_filter, &extension::Caps::linear_blending});
  const extension::Caps defaults;

  for (bool extension::Caps::* const flag : flags) {
    // When
    extension::Caps changed;
    changed.*flag = !(changed.*flag);

    // Then
    EXPECT_FALSE(changed == defaults);
    EXPECT_TRUE(changed == changed);
  }
}

TEST(BackendRegistryTest, FailingAndMissingFactoriesAreErrors) {
  // What is tested: add() without a factory, create() of a backend whose
  // factory gives none, and create_preferred() of a registry without
  // backends.
  // Success criteria: add() refuses; create() fails with
  // ErrorCode::not_supported naming the backend; create_preferred()
  // fails with ErrorCode::not_found.
  // Why it matters: A backend may fail to start (no GPU, a library
  // missing); the program must get an error it can report, not a null
  // backend (specification 14).
  //
  // Given
  BackendRegistry registry;
  const BackendRegistry empty;

  // When
  const bool added_nothing = registry.add("none", 1, {}).has_value();
  (void)registry.add("broken", 1, [] { return nullptr; });
  const auto broken = registry.create("broken");
  const auto nothing = empty.create_preferred("dump");

  // Then
  EXPECT_FALSE(added_nothing);
  ASSERT_FALSE(broken.has_value());
  EXPECT_EQ(broken.error().code, ngui::ErrorCode::not_supported);
  EXPECT_NE(broken.error().message.find("broken"), std::string::npos);
  ASSERT_FALSE(nothing.has_value());
  EXPECT_EQ(nothing.error().code, ngui::ErrorCode::not_found);
}

}  // namespace
