/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/snapshot.hpp>

#include <libngui/error.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/private/report.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ngui::test {

namespace {

std::string stem(const SnapshotKey& key) {
  std::array<char, 32> scale{};
  std::snprintf(scale.data(), scale.size(), "%g",
                static_cast<double>(key.scale));
  return key.name + "." + key.look + "." + key.backend + "." + scale.data() +
         "x";
}

std::optional<std::string> read_text(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  std::string text((std::istreambuf_iterator<char>(file)),
                   std::istreambuf_iterator<char>());
  // A checkout may have turned LF into CR LF.
  std::string normalized;
  normalized.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); i++) {
    if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
      continue;
    }
    normalized += text[i];
  }
  return normalized;
}

bool write_text(const std::filesystem::path& path, std::string_view text) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  return static_cast<bool>(file);
}

bool make_directory(const std::filesystem::path& directory) {
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  return !error;
}

SnapshotResult updated(const std::filesystem::path& reference, bool written) {
  if (!written) {
    return {.outcome = SnapshotOutcome::failed,
            .message = "cannot write the reference " + reference.string(),
            .report = {}};
  }
  return {.outcome = SnapshotOutcome::updated,
          .message = "reference written: " + reference.string(),
          .report = {}};
}

SnapshotResult failed(const std::string& why,
                      const std::filesystem::path& report) {
  std::string message = why;
  if (report.empty()) {
    message += " (no report: cannot write the report directory)";
  } else {
    message += "; report: " + report.string();
  }
  message +=
      "; to take the result as the reference, run with --update-snapshots or"
      " NGUI_UPDATE_SNAPSHOTS=1";
  return {
      .outcome = SnapshotOutcome::failed, .message = message, .report = report};
}

// A variable of the environment; MSVC deprecates std::getenv() (C4996)
// in favor of _dupenv_s(), which copies the value.
std::optional<std::string> environment_variable(const char* name) {
#ifdef _WIN32
  char* value = nullptr;
  std::size_t length = 0;
  if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) {
    return std::nullopt;
  }
  std::string copy(value);
  std::free(value);
  return copy;
#else
  const char* value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string(value);
#endif
}

}  // namespace

SnapshotSettings SnapshotSettings::from_environment(
    const std::function<std::optional<std::string>(const char*)>& lookup) {
  const auto get = [&](const char* name) {
    return lookup ? lookup(name) : environment_variable(name);
  };
  SnapshotSettings settings;
  if (const auto directory = get("NGUI_SNAPSHOT_DIR");
      directory && !directory->empty()) {
    settings.reference_directory = *directory;
  }
  if (const auto directory = get("NGUI_SNAPSHOT_REPORT_DIR");
      directory && !directory->empty()) {
    settings.report_directory = *directory;
  }
  if (const auto update = get("NGUI_UPDATE_SNAPSHOTS"); update.has_value()) {
    settings.update = *update == "1";
  }
  return settings;
}

SnapshotSettings& snapshots() {
  static SnapshotSettings settings = SnapshotSettings::from_environment();
  return settings;
}

void consume_snapshot_flags(int& argc, char** argv,
                            SnapshotSettings& settings) {
  const auto value = [](const char* argument,
                        std::string_view prefix) -> const char* {
    return std::strncmp(argument, prefix.data(), prefix.size()) == 0
               ? argument + prefix.size()
               : nullptr;
  };
  int kept = 0;
  for (int i = 0; i < argc; i++) {
    if (i > 0) {
      if (std::strcmp(argv[i], "--update-snapshots") == 0) {
        settings.update = true;
        continue;
      }
      if (const char* path = value(argv[i], "--snapshot-dir=");
          path != nullptr) {
        settings.reference_directory = path;
        continue;
      }
      if (const char* path = value(argv[i], "--snapshot-report-dir=");
          path != nullptr) {
        settings.report_directory = path;
        continue;
      }
    }
    argv[kept++] = argv[i];
  }
  argc = kept;
  // argv[argc] is the null pointer that ends the list.
  if (argv != nullptr) {
    argv[kept] = nullptr;
  }
}

std::string SnapshotKey::file_name(std::string_view extension) const {
  return stem(*this) + "." + std::string(extension);
}

bool SnapshotResult::passed() const {
  return outcome != SnapshotOutcome::failed;
}

SnapshotResult check_image_snapshot(const SnapshotSettings& settings,
                                    const SnapshotKey& key, const Image& actual,
                                    const Tolerance& tolerance) {
  const std::filesystem::path reference =
      settings.reference_directory / key.file_name("png");
  std::optional<Image> expected;
  // no exception for a directory that cannot be read: it has no reference
  std::error_code error;
  if (std::filesystem::exists(reference, error)) {
    std::expected<Image, Error> read = read_png(reference);
    if (!read.has_value() && !settings.update) {
      const std::filesystem::path report = details::write_image_report(
          settings.report_directory, stem(key), nullptr, actual, nullptr,
          read.error().message);
      return failed("unreadable reference " + reference.string() + ": " +
                        read.error().message,
                    report);
    }
    if (read.has_value()) {
      expected = std::move(*read);
    }
  }

  if (expected.has_value()) {
    const ImageComparison comparison =
        compare_images(*expected, actual, tolerance);
    if (comparison.passed) {
      return {.outcome = SnapshotOutcome::matched,
              .message = comparison.describe(),
              .report = {}};
    }
    if (!settings.update) {
      const std::filesystem::path report = details::write_image_report(
          settings.report_directory, stem(key), &*expected, actual, &comparison,
          comparison.describe());
      return failed(key.file_name("png") + ": " + comparison.describe(),
                    report);
    }
  } else if (!settings.update) {
    const std::filesystem::path report =
        details::write_image_report(settings.report_directory, stem(key),
                                    nullptr, actual, nullptr, "no reference");
    return failed("no reference " + reference.string(), report);
  }

  return updated(reference, make_directory(settings.reference_directory) &&
                                write_png(actual, reference).has_value());
}

SnapshotResult check_text_snapshot(const SnapshotSettings& settings,
                                   const SnapshotKey& key,
                                   std::string_view extension,
                                   std::string_view actual) {
  const std::filesystem::path reference =
      settings.reference_directory / key.file_name(extension);
  const std::optional<std::string> expected = read_text(reference);
  if (expected.has_value() && *expected == actual) {
    return {.outcome = SnapshotOutcome::matched,
            .message = "identical",
            .report = {}};
  }
  if (!settings.update) {
    const std::filesystem::path report = details::write_text_report(
        settings.report_directory, stem(key), extension,
        expected.has_value() ? &*expected : nullptr, actual);
    return failed(expected.has_value()
                      ? key.file_name(extension) + ": the text differs"
                      : "no reference " + reference.string(),
                  report);
  }
  return updated(reference, make_directory(settings.reference_directory) &&
                                write_text(reference, actual));
}

}  // namespace ngui::test
