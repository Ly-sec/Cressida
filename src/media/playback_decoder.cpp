#include "media/playback_decoder.h"

#include "core/log.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <stdexcept>

namespace media::playback {
  namespace {
    constexpr Logger logger{"playback"};
    constexpr std::int64_t maximumAudioInputBytes = 20LL * 1024 * 1024;
    constexpr std::int64_t maximumVideoInputBytes = 512LL * 1024 * 1024;
    constexpr int ioBufferBytes = 32 * 1024;
    constexpr int maximumEdge = 4096;
    constexpr int maximumPixels = 8 * 1024 * 1024;
    constexpr int maximumStreams = 32;
    constexpr int maximumAudioFrameSamples = 65536;
    constexpr int maximumAudioChannels = 32;
    constexpr int minimumSampleRate = 4000;
    constexpr int maximumSampleRate = 384000;
    constexpr int decoderThreads = 2;
    constexpr int audioChunkFrames = sampleRate / 10;
    constexpr auto maximumTimeline = std::chrono::hours(24 * 365);
    constexpr double timestampGap = .1;
    constexpr double defaultFrameDuration = 1.0 / 30;
    constexpr AVRational clockBase{1, AV_TIME_BASE};

    void check(int result, const char* stage) {
      if (result < 0) {
        logger.debug("media operation failed stage={} code={}", stage, result);
        throw std::runtime_error("This media is unavailable or unsupported.");
      }
    }

    void checkCanvas(int width, int height) {
      if (width <= 0
          || height <= 0
          || width > maximumEdge
          || height > maximumEdge
          || std::int64_t(width) * height > maximumPixels)
        throw std::runtime_error("This video exceeds the supported canvas size.");
    }

    struct Input {
      VideoInput& source;
      const std::atomic_bool& cancelled;
      std::int64_t length = 0;
      std::int64_t offset = 0;

      static int read(void* opaque, std::uint8_t* output, int size) noexcept {
        auto& self = *static_cast<Input*>(opaque);
        if (self.cancelled)
          return AVERROR_EXIT;
        if (self.offset >= self.length)
          return AVERROR_EOF;
        try {
          const auto limit = std::min<std::int64_t>(size, self.length - self.offset);
          const auto count = self.source.read(self.offset, {reinterpret_cast<char*>(output), std::size_t(limit)});
          if (count <= 0 || count > limit)
            return AVERROR(EIO);
          self.offset += count;
          return int(count);
        } catch (...) {
          return AVERROR(EIO);
        }
      }

      static std::int64_t seek(void* opaque, std::int64_t offset, int mode) noexcept {
        auto& self = *static_cast<Input*>(opaque);
        mode &= ~AVSEEK_FORCE;
        if (mode == AVSEEK_SIZE)
          return self.length;
        const auto base = mode == SEEK_SET ? 0 : mode == SEEK_CUR ? self.offset : mode == SEEK_END ? self.length : -1;
        if (base < 0 || offset < -base || offset > self.length - base)
          return AVERROR(EINVAL);
        return self.offset = base + offset;
      }

      static int interrupt(void* opaque) noexcept { return static_cast<Input*>(opaque)->cancelled; }
    };

    struct Track {
      AVStream* stream = nullptr;
      AVCodecContext* codec = nullptr;
      double next = 0;

      ~Track() { avcodec_free_context(&codec); }
      void open(AVFormatContext* format, AVMediaType type, bool required) {
        const AVCodec* decoder = nullptr;
        const int index = av_find_best_stream(format, type, -1, -1, &decoder, 0);
        if (index < 0) {
          if (required || index != AVERROR_STREAM_NOT_FOUND)
            check(index, "find-track");
          return;
        }
        stream = format->streams[index];
        if (type == AVMEDIA_TYPE_VIDEO)
          checkCanvas(stream->codecpar->width, stream->codecpar->height);
        codec = avcodec_alloc_context3(decoder);
        if (!codec)
          throw std::bad_alloc();
        check(avcodec_parameters_to_context(codec, stream->codecpar), "track-parameters");
        codec->pkt_timebase = stream->time_base;
        codec->thread_count = decoderThreads;
        codec->max_pixels = maximumPixels;
        codec->max_samples = maximumAudioFrameSamples * maximumAudioChannels;
        check(avcodec_open2(codec, decoder, nullptr), "open-codec");
      }
    };

