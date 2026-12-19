/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Replays inputs through a fuzz target in every test run, with any compiler:
// the empty input, then every file in the directories or files given on the
// command line, in sorted order. Linked in place of libFuzzer when the
// package is not built for fuzzing (CONVENTION.md, section N6). A broken
// invariant aborts, which fails the test.
//
// From the template project cmake-canonical
// (libhello/fuzz/regression_main.cpp, MIT License, the same author), where
// it carries no notice; adapted here.

#include <libngui/private/byte_view.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <vector>

// libFuzzer's entry point, defined by the fuzz target; the name is fixed.
// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size);

namespace {
// Replays one file; false if it cannot be read.
bool replay(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
  if (in.bad()) {
    return false;
  }
  // libFuzzer's interface takes unsigned bytes; the file is read as char.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  LLVMFuzzerTestOneInput(
      ngui::details::byte_pointer<std::uint8_t>(bytes.data()), bytes.size());
  return true;
}
}  // namespace

// A corpus that is missing, empty or unreadable fails the test: a renamed
// target or a forgotten corpus would otherwise replay nothing and pass.
int main(int argc, char** argv) {
  const auto args = std::span(argv, static_cast<std::size_t>(argc)).subspan(1);
  if (args.empty()) {
    std::cerr << "usage: <fuzz target> <corpus directory or file>...\n";
    return 2;
  }
  std::vector<std::filesystem::path> inputs;
  for (const char* arg : args) {
    const std::filesystem::path path(arg);
    if (std::filesystem::is_directory(path)) {
      const auto before = inputs.size();
      for (const auto& entry : std::filesystem::directory_iterator(path)) {
        if (entry.is_regular_file()) {
          inputs.push_back(entry.path());
        }
      }
      if (inputs.size() == before) {
        std::cerr << "corpus directory " << path << " holds no file\n";
        return 1;
      }
    } else if (std::filesystem::is_regular_file(path)) {
      inputs.push_back(path);
    } else {
      std::cerr << "no corpus directory or file " << path << '\n';
      return 1;
    }
  }
  // Directory order differs between file systems; tests are deterministic.
  std::ranges::sort(inputs);

  LLVMFuzzerTestOneInput(nullptr, 0);
  for (const auto& path : inputs) {
    if (!replay(path)) {
      std::cerr << "cannot read " << path << '\n';
      return 1;
    }
  }
  std::cout << "replayed the empty input and " << inputs.size()
            << " corpus files\n";
  return 0;
}
