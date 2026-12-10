/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's BFont as far as the ported looks use it: size, width, height and
// truncation, over the TextSystem of the DrawContext. Metrics scale linearly
// from the role's own size to the size set here; that is exact without
// hinting, and hinting is off (specification 13.4).

#include <optional>
#include <string>

#include <libngui/support_defs.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::compat {

struct font_height {
  float ascent;
  float descent;
  float leading;
};

// Haiku's truncation modes.
enum {
  B_TRUNCATE_END = 0,
  B_TRUNCATE_BEGINNING = 1,
  B_TRUNCATE_MIDDLE = 2,
  B_TRUNCATE_SMART = 3
};

class BFont {
 public:
  BFont();
  // Without metrics until GetFont() fills it, as in
  // `BFont font; view->GetFont(&font);`.
  BFont(const TextSystem& text, FontRole role = FontRole::Plain);
  BFont(const TextSystem& text, const FontSpec& spec);
  // a font of NewGUI's (ngui::BFont::Spec()), e.g. a
  // view's (BView::SetFont())

  float Size() const;
  void SetSize(float size);
  float FalseBoldWidth() const;
  void SetFalseBoldWidth(float width);
  FontRole Role() const;
  const TextSystem& Text() const;

  float StringWidth(const char* string) const;
  void GetHeight(font_height* height) const;
  void TruncateString(std::string* inOut, uint32 mode, float width) const;

  // The scale from the role's size to this font's size; 1 for a
  // FontSpec, which has its size.
  float Scale() const;
  // \a string shaped in this font at its size.
  ShapedText Shape(const char* string) const;

 private:
  static const TextSystem& _NoText();

  const TextSystem* fText;
  FontRole fRole;
  float fSize;
  float fFalseBoldWidth = 0;
  std::optional<FontSpec> fSpec;
};

inline const TextSystem& BFont::_NoText() {
  class NoText : public TextSystem {
   public:
    float FontSize(FontRole) const override { return 0; }

    FontHeight Height(FontRole) const override { return {0, 0, 0}; }

    float StringWidth(std::string_view, FontRole) const override { return 0; }

    std::string Truncate(std::string_view text, float, TruncationMode,
                         FontRole) const override {
      return std::string(text);
    }

    ShapedText Shape(std::string_view, FontRole) const override { return {}; }
  };
  static const NoText kNoText;
  return kNoText;
}

inline BFont::BFont() : BFont(_NoText()) {}

inline BFont::BFont(const TextSystem& text, FontRole role)
    : fText(&text), fRole(role), fSize(text.FontSize(role)) {}

inline BFont::BFont(const TextSystem& text, const FontSpec& spec)
    : fText(&text),
      fRole(FontRole::Plain),
      fSize(spec.size),
      fFalseBoldWidth(spec.falseBoldWidth),
      fSpec(spec) {}

inline float BFont::Size() const { return fSize; }

inline void BFont::SetSize(float size) {
  if (size <= 0) {
    return;
  }
  fSize = size;
  if (fSpec.has_value()) {
    fSpec->size = size;
  }
}

inline float BFont::FalseBoldWidth() const { return fFalseBoldWidth; }

inline void BFont::SetFalseBoldWidth(float width) {
  fFalseBoldWidth = width > 0 ? width : 0;
}

inline FontRole BFont::Role() const { return fRole; }

inline const TextSystem& BFont::Text() const { return *fText; }

inline float BFont::Scale() const {
  if (fSpec.has_value()) {
    return 1.0f;
  }
  const float roleSize = fText->FontSize(fRole);
  return roleSize > 0 ? fSize / roleSize : 1.0f;
}

inline ShapedText BFont::Shape(const char* string) const {
  const std::string_view text = string != nullptr ? string : "";
  if (fSpec.has_value()) {
    return fText->Shape(text, *fSpec);
  }
  ShapedText shaped = fText->Shape(text, fRole);
  const float scale = Scale();
  shaped.sizePx *= scale;
  shaped.advance *= scale;
  for (gfx::Point& position : shaped.positions) {
    position.x *= scale;
    position.y *= scale;
  }
  return shaped;
}

inline float BFont::StringWidth(const char* string) const {
  if (fSpec.has_value()) {
    return fText->StringWidth(string != nullptr ? string : "", *fSpec);
  }
  return fText->StringWidth(string != nullptr ? string : "", fRole) * Scale();
}

inline void BFont::GetHeight(font_height* height) const {
  if (fSpec.has_value()) {
    const FontHeight metrics = fText->Height(*fSpec);
    *height = {metrics.ascent, metrics.descent, metrics.leading};
    return;
  }
  const FontHeight metrics = fText->Height(fRole);
  const float scale = Scale();
  *height = {metrics.ascent * scale, metrics.descent * scale,
             metrics.leading * scale};
}

inline void BFont::TruncateString(std::string* inOut, uint32 mode,
                                  float width) const {
  const TruncationMode truncation =
      mode == B_TRUNCATE_BEGINNING ? TruncationMode::Beginning
      : mode == B_TRUNCATE_MIDDLE  ? TruncationMode::Middle
                                   : TruncationMode::End;
  std::string shown =
      fSpec.has_value()
          ? fText->Truncate(*inOut, width, truncation, *fSpec)
          : fText->Truncate(*inOut, width / Scale(), truncation, fRole);
  TextSystem::ReportTruncation(*inOut, shown);
  *inOut = std::move(shown);
}

}  // namespace ngui::compat