    using AudioSink = Decoder::SampleSink;
    struct Tempo {
      AVFilterGraph* graph = nullptr;
      AVFilterContext* source = nullptr;
      AVFilterContext* sink = nullptr;
      Frame output{av_frame_alloc()};
      AVChannelLayout layout{};
      int format = AV_SAMPLE_FMT_NONE;
      int inputRate = 0;
      double position = 0;
      double nextInput = 0;
      double speed;
      double target;
      const AudioSink& emit;

      Tempo(double rate, double seek, const AudioSink& callback) : speed(rate), target(seek), emit(callback) {
        if (!output)
          throw std::bad_alloc();
      }
      ~Tempo() {
        av_channel_layout_uninit(&layout);
        avfilter_graph_free(&graph);
      }

      AVFilterContext* filter(const char* type, const char* arguments) {
        auto* definition = avfilter_get_by_name(type);
        if (!definition)
          throw std::runtime_error("This installation is missing a required audio filter.");
        AVFilterContext* context = nullptr;
        check(avfilter_graph_create_filter(&context, definition, type, arguments, nullptr, graph), type);
        return context;
      }

      void open(const AVFrame& frame, double start) {
        avfilter_graph_free(&graph);
        graph = avfilter_graph_alloc();
        if (!graph)
          throw std::bad_alloc();
        graph->nb_threads = 1;
        av_channel_layout_uninit(&layout);
        check(av_channel_layout_copy(&layout, &frame.ch_layout), "audio-layout");
        format = frame.format;
        inputRate = frame.sample_rate;
        position = start;

        std::array<char, 256> description{};
        const int textSize = av_channel_layout_describe(&layout, description.data(), description.size());
        if (textSize < 0 || std::size_t(textSize) >= description.size())
          throw std::runtime_error("This media uses an unsupported audio layout.");
        const auto parameters = std::format(
            "time_base=1/{}:sample_rate={}:sample_fmt={}:channel_layout={}", inputRate, inputRate,
            av_get_sample_fmt_name(AVSampleFormat(format)), description.data()
        );
        source = filter("abuffer", parameters.c_str());
        const auto outputFormat = std::format("sample_fmts=flt:sample_rates={}:channel_layouts=stereo", sampleRate);
        auto* convert = filter("aformat", outputFormat.c_str());
        check(avfilter_link(source, 0, convert, 0), "audio-convert-link");
        auto* tail = convert;
        if (speed != 1) {
          tail = filter("atempo", std::format("{}", speed).c_str());
          check(avfilter_link(convert, 0, tail, 0), "audio-tempo-link");
        }
        sink = filter("abuffersink", nullptr);
        check(avfilter_link(tail, 0, sink, 0), "audio-sink-link");
        check(avfilter_graph_config(graph, nullptr), "audio-filters");
      }

      bool receive() {
        for (;;) {
          const int result = av_buffersink_get_frame(sink, output.get());
          if (result == AVERROR(EAGAIN) || result == AVERROR_EOF)
            return true;
          check(result, "audio-filter-output");
          const auto count = output->nb_samples;
          const double secondsPerSample = speed / sampleRate;
          const double start = position;
          position += count * secondsPerSample;
          if (count > 0 && position > target) {
            const int skip = target <= start ? 0 : std::min(count, int(std::ceil((target - start) / secondsPerSample)));
            const auto* data = reinterpret_cast<const float*>(output->data[0]);
            for (int first = skip; first < count;) {
              const int last = std::min(first + audioChunkFrames, count);
              if (!emit({{data + first * channels, data + last * channels}, start + first * secondsPerSample}))
                return false;
              first = last;
            }
          }
          av_frame_unref(output.get());
        }
      }

      bool finish() {
        if (!graph)
          return true;
        check(av_buffersrc_add_frame_flags(source, nullptr, 0), "audio-filter-flush");
        return receive();
      }

