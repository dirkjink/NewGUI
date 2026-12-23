/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locale/catalog.hpp>

#include "support/mo_file.hpp"
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/locale/private/languages.hpp>
#include <libngui/locale/private/plural_forms.hpp>
#include <libngui/private/foundation/byte_view.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if !LIBNGUI_IS(OS_WINDOWS)
#  include <sys/stat.h>
#endif

// The context of this file's texts, for LIBNGUI_TRANSLATE().
constexpr const char* translation_context = "CatalogTest";

namespace {

using namespace ngui;
using test::mo_file;

constexpr const char* german_header =
    "Project-Id-Version: test\n"
    "Language: de\n"
    "Content-Type: text/plain; charset=UTF-8\n"
    "Plural-Forms: nplurals=2; plural=(n != 1);\n";

std::shared_ptr<const locale::Catalog> catalog(
    const std::vector<std::byte>& file) {
  auto catalog = locale::Catalog::from_data(file);
  EXPECT_TRUE(catalog.has_value()) << (catalog ? "" : catalog.error().message);
  return catalog.has_value() ? std::move(*catalog) : locale::Catalog::pseudo();
}

TEST(CatalogTest, TranslationsComeFromTheMoFile) {
  // What is tested: A German .mo file with "Open", "Open" in the context
  // "Menu" and the header, read in little and in big endian: get_string()
  // with and without contexts, of a text it lacks; language() and
  // count_items().
  // Success criteria: "Open" is "Öffnen"; in "Menu" "Öffnen…"; in a
  // context it lacks the translation without context; a text it lacks
  // comes back as the same pointer. Both byte orders read alike; the
  // language is "de", two texts.
  // Why it matters: Applications are translated by gettext catalogs, as
  // with Haiku's BCatalog.
  //
  // Given
  const std::vector<std::pair<std::string, std::string>> entries = {
      {"", german_header}, {"Open", "Öffnen"}, {"Menu\x04Open", "Öffnen…"}};
  const auto little = catalog(mo_file(entries));
  const auto big = catalog(mo_file(entries, true));
  const char* close = "Close";

  // When / Then
  for (const auto& catalog : {little, big}) {
    EXPECT_STREQ(catalog->get_string("Open"), "Öffnen");
    EXPECT_STREQ(catalog->get_string("Open", "Menu"), "Öffnen…");
    EXPECT_STREQ(catalog->get_string("Open", "Toolbar"), "Öffnen");
    EXPECT_EQ(catalog->get_string(close), close);
    EXPECT_EQ(catalog->language(), "de");
    EXPECT_EQ(catalog->count_items(), 2U);
  }
}

TEST(CatalogTest, ItReadsWhatMsgfmtWrites) {
  // What is tested: A German catalog as GNU msgfmt wrote it
  // (tests/data/catalogs/de.mo, from de.po beside it, a copy of the
  // demo's; little endian, with msgfmt's hash table, which the reader
  // does not need): texts in the context "Demo", one with an ellipsis
  // and one with line breaks, and the plural message.
  // Success criteria: "Quit" in "Demo" is "Beenden", "Open…" "Öffnen…",
  // the about text has its line breaks; "Clicked %d time(s)" is "%d-mal
  // geklickt" for 1 and 5; 72 texts, language "de".
  // Why it matters: Catalogs come from gettext's own tools, not from
  // NewGUI's tests.
  //
  // Given
  const auto catalog = locale::Catalog::load(LIBNGUI_TEST_CATALOG);

  // When / Then
  ASSERT_TRUE(catalog.has_value()) << catalog.error().message;
  EXPECT_STREQ((*catalog)->get_string("Quit", "Demo"), "Beenden");
  EXPECT_STREQ((*catalog)->get_string("Open\u2026", "Demo"), "Öffnen\u2026");
  EXPECT_STREQ((*catalog)->get_string(
                   "NewGUI\n\nHaiku's Interface Kit on SDL3 and Skia.", "Demo"),
               "NewGUI\n\nHaikus Interface Kit auf SDL3 und Skia.");
  EXPECT_STREQ((*catalog)->get_plural_string("Clicked %d time",
                                             "Clicked %d times", 1, "Demo"),
               "%d-mal geklickt");
  EXPECT_STREQ((*catalog)->get_plural_string("Clicked %d time",
                                             "Clicked %d times", 5, "Demo"),
               "%d-mal geklickt");
  EXPECT_EQ((*catalog)->count_items(), 72U);
  EXPECT_EQ((*catalog)->language(), "de");
}

TEST(CatalogTest, PluralsFollowTheCatalogsRule) {
  // What is tested: Plural messages "%d file(s)" in Polish (three forms
  // by its gettext rule), in Arabic (six forms), in German without a
  // Plural-Forms header, untranslated, and with fewer forms than the rule;
  // broken rules.
  // Success criteria: Polish: 1 plik, 2 and 22 pliki, 5 and 12 plików;
  // for Arabic 0, 1, 2, 3, 11, 100 take forms 0 to 5; German without a rule
  // takes n != 1; an untranslated message the source by n; a missing
  // form the source. A rule with an unfinished formula, too many forms
  // or a nesting of 100 levels is bad_data; division by zero is 0.
  // Why it matters: Counts read right only in each language's own forms
  // (gettext's ngettext).
  //
  // Given
  const auto polish =
      catalog(mo_file({{"",
                        "Language: pl\nPlural-Forms: nplurals=3; "
                        "plural=(n==1 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || "
                        "n%100>=20) ? 1 : 2);\n"},
                       {std::string("%d file\0%d files", 16),
                        std::string("%d plik\0%d pliki\0%d plików", 27)}}));
  const auto arabic =
      catalog(mo_file({{"",
                        "Plural-Forms: nplurals=6; plural=n==0 ? 0 : "
                        "n==1 ? 1 : n==2 ? 2 : n%100>=3 && n%100<=10 ? 3 : "
                        "n%100>=11 ? 4 : 5;\n"},
                       {std::string("x\0y", 3), std::string("0\0"
                                                            "1\0"
                                                            "2\0"
                                                            "3\0"
                                                            "4\0"
                                                            "5",
                                                            11)}}));
  const auto german =
      catalog(mo_file({{"", "Language: de\n"},
                       {std::string("%d file\0%d files", 16),
                        std::string("%d Datei\0%d Dateien", 19)},
                       {std::string("a\0b", 3), std::string("A", 1)}}));

  // When / Then
  EXPECT_STREQ(polish->get_plural_string("%d file", "%d files", 1), "%d plik");
  EXPECT_STREQ(polish->get_plural_string("%d file", "%d files", 2), "%d pliki");
  EXPECT_STREQ(polish->get_plural_string("%d file", "%d files", 22),
               "%d pliki");
  EXPECT_STREQ(polish->get_plural_string("%d file", "%d files", 5),
               "%d plików");
  EXPECT_STREQ(polish->get_plural_string("%d file", "%d files", 12),
               "%d plików");
  const auto counts = std::to_array<std::uint64_t>({0, 1, 2, 3, 11, 100});
  for (std::size_t i = 0; i < std::size(counts); i++) {
    EXPECT_EQ(arabic->get_plural_string("x", "y", counts.at(i)),
              std::to_string(i));
  }
  EXPECT_STREQ(german->get_plural_string("%d file", "%d files", 1), "%d Datei");
  EXPECT_STREQ(german->get_plural_string("%d file", "%d files", 0),
               "%d Dateien");
  EXPECT_STREQ(german->get_plural_string("a", "b", 2), "b");
  EXPECT_STREQ(german->get_plural_string("dog", "dogs", 1), "dog");
  EXPECT_STREQ(german->get_plural_string("dog", "dogs", 3), "dogs");
  EXPECT_FALSE(locale::details::PluralForms::parse("nplurals=2; plural=n !=")
                   .has_value());
  EXPECT_FALSE(locale::details::PluralForms::parse("nplurals=17; plural=n;")
                   .has_value());
  EXPECT_FALSE(locale::details::PluralForms::parse(
                   "nplurals=2; plural=" + std::string(100, '(') + "n" +
                   std::string(100, ')') + ";")
                   .has_value());
  const auto zero =
      locale::details::PluralForms::parse("nplurals=2; plural=n/0 + n%0;");
  ASSERT_TRUE(zero.has_value());
  EXPECT_EQ(zero->form_for(7), 0U);
}

TEST(CatalogTest, PluralFormulasKnowEveryOperator) {
  // What is tested: PluralForms::parse() and form_for() with "!n", "n*2-1",
  //   "n>3", a number of 25 digits, spaces before the count; rules without a
  //   count, with 0 or 99999 forms, without "plural=", with an unknown
  //   name, with "?" but no ":" or nothing after it, with "(" not closed;
  //   100 "!" in a row; chains of 300 and 301
  //   operands of each binary operator.
  // Success criteria: "!n" is 1 for 0 and 0 for 5; "n*2-1" is 5 for 3 and,
  //   below 0, wraps to the last form; "n>3" is 1 for 4, 0 for 3; the long
  //   number saturates, so n never equals it; the spaces are skipped. Every
  //   broken rule, the deep nesting and every chain of more than 512 nodes
  //   is bad_data.
  // Why it matters: Plural-Forms headers come from catalog files of any
  //   source; gettext's whole C subset must work and nothing may make the
  //   parser recurse or allocate without bound.
  //
  // Given
  using locale::details::PluralForms;
  const auto chain = [](std::string_view op, std::size_t operands) {
    std::string formula = "nplurals=2; plural=n";
    for (std::size_t i = 1; i < operands; i++) {
      formula += op;
      formula += 'n';
    }
    return formula + ";";
  };

  // When
  const auto negation = PluralForms::parse("nplurals=2; plural=!n;");
  const auto arithmetic = PluralForms::parse("nplurals=16; plural=n*2-1;");
  const auto greater = PluralForms::parse("nplurals=2; plural=n>3;");
  const auto saturated = PluralForms::parse(
      "nplurals=2; plural=n==9999999999999999999999999 ? 1 : 0;");
  const auto spaced = PluralForms::parse("nplurals=  3; plural=n%3;");
  const std::vector<std::string> broken = {
      "nplurals=; plural=n;",
      "nplurals=0; plural=n;",
      "nplurals=99999; plural=n;",
      "nplurals=2;",
      "nplurals=2; plural=x;",
      "nplurals=2; plural=n ? 1;",
      "nplurals=2; plural=n ? 1 :;",
      "nplurals=2; plural=(n;",
      "nplurals=2; plural=" + std::string(100, '!') + "n;"};
  std::vector<std::string> chains;
  for (const std::string_view op :
       {"||", "&&", "==", "<", ">", "+", "-", "*", "/"}) {
    chains.push_back(chain(op, 300));
    chains.push_back(chain(op, 301));
  }

  // Then
  ASSERT_TRUE(negation.has_value());
  EXPECT_EQ(negation->form_for(0), 1U);
  EXPECT_EQ(negation->form_for(5), 0U);
  ASSERT_TRUE(arithmetic.has_value());
  EXPECT_EQ(arithmetic->form_for(3), 5U);
  EXPECT_EQ(arithmetic->form_for(0), 15U);
  ASSERT_TRUE(greater.has_value());
  EXPECT_EQ(greater->form_for(4), 1U);
  EXPECT_EQ(greater->form_for(3), 0U);
  ASSERT_TRUE(saturated.has_value());
  EXPECT_EQ(saturated->form_for(5), 0U);
  ASSERT_TRUE(spaced.has_value());
  EXPECT_EQ(spaced->count(), 3U);
  EXPECT_EQ(spaced->form_for(4), 1U);
  for (const std::string& header : broken) {
    const auto parsed = PluralForms::parse(header);
    ASSERT_FALSE(parsed.has_value()) << header;
    EXPECT_EQ(parsed.error().code, ErrorCode::bad_data) << header;
  }
  for (const std::string& header : chains) {
    EXPECT_FALSE(PluralForms::parse(header).has_value())
        << header.substr(0, 24);
  }
}

TEST(CatalogTest, BrokenFilesAreRejected) {
  // What is tested: from_data() of bytes too short, of a wrong magic
  // number, of revision 2, with a table beyond the end, with a string
  // beyond the end; load() of a file that is not there and of a
  // directory.
  // Success criteria: bad_data for each broken file, io_error for the
  // missing one and for the directory; nothing is read outside the bytes
  // (AddressSanitizer).
  // Why it matters: Catalogs are files on disk that may be damaged
  // (and the reader has a fuzz target). A directory opens for reading on
  // Linux, and the read error left load() as an exception of the file
  // buffer (finding 8 of the defect analysis 2026-12-19T12-40-14, systemic
  // pattern 3).
  //
  // Given
  const std::vector<std::byte> valid = mo_file({{"Open", "Öffnen"}});
  std::vector<std::byte> magic = valid;
  magic[0] = std::byte{0};
  std::vector<std::byte> revision = valid;
  revision[6] = std::byte{2};
  std::vector<std::byte> table = valid;
  table[8] = std::byte{0xff};
  std::vector<std::byte> string = valid;
  string[32] = std::byte{0xff};
  string[33] = std::byte{0xff};

  // When / Then
  for (const auto& broken :
       {std::vector<std::byte>(10), magic, revision, table, string}) {
    const auto catalog = locale::Catalog::from_data(broken);
    ASSERT_FALSE(catalog.has_value());
    EXPECT_EQ(catalog.error().code, ErrorCode::bad_data);
  }
  const auto missing = locale::Catalog::load("/nonexistent/catalog.mo");
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::io_error);
  const auto directory =
      locale::Catalog::load(std::filesystem::temp_directory_path());
  ASSERT_FALSE(directory.has_value());
  EXPECT_EQ(directory.error().code, ErrorCode::io_error);
}

