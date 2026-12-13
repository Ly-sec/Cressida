#include "app/global_shortcuts.h"

#include "core/process/wake_event.h"

#include <algorithm>
#include <atomic>
#include <gio/gio.h>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace app {
  namespace {
    constexpr auto desktop = "org.freedesktop.portal.Desktop";
    constexpr auto path = "/org/freedesktop/portal/desktop";
    constexpr auto shortcuts = "org.freedesktop.portal.GlobalShortcuts";
    constexpr auto request = "org.freedesktop.portal.Request";
    constexpr auto session = "org.freedesktop.portal.Session";
    constexpr int callDeadlineMs = 5000;
    constexpr unsigned approvalSeconds = 120;
    constexpr unsigned configureVersion = 2;
    constexpr std::size_t queueLimit = 64;
    constexpr std::size_t triggerLimit = 128;
    using State = ShortcutStatus::State;
    using Variant = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;
    GVariant* options(const char* token, bool create = false) {
      // Each connection owns exactly one session with one request per method.
      GVariantBuilder values;
      g_variant_builder_init(&values, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add(&values, "{sv}", "handle_token", g_variant_new_string(token));
      if (create)
        g_variant_builder_add(&values, "{sv}", "session_handle_token", g_variant_new_string("voice"));
      return g_variant_builder_end(&values);
    }
    GVariant* definitions() {
      GVariantBuilder list;
      g_variant_builder_init(&list, G_VARIANT_TYPE("a(sa{sv})"));
      for (const auto& shortcut : voiceShortcuts) {
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&options, "{sv}", "description", g_variant_new_string(shortcut.description));
        if (shortcut.preferred)
          g_variant_builder_add(&options, "{sv}", "preferred_trigger", g_variant_new_string(shortcut.preferred));
        g_variant_builder_add(&list, "(sa{sv})", shortcut.id, &options);
      }
      return g_variant_builder_end(&list);
    }
  } // namespace

  struct GlobalShortcuts::Worker {
    process::WakeEvent wake;
    std::mutex mutex;
    std::optional<ShortcutUpdate> pending;
    GMainContext* context = g_main_context_new();
    GCancellable* cancel = g_cancellable_new();
    std::atomic_bool edit = false;
    std::thread thread;

    // The following fields belong to the portal thread and its private bus connection.
    GDBusConnection* bus = nullptr;
    ShortcutStatus status;
    std::array<bool, voiceShortcuts.size()> held{};
    std::string sessionPath, requestPath;
    Variant response{nullptr, g_variant_unref};
    bool closed = false;
    std::vector<guint> subscriptions;
    ~Worker() {
      stop();
      g_object_unref(cancel);
      g_main_context_unref(context);
    }
    void stop() {
      g_cancellable_cancel(cancel);
      g_main_context_wakeup(context);
      if (thread.joinable())
        thread.join();
      pending.reset();
      wake.drain();
    }
    void publish(std::optional<ShortcutEvent> event = {}) {
      std::lock_guard lock(mutex);
      if (!pending || status.state != State::Ready)
        pending.emplace();
      pending->status = status;
      if (event) {
        if (pending->events.size() == queueLimit) {
          // A lost key release could keep a microphone open. Retire the entire session.
          closed = true;
          pending = ShortcutUpdate{.status = {.state = State::Closed}};
        } else
          pending->events.push_back(*event);
      }
      (void)wake.signal();
    }

    void bindings(GVariant* list) {
      status.triggers = {};
      GVariantIter iter;
      g_variant_iter_init(&iter, list);
      const char* id = nullptr;
      GVariant* properties = nullptr;
      while (g_variant_iter_next(&iter, "(&s@a{sv})", &id, &properties)) {
        const auto item = std::ranges::find(voiceShortcuts, std::string_view(id), &ShortcutDefinition::id);
        const char* trigger = nullptr;
        if (item != voiceShortcuts.end()
            && g_variant_lookup(properties, "trigger_description", "&s", &trigger)
            && std::string_view(trigger).size() <= triggerLimit)
          status.triggers[item - voiceShortcuts.begin()] = trigger;
        g_variant_unref(properties);
      }
      if (status.state == State::Ready) {
        std::optional<ShortcutEvent> release;
        for (std::size_t i = 0; i < held.size(); ++i)
          if (std::exchange(held[i], false) && voiceShortcuts[i].action == VoiceShortcut::PushToTalk)
            release = ShortcutEvent{VoiceShortcut::PushToTalk, false};
        publish(release);
      }
    }

    void signal(std::string_view object, std::string_view interface, std::string_view name, GVariant* args) {
      if (closed)
        return;
      if (interface == request && object == requestPath && g_variant_is_of_type(args, G_VARIANT_TYPE("(ua{sv})"))) {
        response.reset(g_variant_ref(args));
      } else if (
          (interface == session && object == sessionPath)
          || (interface == "org.freedesktop.DBus" && name == "NameOwnerChanged")
      ) {
        closed = true;
      } else if (interface == shortcuts && status.state == State::Ready) {
        const char* handle = nullptr;
        if (name == "ShortcutsChanged" && g_variant_is_of_type(args, G_VARIANT_TYPE("(oa(sa{sv}))"))) {
          g_variant_get_child(args, 0, "&o", &handle);
          if (sessionPath == handle) {
            Variant list(g_variant_get_child_value(args, 1), g_variant_unref);
            bindings(list.get());
          }
        } else if (
            (name == "Activated" || name == "Deactivated") && g_variant_is_of_type(args, G_VARIANT_TYPE("(osta{sv})"))
        ) {
          const char* id = nullptr;
          g_variant_get_child(args, 0, "&o", &handle);
          g_variant_get_child(args, 1, "&s", &id);
          if (sessionPath != handle)
            return;
          const auto item = std::ranges::find(voiceShortcuts, std::string_view(id), &ShortcutDefinition::id);
          if (item == voiceShortcuts.end())
            return;
          const auto index = item - voiceShortcuts.begin();
          const bool pressed = name == "Activated";
          if (std::exchange(held[index], pressed) != pressed && (pressed || item->action == VoiceShortcut::PushToTalk))
            publish(ShortcutEvent{item->action, pressed});
        }
      }
    }

    Variant call(const char* interface, const char* method, GVariant* args, const GVariantType* result) {
      return Variant(
          g_dbus_connection_call_sync(
              bus, desktop, path, interface, method, args, result, G_DBUS_CALL_FLAGS_NONE, callDeadlineMs, cancel,
              nullptr
          ),
          g_variant_unref
      );
    }
    bool alive() const { return !closed && !g_cancellable_is_cancelled(cancel) && !g_dbus_connection_is_closed(bus); }
    bool ask(const char* method, GVariant* parameters) {
      response.reset();
      auto result = call(shortcuts, method, parameters, G_VARIANT_TYPE("(o)"));
      if (!result)
        return false;
      const char* handle = nullptr;
      g_variant_get(result.get(), "(&o)", &handle);
      requestPath = handle;
      // Subscriptions are installed before the call. Even an immediate response is
      // dispatched here, once the returned request path is known.
      auto* timeout = g_timeout_source_new_seconds(approvalSeconds);
      g_source_set_callback(
          timeout,
          [](gpointer data) -> gboolean {
            static_cast<Worker*>(data)->closed = true;
            return G_SOURCE_REMOVE;
          },
          this, nullptr
      );
      g_source_attach(timeout, context);
      while (alive() && !response)
        g_main_context_iteration(context, true);
      g_source_destroy(timeout);
      g_source_unref(timeout);
      if (!alive() || !response)
        return false;
      requestPath.clear();
      guint code = 0;
      g_variant_get_child(response.get(), 0, "u", &code);
      if (code != 0) {
        status.state = State::Denied;
        return false;
      }
      Variant values(g_variant_get_child_value(response.get(), 1), g_variant_unref);
      if (sessionPath.empty()) {
        const char* created = nullptr;
        if (!g_variant_lookup(values.get(), "session_handle", "&s", &created)
            && !g_variant_lookup(values.get(), "session_handle", "&o", &created))
          return false;
        if (!g_variant_is_object_path(created)
            || !std::string_view(created).starts_with("/org/freedesktop/portal/desktop/session/"))
          return false;
        sessionPath = created;
      } else {
        Variant list(g_variant_lookup_value(values.get(), "shortcuts", G_VARIANT_TYPE("a(sa{sv})")), g_variant_unref);
        if (!list)
          return false;
        bindings(list.get());
      }
      return true;
    }

    void serve() {
      // Register the installed desktop file before the first portal request.
      // Sandboxed clients and older portals determine their own identity.
      call(
          "org.freedesktop.host.portal.Registry", "Register", g_variant_new("(sa{sv})", "cressida", nullptr),
          G_VARIANT_TYPE_UNIT
      );
      auto version = call(
          "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", shortcuts, "version"), G_VARIANT_TYPE("(v)")
      );
      if (!version)
        return;
      Variant value(g_variant_get_child_value(version.get(), 0), g_variant_unref);
      Variant number(g_variant_get_variant(value.get()), g_variant_unref);
      status.configurable = g_variant_is_of_type(number.get(), G_VARIANT_TYPE_UINT32)
          && g_variant_get_uint32(number.get()) >= configureVersion;
      auto subscribe = [&](const char* sender, const char* interface, const char* name, const char* object,
                           const char* arg) {
        subscriptions.push_back(g_dbus_connection_signal_subscribe(
            bus, sender, interface, name, object, arg, G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, const char*, const char* object, const char* interface, const char* name,
               GVariant* args, gpointer data) { static_cast<Worker*>(data)->signal(object, interface, name, args); },
            this, nullptr
        ));
      };
      subscribe(desktop, request, "Response", nullptr, nullptr);
      subscribe(desktop, session, "Closed", nullptr, nullptr);
      subscribe(desktop, shortcuts, nullptr, path, nullptr);
      subscribe("org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", "/org/freedesktop/DBus", desktop);

      if (!ask("CreateSession", g_variant_new("(@a{sv})", options("create", true)))
          || !ask("ListShortcuts", g_variant_new("(o@a{sv})", sessionPath.c_str(), options("list"))))
        return;
      if (std::ranges::all_of(status.triggers, &std::string::empty)
          && !ask(
              "BindShortcuts",
              g_variant_new("(o@a(sa{sv})s@a{sv})", sessionPath.c_str(), definitions(), "", options("bind"))
          ))
        return;
      status.state = State::Ready;
      publish();
      while (alive()) {
        if (edit.exchange(false) && status.configurable)
          g_dbus_connection_call(
              bus, desktop, path, shortcuts, "ConfigureShortcuts",
              g_variant_new("(osa{sv})", sessionPath.c_str(), "", nullptr), nullptr, G_DBUS_CALL_FLAGS_NONE,
              callDeadlineMs, cancel, nullptr, nullptr
          );
        g_main_context_iteration(context, true);
      }
      status = {.state = State::Closed};
    }

    void run() {
      g_main_context_push_thread_default(context);
      status = {.state = State::Unavailable};
      auto* address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, cancel, nullptr);
      if (address) {
        bus = g_dbus_connection_new_for_address_sync(
            address,
            GDBusConnectionFlags(
                G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION
            ),
            nullptr, cancel, nullptr
        );
        g_free(address);
      }
      if (bus) {
        g_dbus_connection_set_exit_on_close(bus, false);
        const auto disconnect = g_signal_connect(
            bus, "closed", G_CALLBACK(+[](GDBusConnection*, gboolean, GError*, gpointer data) {
              static_cast<Worker*>(data)->closed = true;
            }),
            this
        );
        serve();
        g_signal_handler_disconnect(bus, disconnect);
        for (auto id : subscriptions)
          g_dbus_connection_signal_unsubscribe(bus, id);
        // Closing this dedicated connection also retires any pending approval.
        g_dbus_connection_close(bus, nullptr, nullptr, nullptr);
        g_object_unref(bus);
        bus = nullptr;
      }
      publish();
      g_main_context_pop_thread_default(context);
    }
  };

  GlobalShortcuts::GlobalShortcuts() = default;
  GlobalShortcuts::~GlobalShortcuts() = default;
  void GlobalShortcuts::start() {
    m_worker = std::make_unique<Worker>();
    auto& worker = *m_worker;
    worker.thread = std::thread([&worker] { worker.run(); });
  }
  void GlobalShortcuts::stop() { m_worker.reset(); }
  void GlobalShortcuts::configure() {
    if (!m_worker)
      return;
    m_worker->edit = true;
    g_main_context_wakeup(m_worker->context);
  }
  int GlobalShortcuts::eventFd() const { return m_worker ? m_worker->wake.fd() : -1; }
  std::optional<ShortcutUpdate> GlobalShortcuts::poll() {
    if (!m_worker)
      return {};
    std::lock_guard lock(m_worker->mutex);
    m_worker->wake.drain();
    return std::exchange(m_worker->pending, {});
  }
} // namespace app
