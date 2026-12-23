/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The fonts of the system over DirectWrite: the system's font fallback
// (IDWriteFontFallback, Windows 8.1) for characters, the system's font
// collection for the list; the font files through the local font file
// loader, as paths for HarfBuzz and the backends.

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/text/font_source.hpp>

#include <expected>
#include <memory>

#if LIBNGUI_IS(OS_WINDOWS)

#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <libngui/private/foundation/wide_text.hpp>
#  include <libngui/text/private/named_instances.hpp>

#  include <algorithm>
#  include <array>
#  include <bit>
#  include <cstdint>
#  include <map>
#  include <mutex>
#  include <set>
#  include <string>
#  include <tuple>
#  include <utility>
#  include <vector>

#  include <windows.h>
#  include <dwrite_3.h>

#endif

namespace ngui::text {

#if LIBNGUI_IS(OS_WINDOWS)

namespace {

using ngui::details::to_utf8;
using ngui::details::to_wide;

// Holds a COM interface and releases it.
template <typename T>
class Com {
 public:
  Com() = default;
  Com(const Com&) = delete;
  Com& operator=(const Com&) = delete;

  ~Com() {
    if (pointer_ != nullptr) {
      pointer_->Release();
    }
  }

  T* operator->() const { return pointer_; }

  T* get() const { return pointer_; }

  // For the out parameter of a COM call; releases what it holds.
  T** out() {
    if (pointer_ != nullptr) {
      pointer_->Release();
    }
    pointer_ = nullptr;
    return &pointer_;
  }

  // The same object as interface \a U, or an empty holder.
  template <typename U>
  Com<U> as() const {
    Com<U> other;
    if (pointer_ != nullptr) {
      (void)pointer_->QueryInterface(
          __uuidof(U),
          // COM's out parameter is a void**
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
          reinterpret_cast<void**>(other.out()));
    }
    return other;
  }

  Com(Com&& other) noexcept
      : pointer_(std::exchange(other.pointer_, nullptr)) {}
  Com& operator=(Com&& other) noexcept {
    if (this != &other) {
      if (pointer_ != nullptr) {
        pointer_->Release();
      }
      pointer_ = std::exchange(other.pointer_, nullptr);
    }
    return *this;
  }

