// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/text/font_text_system.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/private/embedded_fonts.hpp>
#include <libngui/text/private/font_text_system_font.hpp>
#include <libngui/text/private/font_weight.hpp>
#include <libngui/text/private/harfbuzz_holders.hpp>
#include <libngui/text/private/role_fonts.hpp>
#include <libngui/text/text_system.hpp>

#include <hb-ot.h>
#include <hb.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::text {

namespace {

using details::HbBlob;
using details::HbSet;

// The bundled fonts: Noto Sans, Bold and Mono (ids 1 to 3), then the BeOS
// look's Liberation Sans, Bold and Mono (ids 4 to 6). The fonts loaded later
// get the identifiers after them (FontTextSystem::next_id_).
constexpr std::size_t noto_fonts = 3;
constexpr std::size_t bundled_fonts = 6;

// The styles of the bundled fonts, 1 to bundled_fonts.
std::vector<FontFamilyStyle> bundled_styles() {
  return {{.family = "Noto Sans",
           .style = "Regular",
           .font = 1,
           .face = FontFace::regular,
           .fixed = false},
          {.family = "Noto Sans",
           .style = "Bold",
           .font = 2,
           .face = FontFace::bold,
           .fixed = false},
          {.family = "Noto Sans Mono",
           .style = "Regular",
           .font = 3,
           .face = FontFace::regular,
           .fixed = true},
          {.family = "Liberation Sans",
           .style = "Regular",
           .font = 4,
           .face = FontFace::regular,
           .fixed = false},
          {.family = "Liberation Sans",
           .style = "Bold",
           .font = 5,
           .face = FontFace::bold,
           .fixed = false},
          {.family = "Liberation Mono",
           .style = "Regular",
           .font = 6,
           .face = FontFace::regular,
           .fixed = true}};
}

// A name of \a face from its name table, UTF-8; empty if it has none.
std::string face_name(hb_face_t* face, hb_ot_name_id_t id) {
  unsigned int size =
      hb_ot_name_get_utf8(face, id, HB_LANGUAGE_INVALID, nullptr, nullptr);
  if (size == 0) {
    return {};
  }
  std::string name(size + 1, '\0');
  size++;
  (void)hb_ot_name_get_utf8(face, id, HB_LANGUAGE_INVALID, &size, name.data());
  name.resize(size);
  return name;
}

// How a font looks by its OS/2 weight and slant (HarfBuzz's style values),
// as the font sources tell it.
FontFaceFlags face_of(hb_font_t* font) {
  const float weight = hb_style_get_value(font, HB_STYLE_TAG_WEIGHT);
  const float italic = hb_style_get_value(font, HB_STYLE_TAG_ITALIC);
  const bool slanted =
      italic > 0 || hb_style_get_value(font, HB_STYLE_TAG_SLANT_ANGLE) != 0;
  return details::face_of_weight(weight, details::os2_weights, slanted);
}

// Whether a face is monospaced: isFixedPitch of its post table.
bool is_fixed_pitch(const hb_face_t* face) {
  const HbBlob post(hb_face_reference_table(face, HB_TAG('p', 'o', 's', 't')));
  unsigned int length = 0;
  const char* bytes = hb_blob_get_data(post.get(), &length);
  const std::span<const char> data(bytes, length);
  bool fixed = false;
  if (data.size() >= 16) {
    const auto at = [data](std::size_t index) {
      return static_cast<std::uint32_t>(
          static_cast<unsigned char>(data[index]));
    };
    fixed = (at(12) << 24 | at(13) << 16 | at(14) << 8 | at(15)) != 0;
  }
  return fixed;
}

}  // namespace

// A font of the source: listed (with its look) or found as a fallback,
// loaded on first use.
struct FontTextSystem::Known {
  FontLocation location;
  gfx::FontId id = 0;
  std::optional<FontFamilyStyle> look;
  const Font* font = nullptr;
  bool failed = false;
};

FontTextSystem::FontTextSystem() = default;

FontTextSystem::~FontTextSystem() = default;

std::expected<std::unique_ptr<FontTextSystem>, Error>
FontTextSystem::create_bundled(float size) {
  return create(nullptr, size);
}

