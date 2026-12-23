/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/snapshot.hpp>

#include <libngui/error.hpp>
#include <libngui/private/foundation/environment.hpp>
#include <libngui/private/foundation/read_file.hpp>
#include <libngui/private/foundation/utf8_path.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/private/report.hpp>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui::test {

namespace {

std::string stem(const SnapshotKey& key) {
  if (key.scheme == "none") {
    return std::format("{}.{}.{}.{:g}x", key.name, key.look, key.backend,
                       static_cast<double>(key.scale));
  }
  return std::format("{}.{}.{}.{}.{:g}x", key.name, key.look, key.scheme,
                     key.backend, static_cast<double>(key.scale));
}

// Why \a key names no reference, or nothing: a look draws in a color
// scheme, so its snapshots say which; without a look there is none.
std::optional<std::string> key_error(const SnapshotKey& key) {
  const bool look = key.look != "none";
  if (look && key.scheme != "light" && key.scheme != "dark") {
    return key.name + R"(: a snapshot of the look ")" + key.look +
           R"(" names its color scheme, "light" or "dark", not ")" +
           key.scheme + R"(")";
  }
  if (!look && key.scheme != "none") {
    return key.name + ": a snapshot without a look has no color scheme";
  }
  return std::nullopt;
}

SnapshotResult invalid(const std::string& why) {
  return {.outcome = SnapshotOutcome::failed, .message = why, .report = {}};
}

std::optional<std::string> read_text(const std::filesystem::path& path) {
  // not through iterators over the file's buffer, which let its exception
  // out for a path that opens and cannot be read, a directory say
  const std::optional<std::vector<char>> bytes = ngui::details::read_file(path);
  if (!bytes.has_value()) {
    return std::nullopt;
  }
  const std::string_view text(bytes->data(), bytes->size());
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

// A note for a reference that lies where the test kit kept references
// before: directly in the reference directory, or in the directory of its
// look without a color scheme, so that a missing one is found again.
std::string moved_hint(const SnapshotSettings& settings, const SnapshotKey& key,
                       std::string_view extension) {
  const SnapshotKey without_scheme{.name = key.name,
                                   .look = key.look,
                                   .scheme = "none",
                                   .backend = key.backend,
                                   .scale = key.scale};
  std::error_code error;
  for (const std::filesystem::path& before :
       {without_scheme.path(extension),
        std::filesystem::path(without_scheme.file_name(extension))}) {
    if (before != key.path(extension) &&
        std::filesystem::exists(settings.reference_directory / before, error)) {
      return " (" + before.generic_string() +
             " lies where references were kept before; they are kept in a "
             "directory per look and color scheme now: move it to " +
             key.path(extension).generic_string() + ")";
    }
  }
  return {};
}

SnapshotResult updated(const std::filesystem::path& reference, bool written) {
  if (!written) {
    return {.outcome = SnapshotOutcome::failed,
            .message = "cannot write the reference " +
                       ngui::details::utf8_from_path(reference),
            .report = {}};
  }
  return {.outcome = SnapshotOutcome::updated,
          .message =
              "reference written: " + ngui::details::utf8_from_path(reference),
          .report = {}};
}

SnapshotResult failed(const std::string& why,
                      const std::filesystem::path& report) {
  std::string message = why;
  if (report.empty()) {
    message += " (no report: cannot write the report directory)";
  } else {
    message += "; report: " + ngui::details::utf8_from_path(report);
  }
  message +=
      "; to take the result as the reference, run with --update-snapshots or"
      " NGUI_UPDATE_SNAPSHOTS=1";
  return {
      .outcome = SnapshotOutcome::failed, .message = message, .report = report};
}

}  // namespace