      bool push(AVFrame& frame, double start) {
        if (frame.nb_samples <= 0
            || frame.nb_samples > maximumAudioFrameSamples
            || frame.sample_rate < minimumSampleRate
            || frame.sample_rate > maximumSampleRate
            || frame.ch_layout.nb_channels <= 0
            || frame.ch_layout.nb_channels > maximumAudioChannels
            || !av_get_sample_fmt_name(AVSampleFormat(frame.format)))
          throw std::runtime_error("This media uses an unsupported audio format.");
        if (frame.ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
          const auto count = frame.ch_layout.nb_channels;
          av_channel_layout_uninit(&frame.ch_layout);
          av_channel_layout_default(&frame.ch_layout, count);
        }
        if (!graph
            || format != frame.format
            || inputRate != frame.sample_rate
            || av_channel_layout_compare(&layout, &frame.ch_layout)
            || std::abs(start - nextInput) > timestampGap) {
          if (!finish())
            return false;
          open(frame, start);
        }
        nextInput = start + double(frame.nb_samples) / frame.sample_rate;
        frame.pts = std::llround(start * inputRate);
        check(av_buffersrc_add_frame_flags(source, &frame, AV_BUFFERSRC_FLAG_KEEP_REF), "audio-filter-input");
        return receive();
      }
    };

    int rotation(const std::uint8_t* data, std::size_t size) {
      if (size < 9 * sizeof(std::int32_t))
        return 0;
      std::array<std::int32_t, 9> matrix{};
      std::memcpy(matrix.data(), data, sizeof(matrix));
      const double degrees = av_display_rotation_get(matrix.data());
      return std::isfinite(degrees) ? (int(std::lround(degrees / 90)) + 4) % 4 : 0;
    }
  } // namespace

  void FrameDeleter::operator()(AVFrame* frame) const noexcept { av_frame_free(&frame); }

  struct Decoder::Impl {
    Input input;
    bool audioOnly;
    AVFormatContext* format = nullptr;
    AVIOContext* io = nullptr;
    AVPacket* packet = av_packet_alloc();
    Track video, audio;
    double origin = 0;
    double frameDuration = defaultFrameDuration;
    int streamRotation = 0;

    Impl(VideoInput& source, bool audio, const std::atomic_bool& cancelled)
        : input{source, cancelled}, audioOnly(audio) {}
    ~Impl() {
      av_packet_free(&packet);
      avformat_close_input(&format);
      if (io)
        av_freep(&io->buffer);
      avio_context_free(&io);
    }

    double time(Track& track, const AVFrame& frame) const {
      const double value = frame.best_effort_timestamp == AV_NOPTS_VALUE
          ? track.next
          : frame.best_effort_timestamp * av_q2d(track.stream->time_base) - origin;
      // Reject timestamps that cannot be represented by the playback clock or sample indexes.
      if (std::abs(value) > std::chrono::duration<double>(maximumTimeline).count())
        throw std::runtime_error("This media uses unsupported timestamps.");
      return value;
    }

    Picture picture(AVFrame& frame, double start, double end) const {
      checkCanvas(frame.width, frame.height);
      const auto bytes = av_image_get_buffer_size(AVPixelFormat(frame.format), frame.width, frame.height, 1);
      check(bytes, "frame-buffer-size");
      const auto* matrix = av_frame_get_side_data(&frame, AV_FRAME_DATA_DISPLAYMATRIX);
      const auto turn = matrix ? rotation(matrix->data, matrix->size) : streamRotation;
      const auto aspect = av_guess_sample_aspect_ratio(format, video.stream, &frame);
      int width = frame.width, height = frame.height;
      if (aspect.num > 0 && aspect.den > 0) {
        const auto adjusted = std::llround(width * av_q2d(aspect));
        if (adjusted > 0 && adjusted <= maximumEdge && adjusted * height <= maximumPixels)
          width = int(adjusted);
      }
      Frame retained{av_frame_clone(&frame)};
      if (!retained)
        throw std::bad_alloc();
      return {std::move(retained), start, end, std::size_t(bytes), turn, width, height};
    }
  };

  Decoder::Decoder(VideoInput& input, bool audioOnly, const std::atomic_bool& cancelled)
      : m(std::make_unique<Impl>(input, audioOnly, cancelled)) {}
  Decoder::~Decoder() = default;

