/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/rect.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace {

using namespace ngui::gfx;

// Records which images a backend was asked to create and release.
class CountingBackend : public DumpBackend {
 public:
  [[nodiscard]] ImageHandle create_image(
      const extension::PixelData& pixels) override {
    created++;
    last_width = pixels.width;
    return static_cast<ImageHandle>(100 + created);
  }
  void release_image(ImageHandle image) override { released.push_back(image); }

  int created = 0;
  std::int32_t last_width = 0;
  std::vector<ImageHandle> released;
};

std::vector<std::uint8_t> pixels(std::size_t count) {
  return std::vector<std::uint8_t>(count, 0x7f);
}

TEST(ImageRegistryTest, PixelDataIsChecked) {
  // What is tested: PixelData::is_valid() and add() for valid data,
  // a stride with padding, a short last row, and invalid data.
  // Success criteria: Positive extent, a stride of at least width * 4 and
  // enough bytes are accepted; zero width, a too small stride, too few
  // bytes and a stride that would overflow are rejected.
  // Why it matters: Backends read width, height and stride of the pixels
  // they are given (specification 9); a wrong length is an out-of-bounds
  // read.
  //
  // Given
  const std::vector<std::uint8_t> bytes = pixels(64);
  ImageRegistry registry;

  // When / Then
  EXPECT_TRUE((extension::PixelData{2, 2, 8, bytes}).is_valid());
  EXPECT_TRUE(
      (extension::PixelData{2, 2, 32, std::span(bytes).first(40)}).is_valid());
  EXPECT_FALSE((extension::PixelData{0, 2, 8, bytes}).is_valid());
  EXPECT_FALSE((extension::PixelData{2, 2, 4, bytes}).is_valid());
  EXPECT_FALSE(
      (extension::PixelData{4, 4, 16, std::span(bytes).first(63)}).is_valid());
  EXPECT_FALSE((extension::PixelData{
                    1, 3, std::numeric_limits<std::size_t>::max() / 2, bytes})
                   .is_valid());
  EXPECT_EQ(registry.add({0, 1, 0, bytes}).error().code,
            ngui::ErrorCode::invalid_argument);
}

TEST(ImageRegistryTest, ReferencesKeepImagesAlive) {
  // What is tested: add(), retain(), release() and reference_count()
  // of two images, and unknown handles.
  // Success criteria: Handles are unique and non-zero; an image lives until
  // its last reference is given back; then it has no reference count
  // (std::nullopt), and retain() and release() of the unknown handle are
  // not_found and change nothing (API consistency finding 57).
  // Why it matters: Specification 9: an image is freed only when nothing
  // refers to it any more.
  //
  // Given
  ImageRegistry registry;
  const std::vector<std::uint8_t> bytes = pixels(16);

  // When
  const ImageHandle a =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = bytes});
  const ImageHandle b =
      *registry.add({.width = 1, .height = 1, .stride = 4, .bytes = bytes});
  const auto retained = registry.retain(a);

  // Then
  EXPECT_TRUE(retained.has_value());
  EXPECT_NE(a, 0U);
  EXPECT_NE(a, b);
  EXPECT_EQ(registry.reference_count(a), 2U);
  EXPECT_EQ(registry.pixel_size(a), (Size{2, 2}));
  EXPECT_TRUE(registry.release(a).has_value());
  EXPECT_EQ(registry.reference_count(a), 1U);
  EXPECT_TRUE(registry.release(a).has_value());
  EXPECT_EQ(registry.reference_count(a), std::nullopt);
  EXPECT_FALSE(registry.pixel_size(a).has_value());
  EXPECT_EQ(registry.retain(a).error().code, ngui::ErrorCode::not_found);
  EXPECT_EQ(registry.release(a).error().code, ngui::ErrorCode::not_found);
  EXPECT_EQ(registry.reference_count(b), 1U);
}

TEST(ImageRegistryTest, BackendResourcesFollowTheImage) {
  // What is tested: backend_image() for two backends, repeated, and the
  // last release() of the image.
  // Success criteria: Each backend gets its resource once, on first use,
  // with the registered pixels; the last release() frees it in every
  // backend; detach_backend() makes the registry forget a backend.
  // Why it matters: Handles are frontend-wide and map to the resources of
  // each backend (specification 9), so switching the backend needs no
  // change in the Views.
  //
  // Given
  ImageRegistry registry;
  const std::vector<std::uint8_t> bytes = pixels(36);
  CountingBackend first;
  CountingBackend second;
  const ImageHandle image =
      *registry.add({.width = 3, .height = 3, .stride = 12, .bytes = bytes});

  // When
  const std::optional<ImageHandle> a = registry.backend_image(image, first);
  const std::optional<ImageHandle> again = registry.backend_image(image, first);
  const std::optional<ImageHandle> b = registry.backend_image(image, second);
  (void)registry.release(image);

  // Then
  ASSERT_TRUE(a.has_value());
  ASSERT_TRUE(b.has_value());
  EXPECT_EQ(a, again);
  EXPECT_EQ(first.created, 1);
  EXPECT_EQ(first.last_width, 3);
  EXPECT_EQ(second.created, 1);
  EXPECT_EQ(first.released, (std::vector<ImageHandle>{a.value_or(0)}));
  EXPECT_EQ(second.released, (std::vector<ImageHandle>{b.value_or(0)}));
  EXPECT_EQ(registry.backend_image(image, first), std::nullopt);

  const ImageHandle other =
      *registry.add({.width = 1, .height = 1, .stride = 4, .bytes = bytes});
  (void)registry.backend_image(other, first);
  registry.detach_backend(first);
  (void)registry.release(other);
  EXPECT_EQ(first.released.size(), 1U);
}

