#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

struct wl_data_offer;

namespace wayland {
  // The window retains offer ownership while this target receives URI metadata.
  // File contents are read separately on the file-picker worker.
  class FileDrop {
  public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::size_t maximumUriBytes = 256 * 1024;
    static constexpr auto transferTimeout = std::chrono::seconds(10);
    FileDrop() = default;
    FileDrop(const FileDrop&) = delete;
    FileDrop& operator=(const FileDrop&) = delete;
    ~FileDrop();
    void enter(wl_data_offer* offer, bool uris, std::uint32_t serial, float x, float y);
    void action(wl_data_offer* offer, std::uint32_t action);
    void motion(float x, float y);
    void leave();
    void drop();
    void cancel();
    void dispatch(Clock::time_point now = Clock::now());
    bool owns(wl_data_offer* offer) const;
    int fd() const { return m_fd; }
    std::function<bool(float, float)> accepts;
    std::function<std::uint64_t()> begin;
    std::function<void(std::uint64_t, std::string, std::string)> received;

  private:
    void complete(std::string error);
    wl_data_offer* m_drag = nullptr;
    wl_data_offer* m_pending = nullptr;
    std::uint32_t m_serial = 0, m_action = 0;
    bool m_uris = false, m_accepted = false;
    float m_x = 0, m_y = 0;
    int m_fd = -1;
    std::uint64_t m_request = 0;
    std::string m_bytes;
    Clock::time_point m_deadline;
  };
} // namespace wayland