std::expected<std::unique_ptr<FontTextSystem>, Error> FontTextSystem::create(
    std::unique_ptr<FontSource> fonts, float size) {
  if (!(size > 0) || !std::isfinite(size)) {
    return failure(ErrorCode::invalid_argument,
                   "the font size must be positive and finite");
  }
  std::unique_ptr<FontTextSystem> system(new FontTextSystem());
  system->size_ = size;
  system->source_ = std::move(fonts);
  struct Bundled {
    gfx::FontId id;
    FontRole role;
    std::span<const unsigned char> (*bytes)();
  };
  const auto bundled = std::to_array<Bundled>(
      {{.id = 1, .role = FontRole::plain, .bytes = details::noto_sans_regular},
       {.id = 2, .role = FontRole::bold, .bytes = details::noto_sans_bold},
       {.id = 3,
        .role = FontRole::fixed,
        .bytes = details::noto_sans_mono_regular},
       // the BeOS look's (LookInfo::fonts)
       {.id = 4,
        .role = FontRole::plain,
        .bytes = details::liberation_sans_regular},
       {.id = 5,
        .role = FontRole::bold,
        .bytes = details::liberation_sans_bold},
       {.id = 6,
        .role = FontRole::fixed,
        .bytes = details::liberation_mono_regular}});
  static_assert(std::size(bundled) == bundled_fonts);
  assert(system->next_id_ == bundled_fonts + 1 &&
         "the identifiers of loaded fonts begin after the bundled ones");
  const std::vector<FontFamilyStyle> styles = bundled_styles();
  for (std::size_t i = 0; i < std::size(bundled); i++) {
    const Bundled& entry = bundled.at(i);
    const std::span<const unsigned char> bytes = entry.bytes();
    auto font = std::make_unique<Font>();
    font->file = {
        .id = entry.id, .role = entry.role, .data = std::as_bytes(bytes)};
    font->look = styles[i];
    if (!font->open(HbBlob(hb_blob_create(
                        ngui::details::byte_pointer<char>(bytes.data()),
                        static_cast<unsigned int>(bytes.size()),
                        HB_MEMORY_MODE_READONLY, nullptr, nullptr)),
                    0)) {
      return failure(ErrorCode::bad_data, "a bundled font cannot be read");
    }
    system->fonts_.push_back(std::move(font));
  }
  return system;
}

const FontTextSystem::Font* FontTextSystem::find_font(gfx::FontId id) const {
  const std::scoped_lock lock(lock_);
  for (const std::unique_ptr<Font>& font : fonts_) {
    if (font->file.id == id) {
      return font.get();
    }
  }
  // a font the source listed, not loaded yet
  for (const std::unique_ptr<Known>& known : known_) {
    if (known->id == id) {
      return load_locked(*known);
    }
  }
  return nullptr;
}

const FontTextSystem::Font& FontTextSystem::font(gfx::FontId id) const {
  // an unknown font, or one that cannot be read: the plain one
  const Font* found = find_font(id);
  if (found != nullptr) {
    return *found;
  }
  const std::scoped_lock lock(lock_);
  return *fonts_[0];
}

// The font for the grapheme cluster \a cluster that \a primary lacks:
// the first of the other Noto fonts (that of \a primary's role first) and
// the source's font that has all of it, else the first that has its first
// missing character; nullptr if none has that. A look's bundled font
// (Liberation) so falls back on Noto before the system's fonts.
const FontTextSystem::Font* FontTextSystem::font_for(
    const Font& primary, std::span<const char32_t> cluster) const {
  const auto missing = std::ranges::find_if(
      cluster, [&](char32_t c) { return !primary.has(c); });
  if (missing == cluster.end()) {
    return &primary;
  }

  std::vector<const Font*> candidates;
  {
    const std::scoped_lock lock(lock_);
    for (const bool same_role : {true, false}) {
      for (std::size_t i = 0; i < noto_fonts; i++) {
        const Font* noto = fonts_[i].get();
        if (noto != &primary &&
            (noto->file.role == primary.file.role) == same_role) {
          candidates.push_back(noto);
        }
      }
    }
  }
  if (const Font* found = source_font(primary, *missing)) {
    candidates.push_back(found);
  }

  const Font* partial = nullptr;
  for (const Font* candidate : candidates) {
    if (std::ranges::all_of(cluster,
                            [&](char32_t c) { return candidate->has(c); })) {
      return candidate;
    }
    if (partial == nullptr && candidate->has(*missing)) {
      partial = candidate;
    }
  }
  return partial;
}

