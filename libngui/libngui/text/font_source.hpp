/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief FontSource: where fonts come from, and FontLocation, a face in a
/// file.

#include <libngui/error.hpp>
#include <libngui/export_text.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::text {

/// Where a font is: a font file and the face in it.
struct FontLocation {
  std::string path;  ///< The file, UTF-8.
  /// The face in a collection (.ttc), 0 otherwise. The upper 16 bits are the
  /// named instance of a variable font, from 1 in the order of the file; 0 for
  /// the default one.
  std::uint32_t face_index = 0;

  /// The same file and face.
  /// \return Whether path and face index are equal.
  bool operator==(const FontLocation&) const = default;
};

/// A font of the system, as a FontSource lists it.
struct SourceFont {
  FontLocation location;  ///< Where it is.
  std::string family;     ///< Its family, e.g. "DejaVu Serif".
  std::string style;      ///< Its style, e.g. "Bold Italic".
  FontFaceFlags face;     ///< How it looks.
  /// Monospaced, as the system sees it (fontconfig: from the advances of the
  /// glyphs, so a font with a few wider glyphs may not be, and one with only
  /// ideographs may).
  bool fixed = false;
};

/// The fonts of the system for a FontTextSystem: which fonts there
/// are, and where to find a font for characters the fonts it has do not have.
/// Implemented over the system's font services (fontconfig, DirectWrite,
/// CoreText) and, in tests, over fixed files. Thread-safe: several window
/// threads shape at once.
class LIBNGUI_TEXT_EXPORT FontSource {
 public:
  FontSource() = default;
  virtual ~FontSource() = default;
  FontSource(const FontSource&) = delete;
  FontSource& operator=(const FontSource&) = delete;
  FontSource(FontSource&&) = delete;
  FontSource& operator=(FontSource&&) = delete;

  /// A font that has \a code_point, as like the font \a like as the system can
  /// find; nullopt if it has none.
  /// \param code_point The Unicode code point the font must have.
  /// \param like The family and style the font should resemble.
  /// \return The font's file and face; std::nullopt if the system has no font
  /// with \a code_point.
  [[nodiscard]] virtual std::optional<FontLocation> fallback(
      char32_t code_point, const FontFamilyStyle& like) const = 0;
  /// The fonts of the system, a family and style once, for Haiku's
  /// get_font_family(); none by default.
  /// \return The fonts, each family and style once; empty by default.
  [[nodiscard]] virtual std::vector<SourceFont> list() const;
};

/// The font source of this system: DirectWrite under Windows, CoreText under
/// macOS, fontconfig under Linux and other Unix systems (if its library is
/// there), else none (nullptr).
/// \return The source, owned by the caller; nullptr if the system has none.
[[nodiscard]] LIBNGUI_TEXT_EXPORT std::unique_ptr<FontSource>
system_font_source();

/// A FontSource over fontconfig (Linux and other Unix systems except macOS),
/// its library libfontconfig.so.1 loaded at run time, so that the system's
/// configuration in /etc/fonts applies (a fontconfig of vcpkg would look for
/// its own). \a config_file replaces that configuration (fonts.conf, for
/// tests); empty for the system's. not_supported on other systems or without
/// the library, io_error if fontconfig cannot read its configuration.
///
/// fallback() asks fontconfig for the fonts sorted by how well they match the
/// family, weight and slant of the font to resemble (FcFontSort(), the system's
/// preferences and aliases included) and takes the first TrueType or CFF font
/// that has the character. list() lists those fonts. Of a variable font each
/// named instance ("Bold", "Condensed Light") is a font of its own.
/// \param config_file The path of a fonts.conf to use instead of the system's
/// configuration; empty for the system's.
/// \return The source; ErrorCode::not_supported on other systems or without the
/// library, ErrorCode::io_error if fontconfig cannot read its configuration.
[[nodiscard]] LIBNGUI_TEXT_EXPORT
    std::expected<std::unique_ptr<FontSource>, Error>
    create_fontconfig_source(std::string_view config_file = {});

/// A FontSource over DirectWrite (Windows 8.1 and later), with the system's
/// font collection. not_supported on other systems, io_error if DirectWrite
/// cannot be started.
///
/// fallback() asks the system's font fallback (IDWriteFontFallback) for the
/// font Windows itself would take for the character after the family, weight
/// and slant of the font to resemble. list() lists the fonts of the system's
/// collection, without the faces DirectWrite only simulates (an emboldened or
/// slanted regular face) and fonts that are not local files. Of a variable
/// font each named instance is a font of its own (Windows 10 1803 and later;
/// before, all stand for the default one).
/// \return The source; ErrorCode::not_supported on other systems,
/// ErrorCode::io_error if DirectWrite cannot be started.
[[nodiscard]] LIBNGUI_TEXT_EXPORT
    std::expected<std::unique_ptr<FontSource>, Error>
    create_directwrite_source();

/// A FontSource over CoreText (macOS), with the system's fonts. not_supported
/// on other systems.
///
/// fallback() asks the system's cascade of fonts
/// (CTFontCreateForStringWithLanguage(), in the user's first language) for the
/// font macOS itself would take for the character after the family, weight and
/// slant of the font to resemble; without that family, after the system's font.
/// A font that does not have the character (LastResort) counts as none, as does
/// one whose glyphs FreeType cannot draw (no glyf, CFF, CFF2, sbix or CBDT
/// table; macOS 26's PingFang has only Apple's hvgl): then the font taken in
/// its place before, else the next font of macOS's cascade list for the
/// language that the backends can draw, else any of the system's fonts with the
/// character. A character macOS has no font for finds none at once, without
/// that search. list() lists the available fonts, without the system's own
/// (their family starts with "."). The face of a collection (.ttc) is found by
/// its PostScript name. Of a variable font each named
/// instance is a font of its own.
/// \return The source; ErrorCode::not_supported on other systems.
[[nodiscard]] LIBNGUI_TEXT_EXPORT
    std::expected<std::unique_ptr<FontSource>, Error>
    create_core_text_source();

}  // namespace ngui::text
