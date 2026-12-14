/*
 * Copyright 2006-2008, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The parts of Haiku's BIconUtils (src/libs/icon/IconUtils.cpp, commit
// b1d497bb69) that NewGUI has: get_vector_icon() and get_system_icon(), for SVG
// instead of HVIF. Haiku drew an icon of another color space than B_RGBA32
// into a temporary B_RGBA32 bitmap and converted it; so does NewGUI. The
// system icons are Haiku's as SVG (data/icons/haiku/svg/): those NewGUI shows
// itself built in, the others read from the icon directory.

#include <libngui/gfx/icon_utils.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/mime_type.hpp>

#include <libngui/private/environment.hpp>
#include <libngui/private/utf8_path.hpp>

namespace ngui::gfx::embedded {

// NOLINTBEGIN(*-avoid-c-arrays): defined by NguiEmbedFile.cmake
extern const unsigned char alert_info[];
extern const std::size_t alert_info_size;
extern const unsigned char alert_idea[];
extern const std::size_t alert_idea_size;
extern const unsigned char alert_warning[];
extern const std::size_t alert_warning_size;
extern const unsigned char alert_stop[];
extern const std::size_t alert_stop_size;
extern const unsigned char notify_notice[];
extern const std::size_t notify_notice_size;
extern const unsigned char notify_achtung[];
extern const std::size_t notify_achtung_size;
extern const unsigned char notify_danger[];
extern const std::size_t notify_danger_size;
// NOLINTEND(*-avoid-c-arrays)

}  // namespace ngui::gfx::embedded

namespace ngui::gfx {

namespace {

std::atomic<const VectorIconRenderer*>& default_renderer() {
  static std::atomic<const VectorIconRenderer*> value{nullptr};
  return value;
}

struct SystemIcon {
  std::string_view name;
  const unsigned char* data;
  const std::size_t* size;
};

// The icons NewGUI shows itself, built into the library (the list in
// src/CMakeLists.txt).
const std::array<SystemIcon, 7> system_icons = {{
    {.name = "Alert_Info",
     .data = gfx::embedded::alert_info,
     .size = &gfx::embedded::alert_info_size},
    {.name = "Alert_Idea",
     .data = gfx::embedded::alert_idea,
     .size = &gfx::embedded::alert_idea_size},
    {.name = "Alert_Warning",
     .data = gfx::embedded::alert_warning,
     .size = &gfx::embedded::alert_warning_size},
    {.name = "Alert_Stop",
     .data = gfx::embedded::alert_stop,
     .size = &gfx::embedded::alert_stop_size},
    {.name = "Notify_Notice",
     .data = gfx::embedded::notify_notice,
     .size = &gfx::embedded::notify_notice_size},
    {.name = "Notify_Achtung",
     .data = gfx::embedded::notify_achtung,
     .size = &gfx::embedded::notify_achtung_size},
    {.name = "Notify_Danger",
     .data = gfx::embedded::notify_danger,
     .size = &gfx::embedded::notify_danger_size},
}};

// Larger files are no icons (Haiku's largest SVG has some 100 KB).
constexpr std::uintmax_t largest_icon_file =
    static_cast<std::uintmax_t>(4 * 1024 * 1024);

// The icon directory set and the icons read from it, by path: read once,
// kept for the process so their spans stay valid.
std::mutex& icon_lock() {
  static std::mutex value;
  return value;
}
std::optional<std::filesystem::path>& icon_directory() {
  static std::optional<std::filesystem::path> value;
  return value;
}
std::map<std::filesystem::path,
         std::unique_ptr<const std::vector<std::uint8_t>>>&
read_icons() {
  static std::map<std::filesystem::path,
                  std::unique_ptr<const std::vector<std::uint8_t>>>
      value;
  return value;
}

// Whether \a name names a file below the icon directory: relative, without
// "..", "." or empty parts, without a backslash, colon or NUL.
bool is_icon_name(std::string_view name) {
  if (name.empty() || name.find_first_of(std::string_view("\\:\0", 3)) !=
                          std::string_view::npos) {
    return false;
  }
  std::size_t start = 0;
  while (start <= name.size()) {
    std::size_t slash = name.find('/', start);
    if (slash == std::string_view::npos) {
      slash = name.size();
    }
    const std::string_view part = name.substr(start, slash - start);
    if (part.empty() || part == "." || part == "..") {
      return false;
    }
    start = slash + 1;
  }
  return true;
}

// The SVG of the icon \a name in the icon directory, empty without it.
std::span<const std::uint8_t> read_icon(std::string_view name) {
  if (!is_icon_name(name)) {
    return {};
  }
  const std::filesystem::path directory = IconUtils::system_icon_directory();
  if (directory.empty()) {
    return {};
  }
  const std::optional<std::filesystem::path> file =
      ngui::details::path_from_utf8(std::string(name) + ".svg");
  if (!file.has_value()) {
    return {};
  }
  const std::filesystem::path path = directory / *file;

  const std::scoped_lock lock(icon_lock());
  if (const auto found = read_icons().find(path); found != read_icons().end()) {
    return *found->second;
  }
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error)) {
    return {};
  }
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error || size == 0 || size > largest_icon_file) {
    return {};
  }
  std::ifstream stream(path, std::ios::binary);
  auto data = std::make_unique<std::vector<std::uint8_t>>(
      (std::istreambuf_iterator<char>(stream)),
      std::istreambuf_iterator<char>());
  if (!stream.good() && !stream.eof()) {
    return {};
  }
  const std::span<const std::uint8_t> read(*data);
  read_icons().emplace(path, std::move(data));
  return read;
}

}  // namespace

std::expected<gfx::Size, Error> VectorIconRenderer::intrinsic_size(
    std::span<const std::uint8_t> /*unused*/) const {
  return failure(ErrorCode::not_supported, "the icon renderer tells no sizes");
}