  VideoState Decoder::open() {
    m->input.length = m->input.source.size();
    if (m->input.length <= 0 || m->input.length > (m->audioOnly ? maximumAudioInputBytes : maximumVideoInputBytes))
      throw std::runtime_error("This media is unavailable or exceeds the supported size.");
    m->format = avformat_alloc_context();
    if (!m->format || !m->packet)
      throw std::bad_alloc();
    auto* buffer = static_cast<std::uint8_t*>(av_malloc(ioBufferBytes));
    if (!buffer)
      throw std::bad_alloc();
    m->io = avio_alloc_context(buffer, ioBufferBytes, 0, &m->input, Input::read, nullptr, Input::seek);
    if (!m->io) {
      av_free(buffer);
      throw std::bad_alloc();
    }
    m->format->pb = m->io;
    m->format->flags |= AVFMT_FLAG_CUSTOM_IO;
    m->format->interrupt_callback = {Input::interrupt, &m->input};
    m->format->max_streams = maximumStreams;
    m->format->io_open = [](AVFormatContext*, AVIOContext**, const char*, int, AVDictionary**) {
      return AVERROR(EACCES);
    };
    m->format->format_whitelist = av_strdup(m->audioOnly ? "ogg,mp3" : "mov,matroska,webm");
    if (!m->format->format_whitelist)
      throw std::bad_alloc();
    check(avformat_open_input(&m->format, nullptr, nullptr, nullptr), "open-input");
    check(avformat_find_stream_info(m->format, nullptr), "stream-info");
    if (!m->audioOnly) {
      m->video.open(m->format, AVMEDIA_TYPE_VIDEO, true);
      const auto rate = av_guess_frame_rate(m->format, m->video.stream, nullptr);
      if (rate.num > 0 && rate.den > 0)
        m->frameDuration = av_q2d(av_inv_q(rate));
      const auto* matrix = av_packet_side_data_get(
          m->video.stream->codecpar->coded_side_data, m->video.stream->codecpar->nb_coded_side_data,
          AV_PKT_DATA_DISPLAYMATRIX
      );
      if (matrix)
        m->streamRotation = rotation(matrix->data, matrix->size);
    }
    m->audio.open(m->format, AVMEDIA_TYPE_AUDIO, m->audioOnly);
    if (m->format->start_time != AV_NOPTS_VALUE)
      m->origin = m->format->start_time * av_q2d(clockBase);
    VideoState result;
    if (m->video.stream) {
      result.width = m->video.codec->width;
      result.height = m->video.codec->height;
      if (m->streamRotation % 2)
        std::swap(result.width, result.height);
    }
    if (m->format->duration > 0)
      result.duration = m->format->duration * av_q2d(clockBase);
    if (std::abs(m->origin) > std::chrono::duration<double>(maximumTimeline).count()
        || result.duration > std::chrono::duration<double>(maximumTimeline).count())
      throw std::runtime_error("This media uses unsupported timestamps.");
    result.hasAudio = m->audio.stream != nullptr;
    return result;
  }

  void Decoder::decode(
      double target, double speed, bool seek, const PictureSink& pictures, const SampleSink& samples,
      const std::function<bool()>& current
  ) {
    av_packet_unref(m->packet);
    if (seek) {
      const auto timestamp = std::llround((target + m->origin) / av_q2d(clockBase));
      check(avformat_seek_file(m->format, -1, INT64_MIN, timestamp, timestamp, 0), "seek-input");
      for (auto* track : {&m->video, &m->audio})
        if (track->codec)
          avcodec_flush_buffers(track->codec);
    }
    m->video.next = m->audio.next = target;
    Tempo tempo(speed, target, samples);
    Frame frame{av_frame_alloc()};
    if (!frame)
      throw std::bad_alloc();
    const auto decodePacket = [&](Track& track, AVPacket* packet) {
      const auto skipUnsupportedAudio = [&](int error) {
        if (error != AVERROR_PATCHWELCOME || !packet || m->audioOnly || &track != &m->audio)
          return false;
        // Some xHE-AAC packets are unsupported. Restart the filter at the next frame's timestamp.
        tempo.format = AV_SAMPLE_FMT_NONE;
        return true;
      };
      const int submitted = avcodec_send_packet(track.codec, packet);
      if (skipUnsupportedAudio(submitted))
        return true;
      check(submitted, "decode-submit");
      for (;;) {
        const auto result = avcodec_receive_frame(track.codec, frame.get());
        if (result == AVERROR(EAGAIN) || result == AVERROR_EOF || skipUnsupportedAudio(result))
          return true;
        check(result, "decode-receive");
        const auto start = m->time(track, *frame);
        if (&track == &m->video) {
          const auto duration =
              frame->duration > 0 ? frame->duration * av_q2d(track.stream->time_base) : m->frameDuration;
          track.next = start + duration;
          if (track.next > target && !pictures(m->picture(*frame, start, track.next)))
            return false;
        } else {
          track.next = start + double(frame->nb_samples) / std::max(1, frame->sample_rate);
          if (!tempo.push(*frame, start))
            return false;
        }
        av_frame_unref(frame.get());
      }
    };
    while (current()) {
      const auto result = av_read_frame(m->format, m->packet);
      if (!current())
        return;
      if (result == AVERROR_EOF) {
        if (m->io->error < 0)
          check(m->io->error, "read-input");
        for (auto* track : {&m->video, &m->audio})
          if (track->codec && !decodePacket(*track, nullptr))
            return;
        (void)tempo.finish();
        return;
      }
      check(result, "read-input");
      for (auto* track : {&m->video, &m->audio})
        if (track->stream && track->stream->index == m->packet->stream_index && !decodePacket(*track, m->packet))
          return;
      av_packet_unref(m->packet);
    }
  }

