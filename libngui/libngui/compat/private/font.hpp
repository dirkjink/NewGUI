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

#include <libngui/text/text_system.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::compat {

struct FontHeight {
  float ascent;
  float descent;
  float leading;
};

class Font {
 public:
  Font();
  // Without metrics until CompatView::font() gives one, as Haiku's
  // `BFont font; view->GetFont(&font);`.
  explicit Font(const text::TextSystem& text,
                text::FontRole role = text::FontRole::plain);
  // a font of NewGUI's (text::Font::spec()), e.g. a
  // view's (View::set_font())
  Font(const text::TextSystem& text, const text::FontSpec& spec);

  [[nodiscard]] float size() const;
  void set_size(float size);
  [[nodiscard]] float false_bold_width() const;
  void set_false_bold_width(float width);
  [[nodiscard]] text::FontRole role() const;
  [[nodiscard]] const text::TextSystem& text() const;

  float string_width(const char* string) const;
  [[nodiscard]] FontHeight height() const;
  [[nodiscard]] std::string truncate_string(std::string_view text,
                                            text::TruncationMode truncation,
                                            float width) const;

  // The scale from the role's size to this font's size; 1 for a
  // FontSpec, which has its size.
  [[nodiscard]] float scale() const;
  // \a string shaped in this font at its size.
  text::ShapedText shape(const char* string) const;

 private:
  static const text::TextSystem& no_text();

  const text::TextSystem* text_;
  text::FontRole role_;
  float size_;
  float false_bold_width_ = 0;
  std::optional<text::FontSpec> spec_;
};

inline const text::TextSystem& Font::no_text() {
  class NoText : public text::TextSystem {
   public:
    [[nodiscard]] float font_size(text::FontRole /*role*/) const override {
      return 0;
    }

    [[nodiscard]] text::FontHeight height(
        text::FontRole /*role*/) const override {
      return {.ascent = 0, .descent = 0, .leading = 0};
    }

    [[nodiscard]] float string_width(std::string_view /*text*/,
                                     text::FontRole /*role*/) const override {
      return 0;
    }

    [[nodiscard]] std::string truncate(std::string_view text, float /*width*/,
                                       text::TruncationMode /*mode*/,
                                       text::FontRole /*role*/) const override {
      return std::string(text);
    }

    [[nodiscard]] text::ShapedText shape(
        std::string_view /*text*/, text::FontRole /*role*/) const override {
      return {};
    }
  };
  static const NoText instance;
  return instance;
}

inline Font::Font() : Font(no_text()) {}

inline Font::Font(const text::TextSystem& text, text::FontRole role)
    : text_(&text), role_(role), size_(text.font_size(role)) {}

inline Font::Font(const text::TextSystem& text, const text::FontSpec& spec)
    : text_(&text),
      role_(text::FontRole::plain),
      size_(spec.size),
      false_bold_width_(spec.false_bold_width),
      spec_(spec) {}

inline float Font::size() const { return size_; }

inline void Font::set_size(float size) {
  if (size <= 0) {
    return;
  }
  size_ = size;
  if (spec_.has_value()) {
    spec_->size = size;
  }
}

inline float Font::false_bold_width() const { return false_bold_width_; }

inline void Font::set_false_bold_width(float width) {
  false_bold_width_ = width > 0 ? width : 0;
}

inline text::FontRole Font::role() const { return role_; }

inline const text::TextSystem& Font::text() const { return *text_; }

inline float Font::scale() const {
  if (spec_.has_value()) {
    return 1.0F;
  }
  const float role_size = text_->font_size(role_);
  return role_size > 0 ? size_ / role_size : 1.0F;
}

inline text::ShapedText Font::shape(const char* string) const {
  const std::string_view text = string != nullptr ? string : "";
  if (spec_.has_value()) {
    return text_->shape(text, *spec_);
  }
  text::ShapedText shaped = text_->shape(text, role_);
  const float factor = scale();
  shaped.size_px *= factor;
  shaped.advance *= factor;
  for (gfx::Point& position : shaped.positions) {
    position.x *= factor;
    position.y *= factor;
  }
  return shaped;
}

inline float Font::string_width(const char* string) const {
  if (spec_.has_value()) {
    return text_->string_width(string != nullptr ? string : "", *spec_);
  }
  return text_->string_width(string != nullptr ? string : "", role_) * scale();
}

inline FontHeight Font::height() const {
  if (spec_.has_value()) {
    const text::FontHeight metrics = text_->height(*spec_);
    return {.ascent = metrics.ascent,
            .descent = metrics.descent,
            .leading = metrics.leading};
  }
  const text::FontHeight metrics = text_->height(role_);
  const float factor = scale();
  return {.ascent = metrics.ascent * factor,
          .descent = metrics.descent * factor,
          .leading = metrics.leading * factor};
}

inline std::string Font::truncate_string(std::string_view text,
                                         text::TruncationMode truncation,
                                         float width) const {
  std::string shown =
      spec_.has_value()
          ? text_->truncate(text, width, truncation, *spec_)
          : text_->truncate(text, width / scale(), truncation, role_);
  text::TextSystem::report_truncation(text, shown);
  return shown;
}

}  // namespace ngui::compat