std::expected<std::optional<gfx::Point>, Error>
VectorIconRenderer::circle_center(std::span<const std::uint8_t> /*unused*/,
                                  std::string_view /*unused*/,
                                  gfx::Size /*unused*/) const {
  return failure(ErrorCode::not_supported,
                 "the icon renderer finds no circles");
}

const VectorIconRenderer* VectorIconRenderer::get_default() {
  return default_renderer().load();
}

void VectorIconRenderer::set_default(const VectorIconRenderer* renderer) {
  default_renderer().store(renderer);
}

std::expected<void, Error> IconUtils::get_vector_icon(
    std::span<const std::uint8_t> icon, Bitmap* result) {
  if (result == nullptr || !result->is_valid()) {
    return failure(ErrorCode::invalid_argument, "no valid bitmap");
  }
  const VectorIconRenderer* renderer = VectorIconRenderer::get_default();
  if (renderer == nullptr) {
    return failure(ErrorCode::not_supported, "no vector icon renderer");
  }

  if (result->color_space() == ColorSpace::rgba32) {
    return renderer->render(icon, *result);
  }

  // Draw into a B_RGBA32 bitmap of the same size, then convert.
  Bitmap temporary(result->bounds(), ColorSpace::rgba32);
  if (!temporary.is_valid()) {
    return failure(ErrorCode::out_of_memory, "no temporary bitmap");
  }
  if (auto drawn = renderer->render(icon, temporary); !drawn.has_value()) {
    return drawn;
  }
  return result->import_bits(temporary);
}

std::expected<void, Error> IconUtils::get_system_icon(std::string_view name,
                                                      Bitmap* result) {
  const std::span<const std::uint8_t> icon = system_icon_data(name);
  if (icon.empty()) {
    return failure(ErrorCode::not_found, "no system icon of that name");
  }
  return get_vector_icon(icon, result);
}

