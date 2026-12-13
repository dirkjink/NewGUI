// Replays inputs through a fuzz target in every test run, with any compiler:
// the empty input, then every file in the directories or files given on the
// command line, in sorted order. Linked in place of libFuzzer when the
// package is not built for fuzzing (CONVENTION.md, section N6). A broken
// invariant aborts, which fails the test.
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
void replay(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
  // libFuzzer's interface takes unsigned bytes; the file is read as char.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  LLVMFuzzerTestOneInput(
      ngui::details::byte_pointer<std::uint8_t>(bytes.data()), bytes.size());
}
}  // namespace

int main(int argc, char** argv) {
  std::vector<std::filesystem::path> inputs;
  for (const char* arg :
       std::span(argv, static_cast<std::size_t>(argc)).subspan(1)) {
    const std::filesystem::path path(arg);
    if (std::filesystem::is_directory(path)) {
      for (const auto& entry : std::filesystem::directory_iterator(path)) {
        if (entry.is_regular_file()) {
          inputs.push_back(entry.path());
        }
      }
    } else if (std::filesystem::is_regular_file(path)) {
      inputs.push_back(path);
    }
  }
  // Directory order differs between file systems; tests are deterministic.
  std::ranges::sort(inputs);

  LLVMFuzzerTestOneInput(nullptr, 0);
  for (const auto& path : inputs) {
    replay(path);
  }
  std::cout << "replayed the empty input and " << inputs.size()
            << " corpus files\n";
  return 0;
}
