// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// GNOME's "System Sounds" (org.gnome.desktop.sound event-sounds), which the
// desktop's portal passes on (org.freedesktop.portal.Settings). A desktop that
// does not know the key answers with an error: the sounds are on.

#include <libngui/platform/sdl3/linux/private/dbus.hpp>
#include <libngui/platform/sdl3/private/system_sound_setting.hpp>

#include <chrono>
#include <memory>

namespace ngui::platform::details {

namespace {

using namespace std::chrono_literals;
using SteadyClock = std::chrono::steady_clock;

// how long the portal may take to answer; it may be started for the call
constexpr int read_timeout_ms = 1000;
// how long a portal that did not answer in time is not asked again
constexpr auto pause_after_silence = 30s;

// The boolean of \a value inside as many variants as it comes in; true for
// another value.
bool is_not_false(const dbus::Library& dbus, const DBusMessageIter* value) {
  DBusMessageIter iter = *value;
  while (dbus.iter_arg_type(&iter) == DBUS_TYPE_VARIANT) {
    DBusMessageIter inner;
    dbus.iter_recurse(&iter, &inner);
    iter = inner;
  }
  dbus_bool_t on = TRUE;
  if (dbus.iter_arg_type(&iter) == DBUS_TYPE_BOOLEAN) {
    dbus.iter_get_basic(&iter, &on);
  }
  return on != FALSE;
}

class DbusSoundSetting final : public SystemSoundSetting {
 public:
  DbusSoundSetting(const dbus::Library& dbus, DBusConnection* connection)
      : dbus_(dbus), connection_(connection) {}
  ~DbusSoundSetting() override {
    dbus_.connection_close(connection_);
    dbus_.connection_unref(connection_);
  }
  DbusSoundSetting(const DbusSoundSetting&) = delete;
  DbusSoundSetting& operator=(const DbusSoundSetting&) = delete;
  DbusSoundSetting(DbusSoundSetting&&) = delete;
  DbusSoundSetting& operator=(DbusSoundSetting&&) = delete;

  bool is_on() override {
    const SteadyClock::time_point begin = SteadyClock::now();
    if (begin < next_question_) {
      return true;
    }
    DBusMessage* reply =
        dbus::read_portal_setting(dbus_, connection_, "org.gnome.desktop.sound",
                                  "event-sounds", read_timeout_ms);
    if (reply == nullptr) {
      if (SteadyClock::now() - begin >=
          std::chrono::milliseconds(read_timeout_ms)) {
        next_question_ = SteadyClock::now() + pause_after_silence;
      }
      return true;
    }
    DBusMessageIter value;
    const bool on =
        dbus_.iter_init(reply, &value) == 0U || is_not_false(dbus_, &value);
    dbus_.message_unref(reply);
    return on;
  }

 private:
  const dbus::Library& dbus_;
  DBusConnection* connection_;
  SteadyClock::time_point next_question_;
};

}  // namespace

std::unique_ptr<SystemSoundSetting> create_system_sound_setting() {
  const dbus::Library* dbus = dbus::load();
  if (dbus == nullptr) {
    return nullptr;
  }
  const auto connected = dbus::connect_session(*dbus);
  return connected.has_value()
             ? std::make_unique<DbusSoundSetting>(*dbus, *connected)
             : nullptr;
}

}  // namespace ngui::platform::details
