/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The fonts of the system over fontconfig, its library loaded at run time
// (like SDL loads libdbus): only the few functions below, declared here
// after fontconfig's stable ABI (libfontconfig.so.1, fontconfig.h), so
// that building needs no fontconfig headers.

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// fontconfig is loaded with dlopen() where it is the system's font list
#if LIBNGUI_IS(OS_LINUX) || LIBNGUI_IS(OS_FREEBSD)
#  include <libngui/private/foundation/library_symbols.hpp>

#  include <dlfcn.h>
#endif

namespace ngui::text {

#if LIBNGUI_IS(OS_LINUX) || LIBNGUI_IS(OS_FREEBSD)

namespace {

// fontconfig.h
using FcChar8 = unsigned char;
using FcChar32 = unsigned int;
using FcBool = int;
struct FcConfig;
struct FcPattern;
struct FcCharSet;
struct FcObjectSet;
struct FcFontSet {
  int nfont;
  int sfont;
  FcPattern** fonts;
};

// The patterns of \a set; none without a set.
std::span<FcPattern* const> patterns(const FcFontSet* set) {
  if (set == nullptr || set->nfont <= 0) {
    return {};
  }
  return {set->fonts, static_cast<std::size_t>(set->nfont)};
}

enum FcResult { fc_result_match = 0 };
enum FcMatchKind { fc_match_pattern = 0 };

constexpr const char* family_object = "family";
constexpr const char* style_object = "style";
constexpr const char* file_object = "file";
constexpr const char* index_object = "index";
constexpr const char* weight_object = "weight";
constexpr const char* slant_object = "slant";
constexpr const char* spacing_object = "spacing";
constexpr const char* char_set_object = "charset";
constexpr const char* font_format_object = "fontformat";
constexpr const char* variable_object = "variable";
constexpr int weight_light = 50;
constexpr int weight_regular = 80;
constexpr int weight_bold = 200;
constexpr int weight_heavy = 210;
constexpr int slant_italic = 100;
constexpr int spacing_mono = 100;

// A fontconfig object, released by the library's destroy function for it.
template <typename T>
using FcHolder = std::unique_ptr<T, void (*)(T*)>;

// The functions of the library, loaded once per process and never
// unloaded: fontconfig keeps global state (interned strings, the default
// languages) that only FcFini() frees, which a library must not call while
// other code of the process may use fontconfig.
struct Fontconfig {
  void* library = nullptr;
  FcConfig* (*init_load_config_and_fonts)() = nullptr;
  FcConfig* (*config_create)() = nullptr;
  FcBool (*config_parse_and_load)(FcConfig*, const FcChar8*, FcBool) = nullptr;
  FcBool (*config_build_fonts)(FcConfig*) = nullptr;
  void (*config_destroy)(FcConfig*) = nullptr;
  FcPattern* (*pattern_create)() = nullptr;
  void (*pattern_destroy)(FcPattern*) = nullptr;
  FcBool (*pattern_add_string)(FcPattern*, const char*,
                               const FcChar8*) = nullptr;
  FcBool (*pattern_add_integer)(FcPattern*, const char*, int) = nullptr;
  FcBool (*pattern_add_char_set)(FcPattern*, const char*,
                                 const FcCharSet*) = nullptr;
  FcResult (*pattern_get_string)(const FcPattern*, const char*, int,
                                 FcChar8**) = nullptr;
  FcResult (*pattern_get_integer)(const FcPattern*, const char*, int,
                                  int*) = nullptr;
  FcResult (*pattern_get_bool)(const FcPattern*, const char*, int,
                               FcBool*) = nullptr;
  FcResult (*pattern_get_char_set)(const FcPattern*, const char*, int,
                                   FcCharSet**) = nullptr;
  FcCharSet* (*char_set_create)() = nullptr;
  FcBool (*char_set_add_char)(FcCharSet*, FcChar32) = nullptr;
  FcBool (*char_set_has_char)(const FcCharSet*, FcChar32) = nullptr;
  void (*char_set_destroy)(FcCharSet*) = nullptr;
  FcBool (*config_substitute)(FcConfig*, FcPattern*, FcMatchKind) = nullptr;
  void (*default_substitute)(FcPattern*) = nullptr;
  FcFontSet* (*font_sort)(FcConfig*, FcPattern*, FcBool, FcCharSet**,
                          FcResult*) = nullptr;
  FcFontSet* (*font_list)(FcConfig*, FcPattern*, FcObjectSet*) = nullptr;
  void (*font_set_destroy)(FcFontSet*) = nullptr;
  FcObjectSet* (*object_set_create)() = nullptr;
  FcBool (*object_set_add)(FcObjectSet*, const char*) = nullptr;
  void (*object_set_destroy)(FcObjectSet*) = nullptr;