// The font the source finds for \a code_point like \a primary, loaded;
// nullptr if there is none or it lacks the character. Asked once per font
// and character.
const FontTextSystem::Font* FontTextSystem::source_font(
    const Font& primary, char32_t code_point) const {
  if (source_ == nullptr) {
    return nullptr;
  }
  const std::pair key(primary.file.id, code_point);
  {
    const std::scoped_lock lock(lock_);
    if (const auto found = fallbacks_.find(key); found != fallbacks_.end()) {
      if (found->second == 0) {
        return nullptr;
      }
      for (const std::unique_ptr<Font>& font : fonts_) {
        if (font->file.id == found->second) {
          return font.get();
        }
      }
      return nullptr;
    }
  }

  // not under the lock: the system may take its time
  const std::optional<FontLocation> location =
      source_->fallback(code_point, primary.look);
  const Font* font = location.has_value() ? load(*location) : nullptr;
  if (font != nullptr && !font->has(code_point)) {
    font = nullptr;
  }
  const std::scoped_lock lock(lock_);
  fallbacks_[key] = font != nullptr ? font->file.id : 0;
  return font;
}

// The font at \a location, loaded on first use; nullptr if it cannot be
// read.
const FontTextSystem::Font* FontTextSystem::load(
    const FontLocation& location) const {
  const std::scoped_lock lock(lock_);
  return load_locked(known_locked(location));
}

// The entry of \a location, with the next free FontId if it is new.
FontTextSystem::Known& FontTextSystem::known_locked(
    const FontLocation& location) const {
  for (const std::unique_ptr<Known>& known : known_) {
    if (known->location == location) {
      return *known;
    }
  }
  auto known = std::make_unique<Known>();
  known->location = location;
  known->id = next_id_++;
  known_.push_back(std::move(known));
  return *known_.back();
}

// Adds \a font (opened, with its face index) under the family and style of
// its name table, unless a font has them.
std::expected<FontFamilyStyle, Error> FontTextSystem::add(
    std::unique_ptr<Font> font) const {
  std::string family =
      face_name(font->face.get(), HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY);
  if (family.empty()) {
    family = face_name(font->face.get(), HB_OT_NAME_ID_FONT_FAMILY);
  }
  std::string style =
      face_name(font->face.get(), HB_OT_NAME_ID_TYPOGRAPHIC_SUBFAMILY);
  if (style.empty()) {
    style = face_name(font->face.get(), HB_OT_NAME_ID_FONT_SUBFAMILY);
  }
  if (family.empty()) {
    return failure(ErrorCode::bad_data, "the font has no family name");
  }
  if (style.empty()) {
    style = "Regular";
  }
  const FontFaceFlags face = face_of(font->font.get());
  const bool fixed = is_fixed_pitch(font->face.get());

  (void)styles();
  const std::scoped_lock lock(lock_);
  const std::pair key(family, style);
  if (style_index_.contains(key)) {
    return failure(ErrorCode::already_exists,
                   "a font of this family and style exists");
  }
  const gfx::FontId id = next_id_++;
  unsigned int length = 0;
  const char* data = hb_blob_get_data(font->blob.get(), &length);
  font->file = {.id = id,
                .role = FontRole::plain,
                .data = std::as_bytes(std::span(data, length)),
                .face_index = font->file.face_index};
  font->look = {.family = std::move(family),
                .style = std::move(style),
                .font = id,
                .face = face,
                .fixed = fixed};
  FontFamilyStyle look = font->look;
  fonts_.push_back(std::move(font));
  style_index_.emplace(key, styles_.size());
  styles_.push_back(look);
  added_.push_back(id);
  system_roles_for_.reset();
  return look;
}

