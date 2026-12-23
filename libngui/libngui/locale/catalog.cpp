/*
 * Copyright 2003-2017, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's BCatalog (headers/os/locale/Catalog.h, commit b1d497bb69) over
// gettext's .mo files, read here (the format of GNU gettext's manual,
// "The Format of GNU MO Files"): a header of 32-bit words in the file's
// byte order, two tables of (length, offset) for the original and the
// translated strings. A msgctxt comes before its msgid, joined by EOT
// (\4); a plural message's msgid is singular \0 plural, its translation
// the forms joined by \0. The entry with the empty msgid is the header.

#include <libngui/locale/catalog.hpp>

#include <libngui/error.hpp>
#include <libngui/locale/private/plural_forms.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/read_file.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ngui::locale {

struct Catalog::Data {
  // msgid (with its context) to its translation
  std::unordered_map<std::string, std::string> entries;
  std::string language;
  details::PluralForms plural;
  bool pseudo = false;
  mutable std::mutex lock;
  // pseudo: the texts made so far, by original
  mutable std::unordered_map<std::string, std::string> pseudo_texts;
};

namespace {

constexpr std::uint32_t magic = 0x950412de;

// The largest .mo file load() reads: far above any catalog (those of large
// programs have a few megabytes). A file beyond it is refused and not read
// into memory.
constexpr std::size_t largest_catalog_file = std::size_t{64} * 1024 * 1024;
constexpr char context_separator = '\x04';

// A 32-bit word of the file at \a offset, in its byte order.
std::uint32_t word(std::span<const std::byte> data, std::size_t offset,
                   bool big_endian) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; i++) {
    const auto byte = static_cast<std::uint32_t>(data[offset + i]);
    value |= big_endian ? byte << (8 * (3 - i)) : byte << (8 * i);
  }
  return value;
}

// The value of the header field \a name ("Language"), up to its line end.
std::string_view header_field(std::string_view header, std::string_view name) {
  std::size_t at = 0;
  while (at < header.size()) {
    const std::size_t end = std::min(header.find('\n', at), header.size());
    const std::string_view line = header.substr(at, end - at);
    if (line.size() > name.size() && line.starts_with(name) &&
        line[name.size()] == ':') {
      std::string_view value = line.substr(name.size() + 1);
      while (!value.empty() && value.front() == ' ') {
        value.remove_prefix(1);
      }
      return value;
    }
    at = end + 1;
  }
  return {};
}

// What the header of a .mo file says.
struct Header {
  std::string language;
  // std::nullopt without a plural rule, or with one that cannot be read
  std::optional<details::PluralForms> plural;
};

// The language and the plural rule from the \a header of a .mo file.
Header read_header(std::string_view header) {
  Header read{.language = std::string(header_field(header, "Language")),
              .plural = std::nullopt};
  if (const std::string_view rule = header_field(header, "Plural-Forms");
      !rule.empty()) {
    if (auto parsed = details::PluralForms::parse(rule)) {
      read.plural = std::move(*parsed);
    }
  }
  return read;
}

// The \a index'th form of a translation (forms joined by \0), or nullptr.
const char* form(const std::string& translation, std::size_t index) {
  std::size_t at = 0;
  for (std::size_t i = 0; i < index; i++) {
    at = translation.find('\0', at);
    if (at == std::string::npos) {
      return nullptr;
    }
    at++;
  }
  return at <= translation.size()
             ? std::string_view(translation).substr(at).data()
             : nullptr;
}

// The pseudo-localized form of \a text: letters accented, printf
// conversions (%d, %1$s, %%) and {...} placeholders kept, a third longer
// and in brackets.
std::string pseudo_text(std::string_view text) {
  static constexpr std::string_view plain = "aceinosuyzACEINOSUYZ";
  static constexpr auto accented = std::to_array<std::string_view>(
      {"á", "ç", "é", "í", "ñ", "ó", "š", "ú", "ý", "ž",
       "Á", "Ç", "É", "Í", "Ñ", "Ó", "Š", "Ú", "Ý", "Ž"});
  std::string result = "[";
  std::size_t letters = 0;
  for (std::size_t i = 0; i < text.size(); i++) {
    const char c = text[i];
    if (c == '%') {
      // a conversion: up to its letter (or a second %)
      const std::size_t start = i++;
      while (i < text.size() &&
             std::string_view("0123456789$#-+ .lhqjzt'").find(text[i]) !=
                 std::string_view::npos) {
        i++;
      }
      result.append(text.substr(start, std::min(i + 1, text.size()) - start));
      continue;
    }
    if (c == '{') {
      const std::size_t end = text.find('}', i);
      if (end != std::string_view::npos) {
        result.append(text.substr(i, end + 1 - i));
        i = end;
        continue;
      }
    }
    const std::size_t at = plain.find(c);
    if (at != std::string_view::npos) {
      result.append(accented.at(at));
    } else {
      result.push_back(c);
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
      letters++;
    }
  }
  result.append((letters + 2) / 3, '~');
  result.push_back(']');
  return result;
}

}  // namespace

Catalog::Catalog() : data_(std::make_unique<Data>()) {}

Catalog::~Catalog() = default;

std::expected<std::shared_ptr<const Catalog>, Error> Catalog::from_data(
    std::span<const std::byte> data) {
  if (data.size() < 28) {
    return failure(ErrorCode::bad_data, "too short for a .mo file");
  }
  bool big_endian = false;
  if (word(data, 0, false) != magic) {
    if (word(data, 0, true) != magic) {
      return failure(ErrorCode::bad_data, "not a .mo file");
    }
    big_endian = true;
  }
  if ((word(data, 4, big_endian) >> 16) > 1) {
    return failure(ErrorCode::bad_data, "a .mo file of an unknown revision");
  }

  const std::uint64_t count = word(data, 8, big_endian);
  const std::uint64_t originals = word(data, 12, big_endian);
  const std::uint64_t translations = word(data, 16, big_endian);
  if (originals + count * 8 > data.size() ||
      translations + count * 8 > data.size()) {
    return failure(ErrorCode::bad_data,
                   "the tables of the .mo file are cut off");
  }

  // the string the table entry at \a at points to; std::nullopt if it lies
  // past the file
  const auto string = [&](std::uint64_t at) -> std::optional<std::string_view> {
    const std::uint64_t length =
        word(data, static_cast<std::size_t>(at), big_endian);
    const std::uint64_t offset =
        word(data, static_cast<std::size_t>(at + 4), big_endian);
    if (offset + length > data.size()) {
      return std::nullopt;
    }
    return ngui::details::as_chars(data.subspan(
        static_cast<std::size_t>(offset), static_cast<std::size_t>(length)));
  };

  // Entries may point to the same bytes; each is copied, so a small file
  // could ask for any amount of memory. A file of msgfmt's holds each
  // string once; a few shared ones are allowed.
  const std::uint64_t most_copied = 4 * static_cast<std::uint64_t>(data.size());
  std::uint64_t copied = 0;
  std::shared_ptr<Catalog> catalog(new Catalog());
  for (std::uint64_t i = 0; i < count; i++) {
    const std::optional<std::string_view> original_at =
        string(originals + (i * 8));
    const std::optional<std::string_view> translation_at =
        string(translations + (i * 8));
    if (!original_at.has_value() || !translation_at.has_value()) {
      return failure(ErrorCode::bad_data,
                     "a string of the .mo file is cut off");
    }
    const std::string_view original = *original_at;
    const std::string_view translation = *translation_at;
    if (original.empty()) {
      // the header; read through, not copied, but it counts as well:
      // many headers on the same bytes would make loading take time
      // quadratic in the size of the file
      copied += translation.size();
      if (copied > most_copied) {
        return failure(ErrorCode::bad_data,
                       "the strings of the .mo file overlap too much");
      }
      Header header = read_header(translation);
      catalog->data_->language = std::move(header.language);
      if (header.plural.has_value()) {
        catalog->data_->plural = std::move(*header.plural);
      }
      continue;
    }
    // a plural message by its singular
    const std::string_view key = original.substr(0, original.find('\0'));
    copied += key.size() + translation.size();
    if (copied > most_copied) {
      return failure(ErrorCode::bad_data,
                     "the strings of the .mo file overlap too much");
    }
    catalog->data_->entries.insert_or_assign(std::string(key),
                                             std::string(translation));
  }
  return catalog;
}

std::expected<std::shared_ptr<const Catalog>, Error> Catalog::load(
    const std::filesystem::path& path) {
  // read_file(): what is no regular file (a directory, a device) is an
  // error here, not an exception of the file buffer; so is a file beyond
  // the limit
  const std::optional<std::vector<char>> bytes =
      ngui::details::read_file(path, largest_catalog_file);
  if (!bytes.has_value()) {
    return failure(ErrorCode::io_error,
                   "the catalog is no readable file or larger than 64 MiB");
  }
  return from_data(std::as_bytes(std::span(*bytes)));
}

std::shared_ptr<const Catalog> Catalog::pseudo() {
  std::shared_ptr<Catalog> catalog(new Catalog());
  catalog->data_->pseudo = true;
  catalog->data_->language = "x-pseudo";
  return catalog;
}

const char* Catalog::get_string(const char* string, const char* context,
                                const char* /*unused*/) const {
  if (string == nullptr) {
    return nullptr;
  }
  if (data_->pseudo) {
    const std::scoped_lock lock(data_->lock);
    auto [entry, added] = data_->pseudo_texts.try_emplace(string);
    if (added) {
      entry->second = pseudo_text(string);
    }
    return entry->second.c_str();
  }
  if (context != nullptr && *context != '\0') {
    std::string key(context);
    key.push_back(context_separator);
    key.append(string);
    if (const auto found = data_->entries.find(key);
        found != data_->entries.end()) {
      return found->second.c_str();
    }
  }
  if (const auto found = data_->entries.find(string);
      found != data_->entries.end()) {
    return found->second.c_str();
  }
  return string;
}

const char* Catalog::get_plural_string(const char* singular, const char* plural,
                                       std::uint64_t count,
                                       const char* context) const {
  if (singular == nullptr || plural == nullptr) {
    return count == 1 ? singular : plural;
  }
  const char* source = count == 1 ? singular : plural;
  if (data_->pseudo) {
    return get_string(source, context);
  }

  const std::string* translation = nullptr;
  if (context != nullptr && *context != '\0') {
    std::string key(context);
    key.push_back(context_separator);
    key.append(singular);
    if (const auto found = data_->entries.find(key);
        found != data_->entries.end()) {
      translation = &found->second;
    }
  }
  if (translation == nullptr) {
    if (const auto found = data_->entries.find(singular);
        found != data_->entries.end()) {
      translation = &found->second;
    }
  }
  if (translation == nullptr) {
    return source;
  }
  const char* chosen = form(*translation, data_->plural.form_for(count));
  return chosen != nullptr ? chosen : source;
}

const std::string& Catalog::language() const { return data_->language; }

std::size_t Catalog::count_items() const { return data_->entries.size(); }

}  // namespace ngui::locale
