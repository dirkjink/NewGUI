// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/scoped_look.hpp"
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::text;

constexpr float tolerance = 1e-3F;

// The test collection: face 0 (Noto Sans CJK JP) has 一 日 本 語, face 1
// (Noto Sans CJK KR) 한 글; tests/data/fonts/README.md.
const std::string collection =
    std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansCJK-Subset.ttc";

// A font source over the test collection that records what it is asked:
// Han in face 0, Hangul in face 1, Thai in a file that does not exist,
// U+0E02 in a face the collection does not have, and an emoji in face 0,
// which lacks it.
class TestSource : public FontSource {
 public:
  struct Request {
    char32_t code_point;
    std::string family;
    std::string style;
  };

  explicit TestSource(std::shared_ptr<std::vector<Request>> requests)
      : requests_(std::move(requests)) {}

  std::optional<FontLocation> fallback(
      char32_t code_point, const text::FontFamilyStyle& like) const override {
    {
      const std::scoped_lock lock(lock_);
      requests_->push_back({.code_point = code_point,
                            .family = like.family,
                            .style = like.style});
    }
    if (code_point >= 0x4e00 && code_point <= 0x9fff) {
      return FontLocation{.path = collection, .face_index = 0};
    }
    if (code_point >= 0xac00 && code_point <= 0xd7af) {
      return FontLocation{.path = collection, .face_index = 1};
    }
    if (code_point == 0x0e01) {
      return FontLocation{
          .path = std::string(LIBNGUI_TEST_FONTS_DIR) + "/missing.ttf",
          .face_index = 0};
    }
    if (code_point == 0x0e02) {
      return FontLocation{.path = collection, .face_index = 7};
    }
    if (code_point == 0x1f600) {
      return FontLocation{.path = collection, .face_index = 0};
    }
    return std::nullopt;
  }

 private:
  mutable std::mutex lock_;
  std::shared_ptr<std::vector<Request>> requests_;
};

TEST(FontFallbackTest, CharactersComeFromTheOtherBundledFonts) {
  // What is tested: "a→b" in the plain role of the bundled text system:
  // Noto Sans has no arrows, Noto Sans Mono has; "一" that no bundled font
  // has; "→" truncated.
  // Success criteria: Three runs: "a" in font 1, "→" in font 3 (a real
  // glyph, not the missing one), "b" in font 1; runs() views them with
  // their clusters, offsets in the whole text (0, 1, 4). The arrow is
  // Noto Sans Mono's 7.2 px wide (600 units at 12 px), so "b" starts
  // 7.2 px after the arrow; string_width() is the advance of all. "一"
  // stays in font 1 as its missing glyph, in one run. Truncation uses the
  // arrow's 7.2 px: "→…" fits 20 px.
  // Why it matters: Text must not show boxes for characters the default
  // font lacks while another font has them.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = std::move(*FontTextSystem::create_bundled());

  // When
  const text::ShapedText shaped = text->shape("a→b", text::FontRole::plain);
  const std::vector<gfx::GlyphRun> runs = shaped.runs();
  const text::ShapedText none = text->shape("一", text::FontRole::plain);

  // Then
  ASSERT_EQ(shaped.glyphs.size(), 3U);
  ASSERT_EQ(shaped.font_runs.size(), 3U);
  EXPECT_EQ(shaped.font_runs[0].font, 1U);
  EXPECT_EQ(shaped.font_runs[1].font, 3U);
  EXPECT_EQ(shaped.font_runs[1].end, 2U);
  EXPECT_EQ(shaped.font_runs[2].font, 1U);
  EXPECT_EQ(shaped.font_of(1), 3U);
  EXPECT_NE(shaped.glyphs[1], 0U);
  EXPECT_EQ(shaped.clusters, (std::vector<std::uint32_t>{0, 1, 4}));
  EXPECT_NEAR(shaped.positions[2].x - shaped.positions[1].x, 7.2F, tolerance);
  EXPECT_NEAR(text->string_width("a→b", text::FontRole::plain), shaped.advance,
              tolerance);
  ASSERT_EQ(runs.size(), 3U);
  EXPECT_EQ(runs[1].font, 3U);
  ASSERT_EQ(runs[1].glyphs.size(), 1U);
  ASSERT_EQ(runs[1].clusters.size(), 1U);
  EXPECT_EQ(runs[1].clusters[0], 1U);
  EXPECT_EQ(runs[2].clusters[0], 4U);
  EXPECT_EQ(runs[1].text.size(), 5U);
  ASSERT_EQ(none.glyphs.size(), 1U);
  EXPECT_EQ(none.glyphs[0], 0U);
  EXPECT_TRUE(none.font_runs.empty());
  EXPECT_EQ(none.runs().size(), 1U);
  EXPECT_EQ(text->truncate("→→→→", 20, text::TruncationMode::end,
                           text::FontRole::plain),
            "→…");
  EXPECT_EQ(text->fonts().size(), 6U);
}

