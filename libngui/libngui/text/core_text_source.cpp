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

#include <libngui/text/font_source.hpp>

#ifdef __APPLE__

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>

#include <hb-ot.h>
#include <hb.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#endif

namespace ngui::text {

#ifdef __APPLE__

namespace {

// The size the fonts are asked for in: CoreText's cascade does not depend
// on it.
constexpr CGFloat kSize = 12;

// CoreText's weights (CTFontDescriptor's kCTFontWeightTrait, -1 to 1) at
// Haiku's faces: bold from 0.4 (700), heavy from 0.56 (900), light up to
// -0.4 (300), as DirectWrite's weights.
constexpr double kBoldWeight = 0.4;
constexpr double kHeavyWeight = 0.56;
constexpr double kLightWeight = -0.4;

// Holds a CoreFoundation object and releases it.
template <typename T>
class Cf {
 public:
  Cf() = default;

  explicit Cf(T object) : fObject(object) {}

  Cf(const Cf&) = delete;
  Cf& operator=(const Cf&) = delete;

  Cf(Cf&& other) noexcept : fObject(std::exchange(other.fObject, nullptr)) {}

  Cf& operator=(Cf&& other) noexcept {
    if (this != &other) {
      _Release();
      fObject = std::exchange(other.fObject, nullptr);
    }
    return *this;
  }

  ~Cf() { _Release(); }

  T Get() const { return fObject; }

  explicit operator bool() const { return fObject != nullptr; }

 private:
  void _Release() {
    if (fObject != nullptr) {
      CFRelease(fObject);
    }
    fObject = nullptr;
  }

