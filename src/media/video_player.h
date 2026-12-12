#pragma once

#include "core/process/wake_event.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace media {
  inline constexpr int defaultPlaybackVolume = 25, maximumPlaybackVolume = 100;

  // Reads occur on the playback engine's worker, never on the UI thread.
  // Implementations provide bounded random access and cancellable IO.
  class VideoInput {
  public:
    virtual ~VideoInput() = default;
    virtual std::int64_t read(std::uint64_t offset, std::span<char> output) = 0;
    virtual std::int64_t size() = 0;
    virtual void cancel() noexcept = 0;
  };
  std::shared_ptr<VideoInput> memoryVideoInput(std::span<const std::uint8_t> bytes);
  struct VideoState {
    bool loading = false, playing = false, buffering = false, ended = false, muted = false, hasAudio = false;
    double position = 0, duration = 0, volume = defaultPlaybackVolume, speed = 1;
    int width = 0, height = 0;
    std::string error;
    bool operator==(const VideoState&) const = default;
  };
  struct VideoFrame {
    double position = 0;
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
  };
  // One active video, with bounded streaming/decoder queues rather than a stored
  // RGBA loop. All public calls belong to the owning UI/render thread.
  class VideoPlayer {
  public:
    VideoPlayer();
    ~VideoPlayer();
    VideoPlayer(const VideoPlayer&) = delete;
    VideoPlayer& operator=(const VideoPlayer&) = delete;
    bool open(std::shared_ptr<VideoInput> input, bool silent = false, double initialVolume = defaultPlaybackVolume);
    bool openAudio(std::shared_ptr<VideoInput> input, bool silent = false);
    bool openSound(std::shared_ptr<VideoInput> input, double volume, bool silent = false);
    void close();
    bool drain();
    void pause(bool paused);
    void seek(double seconds);
    void volume(double percent);
    void speed(double rate);
    void mute(bool muted);
    const std::shared_ptr<const VideoFrame>& frame() const;
    const VideoState& state() const;
    int eventFd() const noexcept;

  private:
    bool openInternal(std::shared_ptr<VideoInput> input, bool audioOnly, bool silent, double initialVolume);
    struct Impl;
    std::unique_ptr<Impl> m;
  };
} // namespace media
