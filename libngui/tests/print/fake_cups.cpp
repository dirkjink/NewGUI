// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// A stand-in for libcups 2 that SkiaPrintTest loads instead of the system's:
// the destinations Office (default, "Office printer"), Lab and its instance
// Lab/duplex, and Broken, which refuses jobs. A job is written to the
// directory of the environment variable FAKE_CUPS_DIR: job.pdf with the
// document, job.txt with the printer, title, format and copies, and "sides"
// if the job has that option. Lab/duplex has the options sides and copies.
//
// The environment variable FAKE_CUPS_MODE makes it misbehave: "none" has no
// destinations and no list, "empty" an empty list, "nameless" a destination
// without a name before the others, "stalled" refuses the document after the
// job is created, "silent" has no message for its errors.

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <string>
namespace {

struct Option {
  char* name;
  char* value;
};

struct Dest {
  char* name;
  char* instance;
  int is_default;
  int num_options;
  Option* options;
};

std::string& last_error() {
  static std::string value;
  return value;
}
std::string& job_printer() {
  static std::string value;
  return value;
}
std::string& job_title() {
  static std::string value;
  return value;
}
std::string& job_copies() {
  static std::string value;
  return value;
}
std::string& job_sides() {
  static std::string value;
  return value;
}
std::string& job_format() {
  static std::string value;
  return value;
}
std::string& job_document() {
  static std::string value;
  return value;
}

// Whether FAKE_CUPS_MODE is \a mode.
bool mode_is(const char* mode) {
  const char* value = std::getenv("FAKE_CUPS_MODE");
  return value != nullptr && std::strcmp(value, mode) == 0;
}

// CUPS's C API: its callers free what it gives with cupsFreeDests() and
// cupsFreeOptions(), so this memory is malloc()'s, and its lists are a
// pointer and a count.
// NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc,cppcoreguidelines-pro-bounds-pointer-arithmetic)
char* copy(const char* text) {
  if (text == nullptr) {
    return nullptr;
  }
  const std::size_t length = std::strlen(text) + 1;
  auto* copy = static_cast<char*>(std::malloc(length));
  std::memcpy(copy, text, length);
  return copy;
}

}  // namespace