TEST(CatalogTest, LoadReadsRegularFilesOfACatalogsSizeOnly) {
  // What is tested: load() of a file of 64 MiB and one byte (all zero, made
  // by resizing an empty file) and, where they exist (not on Windows), of
  // the device /dev/zero and of a FIFO nobody writes to.
  // Success criteria: io_error for each, and each call returns: the file
  // too large is not taken for a broken catalog (bad_data), the device is
  // not read without end and the FIFO is not waited for.
  // Why it matters: The path of a catalog comes from the environment
  // (LocaleRoster's search path) or from the application. A device opens
  // like a file and never ends, so reading it whole takes all memory; a
  // FIFO blocks the thread until someone writes to it.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::temp_directory_path() /
      ("ngui-catalog-size-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  std::filesystem::create_directories(directory);
  const std::filesystem::path large = directory / "large.mo";
  {
    const std::ofstream out(large, std::ios::binary);
  }
  std::filesystem::resize_file(large, (std::uintmax_t{64} * 1024 * 1024) + 1);

  // When
  const auto too_large = locale::Catalog::load(large);
#if !LIBNGUI_IS(OS_WINDOWS)
  const std::filesystem::path fifo = directory / "fifo.mo";
  ASSERT_EQ(::mkfifo(fifo.c_str(), 0600), 0);
  const auto endless = locale::Catalog::load("/dev/zero");
  const auto unwritten = locale::Catalog::load(fifo);
#endif
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);

  // Then
  ASSERT_FALSE(too_large.has_value());
  EXPECT_EQ(too_large.error().code, ErrorCode::io_error);
#if !LIBNGUI_IS(OS_WINDOWS)
  ASSERT_FALSE(endless.has_value());
  EXPECT_EQ(endless.error().code, ErrorCode::io_error);
  ASSERT_FALSE(unwritten.has_value());
  EXPECT_EQ(unwritten.error().code, ErrorCode::io_error);
#endif
}