TEST(FontFallbackTest, ASourceAddsFontsOfTheSystem) {
  // What is tested: A text system whose source finds the test collection:
  // "a日本한X😀" in the plain role, shaped twice; "日" in the bold role;
  // "一一一" truncated to 25 px; Thai characters whose fonts cannot be
  // read (a missing file, a face the collection lacks).
  // Success criteria: Runs "a" in font 1, "日本" in font 7 (face 0; the
  // six bundled fonts have 1 to 6), "한" in font 8 (face 1), "X😀" in
  // font 1 (the source's font lacks the emoji, which stays a missing
  // glyph). fonts() lists 7 and 8 with their face indices and the mapped
  // file. The source is asked once per font and character, like the font
  // asked for ("Noto Sans" "Regular", then "Bold"), not again for the
  // second shaping; the bold "日" reuses font 7. Truncation uses 一's
  // 12 px (1000 units): "一…" fits 25 px, two would not. Unreadable fonts
  // are not added and the text keeps its font.
  // Why it matters: Fonts of the system fill in what the bundled ones
  // lack, loaded once and handed to the backends.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto requests = std::make_shared<std::vector<TestSource::Request>>();
  const auto text = std::move(
      *FontTextSystem::create(std::make_unique<TestSource>(requests)));

  // When
  const text::ShapedText shaped =
      text->shape("a日本한X\U0001f600", text::FontRole::plain);
  const std::size_t asked = requests->size();
  (void)text->shape("a日本한X\U0001f600", text::FontRole::plain);
  const std::size_t asked_again = requests->size();
  const text::ShapedText bold = text->shape("日", text::FontRole::bold);
  const std::string truncated = text->truncate(
      "一一一", 25, text::TruncationMode::end, text::FontRole::plain);
  const text::ShapedText thai = text->shape("กข", text::FontRole::plain);
  const std::vector<text::FontFile> fonts = text->fonts();

  // Then
  ASSERT_EQ(shaped.font_runs.size(), 4U);
  EXPECT_EQ(shaped.font_runs[0].font, 1U);
  EXPECT_EQ(shaped.font_runs[1].font, 7U);
  EXPECT_EQ(shaped.font_runs[1].end, 3U);
  EXPECT_EQ(shaped.font_runs[2].font, 8U);
  EXPECT_EQ(shaped.font_runs[3].font, 1U);
  EXPECT_NE(shaped.glyphs[1], 0U);
  EXPECT_NE(shaped.glyphs[3], 0U);
  EXPECT_EQ(shaped.glyphs.back(), 0U);
  EXPECT_EQ(asked, 4U);
  EXPECT_EQ(asked_again, asked);
  ASSERT_GE(requests->size(), 5U);
  EXPECT_EQ((*requests)[0].family, "Noto Sans");
  EXPECT_EQ((*requests)[0].style, "Regular");
  EXPECT_EQ((*requests)[4].style, "Bold");
  ASSERT_EQ(bold.font_runs.size(), 1U);
  EXPECT_EQ(bold.font_runs[0].font, 7U);
  EXPECT_EQ(truncated, "一…");
  EXPECT_TRUE(thai.font_runs.empty());
  ASSERT_EQ(fonts.size(), 8U);
  EXPECT_EQ(fonts[6].id, 7U);
  EXPECT_EQ(fonts[6].face_index, 0U);
  EXPECT_EQ(fonts[7].id, 8U);
  EXPECT_EQ(fonts[7].face_index, 1U);
  EXPECT_GT(fonts[7].data.size(), 1000U);
}

TEST(FontFallbackTest, ClustersStayTogetherAndThreadsShareTheFonts) {
  // What is tested: "日" with a combining acute accent (one grapheme
  // cluster; the collection lacks the accent, Noto Sans has it), and
  // "日한" shaped from eight threads at once on a new text system.
  // Success criteria: The cluster stays in one run, font 7 (after the six
  // bundled fonts), both glyphs with cluster 0. From the threads every
  // shaping has the same runs, and each font is loaded once: fonts() has
  // eight.
  // Why it matters: Splitting a cluster between fonts would draw an
  // accent away from its letter; window threads shape at once (the text
  // system is thread-safe).
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto requests = std::make_shared<std::vector<TestSource::Request>>();
  const auto text = std::move(
      *FontTextSystem::create(std::make_unique<TestSource>(requests)));
  const auto shared =
      std::move(*FontTextSystem::create(std::make_unique<TestSource>(
          std::make_shared<std::vector<TestSource::Request>>())));

  // When
  const text::ShapedText accented = text->shape("日́", text::FontRole::plain);
  std::atomic<int> wrong = 0;
  std::vector<std::thread> threads;
  threads.reserve(8);
  for (int i = 0; i < 8; i++) {
    threads.emplace_back([&] {
      for (int k = 0; k < 20; k++) {
        const text::ShapedText shaped =
            shared->shape("日한", text::FontRole::plain);
        if (shaped.font_runs.size() != 2 || shaped.font_runs[0].font == 1 ||
            shaped.font_runs[1].font == 1) {
          wrong++;
        }
      }
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }

  // Then
  ASSERT_EQ(accented.glyphs.size(), 2U);
  ASSERT_EQ(accented.font_runs.size(), 1U);
  EXPECT_EQ(accented.font_runs[0].font, 7U);
  EXPECT_EQ(accented.clusters, (std::vector<std::uint32_t>{0, 0}));
  EXPECT_EQ(wrong, 0);
  EXPECT_EQ(shared->fonts().size(), 8U);
}

}  // namespace