// The font of \a known, loaded now if it is not yet; nullptr if it cannot
// be read (and is not tried again).
const FontTextSystem::Font* FontTextSystem::load_locked(Known& known) const {
  if (known.font != nullptr || known.failed) {
    return known.font;
  }

  // HarfBuzz maps the file (and reads UTF-8 paths under Windows too)
  auto font = std::make_unique<Font>();
  if (!font->open(
          HbBlob(hb_blob_create_from_file_or_fail(known.location.path.c_str())),
          known.location.face_index)) {
    known.failed = true;
    return nullptr;
  }
  unsigned int length = 0;
  const char* data = hb_blob_get_data(font->blob.get(), &length);
  font->file = {.id = known.id,
                .role = FontRole::plain,
                .data = std::as_bytes(std::span(data, length)),
                .face_index = known.location.face_index};
  if (known.look.has_value()) {
    font->look = *known.look;
  } else {
    // found as a fallback: named after its name table
    std::string family =
        face_name(font->face.get(), HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY);
    if (family.empty()) {
      family = face_name(font->face.get(), HB_OT_NAME_ID_FONT_FAMILY);
    }
    std::string style =
        face_name(font->face.get(), HB_OT_NAME_ID_TYPOGRAPHIC_SUBFAMILY);
    if (style.empty()) {
      style = face_name(font->face.get(), HB_OT_NAME_ID_FONT_SUBFAMILY);
    }
    font->look = {.family = std::move(family),
                  .style = std::move(style),
                  .font = known.id,
                  .face = FontFace::regular,
                  .fixed = false};
  }
  fonts_.push_back(std::move(font));
  known.font = fonts_.back().get();
  return known.font;
}

// The styles: the bundled ones, then those of \a listed that are not
// bundled, each with its FontId (loaded when it is used).
void FontTextSystem::list_locked(std::vector<SourceFont> listed) const {
  styles_ = bundled_styles();
  for (SourceFont& font : listed) {
    const std::pair key(font.family, font.style);
    if (style_index_.contains(key) ||
        std::ranges::any_of(styles_, [&](const FontFamilyStyle& style) {
          return style.family == font.family && style.style == font.style;
        })) {
      continue;
    }
    Known& known = known_locked(font.location);
    known.look = FontFamilyStyle{.family = font.family,
                                 .style = font.style,
                                 .font = known.id,
                                 .face = font.face,
                                 .fixed = font.fixed};
    style_index_.emplace(key, styles_.size());
    styles_.push_back(*known.look);
  }
  for (std::size_t i = 0; i < bundled_fonts; i++) {
    style_index_.emplace(std::pair(styles_[i].family, styles_[i].style), i);
  }
  listed_ = true;
}

namespace {

// HarfBuzz's draw callbacks into a gfx::Path, scaled from font units (y up)
// to pixels (y down).
struct OutlineDrawing {
  gfx::Path path;
  float scale{};

  [[nodiscard]] gfx::Point at(float x, float y) const {
    return {x * scale, -y * scale};
  }
};

void move_to(hb_draw_funcs_t* /*unused*/, void* data,
             hb_draw_state_t* /*unused*/, float x, float y, void* /*unused*/) {
  auto* drawing = static_cast<OutlineDrawing*>(data);
  drawing->path.move_to(drawing->at(x, y));
}

void line_to(hb_draw_funcs_t* /*unused*/, void* data,
             hb_draw_state_t* /*unused*/, float x, float y, void* /*unused*/) {
  auto* drawing = static_cast<OutlineDrawing*>(data);
  drawing->path.line_to(drawing->at(x, y));
}

// A quadratic curve is the cubic one with its control points two thirds of
// the way from the ends to the quadratic control point.
void quadratic_to(hb_draw_funcs_t* /*unused*/, void* data,
                  // HarfBuzz gives the signature.
                  // NOLINTNEXTLINE(misc-const-correctness)
                  hb_draw_state_t* state, float control_x, float control_y,
                  float x, float y, void* /*unused*/) {
  auto* drawing = static_cast<OutlineDrawing*>(data);
  constexpr float two_thirds = 2.0F / 3.0F;
  const float start_x = state->current_x;
  const float start_y = state->current_y;
  drawing->path.cubic_to(
      drawing->at(start_x + (two_thirds * (control_x - start_x)),
                  start_y + (two_thirds * (control_y - start_y))),
      drawing->at(x + (two_thirds * (control_x - x)),
                  y + (two_thirds * (control_y - y))),
      drawing->at(x, y));
}

void cubic_to(hb_draw_funcs_t* /*unused*/, void* data,
              hb_draw_state_t* /*unused*/, float control1_x, float control1_y,
              float control2_x, float control2_y, float x, float y,
              void* /*unused*/) {
  auto* drawing = static_cast<OutlineDrawing*>(data);
  drawing->path.cubic_to(drawing->at(control1_x, control1_y),
                         drawing->at(control2_x, control2_y),
                         drawing->at(x, y));
}

void close_path(hb_draw_funcs_t* /*unused*/, void* data,
                hb_draw_state_t* /*unused*/, void* /*unused*/) {
  static_cast<OutlineDrawing*>(data)->path.close();
}

// The callbacks, made once and never freed (immutable, shared by threads).
hb_draw_funcs_t* outline_funcs() {
  static hb_draw_funcs_t* const funcs = [] {
    hb_draw_funcs_t* made = hb_draw_funcs_create();
    hb_draw_funcs_set_move_to_func(made, move_to, nullptr, nullptr);
    hb_draw_funcs_set_line_to_func(made, line_to, nullptr, nullptr);
    hb_draw_funcs_set_quadratic_to_func(made, quadratic_to, nullptr, nullptr);
    hb_draw_funcs_set_cubic_to_func(made, cubic_to, nullptr, nullptr);
    hb_draw_funcs_set_close_path_func(made, close_path, nullptr, nullptr);
    hb_draw_funcs_make_immutable(made);
    return made;
  }();
  return funcs;
}

}  // namespace