std::expected<void, Error> IconUtils::get_type_icon(const MimeType& type,
                                                    Bitmap* result) {
  // BNodeInfo::GetTrackerIcon() without preferred applications: the type's
  // icon, else the supertype's
  if (type.get_icon(result).has_value()) {
    return {};
  }
  if (const auto super = type.get_supertype(); super.has_value()) {
    if (super->get_icon(result).has_value()) {
      return {};
    }
  }
  return failure(ErrorCode::not_found,
                 "neither the type nor its supertype has an icon");
}

std::expected<void, Error> IconUtils::get_file_icon(std::string_view path,
                                                    Bitmap* result) {
  const std::optional<std::filesystem::path> utf8 =
      ngui::details::path_from_utf8(path);
  if (!utf8.has_value()) {
    return failure(ErrorCode::not_found,
                   "no such file (no UTF-8 the system can take)");
  }
  const std::filesystem::path& file = *utf8;
  std::error_code error;
  const std::filesystem::file_status link =
      std::filesystem::symlink_status(file, error);
  if (error || !std::filesystem::exists(link)) {
    return failure(ErrorCode::not_found, "no such file");
  }
  // Tracker shows a link with its target's icon
  const std::filesystem::file_status status =
      std::filesystem::status(file, error);
  if (std::filesystem::is_symlink(link) &&
      (error || !std::filesystem::exists(status))) {
    return get_type_icon(MimeType(symlink_mime_type), result);
  }
  if (std::filesystem::is_directory(status)) {
    // the root of a file system is a volume
    const std::filesystem::path absolute =
        std::filesystem::absolute(file, error);
    const bool root = !error && absolute == absolute.root_path();
    return get_type_icon(
        MimeType(root ? std::string_view("application/x-vnd.Be-volume")
                      : directory_mime_type),
        result);
  }
  // a link's type by the name of what it leads to
  std::string name(path);
  if (std::filesystem::is_symlink(link)) {
    const std::u8string target =
        std::filesystem::canonical(file, error).u8string();
    if (!error) {
      name.assign(target.begin(), target.end());
    }
  }
  const MimeType type = MimeType::guess_mime_type(name);
  if (type == file_mime_type && std::filesystem::is_regular_file(status)) {
#ifdef _WIN32
    std::u8string extension = file.extension().u8string();
    for (char8_t& c : extension) {
      if (c >= u8'A' && c <= u8'Z') {
        c = static_cast<char8_t>(c - u8'A' + u8'a');
      }
    }
    const bool runs = extension == u8".exe" || extension == u8".com" ||
                      extension == u8".bat" || extension == u8".cmd";
#else
    const bool runs =
        (status.permissions() & std::filesystem::perms::owner_exec) !=
        std::filesystem::perms::none;
#endif
    if (runs) {
      return get_type_icon(MimeType(app_mime_type), result);
    }
  }
  return get_type_icon(type, result);
}

std::span<const std::uint8_t> IconUtils::system_icon_data(
    std::string_view name) {
  for (const SystemIcon& icon : system_icons) {
    if (icon.name == name) {
      return {icon.data, *icon.size};
    }
  }
  return read_icon(name);
}

void IconUtils::set_system_icon_directory(
    const std::filesystem::path& directory) {
  const std::scoped_lock lock(icon_lock());
  if (directory.empty()) {
    icon_directory().reset();
  } else {
    icon_directory() = directory;
  }
}

std::filesystem::path IconUtils::system_icon_directory() {
  {
    const std::scoped_lock lock(icon_lock());
    if (const std::optional<std::filesystem::path>& set = icon_directory();
        set.has_value()) {
      return *set;
    }
  }
  if (const std::optional<std::string> variable =
          ngui::details::environment_variable("NGUI_ICON_DIR")) {
    return ngui::details::path_from_utf8(*variable).value_or(
        std::filesystem::path());
  }
  return {};
}

}  // namespace ngui::gfx
