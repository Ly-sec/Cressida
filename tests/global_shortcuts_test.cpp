#include "app/global_shortcuts.h"

#include <algorithm>
#include <chrono>
#include <gio/gio.h>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
  using namespace std::chrono_literals;
  using namespace app;
  constexpr auto desktop = "org.freedesktop.portal.Desktop";
  constexpr auto object = "/org/freedesktop/portal/desktop";
  constexpr auto shortcuts = "org.freedesktop.portal.GlobalShortcuts";
  constexpr auto session = "/org/freedesktop/portal/desktop/session/test/voice";
  constexpr auto other = "/org/freedesktop/portal/desktop/session/test/other";

  void require(bool condition, const char* message) {
    if (!condition)
      throw std::runtime_error(message);
  }
  template <class Function> void until(Function ready) {
    const auto deadline = std::chrono::steady_clock::now() + 4s;
    while (!ready()) {
      require(std::chrono::steady_clock::now() < deadline, "Timed out waiting for shortcut event");
      while (g_main_context_iteration(nullptr, false)) {
      }
      poll(nullptr, 0, 1);
    }
  }

  GVariant* list(const char* trigger) {
    GVariantBuilder entries;
    g_variant_builder_init(&entries, G_VARIANT_TYPE("a(sa{sv})"));
    if (trigger) {
      GVariantBuilder properties;
      g_variant_builder_init(&properties, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add(&properties, "{sv}", "trigger_description", g_variant_new_string(trigger));
      g_variant_builder_add(&entries, "(sa{sv})", "push-to-talk", &properties);
    }
    return g_variant_builder_end(&entries);
  }

  struct Portal {
    GTestDBus* test = g_test_dbus_new(G_TEST_DBUS_NONE);
    GDBusConnection* bus = nullptr;
    GDBusNodeInfo* info = nullptr;
    bool restore = false, reject = false, hold = false, configured = false, valid = false;
    int binds = 0;
    Portal() {
      g_test_dbus_up(test);
      bus = g_dbus_connection_new_for_address_sync(
          g_test_dbus_get_bus_address(test),
          GDBusConnectionFlags(
              G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION
          ),
          nullptr, nullptr, nullptr
      );
      require(bus, "Connect the isolated portal");
      info = g_dbus_node_info_new_for_xml(
          R"XML(
        <node><interface name="org.freedesktop.portal.GlobalShortcuts">
        <property name="version" type="u" access="read"/>
        <method name="CreateSession"><arg type="a{sv}"/><arg type="o" direction="out"/></method>
        <method name="ListShortcuts"><arg type="o"/><arg type="a{sv}"/><arg type="o" direction="out"/></method>
        <method name="BindShortcuts"><arg type="o"/><arg type="a(sa{sv})"/><arg type="s"/><arg type="a{sv}"/><arg type="o" direction="out"/></method>
        <method name="ConfigureShortcuts"><arg type="o"/><arg type="s"/><arg type="a{sv}"/></method>
        </interface></node>)XML",
          nullptr
      );
      static const GDBusInterfaceVTable table{
          .method_call = [](GDBusConnection*, const char*, const char*, const char*, const char* name, GVariant* args,
                            GDBusMethodInvocation* invocation,
                            gpointer data) { static_cast<Portal*>(data)->handle(name, args, invocation); },
          .get_property = [](GDBusConnection*, const char*, const char*, const char*, const char*, GError**,
                             gpointer) { return g_variant_new_uint32(2); }
      };
      require(
          g_dbus_connection_register_object(bus, object, info->interfaces[0], &table, this, nullptr, nullptr),
          "Export the portal interface"
      );
      auto* reply = g_dbus_connection_call_sync(
          bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
          g_variant_new("(su)", desktop, 0u), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, nullptr
      );
      require(reply, "Own the private portal name");
      g_variant_unref(reply);
    }
    ~Portal() {
      g_dbus_connection_close_sync(bus, nullptr, nullptr);
      g_object_unref(bus);
      g_dbus_node_info_unref(info);
      g_test_dbus_down(test);
      g_object_unref(test);
    }
    void handle(std::string_view name, GVariant* args, GDBusMethodInvocation* invocation) {
      if (name == "ConfigureShortcuts") {
        configured = true;
        g_dbus_method_invocation_return_value(invocation, nullptr);
        return;
      }
      GVariantBuilder values;
      g_variant_builder_init(&values, G_VARIANT_TYPE_VARDICT);
      if (name == "CreateSession") {
        auto* options = g_variant_get_child_value(args, 0);
        const char* token = nullptr;
        valid = g_variant_lookup(options, "session_handle_token", "&s", &token) && *token;
        g_variant_unref(options);
        g_variant_builder_add(&values, "{sv}", "session_handle", g_variant_new_string(session));
      } else {
        if (name == "BindShortcuts") {
          ++binds;
          auto* entries = g_variant_get_child_value(args, 1);
          valid &= g_variant_n_children(entries) == voiceShortcuts.size();
          for (std::size_t i = 0; valid && i < voiceShortcuts.size(); ++i) {
            const char* id = nullptr;
            GVariant* properties = nullptr;
            g_variant_get_child(entries, i, "(&s@a{sv})", &id, &properties);
            const char* label = nullptr;
            valid &= std::string_view(id) == voiceShortcuts[i].id
                && g_variant_lookup(properties, "description", "&s", &label)
                && *label;
            g_variant_unref(properties);
          }
          g_variant_unref(entries);
        }
        g_variant_builder_add(
            &values, "{sv}", "shortcuts",
            list(
                restore                       ? "F9"
                    : name == "BindShortcuts" ? "F8"
                                              : nullptr
            )
        );
      }
      const auto path = std::string(object) + "/request/test/" + std::string(name);
      g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", path.c_str()));
      if (hold && name == "BindShortcuts") {
        g_variant_builder_clear(&values);
        return;
      }
      g_dbus_connection_emit_signal(
          bus, nullptr, path.c_str(), "org.freedesktop.portal.Request", "Response",
          g_variant_new("(ua{sv})", reject && name == "BindShortcuts" ? 1u : 0u, &values), nullptr
      );
    }
    void key(const char* name, const char* id, const char* handle = session) {
      g_dbus_connection_emit_signal(
          bus, nullptr, object, shortcuts, name, g_variant_new("(osta{sv})", handle, id, guint64{}, nullptr), nullptr
      );
    }
  };

  void exercise() {
    Portal host;
    GlobalShortcuts service;
    using State = ShortcutStatus::State;
    const auto next = [&] {
      pollfd fd{service.eventFd(), POLLIN, 0};
      until([&] { return poll(&fd, 1, 0) == 1; });
      return service.poll().value();
    };
    require(service.eventFd() < 0 && !service.poll(), "Disabled by default");
    service.start();
    const auto first = next();
    require(
        first.status.state == State::Ready
            && host.valid
            && host.binds == 1
            && first.status.configurable
            && std::ranges::contains(first.status.triggers, "F8"),
        "Bind all actions after empty list"
    );
    service.configure();
    until([&] { return host.configured; });
    host.key("Activated", "mute", other);
    host.key("Activated", "unknown");
    host.key("Activated", "push-to-talk");
    auto press = next();
    require(
        press.events.size() == 1
            && press.events.front().action == VoiceShortcut::PushToTalk
            && press.events.front().pressed,
        "Only the current session can activate push to talk"
    );
    host.key("Activated", "push-to-talk");
    host.key("Deactivated", "push-to-talk");
    auto release = next();
    require(release.events.size() == 1 && !release.events.front().pressed, "Duplicate activations do not repeat");
    host.key("Activated", "push-to-talk");
    require(next().events.front().pressed, "Can hold after release");
    g_dbus_connection_emit_signal(
        host.bus, nullptr, object, shortcuts, "ShortcutsChanged", g_variant_new("(o@a(sa{sv}))", session, list("F10")),
        nullptr
    );
    auto changed = next();
    require(
        std::ranges::contains(changed.status.triggers, "F10")
            && !changed.events.empty()
            && !changed.events.front().pressed,
        "Rebinding cancels a held shortcut"
    );
    g_dbus_connection_emit_signal(
        host.bus, nullptr, session, "org.freedesktop.portal.Session", "Closed", g_variant_new("(a{sv})", nullptr),
        nullptr
    );
    require(next().status.state == State::Closed, "Session revocation stops delivery");
    host.restore = true;
    service.start();
    require(
        std::ranges::contains(next().status.triggers, "F9") && host.binds == 1,
        "Restore never rebinds approved shortcuts"
    );
    host.restore = false;
    host.reject = true;
    service.start();
    require(next().status.state == State::Denied, "Declining a request is visible");
    host.reject = false;
    host.hold = true;
    service.start();
    until([&] { return host.binds == 3; });
    service.stop();
    require(!service.poll() && service.eventFd() < 0, "Cancellation discards pending work");
  }
} // namespace
int main() {
  try {
    exercise();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
