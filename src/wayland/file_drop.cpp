#include "wayland/file_drop.h"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>

namespace wayland {
  FileDrop::~FileDrop() { cancel(); }
  bool FileDrop::owns(wl_data_offer* offer) const { return offer && (offer == m_drag || offer == m_pending); }
  void FileDrop::enter(wl_data_offer* offer, bool uris, std::uint32_t serial, float x, float y) {
    leave();
    m_drag = offer;
    m_uris = uris;
    m_serial = serial;
    m_action = WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
    if (m_drag)
      wl_data_offer_set_actions(m_drag, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
    motion(x, y);
  }
  void FileDrop::action(wl_data_offer* offer, std::uint32_t action) {
    if (offer == m_drag)
      m_action = action;
  }
  void FileDrop::motion(float x, float y) {
    m_x = x;
    m_y = y;
    m_accepted = m_drag && m_uris && !m_pending && accepts && accepts(x, y);
    if (m_drag)
      wl_data_offer_accept(m_drag, m_serial, m_accepted ? "text/uri-list" : nullptr);
  }
  void FileDrop::leave() {
    m_drag = nullptr;
    m_uris = m_accepted = false;
    m_action = 0;
  }
  void FileDrop::drop() {
    motion(m_x, m_y);
    if (!m_accepted || m_action != WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY || !begin)
      return;
    const auto request = begin();
    if (!request)
      return;
    int pipe[2];
    if (pipe2(pipe, O_CLOEXEC) != 0) {
      if (received)
        received(request, {}, "Could not receive the dropped files.");
      return;
    }
    if (fcntl(pipe[0], F_SETFL, O_NONBLOCK) < 0) {
      close(pipe[0]);
      close(pipe[1]);
      if (received)
        received(request, {}, "Could not receive the dropped files.");
      return;
    }
    m_pending = m_drag;
    m_drag = nullptr;
    m_request = request;
    m_fd = pipe[0];
    m_bytes.clear();
    m_deadline = Clock::now() + transferTimeout;
    wl_data_offer_receive(m_pending, "text/uri-list", pipe[1]);
    close(pipe[1]);
  }
  void FileDrop::complete(std::string error) {
    close(std::exchange(m_fd, -1));
    if (error.empty())
      wl_data_offer_finish(m_pending);
    m_pending = nullptr;
    const auto request = std::exchange(m_request, 0);
    auto bytes = std::exchange(m_bytes, {});
    if (!error.empty())
      bytes.clear();
    if (received)
      received(request, std::move(bytes), std::move(error));
  }
  void FileDrop::cancel() {
    if (m_fd >= 0)
      close(std::exchange(m_fd, -1));
    m_pending = nullptr;
    m_request = 0;
    m_bytes.clear();
    leave();
  }
  void FileDrop::dispatch(Clock::time_point now) {
    if (m_fd < 0)
      return;
    if (now >= m_deadline) {
      complete("Receiving the dropped files timed out.");
      return;
    }
    char buffer[4096];
    for (;;) {
      const auto count = read(m_fd, buffer, sizeof(buffer));
      if (count > 0) {
        if (static_cast<std::size_t>(count) > maximumUriBytes - m_bytes.size()) {
          complete("The dropped file list is too large.");
          return;
        }
        m_bytes.append(buffer, count);
      } else if (count == 0) {
        complete({});
        return;
      } else if (errno == EINTR)
        continue;
      else if (errno == EAGAIN || errno == EWOULDBLOCK)
        return;
      else {
        complete("Could not receive the dropped files.");
        return;
      }
    }
  }
} // namespace wayland
