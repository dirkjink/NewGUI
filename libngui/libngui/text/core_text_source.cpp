/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The fonts of the system over CoreText: the system's cascade of fonts
// (CTFontCreateForStringWithLanguage()) for characters, the available fonts
// for the list; the font files as paths for HarfBuzz and the backends, the
// face of a collection (.ttc) found by its PostScript name, which CoreText
// does not give as an index.

#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/text/font_source.hpp>

#include <expected>
#include <memory>

#if LIBNGUI_IS(OS_MACOS)
#  include <libngui/private/foundation/byte_view.hpp>
#  include <libngui/text/private/harfbuzz_holders.hpp>
#  include <libngui/text/private/named_instances.hpp>

#  include <hb-ot.h>
#  include <hb.h>

#  include <algorithm>
#  include <array>
#  include <climits>
#  include <cstdint>
#  include <cstring>
#  include <map>
#  include <mutex>
#  include <set>
#  include <string>
#  include <tuple>
#  include <utility>
#  include <vector>

#  include <CoreFoundation/CoreFoundation.h>
#  include <CoreText/CoreText.h>

#endif

namespace ngui::text {

#if LIBNGUI_IS(OS_MACOS)

namespace {

// The size the fonts are asked for in: CoreText's cascade does not depend
// on it.
constexpr CGFloat base_size = 12;

// CoreText's weights (CTFontDescriptor's kCTFontWeightTrait, -1 to 1) at
// Haiku's faces: bold from 0.4 (700), heavy from 0.56 (900), light up to
// -0.4 (300), as DirectWrite's weights.
constexpr double bold_weight = 0.4;
constexpr double heavy_weight = 0.56;
constexpr double light_weight = -0.4;

// Holds a CoreFoundation object and releases it.
template <typename T>
class Cf {
 public:
  Cf() = default;

  explicit Cf(T object) : object_(object) {}

  Cf(const Cf&) = delete;
  Cf& operator=(const Cf&) = delete;

  Cf(Cf&& other) noexcept : object_(std::exchange(other.object_, nullptr)) {}

  Cf& operator=(Cf&& other) noexcept {
    if (this != &other) {
      release();
      object_ = std::exchange(other.object_, nullptr);
    }
    return *this;
  }

  ~Cf() { release(); }

  T get() const { return object_; }

  explicit operator bool() const { return object_ != nullptr; }

 private:
  void release() {
    if (object_ != nullptr) {
      CFRelease(object_);
    }
    object_ = nullptr;
  }

