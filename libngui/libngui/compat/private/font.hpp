/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

// Haiku's BFont as far as the ported looks use it: size, width, height and
// truncation, over the TextSystem of the DrawContext. Metrics scale linearly
// from the role's own size to the size set here; that is exact without
// hinting, and hinting is off (specification 13.4).

#include <optional>
#include <string>

#include <libngui/compat/private/support_defs.hpp>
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
  BFont(const text::TextSystem& text,
        text::FontRole role = text::FontRole::plain);
  BFont(const text::TextSystem& text, const text::FontSpec& spec);
  // a font of NewGUI's (ngui::BFont::Spec()), e.g. a
  // view's (BView::SetFont())

  float Size() const;
  void SetSize(float size);
  float FalseBoldWidth() const;
  void SetFalseBoldWidth(float width);
  text::FontRole Role() const;
  const text::TextSystem& Text() const;

  float StringWidth(const char* string) const;
  void GetHeight(font_height* height) const;
  void TruncateString(std::string* inOut, uint32 mode, float width) const;

  // The scale from the role's size to this font's size; 1 for a
  // FontSpec, which has its size.
  float Scale() const;
  // \a string shaped in this font at its size.
  text::ShapedText Shape(const char* string) const;

 private:
  static const text::TextSystem& _NoText();

  const text::TextSystem* fText;
  text::FontRole fRole;
  float fSize;
  float fFalseBoldWidth = 0;
  std::optional<text::FontSpec> fSpec;
};

inline const text::TextSystem& BFont::_NoText() {
  class NoText : public text::TextSystem {
   public:
    float font_size(text::FontRole) const override { return 0; }

    text::FontHeight height(text::FontRole) const override { return {0, 0, 0}; }

    float string_width(std::string_view, text::FontRole) const override {
      return 0;
    }

    std::string truncate(std::string_view text, float, text::TruncationMode,
                         text::FontRole) const override {
      return std::string(text);
    }

    text::ShapedText shape(std::string_view, text::FontRole) const override {
      return {};
    }
  };
  static const NoText kNoText;
  return kNoText;
}

inline BFont::BFont() : BFont(_NoText()) {}

inline BFont::BFont(const text::TextSystem& text, text::FontRole role)
    : fText(&text), fRole(role), fSize(text.font_size(role)) {}

inline BFont::BFont(const text::TextSystem& text, const text::FontSpec& spec)
    : fText(&text),
      fRole(text::FontRole::plain),
      fSize(spec.size),
      fFalseBoldWidth(spec.false_bold_width),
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

inline text::FontRole BFont::Role() const { return fRole; }

inline const text::TextSystem& BFont::Text() const { return *fText; }

inline float BFont::Scale() const {
  if (fSpec.has_value()) {
    return 1.0f;
  }
  const float roleSize = fText->font_size(fRole);
  return roleSize > 0 ? fSize / roleSize : 1.0f;
}

inline text::ShapedText BFont::Shape(const char* string) const {
  const std::string_view text = string != nullptr ? string : "";
  if (fSpec.has_value()) {
    return fText->shape(text, *fSpec);
  }
  text::ShapedText shaped = fText->shape(text, fRole);
  const float scale = Scale();
  shaped.size_px *= scale;
  shaped.advance *= scale;
  for (gfx::Point& position : shaped.positions) {
    position.x *= scale;
    position.y *= scale;
  }
  return shaped;
}

inline float BFont::StringWidth(const char* string) const {
  if (fSpec.has_value()) {
    return fText->string_width(string != nullptr ? string : "", *fSpec);
  }
  return fText->string_width(string != nullptr ? string : "", fRole) * Scale();
}

inline void BFont::GetHeight(font_height* height) const {
  if (fSpec.has_value()) {
    const text::FontHeight metrics = fText->height(*fSpec);
    *height = {metrics.ascent, metrics.descent, metrics.leading};
    return;
  }
  const text::FontHeight metrics = fText->height(fRole);
  const float scale = Scale();
  *height = {metrics.ascent * scale, metrics.descent * scale,
             metrics.leading * scale};
}

inline void BFont::TruncateString(std::string* inOut, uint32 mode,
                                  float width) const {
  const text::TruncationMode truncation =
      mode == B_TRUNCATE_BEGINNING ? text::TruncationMode::beginning
      : mode == B_TRUNCATE_MIDDLE  ? text::TruncationMode::middle
                                   : text::TruncationMode::end;
  std::string shown =
      fSpec.has_value()
          ? fText->truncate(*inOut, width, truncation, *fSpec)
          : fText->truncate(*inOut, width / Scale(), truncation, fRole);
  text::TextSystem::report_truncation(*inOut, shown);
  *inOut = std::move(shown);
}

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
