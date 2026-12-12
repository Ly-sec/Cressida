#include "media/video_player.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <poll.h>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
  using namespace std::chrono_literals;
  using Clock = std::chrono::steady_clock;
  void require(bool value, const char* text) {
    if (!value)
      throw std::runtime_error(text);
  }

  std::vector<std::uint8_t> read(const char* path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  }

  template <class Predicate> bool pump(media::VideoPlayer& player, Predicate ready) {
    const auto deadline = Clock::now() + 6s;
    for (;;) {
      player.drain();
      if (!player.state().error.empty())
        throw std::runtime_error(player.state().error);
      if (ready())
        return true;
      if (Clock::now() >= deadline)
        return false;
      pollfd descriptor{player.eventFd(), POLLIN, 0};
      (void)::poll(&descriptor, 1, 25);
    }
  }

  // Model bounded range reads and let the test hold exactly one outstanding
  // read without depending on public media hosts or a network connection.
  class RangeInput final : public media::VideoInput {
    const std::vector<std::uint8_t>& m_bytes;
    mutable std::mutex m_mutex;
    std::condition_variable m_changed;
    bool m_block = false, m_cancel = false, m_waiting = false;

  public:
    explicit RangeInput(const std::vector<std::uint8_t>& bytes) : m_bytes(bytes) {}
    std::int64_t size() override { return std::int64_t(m_bytes.size()); }
    std::int64_t read(std::uint64_t offset, std::span<char> output) override {
      std::unique_lock lock(m_mutex);
      m_waiting = m_block;
      m_changed.notify_all();
      m_changed.wait(lock, [&] { return !m_block || m_cancel; });
      m_waiting = false;
      if (m_cancel || offset > m_bytes.size())
        return -1;
      constexpr std::size_t rangeSize = 4096;
      const auto count = std::min({m_bytes.size() - offset, output.size(), rangeSize});
      std::memcpy(output.data(), m_bytes.data() + offset, count);
      return count;
    }
    void cancel() noexcept override {
      {
        std::lock_guard lock(m_mutex);
        m_cancel = true;
      }
      m_changed.notify_all();
    }
    void block(bool value) {
      {
        std::lock_guard lock(m_mutex);
        m_block = value;
      }
      m_changed.notify_all();
    }
    bool waitForRead() {
      std::unique_lock lock(m_mutex);
      return m_changed.wait_for(lock, 3s, [&] { return m_waiting; });
    }
  };
} // namespace

