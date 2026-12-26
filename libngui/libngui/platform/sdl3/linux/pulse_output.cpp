// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/linux/private/pulse_output.hpp>

#include <libngui/platform/sdl3/private/audio_output.hpp>
#include <libngui/private/foundation/library_symbols.hpp>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>

#include <dlfcn.h>

namespace ngui::platform::details {

namespace {

// pulse/simple.h, pulse/sample.h and pulse/def.h, ABI of libpulse-simple 0
// NOLINTBEGIN(readability-identifier-naming): the names of PulseAudio
struct pa_simple;

struct pa_sample_spec {
  int format;
  std::uint32_t rate;
  std::uint8_t channels;
};

struct pa_buffer_attr {
  std::uint32_t maxlength;
  std::uint32_t tlength;
  std::uint32_t prebuf;
  std::uint32_t minreq;
  std::uint32_t fragsize;
};
// NOLINTEND(readability-identifier-naming)

constexpr int stream_playback = 1;       // PA_STREAM_PLAYBACK
constexpr int sample_s16le = 3;          // PA_SAMPLE_S16LE
constexpr std::uint32_t by_server = -1;  // the server chooses

// The functions of the library, once it is loaded.
struct Pulse {
  pa_simple* (*open)(const char* server, const char* name, int direction,
                     const char* device, const char* stream_name,
                     const pa_sample_spec* spec, const void* channel_map,
                     const pa_buffer_attr* attributes, int* error) = nullptr;
  void (*free)(pa_simple*) = nullptr;
  int (*write)(pa_simple*, const void*, std::size_t, int* error) = nullptr;
  int (*drain)(pa_simple*, int* error) = nullptr;
  int (*flush)(pa_simple*, int* error) = nullptr;

  // Loads \a path and the functions; false if it or one is missing.
  bool load(const std::string& path) {
    void* library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
      return false;
    }
    ngui::details::SymbolBinder bind(library);
    bind(open, "pa_simple_new");
    bind(free, "pa_simple_free");
    bind(write, "pa_simple_write");
    bind(drain, "pa_simple_drain");
    bind(flush, "pa_simple_flush");
    return bind.complete();
  }
};

// The library \a path, or nullptr; each is loaded once and stays, as does
// this table: a thread that hangs in the library may outlive main().
const Pulse* load_pulse(const std::string& path) {
  static std::mutex& lock = *new std::mutex;
  static auto& loaded = *new std::map<std::string, std::unique_ptr<Pulse>>;
  const std::scoped_lock guard(lock);
  auto found = loaded.find(path);
  if (found == loaded.end()) {
    auto pulse = std::make_unique<Pulse>();
    if (!pulse->load(path)) {
      pulse.reset();
    }
    found = loaded.emplace(path, std::move(pulse)).first;
  }
  return found->second.get();
}

class PulseOutput final : public AudioOutput {
 public:
  PulseOutput(const Pulse& pulse, pa_simple* stream)
      : pulse_(pulse), stream_(stream) {}
  ~PulseOutput() override { pulse_.free(stream_); }
  PulseOutput(const PulseOutput&) = delete;
  PulseOutput& operator=(const PulseOutput&) = delete;
  PulseOutput(PulseOutput&&) = delete;
  PulseOutput& operator=(PulseOutput&&) = delete;

  bool write(std::span<const std::int16_t> samples) override {
    return pulse_.write(stream_, samples.data(), samples.size_bytes(),
                        nullptr) >= 0;
  }
  void finish() override { (void)pulse_.drain(stream_, nullptr); }
  void discard() override { (void)pulse_.flush(stream_, nullptr); }

 private:
  const Pulse& pulse_;
  pa_simple* stream_;
};

}  // namespace

std::unique_ptr<AudioOutput> open_pulse_output(const std::string& library) {
  const Pulse* pulse = load_pulse(library);
  if (pulse == nullptr) {
    return nullptr;
  }
  const pa_sample_spec spec{
      .format = sample_s16le, .rate = audio_rate, .channels = 1};
  // 40 ms in the server's buffer, beginning with the first 10: the default,
  // two seconds, would delay the end of a sound (stop())
  constexpr std::uint32_t ms = audio_rate / 1000 * sizeof(std::int16_t);
  const pa_buffer_attr attributes{.maxlength = by_server,
                                  .tlength = 40 * ms,
                                  .prebuf = 10 * ms,
                                  .minreq = by_server,
                                  .fragsize = by_server};
  // The program's name, as the desktop's volume control lists it; <cerrno> has
  // it (GNU), which the check does not know.
  // NOLINTNEXTLINE(misc-include-cleaner)
  const char* const program = program_invocation_short_name;
  pa_simple* stream =
      pulse->open(nullptr, program, stream_playback, nullptr,
                  "Interface sounds", &spec, nullptr, &attributes, nullptr);
  return stream != nullptr ? std::make_unique<PulseOutput>(*pulse, stream)
                           : nullptr;
}

void prepare_system_audio() {}

void release_system_audio() {}

std::unique_ptr<AudioOutput> open_system_audio() {
  return open_pulse_output("libpulse-simple.so.0");
}

}  // namespace ngui::platform::details