  // Loads the library and its functions; false if it or one is missing.
  bool load() {
    library = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    ngui::details::SymbolBinder bind(library);
    bind(init_load_config_and_fonts, "FcInitLoadConfigAndFonts");
    bind(config_create, "FcConfigCreate");
    bind(config_parse_and_load, "FcConfigParseAndLoad");
    bind(config_build_fonts, "FcConfigBuildFonts");
    bind(config_destroy, "FcConfigDestroy");
    bind(pattern_create, "FcPatternCreate");
    bind(pattern_destroy, "FcPatternDestroy");
    bind(pattern_add_string, "FcPatternAddString");
    bind(pattern_add_integer, "FcPatternAddInteger");
    bind(pattern_add_char_set, "FcPatternAddCharSet");
    bind(pattern_get_string, "FcPatternGetString");
    bind(pattern_get_integer, "FcPatternGetInteger");
    bind(pattern_get_bool, "FcPatternGetBool");
    bind(pattern_get_char_set, "FcPatternGetCharSet");
    bind(char_set_create, "FcCharSetCreate");
    bind(char_set_add_char, "FcCharSetAddChar");
    bind(char_set_has_char, "FcCharSetHasChar");
    bind(char_set_destroy, "FcCharSetDestroy");
    bind(config_substitute, "FcConfigSubstitute");
    bind(default_substitute, "FcDefaultSubstitute");
    bind(font_sort, "FcFontSort");
    bind(font_list, "FcFontList");
    bind(font_set_destroy, "FcFontSetDestroy");
    bind(object_set_create, "FcObjectSetCreate");
    bind(object_set_add, "FcObjectSetAdd");
    bind(object_set_destroy, "FcObjectSetDestroy");
    return bind.complete();
  }
};

// The library, or nullptr if it or a function is missing.
const Fontconfig* library() {
  static const Fontconfig* const library = []() -> const Fontconfig* {
    static Fontconfig functions;
    return functions.load() ? &functions : nullptr;
  }();
  return library;
}

class FontconfigSource final : public FontSource {
 public:
  FontconfigSource(const Fontconfig* functions, FcConfig* config)
      : fc_(functions), config_(config) {}

  ~FontconfigSource() override { fc_->config_destroy(config_); }
  FontconfigSource(const FontconfigSource&) = delete;
  FontconfigSource& operator=(const FontconfigSource&) = delete;
  FontconfigSource(FontconfigSource&&) = delete;
  FontconfigSource& operator=(FontconfigSource&&) = delete;

  [[nodiscard]] std::optional<FontLocation> fallback(
      char32_t code_point, const FontFamilyStyle& like) const override {
    // fontconfig's configuration is shared; one query at a time
    const std::scoped_lock lock(lock_);
    const FcHolder<FcPattern> pattern(fc_->pattern_create(),
                                      fc_->pattern_destroy);
    if (!like.family.empty()) {
      (void)fc_->pattern_add_string(
          pattern.get(), family_object,
          ngui::details::byte_pointer<FcChar8>(like.family.c_str()));
    }
    int weight = weight_regular;
    if (like.face.has(FontFace::bold)) {
      weight = weight_bold;
    } else if (like.face.has(FontFace::heavy)) {
      weight = weight_heavy;
    } else if (like.face.has(FontFace::light)) {
      weight = weight_light;
    }
    (void)fc_->pattern_add_integer(pattern.get(), weight_object, weight);
    if (like.face.has(FontFace::italic)) {
      (void)fc_->pattern_add_integer(pattern.get(), slant_object, slant_italic);
    }
    {
      // the pattern keeps a reference of its own
      const FcHolder<FcCharSet> wanted(fc_->char_set_create(),
                                       fc_->char_set_destroy);
      (void)fc_->char_set_add_char(wanted.get(), code_point);
      (void)fc_->pattern_add_char_set(pattern.get(), char_set_object,
                                      wanted.get());
    }
    (void)fc_->config_substitute(config_, pattern.get(), fc_match_pattern);
    fc_->default_substitute(pattern.get());

    FcResult result = fc_result_match;
    const FcHolder<FcFontSet> sorted(
        fc_->font_sort(config_, pattern.get(), 0, nullptr, &result),
        fc_->font_set_destroy);
    std::optional<FontLocation> found;
    for (const FcPattern* font : patterns(sorted.get())) {
      if (found.has_value()) {
        break;
      }
      FcCharSet* char_set = nullptr;
      if (fc_->pattern_get_char_set(font, char_set_object, 0, &char_set) !=
              fc_result_match ||
          (fc_->char_set_has_char(char_set, code_point) == 0)) {
        continue;
      }
      found = location(font);
    }
    return found;
  }

