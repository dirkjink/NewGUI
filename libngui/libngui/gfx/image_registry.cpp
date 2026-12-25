// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/image_registry.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/private/pixel_memory.hpp>
#include <libngui/gfx/size.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace ngui::gfx {

ImageRegistry& ImageRegistry::get_default() {
  // Never destroyed: DisplayLists give their references back in their
  // destructors, and a list in a static variable may outlive any registry
  // object destroyed at exit.
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  static auto* const registry = new ImageRegistry();
  return *registry;
}

std::expected<ImageHandle, Error> ImageRegistry::add(
    const extension::PixelData& pixels, std::optional<Size> logical_size) {
  if (!pixels.is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid pixel data");
  }

  // Packed copy: rows of width * 4 bytes.
  Image image = {
      .width = pixels.width,
      .height = pixels.height,
      .logical_size = logical_size.value_or(Size{
          static_cast<float>(pixels.width), static_cast<float>(pixels.height)}),
      .rgba = {},
      .references = 1,
      .resources = {}};
  const std::size_t row = static_cast<std::size_t>(pixels.width) * 4;
  if (auto allocated = details::try_allocate_pixels([&] {
        image.rgba.reserve(row * static_cast<std::size_t>(pixels.height));
      });
      !allocated.has_value()) {
    return std::unexpected(allocated.error());
  }
  for (std::int32_t y = 0; y < pixels.height; y++) {
    const auto source =
        pixels.bytes.subspan(static_cast<std::size_t>(y) * pixels.stride, row);
    image.rgba.insert(image.rgba.end(), source.begin(), source.end());
  }

  const std::scoped_lock lock(lock_);
  if (last_handle_ == UINT32_MAX) {
    return failure(ErrorCode::out_of_range, "image handles exhausted");
  }
  const ImageHandle handle = ++last_handle_;
  images_.emplace(handle, std::move(image));
  return handle;
}

// NewGUI: a lookup that misses is std::nullopt, an action on an unknown
// handle not_found (ADR-138)
std::expected<void, Error> ImageRegistry::retain(ImageHandle image) {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return failure(ErrorCode::not_found, "no such image");
  }
  found->second.references++;
  return {};
}

std::expected<void, Error> ImageRegistry::release(ImageHandle image) {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return failure(ErrorCode::not_found, "no such image");
  }
  if (--found->second.references > 0) {
    return {};
  }
  for (const auto& [backend, resource] : found->second.resources) {
    backend->release_image(resource);
  }
  images_.erase(found);
  return {};
}

std::optional<std::uint32_t> ImageRegistry::reference_count(
    ImageHandle image) const {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return std::nullopt;
  }
  return found->second.references;
}

std::optional<Size> ImageRegistry::pixel_size(ImageHandle image) const {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return std::nullopt;
  }
  return Size{static_cast<float>(found->second.width),
              static_cast<float>(found->second.height)};
}

std::optional<Size> ImageRegistry::logical_size(ImageHandle image) const {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return std::nullopt;
  }
  return found->second.logical_size;
}

std::optional<std::vector<std::uint8_t>> ImageRegistry::pixels(
    ImageHandle image) const {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return std::nullopt;
  }
  return found->second.rgba;
}

std::optional<ImageHandle> ImageRegistry::backend_image(
    ImageHandle image, extension::Backend& backend) {
  const std::scoped_lock lock(lock_);
  const auto found = images_.find(image);
  if (found == images_.end()) {
    return std::nullopt;
  }

  Image& entry = found->second;
  const auto existing =
      std::ranges::find(entry.resources, &backend,
                        &std::pair<extension::Backend*, ImageHandle>::first);
  if (existing != entry.resources.end()) {
    return existing->second;
  }

  const extension::PixelData pixels = {
      .width = entry.width,
      .height = entry.height,
      .stride = static_cast<std::size_t>(entry.width) * 4,
      .bytes = entry.rgba};
  const ImageHandle resource = backend.create_image(pixels);
  if (resource == 0) {
    return std::nullopt;
  }
  entry.resources.emplace_back(&backend, resource);
  return resource;
}

void ImageRegistry::detach_backend(extension::Backend& backend) {
  const std::scoped_lock lock(lock_);
  for (auto& [handle, image] : images_) {
    std::erase_if(image.resources, [&](const auto& resource) {
      return resource.first == &backend;
    });
  }
}

}  // namespace ngui::gfx
