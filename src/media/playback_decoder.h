#pragma once

#include "media/video_player.h"

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

extern "C" {
#include <libavutil/frame.h>
}

namespace media::playback {
  inline constexpr int sampleRate = 48000;
  inline constexpr int channels = 2;

  struct FrameDeleter {
    void operator()(AVFrame* frame) const noexcept;
  };
  using Frame = std::unique_ptr<AVFrame, FrameDeleter>;

  struct Picture {
    Frame frame;
    double start = 0;
    double end = 0;
    std::size_t bytes = 0;
    int rotation = 0;
    int width = 0;
    int height = 0;
  };

  struct Samples {
    std::vector<float> values;
    double start = 0;
  };

  class Decoder {
  public:
    using PictureSink = std::function<bool(Picture)>;
    using SampleSink = std::function<bool(Samples)>;

    Decoder(VideoInput& input, bool audioOnly, const std::atomic_bool& cancelled);
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    VideoState open();
    void decode(
        double target, double speed, bool seek, const PictureSink& pictures, const SampleSink& samples,
        const std::function<bool()>& current
    );

  private:
    struct Impl;
    std::unique_ptr<Impl> m;
  };

  class PictureConverter {
  public:
    ~PictureConverter();
    PictureConverter();
    PictureConverter(const PictureConverter&) = delete;
    PictureConverter& operator=(const PictureConverter&) = delete;
    std::shared_ptr<const VideoFrame> convert(const Picture& picture);

  private:
    struct Impl;
    std::unique_ptr<Impl> m;
  };
} // namespace media::playback