// NOLINTBEGIN(readability-identifier-naming): the names of libcups
extern "C" {

int cupsAddOption(const char* name, const char* value, int count,
                  Option** options) {
  for (int i = 0; i < count; i++) {
    if (std::strcmp((*options)[i].name, name) == 0) {
      std::free((*options)[i].value);
      (*options)[i].value = copy(value);
      return count;
    }
  }
  auto* grown = static_cast<Option*>(std::realloc(
      *options, sizeof(Option) * static_cast<std::size_t>(count + 1)));
  grown[count] = {.name = copy(name), .value = copy(value)};
  *options = grown;
  return count + 1;
}

void cupsFreeOptions(int count, Option* options) {
  for (int i = 0; i < count; i++) {
    std::free(options[i].name);
    std::free(options[i].value);
  }
  std::free(options);
}

const char* cupsGetOption(const char* name, int count, const Option* options) {
  for (int i = 0; i < count; i++) {
    if (std::strcmp(options[i].name, name) == 0) {
      return options[i].value;
    }
  }
  return nullptr;
}

int cupsGetDests(Dest** dests) {
  if (mode_is("none")) {
    *dests = nullptr;
    return 0;
  }
  if (mode_is("empty")) {
    *dests = static_cast<Dest*>(std::calloc(1, sizeof(Dest)));
    return 0;
  }
  const int first = mode_is("nameless") ? 1 : 0;
  auto* list = static_cast<Dest*>(
      std::calloc(static_cast<std::size_t>(first) + 4, sizeof(Dest)));
  // calloc(): a nameless first destination is all zeros
  Dest* const named = list + first;
  named[0] = {.name = copy("Office"),
              .instance = nullptr,
              .is_default = 1,
              .num_options = 0,
              .options = nullptr};
  named[0].num_options =
      cupsAddOption("printer-info", "Office printer", 0, &named[0].options);
  named[1] = {.name = copy("Lab"),
              .instance = nullptr,
              .is_default = 0,
              .num_options = 0,
              .options = nullptr};
  named[2] = {.name = copy("Lab"),
              .instance = copy("duplex"),
              .is_default = 0,
              .num_options = 0,
              .options = nullptr};
  named[2].num_options =
      cupsAddOption("sides", "two-sided-long-edge", 0, &named[2].options);
  named[2].num_options =
      cupsAddOption("copies", "5", named[2].num_options, &named[2].options);
  named[3] = {.name = copy("Broken"),
              .instance = nullptr,
              .is_default = 0,
              .num_options = 0,
              .options = nullptr};
  *dests = list;
  return first + 4;
}

void cupsFreeDests(int count, Dest* dests) {
  for (int i = 0; i < count; i++) {
    std::free(dests[i].name);
    std::free(dests[i].instance);
    cupsFreeOptions(dests[i].num_options, dests[i].options);
  }
  std::free(dests);
}

Dest* cupsGetNamedDest(void* /* http*/, const char* name,
                       const char* instance) {
  Dest* dests = nullptr;
  const int count = cupsGetDests(&dests);
  Dest* found = nullptr;
  for (int i = 0; i < count; i++) {
    const bool same_instance =
        instance == nullptr || dests[i].instance == nullptr
            ? instance == dests[i].instance
            : std::strcmp(instance, dests[i].instance) == 0;
    if (found == nullptr && dests[i].name != nullptr && same_instance &&
        std::strcmp(name, dests[i].name) == 0) {
      found = static_cast<Dest*>(std::calloc(1, sizeof(Dest)));
      *found = dests[i];
      dests[i] = {};
    }
  }
  cupsFreeDests(count, dests);
  return found;
}

int cupsCreateJob(void* /* http*/, const char* name, const char* title,
                  // CUPS gives the signature.
                  // NOLINTNEXTLINE(misc-const-correctness)
                  int count, Option* options) {
  if (std::strcmp(name, "Broken") == 0) {
    last_error() = "the printer is broken";
    return 0;
  }
  job_printer() = name;
  job_title() = title;
  const char* copies = cupsGetOption("copies", count, options);
  job_copies() = copies != nullptr ? copies : "";
  const char* sides = cupsGetOption("sides", count, options);
  job_sides() = sides != nullptr ? sides : "";
  job_document().clear();
  return 7;
}

int cupsStartDocument(void* /* http*/, const char* /* name*/, int job,
                      const char* /* document*/, const char* format,
                      int /* last*/) {
  job_format() = format;
  if (mode_is("stalled")) {
    last_error() = "the printer stalled";
    return 400;
  }
  return job == 7 ? 100 : 400;
}

int cupsWriteRequestData(void* /* http*/, const char* buffer,
                         std::size_t length) {
  job_document().append(buffer, length);
  return 100;
}

int cupsFinishDocument(void* /* http*/, const char* /* name*/) {
  const char* directory = std::getenv("FAKE_CUPS_DIR");
  if (directory == nullptr) {
    last_error() = "FAKE_CUPS_DIR is not set";
    return 0x0500;
  }
  std::ofstream(std::string(directory) + "/job.pdf", std::ios::binary)
      << job_document();
  std::ofstream(std::string(directory) + "/job.txt")
      << "printer=" << job_printer() << "\ntitle=" << job_title()
      << "\nformat=" << job_format() << "\ncopies=" << job_copies() << "\n"
      << (job_sides().empty() ? "" : "sides=" + job_sides() + "\n");
  return 0;
}

int cupsCancelJob(const char* /* name*/, int /* job*/) { return 1; }

const char* cupsLastErrorString() {
  return mode_is("silent") ? nullptr : last_error().c_str();
}

}  // extern "C"
// NOLINTEND(readability-identifier-naming)
// NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc,cppcoreguidelines-pro-bounds-pointer-arithmetic)