std::optional<gfx::Path> FontTextSystem::glyph_outline(gfx::FontId id,
                                                       std::uint32_t glyph,
                                                       float size_px) const {
  const Font* font = find_font(id);
  if (font == nullptr || glyph >= hb_face_get_glyph_count(font->face.get()) ||
      !(size_px > 0)) {
    return std::nullopt;
  }
  OutlineDrawing drawing{.path = {}, .scale = size_px / font->units_per_em};
  hb_font_draw_glyph(font->font.get(), glyph, outline_funcs(), &drawing);
  return std::move(drawing.path);
}

gfx::Rect FontTextSystem::do_font_bounds(const FontSpec& spec) const {
  const Font* font = find_font(spec.font);
  if (font == nullptr) {
    return TextSystem::do_font_bounds(spec);
  }

  // "head": xMin, yMin, xMax, yMax as big-endian int16 at byte 36 (the
  // font units, y up)
  const HbBlob head(
      hb_face_reference_table(font->face.get(), HB_TAG('h', 'e', 'a', 'd')));
  unsigned int length = 0;
  const char* bytes = hb_blob_get_data(head.get(), &length);
  const std::span<const char> data(bytes, length);
  gfx::Rect bounds = TextSystem::do_font_bounds(spec);
  if (data.size() >= 44) {
    const auto value = [data](std::size_t at) {
      const auto high = static_cast<std::uint8_t>(data[at]);
      const auto low = static_cast<std::uint8_t>(data[at + 1]);
      return static_cast<float>(static_cast<std::int16_t>(
          static_cast<std::uint16_t>((high << 8) | low)));
    };
    const float scale = spec.size / font->units_per_em;
    bounds = {value(36) * scale, -value(42) * scale, value(40) * scale,
              -value(38) * scale};
  }
  return bounds;
}

std::vector<FontFamilyStyle> FontTextSystem::styles() const {
  {
    const std::scoped_lock lock(lock_);
    if (listed_) {
      return styles_;
    }
  }
  // not under the lock: listing the system's fonts takes its time
  std::vector<SourceFont> listed;
  if (source_ != nullptr) {
    listed = source_->list();
  }
  const std::scoped_lock lock(lock_);
  if (!listed_) {
    list_locked(std::move(listed));
  }
  return styles_;
}

std::optional<FontFamilyStyle> FontTextSystem::style(
    std::string_view family, std::string_view style) const {
  {
    const std::scoped_lock lock(lock_);
    if (listed_) {
      const auto found =
          style_index_.find(std::pair(std::string(family), std::string(style)));
      if (found == style_index_.end()) {
        return std::nullopt;
      }
      return styles_[found->second];
    }
  }
  (void)styles();
  return this->style(family, style);
}

std::optional<FontFamilyStyle> FontTextSystem::style_of(
    gfx::FontId font) const {
  {
    const std::scoped_lock lock(lock_);
    const auto found = std::ranges::find(styles_, font, &FontFamilyStyle::font);
    if (found != styles_.end()) {
      return *found;
    }
    if (listed_) {
      return std::nullopt;
    }
  }
  (void)styles();
  return style_of(font);
}