TEST(ImageRegistryTest, DisplayListsHoldTheirImages) {
  // What is tested: A list drawing a registered image, with the owner's
  // reference given back while the list exists, and a deserialized copy.
  // Success criteria: The list and its copy each hold one reference; the
  // image lives as long as either list exists and is freed with the last.
  // Why it matters: Specification 9: a DisplayList keeps the images it
  // uses alive; a View may drop its image right after drawing.
  //
  // Given
  ImageRegistry& registry = ImageRegistry::get_default();
  const std::vector<std::uint8_t> bytes = pixels(16);
  const ImageHandle image =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = bytes});
  Canvas canvas({0, 0, 10, 10});
  canvas.draw_image(image, {0, 0, 2, 2}, {0, 0, 4, 4});

  // When
  DisplayListRef list = canvas.finish();
  (void)registry.release(image);
  auto copy = DisplayList::deserialize(list->serialize());

  // Then
  ASSERT_TRUE(copy.has_value());
  EXPECT_EQ(registry.reference_count(image), 2U);
  list.reset();
  EXPECT_EQ(registry.reference_count(image), 1U);
  copy->reset();
  EXPECT_EQ(registry.reference_count(image), std::nullopt);
}

TEST(ImageRegistryTest, ACanvasHoldsAnImageFromTheDrawOn) {
  // What is tested: A registered image drawn on a canvas, whose owner
  // gives its reference back before the canvas is finished; then the
  // finished list, and a canvas that is dropped unfinished.
  // Success criteria: The image lives while the canvas records (one
  // reference, the canvas's), through finish() (still one, the list's)
  // and is freed with the list; the unfinished canvas gives its reference
  // back when it goes.
  // Why it matters: Specification 9: a DisplayList keeps the images it
  // uses alive; a view may drop or change its bitmap right after drawing.
  // Held only from finish() on, such an image was gone from the frame
  // without an error.
  //
  // Given
  ImageRegistry& registry = ImageRegistry::get_default();
  const std::vector<std::uint8_t> bytes = pixels(16);
  const ImageHandle image =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = bytes});
  const ImageHandle other =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = bytes});
  auto canvas = std::make_unique<Canvas>(Rect{0, 0, 10, 10});
  auto unfinished = std::make_unique<Canvas>(Rect{0, 0, 10, 10});

  // When
  canvas->draw_image(image, {0, 0, 2, 2}, {0, 0, 4, 4});
  canvas->draw_image(image, {0, 0, 2, 2}, {4, 4, 8, 8});
  unfinished->draw_image(other, {0, 0, 2, 2}, {0, 0, 4, 4});
  (void)registry.release(image);
  (void)registry.release(other);
  const std::optional<std::uint32_t> while_recording =
      registry.reference_count(image);
  DisplayListRef list = canvas->finish();
  canvas.reset();
  const std::optional<std::uint32_t> finished = registry.reference_count(image);
  const std::optional<std::uint32_t> other_recording =
      registry.reference_count(other);
  unfinished.reset();

  // Then
  EXPECT_EQ(while_recording, 1U);
  EXPECT_EQ(finished, 1U);
  list.reset();
  EXPECT_EQ(registry.reference_count(image), std::nullopt);
  EXPECT_EQ(other_recording, 1U);
  EXPECT_EQ(registry.reference_count(other), std::nullopt);
}

// A backend that cannot make images.
class RefusingBackend : public DumpBackend {
 public:
  [[nodiscard]] ImageHandle create_image(
      const extension::PixelData& /*pixels*/) override {
    asked++;
    return 0;
  }

  int asked = 0;
};

TEST(ImageRegistryTest, PixelsArePackedAndFailedResourcesAreNotKept) {
  // What is tested: pixels() of an image of 2 × 2 added with a stride of
  // 12 bytes and of a handle that is not registered; backend_image() twice
  // with a backend whose create_image() fails.
  // Success criteria: pixels() gives the 16 bytes of the two rows without
  // the padding, and nothing for the unknown handle; the failing backend
  // gets std::nullopt and is asked again the second time, since no
  // resource was kept.
  // Why it matters: Backends and exports read the registered pixels as
  // packed rows (specification 9); a resource that failed once (no GPU
  // memory) must not be remembered as made.
  //
  // Given
  ImageRegistry registry;
  std::vector<std::uint8_t> bytes(24, 0);
  for (std::size_t i = 0; i < bytes.size(); i++) {
    bytes[i] = static_cast<std::uint8_t>(i);
  }
  const ImageHandle image =
      *registry.add({.width = 2, .height = 2, .stride = 12, .bytes = bytes});
  RefusingBackend refusing;

  // When
  const auto packed = registry.pixels(image);
  const auto unknown = registry.pixels(image + 1);
  const std::optional<ImageHandle> first =
      registry.backend_image(image, refusing);
  const std::optional<ImageHandle> second =
      registry.backend_image(image, refusing);

  // Then
  EXPECT_EQ(packed, (std::vector<std::uint8_t>{0, 1, 2, 3, 4, 5, 6, 7, 12, 13,
                                               14, 15, 16, 17, 18, 19}));
  EXPECT_FALSE(unknown.has_value());
  EXPECT_EQ(first, std::nullopt);
  EXPECT_EQ(second, std::nullopt);
  EXPECT_EQ(refusing.asked, 2);
}

}  // namespace