  [[nodiscard]] std::vector<SourceFont> list() const override {
    const std::scoped_lock lock(lock_);
    const FcHolder<FcFontSet> fonts = [this] {
      const FcHolder<FcPattern> pattern(fc_->pattern_create(),
                                        fc_->pattern_destroy);
      const FcHolder<FcObjectSet> objects(fc_->object_set_create(),
                                          fc_->object_set_destroy);
      for (const char* object :
           {family_object, style_object, file_object, index_object,
            weight_object, slant_object, spacing_object, font_format_object,
            variable_object}) {
        (void)fc_->object_set_add(objects.get(), object);
      }
      return FcHolder<FcFontSet>(
          fc_->font_list(config_, pattern.get(), objects.get()),
          fc_->font_set_destroy);
    }();

    std::vector<SourceFont> list;
    std::set<std::pair<std::string, std::string>> seen;
    for (const FcPattern* font : patterns(fonts.get())) {
      std::optional<FontLocation> found = location(font);
      const std::string family = string(font, family_object);
      const std::string style = string(font, style_object);
      if (!found.has_value() || family.empty() || style.empty() ||
          !seen.emplace(family, style).second) {
        continue;
      }
      int weight = weight_regular;
      int slant = 0;
      int spacing = 0;
      (void)fc_->pattern_get_integer(font, weight_object, 0, &weight);
      (void)fc_->pattern_get_integer(font, slant_object, 0, &slant);
      (void)fc_->pattern_get_integer(font, spacing_object, 0, &spacing);
      FontFaceFlags face;
      if (weight >= weight_heavy) {
        face |= FontFace::heavy;
      } else if (weight >= weight_bold) {
        face |= FontFace::bold;
      } else if (weight <= weight_light) {
        face |= FontFace::light;
      }
      if (slant >= slant_italic) {
        face |= FontFace::italic;
      }
      if (face.is_empty()) {
        face = FontFace::regular;
      }
      list.push_back(
          {std::move(*found), family, style, face, spacing >= spacing_mono});
    }
    std::ranges::sort(list, [](const SourceFont& a, const SourceFont& b) {
      return std::tie(a.family, a.style) < std::tie(b.family, b.style);
    });
    return list;
  }

 private:
  std::string string(const FcPattern* font, const char* object) const {
    FcChar8* value = nullptr;
    if (fc_->pattern_get_string(font, object, 0, &value) != fc_result_match ||
        value == nullptr) {
      return {};
    }
    return ngui::details::byte_pointer<char>(value);
  }

  // The file and face of \a font, if the text subsystem can read it: an
  // OpenType font with TrueType or CFF outlines (not Type 1 or bitmaps).
  // fontconfig lists a variable font once as a whole, which has no style, and
  // once per named instance: only the instances are taken.
  std::optional<FontLocation> location(const FcPattern* font) const {
    const std::string format = string(font, font_format_object);
    const std::string file = string(font, file_object);
    if ((format != "TrueType" && format != "CFF") || file.empty()) {
      return std::nullopt;
    }
    FcBool variable = 0;
    (void)fc_->pattern_get_bool(font, variable_object, 0, &variable);
    if (variable != 0) {
      return std::nullopt;
    }
    int index = 0;
    (void)fc_->pattern_get_integer(font, index_object, 0, &index);
    // with the named instance in the upper 16 bits, as in FontLocation
    return FontLocation{.path = file,
                        .face_index = static_cast<std::uint32_t>(index)};
  }

  mutable std::mutex lock_;
  const Fontconfig* fc_;
  FcConfig* config_;
};

}  // namespace

std::expected<std::unique_ptr<FontSource>, Error> create_fontconfig_source(
    std::string_view config_file) {
  const Fontconfig* functions = library();
  if (functions == nullptr) {
    return failure(ErrorCode::not_supported,
                   "libfontconfig.so.1 cannot be loaded");
  }
  FcConfig* config = nullptr;
  if (config_file.empty()) {
    config = functions->init_load_config_and_fonts();
  } else {
    config = functions->config_create();
    const std::string file(config_file);
    if (config != nullptr &&
        ((functions->config_parse_and_load(
              config, ngui::details::byte_pointer<FcChar8>(file.c_str()), 1) ==
          0) ||
         (functions->config_build_fonts(config) == 0))) {
      functions->config_destroy(config);
      config = nullptr;
    }
  }
  if (config == nullptr) {
    return failure(ErrorCode::io_error,
                   "fontconfig cannot read its configuration");
  }
  return std::make_unique<FontconfigSource>(functions, config);
}

#else

std::expected<std::unique_ptr<FontSource>, Error> create_fontconfig_source(
    std::string_view) {
  return failure(ErrorCode::not_supported, "no fontconfig on this system");
}

#endif

}  // namespace ngui::text