// The little-endian word at \a at of \a file.
std::uint32_t word_at(const std::vector<std::byte>& file, std::size_t at) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; i++) {
    value |= std::to_integer<std::uint32_t>(file[at + i]) << (8 * i);
  }
  return value;
}

// Makes the translation of entry \a entry of the little-endian \a file
// (msgfmt's order) the same bytes as that of entry \a like.
void share_translation(std::vector<std::byte>& file, std::size_t entry,
                       std::size_t like) {
  const std::size_t translations = word_at(file, 16);
  const std::span<std::byte> table = std::span(file).subspan(translations);
  std::ranges::copy(table.subspan(8 * like, 8),
                    table.subspan(8 * entry, 8).begin());
}

TEST(CatalogTest, SharedStringsCannotMultiplyTheMemory) {
  // What is tested: from_data() of a file of 64 texts whose translations
  // all point to the same 4096 bytes, and of a file of two texts that
  // share one short translation.
  // Success criteria: The first is bad_data (its copies would take about
  // fifty times its size); the second loads, both texts translated to
  // the shared string.
  // Why it matters: Each translation is copied: a small crafted catalog
  // could otherwise ask for memory quadratic in its size (64 GiB for a
  // file of 2 MiB) and end the process, where a broken file must be
  // bad_data.
  //
  // Given
  std::vector<std::pair<std::string, std::string>> entries;
  entries.reserve(65);
  for (int i = 0; i < 64; i++) {
    entries.emplace_back("k" + std::to_string(100 + i), "t");
  }
  entries.emplace_back("z", std::string(4096, 'x'));
  std::vector<std::byte> aliased = mo_file(entries);
  for (std::size_t i = 0; i < 64; i++) {
    share_translation(aliased, i, 64);
  }
  std::vector<std::byte> shared =
      mo_file({{"Close", "Schließen"}, {"Open", "Öffnen"}});
  share_translation(shared, 0, 1);

  // When
  const auto multiplied = locale::Catalog::from_data(aliased);
  const auto fine = locale::Catalog::from_data(shared);

  // Then
  ASSERT_FALSE(multiplied.has_value());
  EXPECT_EQ(multiplied.error().code, ErrorCode::bad_data);
  ASSERT_TRUE(fine.has_value()) << fine.error().message;
  EXPECT_STREQ((*fine)->get_string("Open"), "Öffnen");
  EXPECT_STREQ((*fine)->get_string("Close"), "Öffnen");
}

