// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/icon.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/mime_type.hpp>

#include <cmath>
#include <cstddef>
#include <expected>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::gfx {

// What the copies of an icon share.
struct Icon::State {
  std::string name;  // of a system icon; empty for one from svg
  std::vector<std::byte> svg;
  Size size;

  std::mutex lock{};
  // by scale; never removed, since bitmap() gives them out
  std::map<float, std::unique_ptr<const Bitmap>> drawn{};
};

Icon::Icon(std::shared_ptr<State> state) : state_(std::move(state)) {}

Icon Icon::system(std::string_view name, Size size) {
  return Icon(std::make_shared<State>(std::string(name),
                                      std::vector<std::byte>(), size));
}

Icon Icon::of_type(const MimeType& type, Size size) {
  std::string_view name = type.icon_name();
  if (IconUtils::system_icon_data(name).empty()) {
    if (const auto super = type.get_supertype(); super.has_value()) {
      name = super->icon_name();
    }
  }
  return system(name, size);
}

Icon Icon::from_svg(std::span<const std::byte> svg, Size size) {
  return Icon(std::make_shared<State>(
      std::string(), std::vector<std::byte>(svg.begin(), svg.end()), size));
}

Size Icon::size() const { return state_->size; }

std::expected<const Bitmap*, Error> Icon::bitmap(float scale) const {
  if (!std::isfinite(scale) || scale <= 0) {
    scale = 1;
  }
  const std::scoped_lock lock(state_->lock);
  if (const auto found = state_->drawn.find(scale);
      found != state_->drawn.end()) {
    return found->second.get();
  }

  const Size size = state_->size;
  auto bitmap = std::make_unique<Bitmap>(
      Rect{0, 0, std::ceil(size.w * scale), std::ceil(size.h * scale)},
      ColorSpace::rgba32);
  if (auto made = bitmap->init_check(); !made.has_value()) {
    return std::unexpected(made.error());
  }
  const auto drawn = state_->name.empty()
                         ? IconUtils::get_vector_icon(state_->svg, *bitmap)
                         : IconUtils::get_system_icon(state_->name, *bitmap);
  // not kept: a renderer or an icon directory may be set later
  if (!drawn.has_value()) {
    return std::unexpected(drawn.error());
  }
  bitmap->set_logical_size(size);
  // made here, under the lock: from now on image() only reads
  (void)bitmap->image();
  return state_->drawn.emplace(scale, std::move(bitmap)).first->second.get();
}

void Icon::draw(Canvas& canvas, Point where, float scale, float alpha) const {
  const auto drawn = bitmap(scale);
  if (!drawn.has_value()) {
    return;
  }
  const Bitmap& pixels = **drawn;
  canvas.draw_image(pixels.image(),
                    {0, 0, static_cast<float>(pixels.pixel_width()),
                     static_cast<float>(pixels.pixel_height())},
                    Rect::from_size(where, state_->size), alpha);
}

}  // namespace ngui::gfx
