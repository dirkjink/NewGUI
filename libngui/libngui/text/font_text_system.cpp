/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/font_text_system.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/private/embedded_fonts.hpp>
#include <libngui/text/private/truncate_string.hpp>
#include <libngui/text/text_system.hpp>

#include <SheenBidi/SheenBidi.h>
#include <graphemebreak.h>
#include <hb-ot.h>
#include <hb.h>
#include <linebreak.h>
#include <unibreakbase.h>
#include <wordbreak.h>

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

// The bundled fonts: Noto Sans, Bold and Mono (ids 1 to 3), then the BeOS
// look's Liberation Sans, Bold and Mono (ids 4 to 6). The fonts loaded later
// get the identifiers after them (FontTextSystem::next_id_).
constexpr std::size_t noto_fonts = 3;
constexpr std::size_t bundled_fonts = 6;

// A code point of a text and the byte it begins at.
struct CodePoint {
  char32_t value;
  std::size_t offset;
};

// A HarfBuzz object, released by its destroy function.
template <auto Destroy>
struct HbRelease {
  template <typename T>
  void operator()(T* object) const {
    Destroy(object);
  }
};
using HbBlob = std::unique_ptr<hb_blob_t, HbRelease<&hb_blob_destroy>>;
using HbBuffer = std::unique_ptr<hb_buffer_t, HbRelease<&hb_buffer_destroy>>;
using HbFace = std::unique_ptr<hb_face_t, HbRelease<&hb_face_destroy>>;
using HbFont = std::unique_ptr<hb_font_t, HbRelease<&hb_font_destroy>>;
using HbSet = std::unique_ptr<hb_set_t, HbRelease<&hb_set_destroy>>;

// The UTF-8 decoding HarfBuzz does: the code points of \a text, invalid
// bytes as U+FFFD.
std::vector<CodePoint> decoded_code_points(std::string_view text) {
  std::vector<CodePoint> code_points;
  const HbBuffer buffer(hb_buffer_create());
  hb_buffer_add_utf8(buffer.get(), text.data(), static_cast<int>(text.size()),
                     0, static_cast<int>(text.size()));
  unsigned int count = 0;
  const hb_glyph_info_t* infos =
      hb_buffer_get_glyph_infos(buffer.get(), &count);
  code_points.reserve(count);
  for (const hb_glyph_info_t& info : std::span(infos, count)) {
    code_points.push_back(
        {static_cast<char32_t>(info.codepoint), info.cluster});
  }
  return code_points;
}

// Characters a font need not have: control characters and Unicode's
// default ignorables (joiners, variation selectors, format characters),
// which HarfBuzz hides without a glyph.
bool ignorable(char32_t c) {
  return c < 0x20 || (c >= 0x7f && c <= 0x9f) || c == 0xad || c == 0x34f ||
         c == 0x61c || (c >= 0x115f && c <= 0x1160) ||
         (c >= 0x17b4 && c <= 0x17b5) || (c >= 0x180b && c <= 0x180f) ||
         (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) ||
         (c >= 0x2060 && c <= 0x206f) || c == 0x3164 ||
         (c >= 0xfe00 && c <= 0xfe0f) || c == 0xfeff || c == 0xffa0 ||
         (c >= 0xfff0 && c <= 0xfff8) || (c >= 0x1bca0 && c <= 0x1bca3) ||
         (c >= 0x1d173 && c <= 0x1d17a) || (c >= 0xe0000 && c <= 0xe0fff);
}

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

// Whether \a text may have a character of a right-to-left script or a
// control that makes text right to left; otherwise the bidirectional
// algorithm leaves it left to right, and it is not needed. By the bytes
// that begin such characters in UTF-8, so that malformed text cannot hide
// one (a decoder that loses step could): U+0580 to U+08FF, U+F000 to
// U+FFFF (the presentation forms), U+10000 to U+13FFF and U+1E000 to
// U+1EFFF, RLM, RLE, RLO and RLI. A false yes only costs time.
bool has_right_to_left(std::string_view text) {
  const auto byte = [&](std::size_t i) -> unsigned char {
    return i < text.size() ? static_cast<unsigned char>(text[i]) : 0;
  };
  for (std::size_t i = 0; i < text.size(); i++) {
    const unsigned char lead = byte(i);
    if (lead < 0xd6) {
      continue;
    }
    if (lead <= 0xdf || lead == 0xef) {
      return true;
    }
    if (lead == 0xe0 && byte(i + 1) >= 0xa0 && byte(i + 1) <= 0xa3) {
      return true;
    }
    if (lead == 0xf0 && (byte(i + 1) == 0x90 || byte(i + 1) == 0x9e)) {
      return true;
    }
    if (lead == 0xe2 && byte(i + 1) == 0x80 &&
        (byte(i + 2) == 0x8f || byte(i + 2) == 0xab || byte(i + 2) == 0xae)) {
      return true;
    }
    if (lead == 0xe2 && byte(i + 1) == 0x81 && byte(i + 2) == 0xa7) {
      return true;
    }
  }
  return false;
}