  struct PictureConverter::Impl {
    SwsContext* scale = nullptr;
    ~Impl() { sws_freeContext(scale); }
  };

  PictureConverter::PictureConverter() = default;
  PictureConverter::~PictureConverter() = default;

  std::shared_ptr<const VideoFrame> PictureConverter::convert(const Picture& picture) {
    if (!m)
      m = std::make_unique<Impl>();
    const auto& input = *picture.frame;
    auto result = std::make_shared<VideoFrame>();
    result->position = picture.start;
    result->width = picture.rotation % 2 ? picture.height : picture.width;
    result->height = picture.rotation % 2 ? picture.width : picture.height;
    constexpr int rgba = 4;
    const auto pixelBytes = std::size_t(picture.width) * picture.height * rgba;
    result->rgba.resize(pixelBytes + AV_INPUT_BUFFER_PADDING_SIZE);
    std::vector<std::uint8_t> unrotated;
    if (picture.rotation)
      unrotated.resize(result->rgba.size());
    auto* destination = picture.rotation ? unrotated.data() : result->rgba.data();
    m->scale = sws_getCachedContext(
        m->scale, input.width, input.height, AVPixelFormat(input.format), picture.width, picture.height,
        AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr
    );
    if (!m->scale)
      throw std::runtime_error("Could not convert the video frame.");
    int matrix = SWS_CS_DEFAULT;
    if (input.colorspace == AVCOL_SPC_BT709 || (input.colorspace == AVCOL_SPC_UNSPECIFIED && input.height >= 720))
      matrix = SWS_CS_ITU709;
    else if (input.colorspace == AVCOL_SPC_BT2020_NCL || input.colorspace == AVCOL_SPC_BT2020_CL)
      matrix = SWS_CS_BT2020;
    sws_setColorspaceDetails(
        m->scale, sws_getCoefficients(matrix), input.color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(matrix), 1, 0,
        1 << 16, 1 << 16
    );
    std::uint8_t* planes[4]{destination};
    int strides[4]{picture.width * rgba};
    check(sws_scale(m->scale, input.data, input.linesize, 0, input.height, planes, strides), "convert-frame");
    if (picture.rotation) {
      auto* out = result->rgba.data();
      for (int y = 0; y < picture.height; ++y) {
        for (int x = 0; x < picture.width; ++x) {
          const int dx = picture.rotation == 1 ? y
              : picture.rotation == 2          ? picture.width - 1 - x
                                               : picture.height - 1 - y;
          const int dy = picture.rotation == 1 ? picture.width - 1 - x
              : picture.rotation == 2          ? picture.height - 1 - y
                                               : x;
          std::memcpy(out + (dy * result->width + dx) * rgba, destination + (y * picture.width + x) * rgba, rgba);
        }
      }
    }
    result->rgba.resize(pixelBytes);
    return result;
  }
} // namespace media::playback