int main(int argc, char** argv) {
  try {
    require(argc == 4 || argc == 5, "Three video fixtures are required");
    const bool silent = argc == 4;
    require(
        silent || (std::string_view(argv[4]) == "--pulse" && std::getenv("CRESSIDA_VOICE_TEST_PRIVATE")),
        "An audible test requires a private audio server"
    );
    const auto bytes = read(argv[1]);
    media::VideoPlayer player;
    require(player.open(media::memoryVideoInput(bytes), silent), "Initialize embedded video playback");
    const auto wait = [&](auto ready) { return pump(player, ready); };
    require(wait([&] { return !player.state().loading && player.frame(); }), "Preroll a frame while paused");
    require(
        !player.state().playing && player.state().position < .1 && player.state().volume == 25,
        "Videos never autoplay and begin at 25 percent volume"
    );
    const auto& image = *player.frame();
    const auto* top = image.rgba.data() + (16 * image.width + image.width / 2) * 4;
    const auto* bottom = image.rgba.data() + ((image.height - 16) * image.width + image.width / 2) * 4;
    require(
        top[0] > 200 && top[2] < 40 && bottom[2] > 200 && bottom[0] < 40,
        "Frame rows have the upright orientation required by the native texture"
    );
    require(image.width == 1280 && image.height == 720, "Preserve original HD video dimensions");
    require(std::abs(player.state().duration - 3) < .2 && player.state().hasAudio, "Expose duration and audio stream");
    player.pause(false);
    require(wait([&] { return player.state().position > .18; }), "Explicit Play starts playback");
    player.pause(true);
    require(wait([&] { return !player.state().playing; }), "Pause playback");
    const auto paused = player.state().position;
    std::this_thread::sleep_for(120ms);
    player.drain();
    require(std::abs(player.state().position - paused) < .15, "Paused playback stops advancing");
    player.seek(1.8);
    require(
        wait([&] { return std::abs(player.state().position - 1.8) < .15 && player.frame()->position > 1.65; }),
        "A paused seek replaces the frame with the requested timestamp"
    );
    player.volume(35);
    player.speed(1.5);
    player.mute(true);
    require(
        wait([&] { return player.state().muted && player.state().volume == 35 && player.state().speed == 1.5; }),
        "Volume, mute and playback speed controls"
    );
    player.pause(false);
    require(
        wait([&] { return player.state().position > 2.2 && player.frame()->position > 2.0; }),
        "Video follows the audio clock after seeking and changing playback speed"
    );
    require(std::abs(player.state().position - player.frame()->position) < .2, "Resumed audio and video stay aligned");
    require(wait([&] { return player.state().ended; }), "Videos end without looping as GIFs");
    player.pause(false);
    require(
        wait([&] {
          return !player.state().ended
              && player.state().position > .05
              && player.state().position < 1
              && player.frame()->position < 1;
        }),
        "Replay from the beginning"
    );
    player.close();
    require(!player.frame() && player.state().width == 0 && !player.state().playing, "Close clears playback state");

    const auto stream = read(argv[2]);
    auto ranges = std::make_shared<RangeInput>(stream);
    require(player.open(ranges, silent, 0), "Open an MP4 through bounded range reads");
    require(wait([&] { return player.frame() != nullptr; }), "Range playback prerolls");
    require(player.state().volume == 0 && !player.state().muted, "A zero starting volume survives preroll");
    player.pause(false);
    require(wait([&] { return player.state().position > .15; }), "Range playback advances");
    require(player.state().volume == 0, "Playback respects a silent starting volume");
    player.volume(35);
    ranges->block(true);
    require(ranges->waitForRead(), "The decoder is blocked on a media read");
    require(
        wait([&] { return player.state().buffering; }), "Playback reports buffering while an input read is blocked"
    );
    const auto stalled = player.state().position;
    std::this_thread::sleep_for(120ms);
    player.drain();
    require(std::abs(stalled - player.state().position) < .08, "The audio clock stops during a stalled range request");
    ranges->block(false);
    require(
        wait([&] { return !player.state().buffering && player.state().position > stalled + .18; }),
        "Playback resumes after the range completes"
    );
    player.seek(5.1);
    player.seek(4.2);
    require(
        wait([&] {
          return player.state().position > 4.22
              && player.state().position < 4.9
              && std::abs(player.state().position - player.frame()->position) < .2;
        }),
        "The latest range seek resumes with audio and video aligned"
    );
    player.close();

    auto blocked = std::make_shared<RangeInput>(stream);
    blocked->block(true);
    require(player.open(blocked, silent) && blocked->waitForRead(), "Open has an outstanding range read to cancel");
    const auto closing = Clock::now();
    player.close();
    require(Clock::now() - closing < 1s && !player.frame(), "Close cancels the read and joins the workers promptly");

    require(player.open(media::memoryVideoInput(read(argv[3])), silent), "Open VP8 WebM without an audio track");
    require(wait([&] { return player.frame() && !player.state().hasAudio; }), "Video-only WebM prerolls");
    player.pause(false);
    require(wait([&] { return player.state().ended; }), "Video-only playback advances and ends without an audio clock");
    player.close();

    std::vector<std::uint8_t> invalid(128, 0);
    require(player.open(media::memoryVideoInput(invalid), silent), "Malformed media fails asynchronously");
    const auto deadline = Clock::now() + 3s;
    while (player.state().error.empty() && Clock::now() < deadline) {
      pollfd descriptor{player.eventFd(), POLLIN, 0};
      (void)::poll(&descriptor, 1, 50);
      player.drain();
    }
    require(!player.state().error.empty(), "Malformed media produces a visible error");
    std::cout << "Native video, range buffering, seek, cancellation and playback clock checks passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