// The bidirectional types (UAX #9, SheenBidi) of a text in UTF-8, found once
// for all of its paragraphs. The text must outlive this object.
class BidiText {
 public:
  explicit BidiText(std::string_view text)
      : sequence_{SBStringEncodingUTF8, text.data(), text.size()},
        algorithm_(SBAlgorithmCreate(&sequence_)),
        size_(text.size()) {}

  ~BidiText() {
    if (algorithm_ != nullptr) {
      SBAlgorithmRelease(algorithm_);
    }
  }

  BidiText(const BidiText&) = delete;
  BidiText& operator=(const BidiText&) = delete;
  BidiText(BidiText&&) = delete;
  BidiText& operator=(BidiText&&) = delete;

  // The paragraph that begins at \a start, for its owner to release; nullptr
  // if there is none.
  [[nodiscard]] SBParagraphRef create_paragraph(std::size_t start) const {
    return algorithm_ != nullptr && start < size_
               ? SBAlgorithmCreateParagraph(algorithm_, start, size_ - start,
                                            SBLevelDefaultLTR)
               : nullptr;
  }

 private:
  SBCodepointSequence sequence_;
  SBAlgorithmRef algorithm_;
  std::size_t size_;
};

// The bidirectional algorithm over the first paragraph of a BidiText from
// an offset, and lines of it.
class Bidi {
 public:
  Bidi(const BidiText& text, std::size_t paragraph_start)
      : paragraph_(text.create_paragraph(paragraph_start)) {}

  ~Bidi() {
    if (paragraph_ != nullptr) {
      SBParagraphRelease(paragraph_);
    }
  }

  Bidi(const Bidi&) = delete;
  Bidi& operator=(const Bidi&) = delete;
  Bidi(Bidi&&) = delete;
  Bidi& operator=(Bidi&&) = delete;

  // The offset after the paragraph (its separator included).
  [[nodiscard]] std::size_t paragraph_end() const {
    return paragraph_ != nullptr ? SBParagraphGetOffset(paragraph_) +
                                       SBParagraphGetLength(paragraph_)
                                 : 0;
  }

  [[nodiscard]] bool right_to_left() const {
    return paragraph_ != nullptr &&
           (SBParagraphGetBaseLevel(paragraph_) & 1) != 0;
  }

  // The runs of the line from \a start to \a end in visual order; empty
  // if the line is not in the paragraph.
  [[nodiscard]] std::vector<DirectionRun> line(std::size_t start,
                                               std::size_t end) const {
    std::vector<DirectionRun> runs;
    if (paragraph_ == nullptr || end <= start) {
      return runs;
    }
    const SBLineRef line =
        SBParagraphCreateLine(paragraph_, start, end - start);
    if (line == nullptr) {
      return runs;
    }
    for (const SBRun& item :
         std::span(SBLineGetRunsPtr(line), SBLineGetRunCount(line))) {
      runs.push_back({item.offset, item.offset + item.length,
                      (item.level & 1) != 0 ? TextDirection::right_to_left
                                            : TextDirection::left_to_right});
    }
    SBLineRelease(line);
    return runs;
  }

 private:
  SBParagraphRef paragraph_;
};