namespace {

// How far a style is from the upright one of normal width that a role wants;
// std::nullopt for one that cannot stand for it.
std::optional<int> distance(const FontFamilyStyle& style, bool bold) {
  if (style.face.has(FontFace::italic) || style.face.has(FontFace::condensed) ||
      style.face.has(FontFace::bold) != bold) {
    return std::nullopt;
  }
  if (style.style == (bold ? "Bold" : "Regular")) {
    return 0;
  }
  const bool other_weight =
      style.face.has(FontFace::light) || style.face.has(FontFace::heavy);
  return other_weight ? 2 : 1;
}

// The style of \a family for the plain or the bold role; 0 for none.
gfx::FontId upright_style(const std::vector<FontFamilyStyle>& styles,
                          std::string_view family, bool bold) {
  gfx::FontId font = 0;
  int nearest = std::numeric_limits<int>::max();
  for (const FontFamilyStyle& style : styles) {
    if (style.family != family) {
      continue;
    }
    const std::optional<int> away = distance(style, bold);
    if (away.has_value() && *away < nearest) {
      nearest = *away;
      font = style.font;
    }
  }
  return font;
}

// The font \a name names, a family with or without a style after it, for the
// plain role, or the bold style of its family; 0 for none.
gfx::FontId named_font(const std::vector<FontFamilyStyle>& styles,
                       std::string_view name, bool bold) {
  // the longest family first: "Noto Sans Mono" is no "Noto Sans"
  for (std::size_t end = name.size(); end != 0;) {
    const std::string_view family = name.substr(0, end);
    if (std::ranges::find(styles, family, &FontFamilyStyle::family) !=
        styles.end()) {
      if (end < name.size() && !bold) {
        const auto named =
            std::ranges::find_if(styles, [&](const FontFamilyStyle& style) {
              return style.family == family &&
                     style.style == name.substr(end + 1);
            });
        if (named != styles.end()) {
          return named->font;
        }
      }
      return upright_style(styles, family, bold);
    }
    const std::size_t space = family.rfind(' ');
    end = space == std::string_view::npos ? 0 : space;
  }
  return 0;
}

}  // namespace

// The desktop's font for \a role, whose names are \a plain and \a fixed; 0 if
// there is no name or no such font.
gfx::FontId FontTextSystem::system_role_font(FontRole role,
                                             const std::string& plain,
                                             const std::string& fixed) const {
  const auto index = static_cast<std::size_t>(role);
  const std::pair system(plain, fixed);
  {
    const std::scoped_lock lock(lock_);
    if (system_roles_for_ == system) {
      return system_roles_.at(index);
    }
  }
  // not under the lock, as styles() takes it
  const std::vector<FontFamilyStyle> known = styles();
  const std::array<gfx::FontId, 3> found = {named_font(known, plain, false),
                                            named_font(known, plain, true),
                                            named_font(known, fixed, false)};
  const std::scoped_lock lock(lock_);
  system_roles_for_ = system;
  system_roles_ = found;
  return found.at(index);
}

FontSpec FontTextSystem::role_font(FontRole role) const {
  gfx::FontId font = 1;
  if (role == FontRole::bold) {
    font = 2;
  } else if (role == FontRole::fixed) {
    font = 3;
  }
  // the current look's font of the role, if the text system bundles it
  // (LookInfo::fonts)
  const std::shared_ptr<const details::RoleFonts> fonts = details::role_fonts();
  // the desktop's before it, where the application wants it
  if (fonts->system != details::SystemRoleFonts{}) {
    if (const gfx::FontId system =
            system_role_font(role, fonts->system.plain, fonts->system.fixed);
        system != 0) {
      return {.font = system, .size = size_};
    }
  }
  const details::RoleFont* wanted = &fonts->plain;
  if (role == FontRole::bold) {
    wanted = &fonts->bold;
  } else if (role == FontRole::fixed) {
    wanted = &fonts->fixed;
  }
  if (!wanted->family.empty()) {
    static const std::vector<FontFamilyStyle> styles = bundled_styles();
    for (const FontFamilyStyle& style : styles) {
      if (style.family == wanted->family && style.style == wanted->style) {
        font = style.font;
        break;
      }
    }
  }
  return {.font = font, .size = size_};
}