SnapshotSettings SnapshotSettings::from_environment(
    const std::function<std::optional<std::string>(const char*)>& lookup) {
  const auto get = [&](const char* name) {
    return lookup ? lookup(name) : ngui::details::environment_variable(name);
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
  // NewGUI's rule for switches (API consistency analysis 2026-12-16T15-02-14,
  // finding 76): true, yes and on switch it on as 1 does; an unknown value is
  // warned about
  settings.update = ngui::details::switch_value("NGUI_UPDATE_SNAPSHOTS",
                                                get("NGUI_UPDATE_SNAPSHOTS"));
  return settings;
}

SnapshotSettings& snapshots() {
  static SnapshotSettings settings = SnapshotSettings::from_environment();
  return settings;
}

void consume_snapshot_flags(int& argc, char** argv,
                            SnapshotSettings& settings) {
  if (argv == nullptr || argc <= 0) {
    return;
  }
  const auto value = [](std::string_view argument,
                        std::string_view prefix) -> const char* {
    return argument.starts_with(prefix) ? argument.substr(prefix.size()).data()
                                        : nullptr;
  };
  // argv[argc] is the null pointer that ends the list.
  const std::span<char*> arguments(argv, static_cast<std::size_t>(argc) + 1);
  std::size_t kept = 0;
  for (std::size_t i = 0; i + 1 < arguments.size(); i++) {
    char* argument = arguments[i];
    if (i > 0) {
      if (std::string_view(argument) == "--update-snapshots") {
        settings.update = true;
        continue;
      }
      if (const char* path = value(argument, "--snapshot-dir=");
          path != nullptr) {
        settings.reference_directory = path;
        continue;
      }
      if (const char* path = value(argument, "--snapshot-report-dir=");
          path != nullptr) {
        settings.report_directory = path;
        continue;
      }
    }
    arguments[kept++] = argument;
  }
  argc = static_cast<int>(kept);
  arguments[kept] = nullptr;
}

std::string SnapshotKey::file_name(std::string_view extension) const {
  return stem(*this) + "." + std::string(extension);
}

std::filesystem::path SnapshotKey::path(std::string_view extension) const {
  if (scheme == "none") {
    return std::filesystem::path(look) / file_name(extension);
  }
  return std::filesystem::path(look) / scheme / file_name(extension);
}

bool SnapshotResult::passed() const {
  return outcome != SnapshotOutcome::failed;
}

SnapshotResult check_image_snapshot(const SnapshotSettings& settings,
                                    const SnapshotKey& key, const Image& actual,
                                    const Tolerance& tolerance) {
  if (const std::optional<std::string> why = key_error(key)) {
    return invalid(*why);
  }
  const std::filesystem::path reference =
      settings.reference_directory / key.path("png");
  std::optional<Image> expected;
  // no exception for a directory that cannot be read: it has no reference
  std::error_code error;
  if (std::filesystem::exists(reference, error)) {
    std::expected<Image, Error> read = read_png(reference);
    if (!read.has_value() && !settings.update) {
      const std::filesystem::path report = details::write_image_report(
          settings.report_directory, stem(key), nullptr, actual, nullptr,
          read.error().message);
      return failed("unreadable reference " +
                        ngui::details::utf8_from_path(reference) + ": " +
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
    return failed("no reference " + ngui::details::utf8_from_path(reference) +
                      moved_hint(settings, key, "png"),
                  report);
  }

  return updated(reference, make_directory(reference.parent_path()) &&
                                write_png(actual, reference).has_value());
}

SnapshotResult check_text_snapshot(const SnapshotSettings& settings,
                                   const SnapshotKey& key,
                                   std::string_view extension,
                                   std::string_view actual) {
  if (const std::optional<std::string> why = key_error(key)) {
    return invalid(*why);
  }
  const std::filesystem::path reference =
      settings.reference_directory / key.path(extension);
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
                      : "no reference " +
                            ngui::details::utf8_from_path(reference) +
                            moved_hint(settings, key, extension),
                  report);
  }
  return updated(reference, make_directory(reference.parent_path()) &&
                                write_text(reference, actual));
}

}  // namespace ngui::test