// \a paragraph as SheenBidi reads it as one paragraph. UAX #9 ends a
// paragraph at the information separators U+001C to U+001E too (class B),
// a layout only where a line must end (UAX #14 breaks no line after them),
// so they stand inside the paragraphs it asks about. SheenBidi analyzed the
// text up to the first of them only, and a line past it had no order. Here
// they become U+001F, their neighbor of class S: a segment separator, which
// takes the paragraph's level as they do (rule L1) and ends nothing. The
// offsets stay. \a storage holds a changed copy.
std::string_view as_one_paragraph(std::string_view paragraph,
                                  std::string& storage) {
  const auto ends_paragraph = [](char c) { return c >= 0x1c && c <= 0x1e; };
  if (std::ranges::none_of(paragraph, ends_paragraph)) {
    return paragraph;
  }
  storage.assign(paragraph);
  std::ranges::replace_if(storage, ends_paragraph, '\x1f');
  return storage;
}

// The paragraph that visual_runs() or paragraph_direction() was asked about
// last on this thread, with its analysis. A layout asks for each line of a
// paragraph in turn, and the analysis of the whole paragraph is the same for
// all of them; made anew for every line, the cost of a long paragraph with
// right-to-left text grew with the square of its length. The paragraph is
// kept as a copy and compared by its bytes: at the same address the caller
// may have another text by now.
class AnalyzedParagraph {
 public:
  [[nodiscard]] bool holds(std::string_view paragraph) const {
    return bidi_ != nullptr && text_ == paragraph;
  }

  // The analysis of \a paragraph, made if it is not the one held.
  [[nodiscard]] const Bidi& of(std::string_view paragraph) {
    if (!holds(paragraph)) {
      bidi_.reset();
      types_.reset();
      separated_.clear();
      text_.assign(paragraph);
      types_ = std::make_unique<BidiText>(as_one_paragraph(text_, separated_));
      bidi_ = std::make_unique<Bidi>(*types_, 0);
    }
    return *bidi_;
  }

 private:
  // the paragraph, and what as_one_paragraph() made of it, if it differs;
  // declared before what reads them
  std::string text_;
  std::string separated_;
  std::unique_ptr<BidiText> types_;
  std::unique_ptr<Bidi> bidi_;
};

AnalyzedParagraph& analyzed_paragraph() {
  thread_local AnalyzedParagraph value;
  return value;
}

void init_unibreak() {
  static std::once_flag initialized;
  std::call_once(initialized, [] {
    init_linebreak();
    init_wordbreak();
    init_graphemebreak();
  });
}

// \a text as libunibreak may read it. Its decoder takes a lead byte and the
// bytes after it as one character without looking at them, so a lead byte
// without its continuation bytes swallowed what follows, a line break too
// (open question Q3 of the defect analysis of 2026-11-30). Such a lead byte
// becomes 0xFF, which libunibreak reads as a character of its own, a letter
// as U+FFFD would be; the offsets stay. \a storage holds a changed copy.
std::string_view for_unibreak(std::string_view text, std::string& storage) {
  const auto is_continuation = [&](std::size_t i) {
    return i < text.size() &&
           (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80;
  };
  for (std::size_t i = 0; i < text.size(); i++) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0xc2 || lead > 0xf4) {
      continue;
    }
    std::size_t length = 4;
    if (lead < 0xe0) {
      length = 2;
    } else if (lead < 0xf0) {
      length = 3;
    }
    std::size_t next = 1;
    while (next < length && is_continuation(i + next)) {
      next++;
    }
    if (next == length) {
      i += length - 1;
      continue;
    }
    if (storage.empty()) {
      storage.assign(text);
    }
    storage[i] = '\xff';
  }
  return storage.empty() ? text : std::string_view(storage);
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
  FontFaceFlags face;
  if (weight >= 800) {
    face |= FontFace::heavy;
  } else if (weight >= 600) {
    face |= FontFace::bold;
  } else if (weight <= 300) {
    face |= FontFace::light;
  }
  if (italic > 0 || hb_style_get_value(font, HB_STYLE_TAG_SLANT_ANGLE) != 0) {
    face |= FontFace::italic;
  }
  if (face.is_empty()) {
    face = FontFace::regular;
  }
  return face;
}