TEST(CatalogTest, SharedHeadersCannotMultiplyTheWork) {
  // What is tested: from_data() of a file of 65 headers (entries with an
  // empty msgid) whose texts all point to the same 4096 bytes of short
  // lines.
  // Success criteria: It is bad_data (reading the headers would take about
  // fifty times its size).
  // Why it matters: Each header is read through for its language and
  // plural rule; many headers on the same bytes would make loading a small
  // crafted catalog take time quadratic in its size (finding 20 of the
  // defect analysis of 2026-12-06), so that the application hangs at its
  // start, where a broken file must be bad_data.
  //
  // Given
  std::vector<std::pair<std::string, std::string>> entries;
  entries.emplace_back("", std::string(4095, '\n') + "x");
  for (int i = 0; i < 64; i++) {
    entries.emplace_back("", "t");
  }
  std::vector<std::byte> aliased = mo_file(entries);
  for (std::size_t i = 1; i <= 64; i++) {
    share_translation(aliased, i, 0);
  }

  // When
  const auto multiplied = locale::Catalog::from_data(aliased);

  // Then
  ASSERT_FALSE(multiplied.has_value());
  EXPECT_EQ(multiplied.error().code, ErrorCode::bad_data);
}

TEST(CatalogTest, PseudoLocalizationLengthensAndKeepsPlaceholders) {
  // What is tested: The pseudo catalog's translation of "Open %d files
  // with {app}" and of a plural message.
  // Success criteria: The text is in brackets, its letters accented, at
  // least a third longer in characters; "%d" and "{app}" stay as they
  // are. The plural form follows English: the singular for 1. The same
  // text gives the same pointer again.
  // Why it matters: Pseudo-localization shows untranslated texts and
  // layouts too tight for longer languages (specification 20.6).
  //
  // Given
  const auto pseudo = locale::Catalog::pseudo();

  // When
  const std::string text = pseudo->get_string("Open %d files with {app}");
  const std::string one = pseudo->get_plural_string("%d file", "%d files", 1);

  // Then
  EXPECT_EQ(pseudo->language(), "x-pseudo");
  EXPECT_TRUE(text.starts_with("[Ó"));
  EXPECT_TRUE(text.ends_with("~]"));
  EXPECT_NE(text.find("%d"), std::string::npos);
  EXPECT_NE(text.find("{app}"), std::string::npos);
  EXPECT_EQ(text.find("files"), std::string::npos);
  EXPECT_EQ(one.find("files"), std::string::npos);
  EXPECT_NE(one.find("%d"), std::string::npos);
  EXPECT_EQ(pseudo->get_string("Open"), pseudo->get_string("Open"));
}

