#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <span>

namespace media::playback {
  // The playback worker owns the Pulse stream and its media-time cursor. The
  // silent sink follows the same sample clock without opening a device.
  class AudioOutput {
  public:
    using Clock = std::chrono::steady_clock;
    AudioOutput(bool silent, double gain);
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    void tick(Clock::time_point now, bool playing, double gain);
    std::int64_t played() const;
    std::int64_t written() const;
    int writable() const;
    void write(std::span<const float> samples);
    bool drained();

  private:
    struct Impl;
    std::unique_ptr<Impl> m;
  };
} // namespace media::playback
