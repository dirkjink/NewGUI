/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/remote/install.hpp>

#include <libngui/error.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/foundation/process_info.hpp>
#include <libngui/private/remote_services.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/remote/remote_control.hpp>

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

namespace ngui::remote {

namespace {

class Services final : public ngui::details::RemoteServices {
 public:
  std::expected<void, Error> listen(
      std::unique_ptr<ngui::details::RemoteListener>& listener,
      const std::filesystem::path& directory, const std::string& signature,
      const Messenger& application) override {
    std::filesystem::path where = directory;
    if (where.empty()) {
      auto found = default_directory();
      if (!found.has_value()) {
        return std::unexpected(found.error());
      }
      where = std::move(*found);
    }
    const std::filesystem::path endpoint =
        endpoint_path(where, signature, ngui::details::process_id());
    // The same endpoint again starts anew, with a new token; the old server
    // has to go first, since the new one listens at its path. NewGUI: another
    // endpoint is started before the old one goes, so that a failure there
    // leaves remote control as it was instead of off. The same endpoint is
    // the same name in the same directory, whatever the directory is called
    // this time ("dir/.", a symbolic link to it): told by the text alone, the
    // new server took the old one's socket and token over, and the old one
    // removed both as it went. The directories are compared, which both
    // exist; std::filesystem::equivalent() does not compare two sockets.
    std::error_code ignored;
    if (listener != nullptr &&
        (listener->path() == endpoint ||
         (listener->path().filename() == endpoint.filename() &&
          std::filesystem::equivalent(listener->path().parent_path(),
                                      endpoint.parent_path(), ignored)))) {
      listener.reset();
    }
    auto server = details::RemoteServer::start(endpoint, application);
    if (!server.has_value()) {
      return std::unexpected(server.error());
    }
    listener = std::move(*server);
    return {};
  }

  std::expected<void, Error> start_recording(
      const std::filesystem::path& file,
      const std::string& signature) override {
    RecordingStart start;
    start.signature = signature;
    if (const auto look = look::LookRegistry::default_look()) {
      start.look = std::string(look->info().id);
    }
    start.languages = locale::LocaleRoster::get_default().preferred_languages();
    // the windows are the recorder's to tell: it numbers them as it reads them
    return details::start_recorder(file, start);
  }

  std::expected<void, Error> stop_recording() override {
    return details::stop_recorder();
  }
};

}  // namespace

void install() {
  static Services services;
  ngui::details::set_remote_services(&services);
}

}  // namespace ngui::remote