TEST(CatalogTest, PseudoTextKeepsEveryConversionAndNoStringIsNoText) {
  // What is tested: The pseudo catalog's get_string() of "%1$s and %-5.2f,
  //   50%" (a conversion with flags and one cut off at the end), of
  //   "{open" (a brace never closed) and of nullptr; get_plural_string()
  //   with nullptr as the singular; a catalog whose Plural-Forms cannot be
  //   read and whose Language is blank: a plural in the empty context,
  //   and plurals with nullptr as one of the forms.
  // Success criteria: The conversions stay whole, the last "%" too;
  //   "{open" is no placeholder, so its letters are accented. nullptr
  //   stays nullptr; without a singular the plural is given for 2. A rule
  //   that cannot be read leaves English plurals (the second form for 2);
  //   a blank language is none. With a form missing, the given one is
  //   returned for 1 (nullptr if that is the missing one).
  // Why it matters: Pseudo-localization must not break printf formats,
  //   and broken catalogs or calls must not crash the application.
  //
  // Given
  const auto pseudo = locale::Catalog::pseudo();
  const auto broken_rule =
      catalog(mo_file({{"", "Language:   \nPlural-Forms: nonsense\n"},
                       {std::string("%d file\0%d files", 16),
                        std::string("%d Datei\0%d Dateien", 19)}}));

  // When
  const std::string conversions = pseudo->get_string("%1$s and %-5.2f, 50%");
  const std::string open = pseudo->get_string("{open");
  const char* none = pseudo->get_string(nullptr);
  const char* no_singular = pseudo->get_plural_string(nullptr, "x", 2);
  const std::string two =
      broken_rule->get_plural_string("%d file", "%d files", 2, "");
  const char* no_plural = broken_rule->get_plural_string("a", nullptr, 1);
  const char* only_plural = broken_rule->get_plural_string(nullptr, "b", 1);

  // Then
  EXPECT_EQ(conversions, "[%1$s \u00e1\u00f1d %-5.2f, 50%~]");
  EXPECT_EQ(open, "[{\u00f3p\u00e9\u00f1~~]");
  EXPECT_EQ(none, nullptr);
  EXPECT_STREQ(no_singular, "x");
  EXPECT_EQ(two, "%d Dateien");
  EXPECT_STREQ(no_plural, "a");
  EXPECT_EQ(only_plural, nullptr);
  EXPECT_EQ(broken_rule->language(), "");
}