std::vector<FontFile> FontTextSystem::fonts() const {
  const std::scoped_lock lock(lock_);
  std::vector<FontFile> files;
  files.reserve(fonts_.size());
  for (const std::unique_ptr<Font>& font : fonts_) {
    files.push_back(font->file);
  }
  return files;
}

std::optional<std::vector<CodePointRange>> FontTextSystem::code_points(
    gfx::FontId font) const {
  // NewGUI: an unknown font is std::nullopt, as for glyph_outline(); the
  // plain font's answered for it (API consistency analysis 2026-12-16T15-02-14,
  // finding 38)
  const Font* found = find_font(font);
  if (found == nullptr) {
    return std::nullopt;
  }
  const HbSet set(hb_set_create());
  hb_face_collect_unicodes(found->face.get(), set.get());
  std::vector<CodePointRange> ranges;
  hb_codepoint_t first = HB_SET_VALUE_INVALID;
  hb_codepoint_t last = HB_SET_VALUE_INVALID;
  while (hb_set_next_range(set.get(), &first, &last) != 0) {
    ranges.push_back({.first = static_cast<char32_t>(first),
                      .last = static_cast<char32_t>(last)});
  }
  return ranges;
}

std::expected<FontFamilyStyle, Error> FontTextSystem::add_font(
    const std::filesystem::path& file, std::uint32_t face_index) const {
  // HarfBuzz maps the file (and reads UTF-8 paths under Windows too)
  HbBlob blob(hb_blob_create_from_file_or_fail(
      ngui::details::byte_pointer<char>(file.u8string().c_str())));
  if (blob == nullptr) {
    // NewGUI: io_error for a file that cannot be read, as everywhere (ADR-138)
    return failure(ErrorCode::io_error, "the font file cannot be read");
  }
  auto font = std::make_unique<Font>();
  // a named instance has no name of its own here: add() reads the file's
  if (face_index > 0xffffU || !font->open(std::move(blob), face_index)) {
    return failure(ErrorCode::bad_data, "no font at this index of the file");
  }
  font->file.face_index = face_index;
  return add(std::move(font));
}

std::expected<FontFamilyStyle, Error> FontTextSystem::add_font(
    std::span<const std::byte> data, std::uint32_t face_index) const {
  if (data.empty() || data.size() > std::numeric_limits<unsigned int>::max()) {
    return failure(ErrorCode::bad_data, "no font in these bytes");
  }
  // a copy, freed with the blob: the caller's bytes may go
  auto copy =
      std::make_unique<std::vector<std::byte>>(data.begin(), data.end());
  // read before the blob takes the copy over: arguments come in any order
  const char* bytes = ngui::details::byte_pointer<char>(copy->data());
  const auto length = static_cast<unsigned int>(copy->size());
  HbBlob blob(hb_blob_create(
      bytes, length, HB_MEMORY_MODE_READONLY, copy.release(), [](void* owned) {
        const std::unique_ptr<std::vector<std::byte>> taken(
            static_cast<std::vector<std::byte>*>(owned));
      }));
  auto font = std::make_unique<Font>();
  // a named instance has no name of its own here: add() reads the file's
  if (face_index > 0xffffU || !font->open(std::move(blob), face_index)) {
    return failure(ErrorCode::bad_data, "no font at this index of the bytes");
  }
  font->file.face_index = face_index;
  return add(std::move(font));
}

std::expected<void, Error> FontTextSystem::remove_font(
    std::string_view family, std::string_view style) const {
  (void)styles();
  const std::scoped_lock lock(lock_);
  const auto found =
      style_index_.find(std::pair(std::string(family), std::string(style)));
  if (found == style_index_.end() ||
      std::ranges::find(added_, styles_[found->second].font) == added_.end()) {
    return failure(ErrorCode::not_found,
                   "no font added with this family and style");
  }
  std::erase(added_, styles_[found->second].font);
  styles_.erase(styles_.begin() + static_cast<std::ptrdiff_t>(found->second));
  style_index_.clear();
  for (std::size_t i = 0; i < styles_.size(); i++) {
    style_index_.emplace(std::pair(styles_[i].family, styles_[i].style), i);
  }
  return {};
}

}  // namespace ngui::text