  T object_ = nullptr;
};

std::string to_utf8(CFStringRef string) {
  if (string == nullptr) {
    return {};
  }
  const CFIndex length = CFStringGetLength(string);
  const CFIndex size =
      CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8) + 1;
  std::string utf8(static_cast<std::size_t>(size), '\0');
  if (!CFStringGetCString(string, utf8.data(), size, kCFStringEncodingUTF8)) {
    return {};
  }
  utf8.resize(std::strlen(utf8.c_str()));
  return utf8;
}

Cf<CFStringRef> to_cf_string(std::string_view text) {
  return Cf<CFStringRef>(CFStringCreateWithBytes(
      kCFAllocatorDefault, ngui::details::byte_pointer<UInt8>(text.data()),
      static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false));
}

// The string \a attribute of \a descriptor; empty if it has none.
std::string string_attribute(CTFontDescriptorRef descriptor,
                             CFStringRef attribute) {
  const Cf<CFTypeRef> value(
      CTFontDescriptorCopyAttribute(descriptor, attribute));
  if (!value || CFGetTypeID(value.get()) != CFStringGetTypeID()) {
    return {};
  }
  return to_utf8(static_cast<CFStringRef>(value.get()));
}

// The path of the file of \a descriptor's font; empty if it is no local
// file.
std::string path_of(CTFontDescriptorRef descriptor) {
  const Cf<CFTypeRef> value(
      CTFontDescriptorCopyAttribute(descriptor, kCTFontURLAttribute));
  if (!value || CFGetTypeID(value.get()) != CFURLGetTypeID()) {
    return {};
  }
  std::array<char, PATH_MAX> path{};
  if (!CFURLGetFileSystemRepresentation(
          static_cast<CFURLRef>(value.get()), true,
          // CoreFoundation writes the path as UInt8
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
          reinterpret_cast<UInt8*>(path.data()), path.size())) {
    return {};
  }
  return path.data();
}

// The PostScript name of \a face, as HarfBuzz reads it from its name table.
std::string postscript_name(hb_face_t* face) {
  unsigned int size =
      hb_ot_name_get_utf8(face, HB_OT_NAME_ID_POSTSCRIPT_NAME,
                          HB_LANGUAGE_INVALID, nullptr, nullptr);
  if (size == 0) {
    return {};
  }
  std::string name(size + 1, '\0');
  size++;
  (void)hb_ot_name_get_utf8(face, HB_OT_NAME_ID_POSTSCRIPT_NAME,
                            HB_LANGUAGE_INVALID, &size, name.data());
  name.resize(std::strlen(name.c_str()));
  return name;
}

// The faces of a font file, as HarfBuzz reads them.
struct FileFaces {
  // a collection's faces by PostScript name; empty for a single face
  std::map<std::string, std::uint32_t, std::less<>> by_name;
  // whether each face has glyphs FreeType draws (is_drawable())
  std::vector<bool> drawable;
  // the named instances of each face, none for one that is not variable
  std::vector<details::NamedInstances> instances;
};

// Whether \a face has glyphs that FreeType, and so the backends, can draw:
// outlines (glyf, CFF, CFF2) or color bitmaps (sbix, CBDT). macOS 26's
// PingFang has only Apple's hvgl outlines; its Han characters stayed gaps.
bool is_drawable(hb_face_t* face) {
  for (const hb_tag_t tag :
       {HB_TAG('g', 'l', 'y', 'f'), HB_TAG('C', 'F', 'F', ' '),
        HB_TAG('C', 'F', 'F', '2'), HB_TAG('s', 'b', 'i', 'x'),
        HB_TAG('C', 'B', 'D', 'T')}) {
    const details::HbBlob table(hb_face_reference_table(face, tag));
    if (hb_blob_get_length(table.get()) > 0) {
      return true;
    }
  }
  return false;
}

// The faces of the file at \a path; none for a file HarfBuzz cannot read.
FileFaces read_faces(const std::string& path) {
  FileFaces faces;
  const details::HbBlob blob(hb_blob_create_from_file_or_fail(path.c_str()));
  if (blob == nullptr) {
    return faces;
  }
  const unsigned int count = hb_face_count(blob.get());
  for (unsigned int index = 0; index < count; index++) {
    const details::HbFace face(hb_face_create(blob.get(), index));
    faces.drawable.push_back(is_drawable(face.get()));
    faces.instances.push_back(hb_ot_var_has_data(face.get()) != 0
                                  ? details::read_named_instances(path, index)
                                  : details::NamedInstances{});
    if (count > 1) {
      const std::string name = postscript_name(face.get());
      if (!name.empty()) {
        faces.by_name.emplace(name, index);
      }
    }
  }
  return faces;
}

// The value of \a key in \a traits as \a T (CoreFoundation's
// \a type); nullopt without it.
template <typename T>
std::optional<T> trait(CFDictionaryRef traits, CFStringRef key,
                       CFNumberType type) {
  const auto* number =
      static_cast<CFNumberRef>(CFDictionaryGetValue(traits, key));
  T value = 0;
  if (number == nullptr || CFGetTypeID(number) != CFNumberGetTypeID() ||
      !CFNumberGetValue(number, type, &value)) {
    return std::nullopt;
  }
  return value;
}

// The values of the axes of \a descriptor's font; CoreText leaves out those
// with their default.
std::vector<details::AxisValue> axis_values(CTFontDescriptorRef descriptor) {
  std::vector<details::AxisValue> values;
  const Cf<CTFontRef> font(
      CTFontCreateWithFontDescriptor(descriptor, base_size, nullptr));
  const Cf<CFDictionaryRef> variation(font ? CTFontCopyVariation(font.get())
                                           : nullptr);
  if (!variation) {
    return values;
  }
  CFDictionaryApplyFunction(
      variation.get(),
      [](const void* key, const void* value, void* context) {
        std::int64_t tag = 0;
        double number = 0;
        if (CFGetTypeID(key) == CFNumberGetTypeID() &&
            CFGetTypeID(value) == CFNumberGetTypeID() &&
            CFNumberGetValue(static_cast<CFNumberRef>(key), kCFNumberSInt64Type,
                             &tag) &&
            CFNumberGetValue(static_cast<CFNumberRef>(value),
                             kCFNumberDoubleType, &number)) {
          static_cast<std::vector<details::AxisValue>*>(context)->push_back(
              {.tag = static_cast<std::uint32_t>(tag),
               .value = static_cast<float>(number)});
        }
      },
      &values);
  return values;
}

class CoreTextSource final : public FontSource {
 public:
  CoreTextSource() {
    // the user's first language: Han characters come in the fonts of its
    // region
    const Cf<CFArrayRef> languages(CFLocaleCopyPreferredLanguages());
    if (languages && CFArrayGetCount(languages.get()) > 0) {
      const auto* language =
          static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages.get(), 0));
      CFRetain(language);
      language_ = Cf<CFStringRef>(language);
    }
  }

  [[nodiscard]] std::optional<FontLocation> fallback(
      char32_t code_point, const FontFamilyStyle& like) const override {
    if (code_point > 0x10ffff ||
        (code_point >= 0xd800 && code_point <= 0xdfff)) {
      return std::nullopt;
    }
    std::array<UniChar, 2> characters{};
    CFIndex length = 1;
    if (code_point >= 0x10000) {
      const char32_t value = code_point - 0x10000;
      characters[0] = static_cast<UniChar>(0xd800 + (value >> 10));
      characters[1] = static_cast<UniChar>(0xdc00 + (value & 0x3ff));
      length = 2;
    } else {
      characters[0] = static_cast<UniChar>(code_point);
    }
    const Cf<CFStringRef> text(CFStringCreateWithCharacters(
        kCFAllocatorDefault, characters.data(), length));
    const Cf<CTFontRef> base = base_font(like);
    if (!text || !base) {
      return std::nullopt;
    }

    // The font macOS takes, if the backends can draw it
    Cf<CTFontRef> font;
    if (__builtin_available(macOS 10.15, *)) {
      font = Cf<CTFontRef>(CTFontCreateForStringWithLanguage(
          base.get(), text.get(), CFRangeMake(0, length), language_.get()));
    } else {
      font = Cf<CTFontRef>(CTFontCreateForString(base.get(), text.get(),
                                                 CFRangeMake(0, length)));
    }
    if (!font) {
      return std::nullopt;
    }
    std::optional<FontLocation> found;
    switch (check(font.get(), characters.data(), length, found)) {
      case Verdict::usable:
        return found;
      case Verdict::missing:
        // macOS has no font for it: none (a search through all
        // fonts would take long for every such character)
        return std::nullopt;
      case Verdict::undrawable:
        break;
    }

    // A font of macOS the backends cannot draw: first the one taken
    // in its place before (the next Han character likely is there too)
    const Cf<CFStringRef> undrawable_name(CTFontCopyPostScriptName(font.get()));
    const std::string undrawable = to_utf8(undrawable_name.get());
    Cf<CTFontDescriptorRef> before;
    {
      const std::scoped_lock lock(lock_);
      if (const auto known = replacements_.find(undrawable);
          known != replacements_.end()) {
        CFRetain(known->second.get());
        before = Cf<CTFontDescriptorRef>(known->second.get());
      }
    }
    if (before) {
      const Cf<CTFontRef> again(
          CTFontCreateWithFontDescriptor(before.get(), base_size, nullptr));
      if (again && check(again.get(), characters.data(), length, found) ==
                       Verdict::usable) {
        return found;
      }
    }

    // else the next one in macOS's cascade for the user's language
    std::array<const void*, 1> languages{language_.get()};
    const Cf<CFArrayRef> language_list(
        language_ ? CFArrayCreate(kCFAllocatorDefault, languages.data(), 1,
                                  &kCFTypeArrayCallBacks)
                  : nullptr);
    const Cf<CFArrayRef> cascade(CTFontCopyDefaultCascadeListForLanguages(
        base.get(), language_list.get()));
    found = first_usable(cascade.get(), characters.data(), length, undrawable);
    if (found.has_value()) {
      return found;
    }

    // else any of the system's fonts that has it
    const Cf<CFCharacterSetRef> set(CFCharacterSetCreateWithCharactersInRange(
        kCFAllocatorDefault, CFRangeMake(static_cast<CFIndex>(code_point), 1)));
    const void* keys[] = {kCTFontCharacterSetAttribute};
    const void* values[] = {set.get()};
    const Cf<CFDictionaryRef> attributes(CFDictionaryCreate(
        kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks));
    const Cf<CTFontDescriptorRef> wanted(
        CTFontDescriptorCreateWithAttributes(attributes.get()));
    const Cf<CFSetRef> mandatory(
        CFSetCreate(kCFAllocatorDefault, keys, 1, &kCFTypeSetCallBacks));
    const Cf<CFArrayRef> matching(
        wanted ? CTFontDescriptorCreateMatchingFontDescriptors(wanted.get(),
                                                               mandatory.get())
               : nullptr);
    return first_usable(matching.get(), characters.data(), length, undrawable);
  }

  [[nodiscard]] std::vector<SourceFont> list() const override {
    std::vector<SourceFont> list;
    const Cf<CTFontCollectionRef> collection(
        CTFontCollectionCreateFromAvailableFonts(nullptr));
    if (!collection) {
      return list;
    }
    const Cf<CFArrayRef> descriptors(
        CTFontCollectionCreateMatchingFontDescriptors(collection.get()));
    if (!descriptors) {
      return list;
    }
    std::set<std::pair<std::string, std::string>> seen;
    const CFIndex count = CFArrayGetCount(descriptors.get());
    for (CFIndex i = 0; i < count; i++) {
      const auto* descriptor = static_cast<CTFontDescriptorRef>(
          CFArrayGetValueAtIndex(descriptors.get(), i));
      std::string family =
          string_attribute(descriptor, kCTFontFamilyNameAttribute);
      std::string style =
          string_attribute(descriptor, kCTFontStyleNameAttribute);
      // the system's own fonts (".SF NS") are not for choosing
      if (family.empty() || style.empty() || family.front() == '.' ||
          seen.contains({family, style})) {
        continue;
      }
      std::optional<FontLocation> location = location_of(descriptor);
      if (!location.has_value()) {
        continue;
      }
      seen.emplace(family, style);

      FontFaceFlags face;
      bool fixed = false;
      const Cf<CFTypeRef> traits(
          CTFontDescriptorCopyAttribute(descriptor, kCTFontTraitsAttribute));
      if (traits && CFGetTypeID(traits.get()) == CFDictionaryGetTypeID()) {
        const auto* dictionary = static_cast<CFDictionaryRef>(traits.get());
        // the class of the font is in the top bits: as a signed
        // number negative, so read as 64 bits and cut
        const auto symbolic = static_cast<CTFontSymbolicTraits>(
            trait<std::int64_t>(dictionary, kCTFontSymbolicTrait,
                                kCFNumberSInt64Type)
                .value_or(0));
        const double weight =
            trait<double>(dictionary, kCTFontWeightTrait, kCFNumberDoubleType)
                .value_or(0);
        if (weight >= heavy_weight) {
          face |= FontFace::heavy;
        } else if (weight >= bold_weight ||
                   (symbolic & kCTFontTraitBold) != 0) {
          face |= FontFace::bold;
        } else if (weight <= light_weight) {
          face |= FontFace::light;
        }
        if ((symbolic & kCTFontTraitItalic) != 0) {
          face |= FontFace::italic;
        }
        fixed = (symbolic & kCTFontTraitMonoSpace) != 0;
      }
      if (face.is_empty()) {
        face = FontFace::regular;
      }
      list.push_back({std::move(*location), std::move(family), std::move(style),
                      face, fixed});
    }
    std::ranges::sort(list, [](const SourceFont& a, const SourceFont& b) {
      return std::tie(a.family, a.style) < std::tie(b.family, b.style);
    });
    return list;
  }

 private:
  // The font the cascade starts from: \a like's family if the system has
  // it, else the system's font, in \a like's weight and slant where there
  // is such a face.
  static Cf<CTFontRef> base_font(const FontFamilyStyle& like) {
    Cf<CTFontRef> font;
    if (!like.family.empty()) {
      const Cf<CFStringRef> family = to_cf_string(like.family);
      const void* keys[] = {kCTFontFamilyNameAttribute};
      const void* values[] = {family.get()};
      const Cf<CFDictionaryRef> attributes(CFDictionaryCreate(
          kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
          &kCFTypeDictionaryValueCallBacks));
      const Cf<CTFontDescriptorRef> wanted(
          CTFontDescriptorCreateWithAttributes(attributes.get()));
      const Cf<CTFontDescriptorRef> match(
          wanted ? CTFontDescriptorCreateMatchingFontDescriptor(wanted.get(),
                                                                nullptr)
                 : nullptr);
      if (match && string_attribute(match.get(), kCTFontFamilyNameAttribute) ==
                       like.family) {
        font = Cf<CTFontRef>(
            CTFontCreateWithFontDescriptor(match.get(), base_size, nullptr));
      }
    }
    if (!font) {
      font = Cf<CTFontRef>(CTFontCreateUIFontForLanguage(kCTFontUIFontSystem,
                                                         base_size, nullptr));
    }
    if (!font) {
      return font;
    }
    CTFontSymbolicTraits traits = 0;
    if (like.face.has(FontFace::bold) || like.face.has(FontFace::heavy)) {
      traits |= kCTFontTraitBold;
    }
    if (like.face.has(FontFace::italic)) {
      traits |= kCTFontTraitItalic;
    }
    if (traits != 0) {
      Cf<CTFontRef> styled(CTFontCreateCopyWithSymbolicTraits(
          font.get(), 0, nullptr, traits, traits));
      if (styled) {
        return styled;
      }
    }
    return font;
  }

  enum class Verdict {
    missing,     // without the characters, or LastResort, or no local file
    undrawable,  // with them, but no glyphs the backends draw
    usable
  };

  // Whether \a font has \a characters, is not LastResort (which shows
  // every character as its code) and the backends can draw it; its file
  // and face in \a location if it is usable.
  Verdict check(CTFontRef font, const UniChar* characters, CFIndex length,
                std::optional<FontLocation>& location) const {
    std::array<CGGlyph, 2> glyphs{};
    if (!CTFontGetGlyphsForCharacters(font, characters, glyphs.data(),
                                      length) ||
        glyphs[0] == 0) {
      return Verdict::missing;
    }
    const Cf<CFStringRef> name(CTFontCopyPostScriptName(font));
    if (to_utf8(name.get()) == "LastResort") {
      return Verdict::missing;
    }
    const Cf<CTFontDescriptorRef> descriptor(CTFontCopyFontDescriptor(font));
    if (!descriptor) {
      return Verdict::missing;
    }
    bool drawable = false;
    std::optional<FontLocation> found =
        location_of(descriptor.get(), &drawable);
    if (!found.has_value()) {
      return Verdict::missing;
    }
    if (!drawable) {
      return Verdict::undrawable;
    }
    location = std::move(found);
    return Verdict::usable;
  }

  // The first font of \a descriptors that check() finds usable, kept as
  // the one in place of the font \a undrawable.
  std::optional<FontLocation> first_usable(
      CFArrayRef descriptors, const UniChar* characters, CFIndex length,
      const std::string& undrawable) const {
    if (descriptors == nullptr) {
      return std::nullopt;
    }
    const CFIndex count = CFArrayGetCount(descriptors);
    for (CFIndex i = 0; i < count; i++) {
      const auto* descriptor = static_cast<CTFontDescriptorRef>(
          CFArrayGetValueAtIndex(descriptors, i));
      const Cf<CTFontRef> font(
          CTFontCreateWithFontDescriptor(descriptor, base_size, nullptr));
      std::optional<FontLocation> found;
      if (!font ||
          check(font.get(), characters, length, found) != Verdict::usable) {
        continue;
      }
      CFRetain(descriptor);
      const std::scoped_lock lock(lock_);
      replacements_.insert_or_assign(undrawable,
                                     Cf<CTFontDescriptorRef>(descriptor));
      return found;
    }
    return std::nullopt;
  }

  // The file, face and named instance of \a descriptor's font, if it is a
  // local file; with
  // \a drawable whether the backends can draw that face.
  std::optional<FontLocation> location_of(CTFontDescriptorRef descriptor,
                                          bool* drawable = nullptr) const {
    std::string path = path_of(descriptor);
    if (path.empty()) {
      return std::nullopt;
    }
    const std::string name = string_attribute(descriptor, kCTFontNameAttribute);
    const std::scoped_lock lock(lock_);
    auto known = faces_.find(path);
    if (known == faces_.end()) {
      known = faces_.emplace(path, read_faces(path)).first;
    }
    const FileFaces& faces = known->second;
    const auto face = faces.by_name.find(name);
    const std::uint32_t index = face != faces.by_name.end() ? face->second : 0;
    if (drawable != nullptr) {
      *drawable = index < faces.drawable.size() && faces.drawable[index];
    }
    std::uint32_t instance = 0;
    if (index < faces.instances.size() &&
        !faces.instances[index].axes.empty()) {
      // without such an instance the default one
      instance = details::find_named_instance(faces.instances[index],
                                              axis_values(descriptor))
                     .value_or(0);
    }
    return FontLocation{std::move(path), index | (instance << 16U)};
  }

  Cf<CFStringRef> language_;
  mutable std::mutex lock_;
  // the faces of the files met so far
  mutable std::map<std::string, FileFaces, std::less<>> faces_;
  // the font taken in place of one the backends cannot draw, by the
  // PostScript name of that one
  mutable std::map<std::string, Cf<CTFontDescriptorRef>, std::less<>>
      replacements_;
};

}  // namespace

std::expected<std::unique_ptr<FontSource>, Error> create_core_text_source() {
  return std::make_unique<CoreTextSource>();
}

#else

std::expected<std::unique_ptr<FontSource>, Error> create_core_text_source() {
  return failure(ErrorCode::not_supported, "no CoreText on this system");
}

#endif

}  // namespace ngui::text