TEST(CatalogTest, TheRosterFindsTheCatalogOfTheUsersLanguage) {
  // What is tested: The languages of environment variables; a roster
  // with the preferred language "de-DE" loading the domain "demo" from a
  // directory with de/LC_MESSAGES/demo.mo; LIBNGUI_TRANSLATE() and
  // LIBNGUI_TRANSLATE_PLURAL() with it; then "x-pseudo", "en_US" and "ja".
  // Success criteria: NGUI_LANGUAGE wins; LANGUAGE counts unless the
  // locale is "C"; "de_DE.UTF-8@euro" becomes de_DE, then de. "de-DE"
  // finds the "de" catalog; LIBNGUI_TRANSLATE() translates in this file's
  // context or without one, LIBNGUI_TRANSLATE_PLURAL() by German forms.
  // "x-pseudo" gives the pseudo catalog, "en_US" none without an error
  // (the texts are English), "ja" none and not_found.
  // Why it matters: The user's language decides the catalog, as gettext
  // and Haiku's BLocaleRoster do.
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::temp_directory_path() /
      ("ngui-catalog-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  std::filesystem::create_directories(directory / "de" / "LC_MESSAGES");
  {
    const std::vector<std::byte> file =
        mo_file({{"", german_header},
                 {"CatalogTest\x04Quit", "Beenden"},
                 {"Reset", "Zurücksetzen"},
                 {std::string("%d file\0%d files", 16),
                  std::string("%d Datei\0%d Dateien", 19)}});
    std::ofstream out(directory / "de" / "LC_MESSAGES" / "demo.mo",
                      std::ios::binary);
    out.write(ngui::details::byte_pointer<char>(file.data()),
              static_cast<std::streamsize>(file.size()));
  }
  const std::vector<std::filesystem::path> directories{directory};
  locale::LocaleRoster& roster = locale::LocaleRoster::get_default();

  // When
  const auto from_ngui = locale::details::languages_from_environment(
      "x-pseudo", "fr", "", "", "de_DE");
  const auto from_language = locale::details::languages_from_environment(
      "", "fr:it", "", "", "de_DE.UTF-8@euro");
  const auto in_c =
      locale::details::languages_from_environment("", "fr", "C", "", "de_DE");
  const auto from_lang = locale::details::languages_from_environment(
      "", "", "", "", "de_DE.UTF-8@euro");
  roster.set_preferred_languages({"de-DE"});
  const std::vector<std::string> preferred = roster.preferred_languages();
  const auto german = roster.load_catalog("demo", directories);
  const std::string quit = LIBNGUI_TRANSLATE("Quit");
  const std::string reset = LIBNGUI_TRANSLATE("Reset");
  const std::string other = LIBNGUI_TRANSLATE_CONTEXT("Quit", "Elsewhere");
  const std::string files = LIBNGUI_TRANSLATE_PLURAL("%d file", "%d files", 3);
  const std::string marked = LIBNGUI_TRANSLATE_MARK("Reset");
  roster.set_preferred_languages({"x-pseudo"});
  const auto pseudo = roster.load_catalog("demo", directories);
  const std::string pseudo_language = roster.catalog()->language();
  roster.set_preferred_languages({"en_US", "de"});
  const auto english = roster.load_catalog("demo", directories);
  const bool english_has_none = roster.catalog() == nullptr;
  roster.set_preferred_languages({"ja"});
  const auto japanese = roster.load_catalog("demo", directories);
  const std::string untranslated = LIBNGUI_TRANSLATE("Quit");
  roster.set_preferred_languages({});
  roster.set_catalog(nullptr);
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);

  // Then
  EXPECT_EQ(from_ngui, (std::vector<std::string>{"x-pseudo"}));
  EXPECT_EQ(from_language, (std::vector<std::string>{"fr", "it"}));
  EXPECT_TRUE(in_c.empty());
  EXPECT_EQ(from_lang, (std::vector<std::string>{"de_DE", "de"}));
  EXPECT_EQ(preferred, (std::vector<std::string>{"de_DE", "de"}));
  ASSERT_TRUE(german.has_value()) << german.error().message;
  EXPECT_EQ(quit, "Beenden");
  EXPECT_EQ(reset, "Zurücksetzen");
  EXPECT_EQ(other, "Quit");
  EXPECT_EQ(files, "%d Dateien");
  EXPECT_EQ(marked, "Reset");
  EXPECT_TRUE(pseudo.has_value());
  EXPECT_EQ(pseudo_language, "x-pseudo");
  EXPECT_TRUE(english.has_value());
  EXPECT_TRUE(english_has_none);
  ASSERT_FALSE(japanese.has_value());
  EXPECT_EQ(japanese.error().code, ErrorCode::not_found);
  EXPECT_EQ(untranslated, "Quit");
}