// Whether a face is monospaced: isFixedPitch of its post table.
bool is_fixed_pitch(hb_face_t* face) {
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

// One font: HarfBuzz's face and font over the embedded bytes or a mapped
// file, scaled to font units (the sizes are applied when measuring).
struct FontTextSystem::Font {
  FontFile file;
  FontFamilyStyle look;
  // Destroyed in reverse order: the font, the face, the blob.
  HbBlob blob;
  HbFace face;
  HbFont font;
  float units_per_em = 1000;

  // HarfBuzz's objects over face \a index of \a font_blob, which it takes
  // over; false if it is no font there.
  bool open(HbBlob font_blob, unsigned int index) {
    blob = std::move(font_blob);
    if (blob == nullptr || index >= hb_face_count(blob.get())) {
      return false;
    }
    face.reset(hb_face_create(blob.get(), index));
    const unsigned int units = hb_face_get_upem(face.get());
    if (hb_face_get_glyph_count(face.get()) == 0 || units == 0) {
      return false;
    }
    units_per_em = static_cast<float>(units);
    font.reset(hb_font_create(face.get()));
    hb_font_set_scale(font.get(), static_cast<int>(units),
                      static_cast<int>(units));
    hb_font_make_immutable(font.get());
    return true;
  }

  [[nodiscard]] bool has(char32_t code_point) const {
    hb_codepoint_t glyph = 0;
    return ignorable(code_point) ||
           (hb_font_get_nominal_glyph(font.get(), code_point, &glyph) != 0);
  }
};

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
  if (!(size > 0)) {
    return failure(ErrorCode::invalid_argument,
                   "the font size must be positive");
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
      {{.id = 1, .role = FontRole::plain, .bytes = embedded::noto_sans_regular},
       {.id = 2, .role = FontRole::bold, .bytes = embedded::noto_sans_bold},
       {.id = 3,
        .role = FontRole::fixed,
        .bytes = embedded::noto_sans_mono_regular},
       // the BeOS look's (LookInfo::fonts)
       {.id = 4,
        .role = FontRole::plain,
        .bytes = embedded::liberation_sans_regular},
       {.id = 5,
        .role = FontRole::bold,
        .bytes = embedded::liberation_sans_bold},
       {.id = 6,
        .role = FontRole::fixed,
        .bytes = embedded::liberation_mono_regular}});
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

// The stretches of \a text by font: their ends (byte offsets) and fonts.
// A grapheme cluster stays in one font.
std::vector<std::pair<std::size_t, const FontTextSystem::Font*>>
FontTextSystem::itemize(std::string_view text, const Font& primary) const {
  const std::vector<CodePoint> code_points = decoded_code_points(text);
  if (std::ranges::all_of(code_points, [&](const CodePoint& c) {
        return primary.has(c.value);
      })) {
    return {{text.size(), &primary}};
  }

  init_unibreak();
  std::vector<char> breaks(text.size(), GRAPHEMEBREAK_NOBREAK);
  std::string storage;
  const std::string_view readable = for_unibreak(text, storage);
  set_graphemebreaks_utf8(ngui::details::bytes_of<utf8_t>(readable).data(),
                          readable.size(), nullptr, breaks.data());
  const auto begins_cluster = [&](std::size_t offset) {
    return offset == 0 || breaks[offset - 1] != GRAPHEMEBREAK_NOBREAK;
  };

  std::vector<std::pair<std::size_t, const Font*>> pieces;
  std::vector<char32_t> cluster;
  const auto close = [&](std::size_t end) {
    if (cluster.empty()) {
      return;
    }
    const Font* font = font_for(primary, cluster);
    if (font == nullptr) {
      font = &primary;
    }
    if (!pieces.empty() && pieces.back().second == font) {
      pieces.back().first = end;
    } else {
      pieces.emplace_back(end, font);
    }
    cluster.clear();
  };
  for (const CodePoint& code_point : code_points) {
    if (code_point.offset > 0 && begins_cluster(code_point.offset)) {
      close(code_point.offset);
    }
    cluster.push_back(code_point.value);
  }
  close(text.size());
  return pieces;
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
  const Font* font = nullptr;
  {
    const std::scoped_lock lock(lock_);
    for (const std::unique_ptr<Font>& loaded : fonts_) {
      if (loaded->file.id == spec.font) {
        font = loaded.get();
      }
    }
    for (const std::unique_ptr<Known>& known : known_) {
      if (font == nullptr && known->id == spec.font) {
        font = load_locked(*known);
      }
    }
  }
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

FontSpec FontTextSystem::role_font(FontRole role) const {
  gfx::FontId font = 1;
  if (role == FontRole::bold) {
    font = 2;
  } else if (role == FontRole::fixed) {
    font = 3;
  }
  // the current look's font of the role, if the text system bundles it
  // (LookInfo::fonts)
  if (const std::shared_ptr<const look::ControlLook> look =
          look::LookRegistry::get_default().current()) {
    const look::LookFonts& fonts = look->info().fonts;
    const look::LookFont* wanted_font = &fonts.plain;
    if (role == FontRole::bold) {
      wanted_font = &fonts.bold;
    } else if (role == FontRole::fixed) {
      wanted_font = &fonts.fixed;
    }
    const look::LookFont& wanted = *wanted_font;
    if (!wanted.family.empty()) {
      static const std::vector<FontFamilyStyle> styles = bundled_styles();
      for (const FontFamilyStyle& style : styles) {
        if (style.family == wanted.family && style.style == wanted.style) {
          font = style.font;
          break;
        }
      }
    }
  }
  return {.font = font, .size = size_};
}

float FontTextSystem::font_size(FontRole /*role*/) const { return size_; }

FontHeight FontTextSystem::height(FontRole role) const {
  return do_height(role_font(role));
}

FontHeight FontTextSystem::do_height(const FontSpec& spec) const {
  const Font& face = font(spec.font);
  hb_font_extents_t extents{};
  hb_font_get_h_extents(face.font.get(), &extents);
  const float scale = spec.size / face.units_per_em;
  return {.ascent = static_cast<float>(extents.ascender) * scale,
          .descent = -static_cast<float>(extents.descender) * scale,
          .leading = static_cast<float>(extents.line_gap) * scale};
}

ShapedText FontTextSystem::shape(std::string_view text, FontRole role) const {
  return do_shape(text, role_font(role));
}

ShapedText FontTextSystem::do_shape(std::string_view text,
                                    const FontSpec& spec) const {
  const Font& primary = font(spec.font);
  ShapedText shaped;
  shaped.font = primary.file.id;
  shaped.size_px = spec.size;
  shaped.text.assign(text.begin(), text.end());
  if (text.empty()) {
    return shaped;
  }

  // The text's runs in visual order, each paragraph's lines after the
  // other (UAX #9; left to right without right-to-left characters).
  std::vector<DirectionRun> runs;
  if (!has_right_to_left(text)) {
    runs.push_back({0, text.size(), TextDirection::left_to_right});
  } else {
    // the types of the whole text once, not again for each paragraph
    const BidiText types(text);
    std::size_t paragraph = 0;
    while (paragraph < text.size()) {
      const Bidi bidi(types, paragraph);
      const std::size_t end = bidi.paragraph_end();
      if (end <= paragraph) {
        runs.push_back({paragraph, text.size(), TextDirection::left_to_right});
        break;
      }
      for (const DirectionRun& run : bidi.line(paragraph, end)) {
        runs.push_back(run);
      }
      paragraph = end;
    }
  }

  std::vector<ShapedFontRun> fonts;
  float pen = 0;
  for (const DirectionRun& run : runs) {
    shape_range(&shaped, &fonts, text, run, primary, &pen, spec.spacing);
  }
  set_font_runs(&shaped, std::move(fonts));
  shaped.advance = pen;
  return shaped;
}

ShapedText FontTextSystem::do_shape_run(std::string_view text,
                                        const FontSpec& spec,
                                        TextDirection direction) const {
  const Font& primary = font(spec.font);
  ShapedText shaped;
  shaped.font = primary.file.id;
  shaped.size_px = spec.size;
  shaped.text.assign(text.begin(), text.end());
  std::vector<ShapedFontRun> fonts;
  float pen = 0;
  if (!text.empty()) {
    shape_range(&shaped, &fonts, text,
                {.start = 0, .end = text.size(), .direction = direction},
                primary, &pen, spec.spacing);
  }
  set_font_runs(&shaped, std::move(fonts));
  shaped.advance = pen;
  return shaped;
}

// Appends the glyphs of \a run of \a text to \a shaped from \a pen on,
// each stretch in its font (a fallback for characters \a primary lacks),
// with the whole text as context; the clusters stay offsets in the whole
// text. A right-to-left run's stretches come last first, and HarfBuzz
// gives their glyphs in visual order, mirrored where Unicode says so.
void FontTextSystem::shape_range(ShapedText* shaped,
                                 std::vector<ShapedFontRun>* fonts,
                                 std::string_view text, const DirectionRun& run,
                                 const Font& primary, float* pen,
                                 FontSpacing spacing) const {
  // Haiku's spacing: string as the font shapes; the others character by
  // character (no kerning, no ligatures), bitmap and fixed on whole pixels
  const bool by_character = spacing != FontSpacing::string;
  const bool whole_pixels =
      spacing == FontSpacing::bitmap || spacing == FontSpacing::fixed;
  static const auto unjoined = std::to_array<hb_feature_t>({
      {.tag = HB_TAG('k', 'e', 'r', 'n'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
      {.tag = HB_TAG('l', 'i', 'g', 'a'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
      {.tag = HB_TAG('c', 'l', 'i', 'g'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
  });
  const bool right_to_left = run.direction == TextDirection::right_to_left;
  struct Piece {
    std::size_t begin;
    std::size_t end;
    const Font* font;
  };
  std::vector<Piece> pieces;
  std::size_t begin = run.start;
  for (const auto& [end, font] :
       itemize(text.substr(run.start, run.end - run.start), primary)) {
    pieces.push_back({begin, run.start + end, font});
    begin = run.start + end;
  }
  if (right_to_left) {
    std::ranges::reverse(pieces);
  }

  for (const Piece& piece : pieces) {
    const HbBuffer buffer(hb_buffer_create());
    hb_buffer_add_utf8(buffer.get(), text.data(), static_cast<int>(text.size()),
                       static_cast<unsigned int>(piece.begin),
                       static_cast<int>(piece.end - piece.begin));
    hb_buffer_set_direction(
        buffer.get(), right_to_left ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_guess_segment_properties(buffer.get());
    hb_shape(piece.font->font.get(), buffer.get(),
             by_character ? unjoined.data() : nullptr,
             by_character ? static_cast<unsigned int>(unjoined.size()) : 0);

    unsigned int count = 0;
    const hb_glyph_info_t* info_list =
        hb_buffer_get_glyph_infos(buffer.get(), &count);
    const std::span<const hb_glyph_info_t> infos(info_list, count);
    const hb_glyph_position_t* position_list =
        hb_buffer_get_glyph_positions(buffer.get(), &count);
    const std::span<const hb_glyph_position_t> positions(position_list, count);
    const float scale = shaped->size_px / piece.font->units_per_em;
    float x = 0;  // in pixels
    for (std::size_t i = 0; i < infos.size(); i++) {
      shaped->glyphs.push_back(infos[i].codepoint);
      // HarfBuzz's y grows upwards, the Canvas's downwards.
      shaped->positions.emplace_back(
          *pen + x + (static_cast<float>(positions[i].x_offset) * scale),
          -static_cast<float>(positions[i].y_offset) * scale);
      shaped->clusters.push_back(infos[i].cluster);
      const float advance = static_cast<float>(positions[i].x_advance) * scale;
      x += whole_pixels ? std::round(advance) : advance;
    }
    *pen += x;
    fonts->push_back({piece.font->file.id, shaped->glyphs.size()});
  }
}

// Sets the font runs of \a shaped from \a fonts, a stretch per piece:
// none if all are in its font, else the stretches of one font joined.
void FontTextSystem::set_font_runs(ShapedText* shaped,
                                   std::vector<ShapedFontRun> fonts) {
  if (std::ranges::all_of(fonts, [&](const ShapedFontRun& run) {
        return run.font == shaped->font;
      })) {
    return;
  }
  for (const ShapedFontRun& run : fonts) {
    if (!shaped->font_runs.empty() &&
        shaped->font_runs.back().font == run.font) {
      shaped->font_runs.back().end = run.end;
    } else {
      shaped->font_runs.push_back(run);
    }
  }
}

std::vector<DirectionRun> FontTextSystem::visual_runs(
    std::string_view paragraph, std::size_t line_start,
    std::size_t line_end) const {
  AnalyzedParagraph& analyzed = analyzed_paragraph();
  if (analyzed.holds(paragraph) || has_right_to_left(paragraph)) {
    if (std::vector<DirectionRun> runs =
            analyzed.of(paragraph).line(line_start, line_end);
        !runs.empty()) {
      return runs;
    }
  }
  return {{.start = line_start,
           .end = line_end,
           .direction = TextDirection::left_to_right}};
}

TextDirection FontTextSystem::paragraph_direction(
    std::string_view paragraph) const {
  AnalyzedParagraph& analyzed = analyzed_paragraph();
  if ((analyzed.holds(paragraph) || has_right_to_left(paragraph)) &&
      analyzed.of(paragraph).right_to_left()) {
    return TextDirection::right_to_left;
  }
  return TextDirection::left_to_right;
}

float FontTextSystem::string_width(std::string_view text, FontRole role) const {
  return do_string_width(text, role_font(role));
}

float FontTextSystem::do_string_width(std::string_view text,
                                      const FontSpec& spec) const {
  return do_shape(text, spec).advance;
}

std::string FontTextSystem::truncate(std::string_view text, float width,
                                     TruncationMode mode, FontRole role) const {
  return do_truncate(text, width, mode, role_font(role));
}

std::string FontTextSystem::do_truncate(std::string_view text, float width,
                                        TruncationMode mode,
                                        const FontSpec& spec) const {
  // As Haiku's ServerFont::TruncateString(): the advance of each single
  // character in the font it comes in, in em, and the width of the
  // ellipsis.
  const Font& primary = font(spec.font);
  std::vector<float> escapements;
  for (const CodePoint& code_point : decoded_code_points(text)) {
    const auto single = std::to_array<char32_t>({code_point.value});
    const Font* font = font_for(primary, single);
    if (font == nullptr) {
      font = &primary;
    }
    hb_codepoint_t glyph = 0;
    (void)hb_font_get_nominal_glyph(font->font.get(), code_point.value, &glyph);
    escapements.push_back(static_cast<float>(hb_font_get_glyph_h_advance(
                              font->font.get(), glyph)) /
                          font->units_per_em);
  }
  return details::truncate_string(text, mode, width, escapements, spec.size,
                                  do_string_width("\xE2\x80\xA6", spec));
}

std::vector<TextBoundaryFlags> FontTextSystem::boundaries(
    std::string_view text) const {
  // libunibreak: UAX #14 for lines, UAX #29 for graphemes and words.
  init_unibreak();

  const std::size_t size = text.size();
  std::vector<TextBoundaryFlags> flags(size + 1);
  flags[0] = TextBoundary::grapheme | TextBoundary::word;
  if (size == 0) {
    return flags;
  }

  // Per byte, the break after it; positions libunibreak leaves untouched
  // (it stops at malformed UTF-8) keep unset.
  constexpr char unset = 0x7f;
  std::vector<char> lines(size, unset);
  std::vector<char> graphemes(size, unset);
  std::vector<char> words(size, unset);
  std::string storage;
  const utf8_t* bytes =
      ngui::details::bytes_of<utf8_t>(for_unibreak(text, storage)).data();
  set_linebreaks_utf8(bytes, size, nullptr, lines.data());
  set_graphemebreaks_utf8(bytes, size, nullptr, graphemes.data());
  set_wordbreaks_utf8(bytes, size, nullptr, words.data());

  for (std::size_t k = 0; k < size; k++) {
    const std::size_t boundary = k + 1;
    // never inside a code point
    if (boundary < size &&
        (static_cast<unsigned char>(text[boundary]) & 0xc0) == 0x80) {
      continue;
    }

    // A boundary unless libunibreak says no: a malformed sequence ends
    // where the next code point begins.
    if (graphemes[k] != GRAPHEMEBREAK_NOBREAK) {
      flags[boundary] |= TextBoundary::grapheme;
    }
    if (words[k] != WORDBREAK_NOBREAK) {
      flags[boundary] |= TextBoundary::word;
    }
    if (lines[k] == LINEBREAK_MUSTBREAK) {
      flags[boundary] |= TextBoundary::line | TextBoundary::mandatory_line;
    } else if (lines[k] == LINEBREAK_ALLOWBREAK && boundary < size) {
      flags[boundary] |= TextBoundary::line;
    }
  }
  flags[size] |= TextBoundary::grapheme | TextBoundary::word;
  return flags;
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
    ranges.push_back(
        {static_cast<char32_t>(first), static_cast<char32_t>(last)});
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
  if (!font->open(std::move(blob), face_index)) {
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
  if (!font->open(std::move(blob), face_index)) {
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