 private:
  T* pointer_ = nullptr;
};

// The English name in \a names, else the first.
std::string english_name(IDWriteLocalizedStrings* names) {
  if (names == nullptr || names->GetCount() == 0) {
    return {};
  }
  UINT32 index = 0;
  BOOL exists = FALSE;
  if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) {
    index = 0;
  }
  UINT32 length = 0;
  if (FAILED(names->GetStringLength(index, &length))) {
    return {};
  }
  std::wstring name(length + 1, L'\0');
  if (FAILED(names->GetString(index, name.data(), length + 1))) {
    return {};
  }
  name.resize(length);
  return to_utf8(name);
}

// The values of \a face's axes if its font is variable, else none; none either
// before Windows 10 1803, which has no such interface.
std::vector<details::AxisValue> axis_values(const Com<IDWriteFontFace>& face) {
  const Com<IDWriteFontFace5> variable = face.as<IDWriteFontFace5>();
  if (variable.get() == nullptr || variable->HasVariations() == FALSE) {
    return {};
  }
  std::vector<DWRITE_FONT_AXIS_VALUE> given(variable->GetFontAxisValueCount());
  if (FAILED(variable->GetFontAxisValues(given.data(),
                                         static_cast<UINT32>(given.size())))) {
    return {};
  }
  std::vector<details::AxisValue> values;
  for (const DWRITE_FONT_AXIS_VALUE& axis : given) {
    // DirectWrite has the first letter of the tag in the lowest byte
    values.push_back(
        {.tag = std::byteswap(static_cast<std::uint32_t>(axis.axisTag)),
         .value = axis.value});
  }
  return values;
}

// The named instances of the variable fonts met so far, by file and face.
using InstanceCache =
    std::map<std::pair<std::string, std::uint32_t>, details::NamedInstances>;

// The file, face and named instance of \a font, if it is a single local file.
std::optional<FontLocation> location_of(IDWriteFont* font,
                                        InstanceCache& cache) {
  Com<IDWriteFontFace> face;
  if (FAILED(font->CreateFontFace(face.out()))) {
    return std::nullopt;
  }
  UINT32 count = 0;
  if (FAILED(face->GetFiles(&count, nullptr)) || count != 1) {
    return std::nullopt;
  }
  Com<IDWriteFontFile> file;
  if (FAILED(face->GetFiles(&count, file.out()))) {
    return std::nullopt;
  }
  Com<IDWriteFontFileLoader> loader;
  if (FAILED(file->GetLoader(loader.out()))) {
    return std::nullopt;
  }
  const Com<IDWriteLocalFontFileLoader> local =
      loader.as<IDWriteLocalFontFileLoader>();
  if (local.get() == nullptr) {
    return std::nullopt;
  }
  const void* key = nullptr;
  UINT32 key_size = 0;
  UINT32 length = 0;
  if (FAILED(file->GetReferenceKey(&key, &key_size)) ||
      FAILED(local->GetFilePathLengthFromKey(key, key_size, &length))) {
    return std::nullopt;
  }
  std::wstring path(length + 1, L'\0');
  if (FAILED(
          local->GetFilePathFromKey(key, key_size, path.data(), length + 1))) {
    return std::nullopt;
  }
  path.resize(length);
  FontLocation location{to_utf8(path), face->GetIndex()};
  const std::vector<details::AxisValue> values = axis_values(face);
  if (!values.empty()) {
    const std::pair font_key(location.path, location.face_index);
    auto known = cache.find(font_key);
    if (known == cache.end()) {
      known = cache
                  .emplace(font_key, details::read_named_instances(
                                         location.path, location.face_index))
                  .first;
    }
    // without such an instance the default one
    const std::uint32_t instance =
        details::find_named_instance(known->second, values).value_or(0);
    location.face_index |= instance << 16U;
  }
  return location;
}

// One character for IDWriteFontFallback::MapCharacters(): the text it
// analyzes, left to right, in the user's locale.
class CharacterSource final : public IDWriteTextAnalysisSource {
 public:
  explicit CharacterSource(std::wstring text) : text_(std::move(text)) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,
                                           void** object) noexcept override {
    if (id == __uuidof(IUnknown) || id == __uuidof(IDWriteTextAnalysisSource)) {
      *object = this;
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  // on the stack: no counting
  ULONG STDMETHODCALLTYPE AddRef() noexcept override { return 1; }

  ULONG STDMETHODCALLTYPE Release() noexcept override { return 1; }

  HRESULT STDMETHODCALLTYPE GetTextAtPosition(
      UINT32 position, const WCHAR** text, UINT32* length) noexcept override {
    if (position >= text_.size()) {
      *text = nullptr;
      *length = 0;
    } else {
      *text = text_.data() + position;
      *length = static_cast<UINT32>(text_.size()) - position;
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetTextBeforePosition(
      UINT32 position, const WCHAR** text, UINT32* length) noexcept override {
    if (position == 0 || position > text_.size()) {
      *text = nullptr;
      *length = 0;
    } else {
      *text = text_.data();
      *length = position;
    }
    return S_OK;
  }

  DWRITE_READING_DIRECTION STDMETHODCALLTYPE
  GetParagraphReadingDirection() noexcept override {
    return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
  }

  HRESULT STDMETHODCALLTYPE GetLocaleName(
      UINT32 position, UINT32* length, const WCHAR** locale) noexcept override {
    *locale = locale_.data();
    *length = static_cast<UINT32>(text_.size()) -
              std::min(position, static_cast<UINT32>(text_.size()));
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetNumberSubstitution(
      UINT32 position, UINT32* length,
      IDWriteNumberSubstitution** substitution) noexcept override {
    *substitution = nullptr;
    *length = static_cast<UINT32>(text_.size()) -
              std::min(position, static_cast<UINT32>(text_.size()));
    return S_OK;
  }

  UINT32 length() const { return static_cast<UINT32>(text_.size()); }

  // The user's locale: Han characters come in the fonts of its language.
  void use_user_locale() {
    if (GetUserDefaultLocaleName(locale_.data(), LOCALE_NAME_MAX_LENGTH) == 0) {
      locale_[0] = L'\0';
    }
  }

 private:
  std::wstring text_;
  std::array<WCHAR, LOCALE_NAME_MAX_LENGTH> locale_{};
};

class DirectWriteSource final : public FontSource {
 public:
  DirectWriteSource(Com<IDWriteFactory2> factory,
                    Com<IDWriteFontFallback> fallback,
                    Com<IDWriteFontCollection> fonts)
      : factory_(std::move(factory)),
        fallback_(std::move(fallback)),
        fonts_(std::move(fonts)) {}

  [[nodiscard]] std::optional<FontLocation> fallback(
      char32_t code_point, const FontFamilyStyle& like) const override {
    std::wstring text;
    if (code_point >= 0x10000) {
      const char32_t value = code_point - 0x10000;
      text.push_back(static_cast<wchar_t>(0xd800 + (value >> 10)));
      text.push_back(static_cast<wchar_t>(0xdc00 + (value & 0x3ff)));
    } else {
      text.push_back(static_cast<wchar_t>(code_point));
    }
    CharacterSource source(std::move(text));
    source.use_user_locale();

    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
    if (like.face.has(FontFace::bold)) {
      weight = DWRITE_FONT_WEIGHT_BOLD;
    } else if (like.face.has(FontFace::heavy)) {
      weight = DWRITE_FONT_WEIGHT_HEAVY;
    } else if (like.face.has(FontFace::light)) {
      weight = DWRITE_FONT_WEIGHT_LIGHT;
    }
    const DWRITE_FONT_STYLE style = like.face.has(FontFace::italic)
                                        ? DWRITE_FONT_STYLE_ITALIC
                                        : DWRITE_FONT_STYLE_NORMAL;
    const std::wstring family = to_wide(like.family);

    const std::scoped_lock lock(lock_);
    UINT32 mapped = 0;
    Com<IDWriteFont> font;
    FLOAT scale = 1;
    if (FAILED(fallback_->MapCharacters(
            &source, 0, source.length(), fonts_.get(),
            family.empty() ? nullptr : family.c_str(), weight, style,
            DWRITE_FONT_STRETCH_NORMAL, &mapped, font.out(), &scale)) ||
        font.get() == nullptr) {
      return std::nullopt;
    }
    return location_of(font.get(), instances_);
  }

  [[nodiscard]] std::vector<SourceFont> list() const override {
    const std::scoped_lock lock(lock_);
    std::vector<SourceFont> list;
    std::set<std::pair<std::string, std::string>> seen;
    const UINT32 families = fonts_->GetFontFamilyCount();
    for (UINT32 i = 0; i < families; i++) {
      Com<IDWriteFontFamily> family;
      Com<IDWriteLocalizedStrings> family_names;
      if (FAILED(fonts_->GetFontFamily(i, family.out())) ||
          FAILED(family->GetFamilyNames(family_names.out()))) {
        continue;
      }
      const std::string family_name = english_name(family_names.get());
      const UINT32 count = family->GetFontCount();
      for (UINT32 k = 0; k < count; k++) {
        Com<IDWriteFont> font;
        Com<IDWriteLocalizedStrings> face_names;
        if (FAILED(family->GetFont(k, font.out())) ||
            font->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE ||
            FAILED(font->GetFaceNames(face_names.out()))) {
          continue;
        }
        const std::string style = english_name(face_names.get());
        if (family_name.empty() || style.empty() ||
            seen.contains({family_name, style})) {
          continue;
        }
        std::optional<FontLocation> location =
            location_of(font.get(), instances_);
        if (!location.has_value()) {
          continue;
        }
        seen.emplace(family_name, style);

        FontFaceFlags face;
        const DWRITE_FONT_WEIGHT weight = font->GetWeight();
        if (weight >= DWRITE_FONT_WEIGHT_HEAVY) {
          face |= FontFace::heavy;
        } else if (weight >= DWRITE_FONT_WEIGHT_BOLD) {
          face |= FontFace::bold;
        } else if (weight <= DWRITE_FONT_WEIGHT_LIGHT) {
          face |= FontFace::light;
        }
        if (font->GetStyle() != DWRITE_FONT_STYLE_NORMAL) {
          face |= FontFace::italic;
        }
        if (face.is_empty()) {
          face = FontFace::regular;
        }
        const Com<IDWriteFont1> font1 = font.as<IDWriteFont1>();
        const bool fixed =
            font1.get() != nullptr && font1->IsMonospacedFont() != FALSE;
        list.push_back({std::move(*location), family_name, style, face, fixed});
      }
    }
    std::ranges::sort(list, [](const SourceFont& a, const SourceFont& b) {
      return std::tie(a.family, a.style) < std::tie(b.family, b.style);
    });
    return list;
  }

 private:
  mutable std::mutex lock_;
  mutable InstanceCache instances_;
  Com<IDWriteFactory2> factory_;
  Com<IDWriteFontFallback> fallback_;
  Com<IDWriteFontCollection> fonts_;
};

}  // namespace

std::expected<std::unique_ptr<FontSource>, Error> create_directwrite_source() {
  Com<IDWriteFactory2> factory;
  if (FAILED(DWriteCreateFactory(
          DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2),
          // COM's out parameter is an IUnknown**
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
          reinterpret_cast<IUnknown**>(factory.out())))) {
    return failure(ErrorCode::io_error,
                   "DirectWrite 2 (Windows 8.1) cannot be started");
  }
  Com<IDWriteFontFallback> fallback;
  Com<IDWriteFontCollection> fonts;
  if (FAILED(factory->GetSystemFontFallback(fallback.out())) ||
      FAILED(factory->GetSystemFontCollection(fonts.out(), FALSE))) {
    return failure(ErrorCode::io_error, "DirectWrite has no system fonts");
  }
  return std::make_unique<DirectWriteSource>(
      std::move(factory), std::move(fallback), std::move(fonts));
}

#else

std::expected<std::unique_ptr<FontSource>, Error> create_directwrite_source() {
  return failure(ErrorCode::not_supported, "no DirectWrite on this system");
}

#endif

}  // namespace ngui::text