TEST(CatalogTest, LanguagesComeFromTheMessagesLocaleOrNowhere) {
  // What is tested: languages_from_environment() with only LC_MESSAGES
  //   ("fr_FR") beside LANG ("de_DE"); with LANGUAGE ("it") and no locale
  //   at all; with nothing set.
  // Success criteria: LC_MESSAGES wins over LANG (fr_FR, then fr);
  //   LANGUAGE counts without a locale (it); nothing set gives no
  //   language.
  // Why it matters: gettext reads the same variables in this order; a
  //   user who sets only the messages locale gets texts in that language.
  //
  // Given
  // When
  const auto from_messages =
      locale::details::languages_from_environment("", "", "", "fr_FR", "de_DE");
  const auto without_locale =
      locale::details::languages_from_environment("", "it", "", "", "");
  const auto nothing =
      locale::details::languages_from_environment("", "", "", "", "");

  // Then
  EXPECT_EQ(from_messages, (std::vector<std::string>{"fr_FR", "fr"}));
  EXPECT_EQ(without_locale, (std::vector<std::string>{"it"}));
  EXPECT_TRUE(nothing.empty());
}

TEST(CatalogTest, TheRosterSkipsABrokenCatalogForTheNextDirectory) {
  // What is tested: load_catalog() of the domain "demo" for "de" from two
  //   directories: the first holds a de/LC_MESSAGES/demo.mo that is no
  //   catalog, the second a good one; then for "en" alone from them.
  // Success criteria: The broken file is passed over and the second
  //   directory's catalog is loaded ("Reset" is "Zurücksetzen"). For "en"
  //   no catalog is needed: it succeeds without one.
  // Why it matters: A damaged file in one place must not hide the catalog
  //   installed in another (gettext's search path).
  //
  // Given
  const std::filesystem::path directory =
      std::filesystem::temp_directory_path() /
      ("ngui-catalog-broken-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  for (const char* place : {"broken", "good"}) {
    std::filesystem::create_directories(directory / place / "de" /
                                        "LC_MESSAGES");
  }
  {
    std::ofstream out(directory / "broken" / "de" / "LC_MESSAGES" / "demo.mo",
                      std::ios::binary);
    out << "no catalog";
  }
  {
    const std::vector<std::byte> file =
        mo_file({{"", german_header}, {"Reset", "Zurücksetzen"}});
    std::ofstream out(directory / "good" / "de" / "LC_MESSAGES" / "demo.mo",
                      std::ios::binary);
    out.write(ngui::details::byte_pointer<char>(file.data()),
              static_cast<std::streamsize>(file.size()));
  }
  const std::vector<std::filesystem::path> directories{directory / "broken",
                                                       directory / "good"};
  locale::LocaleRoster& roster = locale::LocaleRoster::get_default();

  // When
  roster.set_preferred_languages({"de"});
  const auto german = roster.load_catalog("demo", directories);
  const std::string reset = LIBNGUI_TRANSLATE("Reset");
  roster.set_preferred_languages({"en"});
  const auto english = roster.load_catalog("demo", directories);
  const bool english_has_none = roster.catalog() == nullptr;
  roster.set_preferred_languages({});
  roster.set_catalog(nullptr);
  std::error_code ignored;
  std::filesystem::remove_all(directory, ignored);

  // Then
  ASSERT_TRUE(german.has_value()) << german.error().message;
  EXPECT_EQ(reset, "Zurücksetzen");
  EXPECT_TRUE(english.has_value());
  EXPECT_TRUE(english_has_none);
}