  T fObject = nullptr;
};

std::string Utf8(CFStringRef string) {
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

Cf<CFStringRef> String(std::string_view text) {
  return Cf<CFStringRef>(CFStringCreateWithBytes(
      kCFAllocatorDefault, reinterpret_cast<const UInt8*>(text.data()),
      static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false));
}

// The string \a attribute of \a descriptor; empty if it has none.
std::string StringAttribute(CTFontDescriptorRef descriptor,
                            CFStringRef attribute) {
  const Cf<CFTypeRef> value(
      CTFontDescriptorCopyAttribute(descriptor, attribute));
  if (!value || CFGetTypeID(value.Get()) != CFStringGetTypeID()) {
    return {};
  }
  return Utf8(static_cast<CFStringRef>(value.Get()));
}

// The path of the file of \a descriptor's font; empty if it is no local
// file.
std::string Path(CTFontDescriptorRef descriptor) {
  const Cf<CFTypeRef> value(
      CTFontDescriptorCopyAttribute(descriptor, kCTFontURLAttribute));
  if (!value || CFGetTypeID(value.Get()) != CFURLGetTypeID()) {
    return {};
  }
  char path[PATH_MAX] = {};
  if (!CFURLGetFileSystemRepresentation(static_cast<CFURLRef>(value.Get()),
                                        true, reinterpret_cast<UInt8*>(path),
                                        sizeof path)) {
    return {};
  }
  return path;
}

// The PostScript name of \a face, as HarfBuzz reads it from its name table.
std::string PostScriptName(hb_face_t* face) {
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
  std::map<std::string, std::uint32_t, std::less<>> byName;
  // whether each face has glyphs FreeType draws (Drawable())
  std::vector<bool> drawable;
};

// Whether \a face has glyphs that FreeType, and so the backends, can draw:
// outlines (glyf, CFF, CFF2) or color bitmaps (sbix, CBDT). macOS 26's
// PingFang has only Apple's hvgl outlines; its Han characters stayed gaps.
bool Drawable(hb_face_t* face) {
  for (const hb_tag_t tag :
       {HB_TAG('g', 'l', 'y', 'f'), HB_TAG('C', 'F', 'F', ' '),
        HB_TAG('C', 'F', 'F', '2'), HB_TAG('s', 'b', 'i', 'x'),
        HB_TAG('C', 'B', 'D', 'T')}) {
    hb_blob_t* table = hb_face_reference_table(face, tag);
    const bool present = hb_blob_get_length(table) > 0;
    hb_blob_destroy(table);
    if (present) {
      return true;
    }
  }
  return false;
}

// The faces of the file at \a path; none for a file HarfBuzz cannot read.
FileFaces Faces(const std::string& path) {
  FileFaces faces;
  hb_blob_t* blob = hb_blob_create_from_file_or_fail(path.c_str());
  if (blob == nullptr) {
    return faces;
  }
  const unsigned int count = hb_face_count(blob);
  for (unsigned int index = 0; index < count; index++) {
    hb_face_t* face = hb_face_create(blob, index);
    faces.drawable.push_back(Drawable(face));
    if (count > 1) {
      const std::string name = PostScriptName(face);
      if (!name.empty()) {
        faces.byName.emplace(name, index);
      }
    }
    hb_face_destroy(face);
  }
  hb_blob_destroy(blob);
  return faces;
}

// The value of \a key in \a traits as \a T (CoreFoundation's
// \a type); nullopt without it.
template <typename T>
std::optional<T> Trait(CFDictionaryRef traits, CFStringRef key,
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

class CoreTextSource final : public FontSource {
 public:
  CoreTextSource() {
    // the user's first language: Han characters come in the fonts of its
    // region
    const Cf<CFArrayRef> languages(CFLocaleCopyPreferredLanguages());
    if (languages && CFArrayGetCount(languages.Get()) > 0) {
      const auto* language =
          static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages.Get(), 0));
      CFRetain(language);
      fLanguage = Cf<CFStringRef>(language);
    }
  }

  std::optional<FontLocation> Fallback(
      char32_t codePoint, const FontFamilyStyle& like) const override {
    if (codePoint > 0x10ffff || (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
      return std::nullopt;
    }
    UniChar characters[2] = {};
    CFIndex length = 1;
    if (codePoint >= 0x10000) {
      const char32_t value = codePoint - 0x10000;
      characters[0] = static_cast<UniChar>(0xd800 + (value >> 10));
      characters[1] = static_cast<UniChar>(0xdc00 + (value & 0x3ff));
      length = 2;
    } else {
      characters[0] = static_cast<UniChar>(codePoint);
    }
    const Cf<CFStringRef> text(
        CFStringCreateWithCharacters(kCFAllocatorDefault, characters, length));
    const Cf<CTFontRef> base = _BaseFont(like);
    if (!text || !base) {
      return std::nullopt;
    }

    // The font macOS takes, if the backends can draw it
    Cf<CTFontRef> font;
    if (__builtin_available(macOS 10.15, *)) {
      font = Cf<CTFontRef>(CTFontCreateForStringWithLanguage(
          base.Get(), text.Get(), CFRangeMake(0, length), fLanguage.Get()));
    } else {
      font = Cf<CTFontRef>(CTFontCreateForString(base.Get(), text.Get(),
                                                 CFRangeMake(0, length)));
    }
    if (!font) {
      return std::nullopt;
    }
    std::optional<FontLocation> found;
    switch (_Check(font.Get(), characters, length, found)) {
      case Verdict::Usable:
        return found;
      case Verdict::Missing:
        // macOS has no font for it: none (a search through all
        // fonts would take long for every such character)
        return std::nullopt;
      case Verdict::Undrawable:
        break;
    }

    // A font of macOS the backends cannot draw: first the one taken
    // in its place before (the next Han character likely is there too)
    const Cf<CFStringRef> undrawableName(CTFontCopyPostScriptName(font.Get()));
    const std::string undrawable = Utf8(undrawableName.Get());
    Cf<CTFontDescriptorRef> before;
    {
      std::scoped_lock lock(fLock);
      if (const auto known = fReplacements.find(undrawable);
          known != fReplacements.end()) {
        CFRetain(known->second.Get());
        before = Cf<CTFontDescriptorRef>(known->second.Get());
      }
    }
    if (before) {
      const Cf<CTFontRef> again(
          CTFontCreateWithFontDescriptor(before.Get(), kSize, nullptr));
      if (again &&
          _Check(again.Get(), characters, length, found) == Verdict::Usable) {
        return found;
      }
    }

    // else the next one in macOS's cascade for the user's language
    const void* languages[] = {fLanguage.Get()};
    const Cf<CFArrayRef> languageList(
        fLanguage ? CFArrayCreate(kCFAllocatorDefault, languages, 1,
                                  &kCFTypeArrayCallBacks)
                  : nullptr);
    const Cf<CFArrayRef> cascade(CTFontCopyDefaultCascadeListForLanguages(
        base.Get(), languageList.Get()));
    found = _FirstUsable(cascade.Get(), characters, length, undrawable);
    if (found.has_value()) {
      return found;
    }

    // else any of the system's fonts that has it
    const Cf<CFCharacterSetRef> set(CFCharacterSetCreateWithCharactersInRange(
        kCFAllocatorDefault, CFRangeMake(static_cast<CFIndex>(codePoint), 1)));
    const void* keys[] = {kCTFontCharacterSetAttribute};
    const void* values[] = {set.Get()};
    const Cf<CFDictionaryRef> attributes(CFDictionaryCreate(
        kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks));
    const Cf<CTFontDescriptorRef> wanted(
        CTFontDescriptorCreateWithAttributes(attributes.Get()));
    const Cf<CFSetRef> mandatory(
        CFSetCreate(kCFAllocatorDefault, keys, 1, &kCFTypeSetCallBacks));
    const Cf<CFArrayRef> matching(
        wanted ? CTFontDescriptorCreateMatchingFontDescriptors(wanted.Get(),
                                                               mandatory.Get())
               : nullptr);
    return _FirstUsable(matching.Get(), characters, length, undrawable);
  }

  std::vector<SourceFont> List() const override {
    std::vector<SourceFont> list;
    const Cf<CTFontCollectionRef> collection(
        CTFontCollectionCreateFromAvailableFonts(nullptr));
    if (!collection) {
      return list;
    }
    const Cf<CFArrayRef> descriptors(
        CTFontCollectionCreateMatchingFontDescriptors(collection.Get()));
    if (!descriptors) {
      return list;
    }
    std::set<std::pair<std::string, std::string>> seen;
    const CFIndex count = CFArrayGetCount(descriptors.Get());
    for (CFIndex i = 0; i < count; i++) {
      const auto* descriptor = static_cast<CTFontDescriptorRef>(
          CFArrayGetValueAtIndex(descriptors.Get(), i));
      std::string family =
          StringAttribute(descriptor, kCTFontFamilyNameAttribute);
      std::string style =
          StringAttribute(descriptor, kCTFontStyleNameAttribute);
      // the system's own fonts (".SF NS") are not for choosing
      if (family.empty() || style.empty() || family.front() == '.' ||
          seen.contains({family, style})) {
        continue;
      }
      std::optional<FontLocation> location = _Location(descriptor);
      if (!location.has_value()) {
        continue;
      }
      seen.emplace(family, style);

      BFontFaceFlags face;
      bool fixed = false;
      const Cf<CFTypeRef> traits(
          CTFontDescriptorCopyAttribute(descriptor, kCTFontTraitsAttribute));
      if (traits && CFGetTypeID(traits.Get()) == CFDictionaryGetTypeID()) {
        const auto* dictionary = static_cast<CFDictionaryRef>(traits.Get());
        // the class of the font is in the top bits: as a signed
        // number negative, so read as 64 bits and cut
        const auto symbolic = static_cast<CTFontSymbolicTraits>(
            Trait<std::int64_t>(dictionary, kCTFontSymbolicTrait,
                                kCFNumberSInt64Type)
                .value_or(0));
        const double weight =
            Trait<double>(dictionary, kCTFontWeightTrait, kCFNumberDoubleType)
                .value_or(0);
        if (weight >= kHeavyWeight) {
          face |= BFontFace::Heavy;
        } else if (weight >= kBoldWeight ||
                   (symbolic & kCTFontTraitBold) != 0) {
          face |= BFontFace::Bold;
        } else if (weight <= kLightWeight) {
          face |= BFontFace::Light;
        }
        if ((symbolic & kCTFontTraitItalic) != 0) {
          face |= BFontFace::Italic;
        }
        fixed = (symbolic & kCTFontTraitMonoSpace) != 0;
      }
      if (face.IsEmpty()) {
        face = BFontFace::Regular;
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
  static Cf<CTFontRef> _BaseFont(const FontFamilyStyle& like) {
    Cf<CTFontRef> font;
    if (!like.family.empty()) {
      const Cf<CFStringRef> family = String(like.family);
      const void* keys[] = {kCTFontFamilyNameAttribute};
      const void* values[] = {family.Get()};
      const Cf<CFDictionaryRef> attributes(CFDictionaryCreate(
          kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
          &kCFTypeDictionaryValueCallBacks));
      const Cf<CTFontDescriptorRef> wanted(
          CTFontDescriptorCreateWithAttributes(attributes.Get()));
      const Cf<CTFontDescriptorRef> match(
          wanted ? CTFontDescriptorCreateMatchingFontDescriptor(wanted.Get(),
                                                                nullptr)
                 : nullptr);
      if (match && StringAttribute(match.Get(), kCTFontFamilyNameAttribute) ==
                       like.family) {
        font = Cf<CTFontRef>(
            CTFontCreateWithFontDescriptor(match.Get(), kSize, nullptr));
      }
    }
    if (!font) {
      font = Cf<CTFontRef>(
          CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, kSize, nullptr));
    }
    if (!font) {
      return font;
    }
    CTFontSymbolicTraits traits = 0;
    if (like.face.Has(BFontFace::Bold) || like.face.Has(BFontFace::Heavy)) {
      traits |= kCTFontTraitBold;
    }
    if (like.face.Has(BFontFace::Italic)) {
      traits |= kCTFontTraitItalic;
    }
    if (traits != 0) {
      Cf<CTFontRef> styled(CTFontCreateCopyWithSymbolicTraits(
          font.Get(), 0, nullptr, traits, traits));
      if (styled) {
        return styled;
      }
    }
    return font;
  }

  enum class Verdict {
    Missing,     // without the characters, or LastResort, or no local file
    Undrawable,  // with them, but no glyphs the backends draw
    Usable
  };

  // Whether \a font has \a characters, is not LastResort (which shows
  // every character as its code) and the backends can draw it; its file
  // and face in \a location if it is usable.
  Verdict _Check(CTFontRef font, const UniChar* characters, CFIndex length,
                 std::optional<FontLocation>& location) const {
    CGGlyph glyphs[2] = {};
    if (!CTFontGetGlyphsForCharacters(font, characters, glyphs, length) ||
        glyphs[0] == 0) {
      return Verdict::Missing;
    }
    const Cf<CFStringRef> name(CTFontCopyPostScriptName(font));
    if (Utf8(name.Get()) == "LastResort") {
      return Verdict::Missing;
    }
    const Cf<CTFontDescriptorRef> descriptor(CTFontCopyFontDescriptor(font));
    if (!descriptor) {
      return Verdict::Missing;
    }
    bool drawable = false;
    std::optional<FontLocation> found = _Location(descriptor.Get(), &drawable);
    if (!found.has_value()) {
      return Verdict::Missing;
    }
    if (!drawable) {
      return Verdict::Undrawable;
    }
    location = std::move(found);
    return Verdict::Usable;
  }

  // The first font of \a descriptors that _Check() finds usable, kept as
  // the one in place of the font \a undrawable.
  std::optional<FontLocation> _FirstUsable(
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
          CTFontCreateWithFontDescriptor(descriptor, kSize, nullptr));
      std::optional<FontLocation> found;
      if (!font ||
          _Check(font.Get(), characters, length, found) != Verdict::Usable) {
        continue;
      }
      CFRetain(descriptor);
      std::scoped_lock lock(fLock);
      fReplacements.insert_or_assign(undrawable,
                                     Cf<CTFontDescriptorRef>(descriptor));
      return found;
    }
    return std::nullopt;
  }

  // The file and face of \a descriptor's font, if it is a local file; with
  // \a drawable whether the backends can draw that face.
  std::optional<FontLocation> _Location(CTFontDescriptorRef descriptor,
                                        bool* drawable = nullptr) const {
    std::string path = Path(descriptor);
    if (path.empty()) {
      return std::nullopt;
    }
    const std::string name = StringAttribute(descriptor, kCTFontNameAttribute);
    std::scoped_lock lock(fLock);
    auto known = fFaces.find(path);
    if (known == fFaces.end()) {
      known = fFaces.emplace(path, Faces(path)).first;
    }
    const FileFaces& faces = known->second;
    const auto face = faces.byName.find(name);
    const std::uint32_t index = face != faces.byName.end() ? face->second : 0;
    if (drawable != nullptr) {
      *drawable = index < faces.drawable.size() && faces.drawable[index];
    }
    return FontLocation{std::move(path), index};
  }

  Cf<CFStringRef> fLanguage;
  mutable std::mutex fLock;
  // the faces of the files met so far
  mutable std::map<std::string, FileFaces, std::less<>> fFaces;
  // the font taken in place of one the backends cannot draw, by the
  // PostScript name of that one
  mutable std::map<std::string, Cf<CTFontDescriptorRef>, std::less<>>
      fReplacements;
};

}  // namespace

std::expected<std::unique_ptr<FontSource>, Error> CreateCoreTextSource() {
  return std::make_unique<CoreTextSource>();
}

#else

std::expected<std::unique_ptr<FontSource>, Error> CreateCoreTextSource() {
  return Failure(ErrorCode::NotSupported, "no CoreText on this system");
}

#endif

}  // namespace ngui::text
