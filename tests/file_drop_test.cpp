#include "wayland/file_drop.h"

#include <atomic>
#include <csignal>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <wayland-client.h>
#include <wayland-server.h>

namespace {
  void require(bool value, const char* text) {
    if (!value)
      throw std::runtime_error(text);
  }
  struct Peer {
    wl_display* server = wl_display_create();
    wl_display* client = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    wl_seat* seat = nullptr;
    wl_surface* surface = nullptr;
    wl_data_device_manager* manager = nullptr;
    wl_data_device* device = nullptr;
    wl_data_offer* offer = nullptr;
    wl_resource* serverSurface = nullptr;
    std::jthread worker;
    std::vector<std::jthread> writers;
    std::atomic<unsigned> receives = 0, finishes = 0, copyRequests = 0;
    int held = -1;
    std::string payload, mime;
    std::uint32_t selectedAction = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
    std::uint32_t negotiatedAction = WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
    bool hold = false, offeredUris = false, allowed = true, delivered = false;
    std::string bytes, error;
    wayland::FileDrop target;
    static void destroy(wl_client*, wl_resource* resource) { wl_resource_destroy(resource); }
    Peer(
        std::string data, bool stalled = false, std::uint32_t action = WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY,
        std::string type = "text/uri-list", bool accept = true
    )
        : payload(std::move(data)), mime(std::move(type)), selectedAction(action), hold(stalled), allowed(accept) {
      require(server, "Create a private file-drop peer");
      target.accepts = [this](float x, float y) { return allowed && x >= 0 && y >= 0; };
      target.begin = [] { return std::uint64_t{42}; };
      target.received = [this](std::uint64_t request, std::string value, std::string failure) {
        require(request == 42, "Dropped data retains its captured request identity");
        delivered = true;
        bytes = std::move(value);
        error = std::move(failure);
      };
      wl_global_create(
          server, &wl_seat_interface, 1, this, [](wl_client* client, void*, std::uint32_t version, std::uint32_t id) {
            auto* resource = wl_resource_create(client, &wl_seat_interface, version, id);
            static const struct wl_seat_interface implementation{};
            wl_resource_set_implementation(resource, &implementation, nullptr, nullptr);
          }
      );
      wl_global_create(
          server, &wl_compositor_interface, 1, this,
          [](wl_client* client, void* data, std::uint32_t version, std::uint32_t id) {
            auto* resource = wl_resource_create(client, &wl_compositor_interface, version, id);
            static const struct wl_compositor_interface implementation{
                .create_surface =
                    [](wl_client* client, wl_resource* resource, std::uint32_t id) {
                      auto& self = *static_cast<Peer*>(wl_resource_get_user_data(resource));
                      self.serverSurface = wl_resource_create(client, &wl_surface_interface, 1, id);
                      static const struct wl_surface_interface surfaceImplementation{.destroy = destroy};
                      wl_resource_set_implementation(self.serverSurface, &surfaceImplementation, nullptr, nullptr);
                    },
                .create_region = [](wl_client*, wl_resource*, std::uint32_t) {}
            };
            wl_resource_set_implementation(resource, &implementation, data, nullptr);
          }
      );
      wl_global_create(
          server, &wl_data_device_manager_interface, 3, this,
          [](wl_client* client, void* data, std::uint32_t version, std::uint32_t id) {
            auto* resource = wl_resource_create(client, &wl_data_device_manager_interface, version, id);
            static const struct wl_data_device_manager_interface implementation{
                .create_data_source = [](wl_client*, wl_resource*, std::uint32_t) {},
                .get_data_device =
                    [](wl_client* client, wl_resource* resource, std::uint32_t id, wl_resource*) {
                      auto& self = *static_cast<Peer*>(wl_resource_get_user_data(resource));
                      auto* device = wl_resource_create(client, &wl_data_device_interface, 3, id);
                      static const struct wl_data_device_interface deviceImplementation{
                          .start_drag = [](wl_client*, wl_resource*, wl_resource*, wl_resource*, wl_resource*,
                                           std::uint32_t) {},
                          .set_selection = [](wl_client*, wl_resource*, wl_resource*, std::uint32_t) {},
                          .release = destroy
                      };
                      wl_resource_set_implementation(device, &deviceImplementation, &self, nullptr);
                      auto* offer = wl_resource_create(client, &wl_data_offer_interface, 3, 0);
                      static const struct wl_data_offer_interface offerImplementation{
                          .accept = [](wl_client*, wl_resource*, std::uint32_t, const char*) {},
                          .receive =
                              [](wl_client*, wl_resource* resource, const char* mime, int fd) {
                                auto& self = *static_cast<Peer*>(wl_resource_get_user_data(resource));
                                require(
                                    std::strcmp(mime, "text/uri-list") == 0,
                                    "Only URI metadata is requested from a drag source"
                                );
                                ++self.receives;
                                if (self.hold) {
                                  self.held = fd;
                                  return;
                                }
                                self.writers.emplace_back([fd, payload = self.payload] {
                                  std::size_t offset = 0;
                                  while (offset < payload.size()) {
                                    const auto count = write(fd, payload.data() + offset, payload.size() - offset);
                                    if (count > 0)
                                      offset += count;
                                    else if (count < 0 && errno == EINTR)
                                      continue;
                                    else
                                      break;
                                  }
                                  close(fd);
                                });
                              },
                          .destroy = destroy,
                          .finish = [](
                                        wl_client*, wl_resource* resource
                                    ) { ++static_cast<Peer*>(wl_resource_get_user_data(resource))->finishes; },
                          .set_actions =
                              [](wl_client*, wl_resource* resource, std::uint32_t supported, std::uint32_t preferred) {
                                auto& self = *static_cast<Peer*>(wl_resource_get_user_data(resource));
                                if (supported == WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY && preferred == supported)
                                  ++self.copyRequests;
                              }
                      };
                      wl_resource_set_implementation(offer, &offerImplementation, &self, nullptr);
                      wl_data_device_send_data_offer(device, offer);
                      wl_data_offer_send_offer(offer, self.mime.c_str());
                      wl_data_offer_send_source_actions(offer, self.selectedAction);
                      wl_data_offer_send_action(offer, self.selectedAction);
                      wl_data_device_send_enter(
                          device, 7, self.serverSurface, wl_fixed_from_int(10), wl_fixed_from_int(10), offer
                      );
                      wl_data_device_send_drop(device);
                      wl_data_device_send_leave(device);
                    }
            };
            wl_resource_set_implementation(resource, &implementation, data, nullptr);
          }
      );
      int sockets[2];
      require(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) == 0, "Create private protocol sockets");
      require(wl_client_create(server, sockets[0]), "Accept the private drag source connection");
      worker = std::jthread([this] { wl_display_run(server); });
      client = wl_display_connect_to_fd(sockets[1]);
      require(client, "Connect the isolated drag target");
      registry = wl_display_get_registry(client);
      static const wl_registry_listener registryListener{
          .global =
              [](void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t) {
                auto& self = *static_cast<Peer*>(data);
                if (std::strcmp(interface, "wl_seat") == 0)
                  self.seat = static_cast<wl_seat*>(wl_registry_bind(registry, name, &wl_seat_interface, 1));
                else if (std::strcmp(interface, "wl_compositor") == 0)
                  self.compositor =
                      static_cast<wl_compositor*>(wl_registry_bind(registry, name, &wl_compositor_interface, 1));
                else if (std::strcmp(interface, "wl_data_device_manager") == 0)
                  self.manager = static_cast<wl_data_device_manager*>(
                      wl_registry_bind(registry, name, &wl_data_device_manager_interface, 3)
                  );
              },
          .global_remove = [](void*, wl_registry*, std::uint32_t) {}
      };
      wl_registry_add_listener(registry, &registryListener, this);
      sync();
      surface = wl_compositor_create_surface(compositor);
      device = wl_data_device_manager_get_data_device(manager, seat);
      static const wl_data_device_listener deviceListener{
          .data_offer =
              [](void* data, wl_data_device*, wl_data_offer* offer) {
                auto& self = *static_cast<Peer*>(data);
                self.offer = offer;
                static const wl_data_offer_listener offerListener{
                    .offer = [](
                                 void* data, wl_data_offer*, const char* mime
                             ) { static_cast<Peer*>(data)->offeredUris |= std::strcmp(mime, "text/uri-list") == 0; },
                    .source_actions = [](void*, wl_data_offer*, std::uint32_t) {},
                    .action =
                        [](void* data, wl_data_offer* offer, std::uint32_t action) {
                          auto& self = *static_cast<Peer*>(data);
                          self.negotiatedAction = action;
                          self.target.action(offer, action);
                        }
                };
                wl_data_offer_add_listener(offer, &offerListener, &self);
              },
          .enter =
              [](void* data, wl_data_device*, std::uint32_t serial, wl_surface*, wl_fixed_t x, wl_fixed_t y,
                 wl_data_offer* offer) {
                auto& self = *static_cast<Peer*>(data);
                self.target.enter(offer, self.offeredUris, serial, wl_fixed_to_double(x), wl_fixed_to_double(y));
                self.target.action(offer, self.negotiatedAction);
              },
          .leave = [](void* data, wl_data_device*) { static_cast<Peer*>(data)->target.leave(); },
          .motion = [](void*, wl_data_device*, std::uint32_t, wl_fixed_t, wl_fixed_t) {},
          .drop = [](void* data, wl_data_device*) { static_cast<Peer*>(data)->target.drop(); },
          .selection = [](void*, wl_data_device*, wl_data_offer*) {}
      };
      wl_data_device_add_listener(device, &deviceListener, this);
      sync();
      sync();
    }
    void sync() { require(wl_display_roundtrip(client) >= 0, "Exchange private drag protocol messages"); }
    void receive() {
      const auto deadline = wayland::FileDrop::Clock::now() + std::chrono::seconds(2);
      while (!delivered && target.fd() >= 0 && wayland::FileDrop::Clock::now() < deadline) {
        pollfd fd{target.fd(), POLLIN, 0};
        ::poll(&fd, 1, 10);
        target.dispatch();
      }
      sync();
    }
    ~Peer() {
      target.cancel();
      if (offer)
        wl_data_offer_destroy(offer);
      if (device)
        wl_data_device_release(device);
      if (surface)
        wl_surface_destroy(surface);
      if (manager)
        wl_data_device_manager_destroy(manager);
      if (seat)
        wl_seat_destroy(seat);
      if (compositor)
        wl_compositor_destroy(compositor);
      if (registry)
        wl_registry_destroy(registry);
      wl_display_disconnect(client);
      wl_display_terminate(server);
      worker.join();
      if (held >= 0)
        close(held);
      writers.clear();
      wl_display_destroy_clients(server);
      wl_display_destroy(server);
    }
  };
} // namespace
int main() {
  std::signal(SIGPIPE, SIG_IGN);
  try {
    {
      const std::string uris = "# local files\r\nfile:///tmp/report%20one.pdf\r\nfile:///tmp/archive.zip\r\n";
      Peer peer(uris);
      require(peer.target.owns(peer.offer), "A post-drop leave keeps the in-flight offer alive");
      require(peer.finishes == 0, "Drops are not finished before the URI stream closes");
      peer.receive();
      require(
          peer.delivered
              && peer.error.empty()
              && peer.bytes == uris
              && peer.receives == 1
              && peer.finishes == 1
              && peer.copyRequests == 1
              && !peer.target.owns(peer.offer),
          "Copy negotiation receives exact URI bytes once and finishes after EOF"
      );
    }
    for (const auto action : {WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE, WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE}) {
      Peer peer("file:///tmp/source\n", false, action);
      require(
          !peer.delivered && peer.receives == 0 && peer.finishes == 0,
          "A file drag never negotiates a move or an unavailable action"
      );
    }
    {
      Peer peer("ignored", false, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY, "text/plain");
      require(peer.receives == 0, "Dragging plain text never starts a file upload");
    }
    {
      Peer peer("file:///tmp/source\n", false, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY, "text/uri-list", false);
      require(peer.receives == 0, "Unavailable destinations reject drops without receiving local paths");
    }
    {
      Peer peer("", true);
      peer.target.dispatch(wayland::FileDrop::Clock::now() + wayland::FileDrop::transferTimeout);
      peer.sync();
      require(
          peer.delivered && !peer.error.empty() && peer.bytes.empty() && peer.finishes == 0 && peer.target.fd() < 0,
          "Stalled drag sources expire without finishing or retaining their data"
      );
    }
    {
      Peer peer(std::string(wayland::FileDrop::maximumUriBytes + 1, 'x'));
      peer.receive();
      require(
          peer.delivered && !peer.error.empty() && peer.bytes.empty() && peer.finishes == 0,
          "Oversized URI streams are bounded and never completed as successful drops"
      );
    }
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