TEST(CatalogTest, TheRosterLooksBesideTheExecutableAndInTheEnvironment) {
  // What is tested: languages_from_environment() with LC_MESSAGES only,
  //   with a locale that is "C", with nothing set, with LANGUAGE only, and
  //   with "fr::POSIX:fr"
  //   as NGUI_LANGUAGE; a roster without preferred languages; its
  //   catalog_directories() and executable_directory(); load_catalog() of
  //   a domain nobody has for "ja" in those directories;
  //   LIBNGUI_TRANSLATE_PLURAL() without a catalog.
  // Success criteria: LC_MESSAGES is the locale when LC_ALL is not set;
  //   "C" and an empty environment give no languages; LANGUAGE alone
  //   counts without a locale; empty items and
  //   POSIX are left out and "fr" is taken once. Without preferred
  //   languages the roster has those of the environment. The catalog
  //   directories are "locale" beside the executable and "share/locale"
  //   beside its directory; the domain is not found there. Without a
  //   catalog the plural follows English (1 file, 2 files).
  // Why it matters: An installed application finds its catalogs beside
  //   itself and must run untranslated without one.
  //
  // Given
  using namespace locale::details;
  locale::LocaleRoster& roster = locale::LocaleRoster::get_default();
  roster.set_preferred_languages({});
  roster.set_catalog(nullptr);

  // When
  const auto from_messages =
      languages_from_environment("", "", "", "it_IT.UTF-8", "de_DE");
  const auto in_c = languages_from_environment("", "", "C", "", "");
  const auto none = languages_from_environment("", "", "", "", "");
  const auto language_only = languages_from_environment("", "fr", "", "", "");
  const auto listed =
      languages_from_environment("fr::POSIX:fr", "", "", "", "");
  const std::vector<std::string> preferred = roster.preferred_languages();
  const std::vector<std::string> system = system_languages();
  const std::vector<std::filesystem::path> directories =
      locale::LocaleRoster::catalog_directories();
  const std::string executable = executable_directory();
  roster.set_preferred_languages({"ja"});
  const auto missing = roster.load_catalog("ngui-no-such-domain", {});
  roster.set_preferred_languages({});
  const std::string one = LIBNGUI_TRANSLATE_PLURAL("%d file", "%d files", 1);
  const std::string two = LIBNGUI_TRANSLATE_PLURAL("%d file", "%d files", 2);

  // Then
  EXPECT_EQ(from_messages, (std::vector<std::string>{"it_IT", "it"}));
  EXPECT_TRUE(in_c.empty());
  EXPECT_TRUE(none.empty());
  EXPECT_EQ(language_only, (std::vector<std::string>{"fr"}));
  EXPECT_EQ(listed, (std::vector<std::string>{"fr"}));
  EXPECT_EQ(preferred, system);
  ASSERT_FALSE(executable.empty());
  EXPECT_TRUE(std::filesystem::is_directory(executable));
  ASSERT_EQ(directories.size(), 2U);
  EXPECT_EQ(directories[0], std::filesystem::path(executable) / "locale");
  EXPECT_EQ(directories[1],
            (std::filesystem::path(executable) / ".." / "share" / "locale")
                .lexically_normal());
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  EXPECT_EQ(one, "%d file");
  EXPECT_EQ(two, "%d files");
}

}  // namespace
