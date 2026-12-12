#include "media/playback_audio.h"

#include "core/log.h"
#include "media/playback_decoder.h"

#include <algorithm>
#include <pulse/pulseaudio.h>
#include <stdexcept>

namespace media::playback {
  namespace {
    constexpr Logger logger{"playback"};
    constexpr auto connectionTimeout = std::chrono::seconds(3);
    constexpr auto outputBuffer = std::chrono::milliseconds(120);
    constexpr auto outputRequest = std::chrono::milliseconds(10);
    constexpr auto prebuffer = std::chrono::milliseconds(40);
    constexpr auto timingInterval = std::chrono::milliseconds(50);
    constexpr int sampleBytes = sizeof(float) * channels;
    constexpr int outputFrames = outputBuffer.count() * sampleRate / 1000;
    constexpr pa_sample_spec sampleSpec{PA_SAMPLE_FLOAT32NE, sampleRate, channels};

    std::uint32_t audioBytes(std::chrono::microseconds time) { return pa_usec_to_bytes(time.count(), &sampleSpec); }

    void check(bool valid, const char* stage) {
      if (!valid) {
        logger.debug("audio output failed stage={}", stage);
        throw std::runtime_error("Could not play audio through the desktop sound service.");
      }
    }

    void release(pa_operation* operation, const char* stage) {
      check(operation != nullptr, stage);
      pa_operation_unref(operation);
    }

    pa_cvolume volume(double gain) {
      pa_cvolume result;
      pa_cvolume_set(&result, channels, pa_sw_volume_from_linear(gain));
      return result;
    }
  } // namespace

  struct AudioOutput::Impl {
    bool silent;
    pa_mainloop* loop = nullptr;
    pa_context* context = nullptr;
    pa_stream* stream = nullptr;
    Clock::time_point lastTick = Clock::now(), deadline = lastTick + connectionTimeout, lastTiming{};
    std::int64_t submitted = 0, consumed = 0;
    double fraction = 0;
    double gain = 1;
    bool running = false, started = false, underflow = false, drainPending = false, drainComplete = false;
    bool failed = false;

    explicit Impl(bool useSilent) : silent(useSilent) {}
    ~Impl() {
      if (stream) {
        pa_stream_disconnect(stream);
        pa_stream_unref(stream);
      }
      if (context) {
        pa_context_disconnect(context);
        pa_context_unref(context);
      }
      if (loop)
        pa_mainloop_free(loop);
    }

    void connect() {
      loop = pa_mainloop_new();
      check(loop != nullptr, "allocate-mainloop");
      context = pa_context_new(pa_mainloop_get_api(loop), "Cressida");
      check(context && pa_context_connect(context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) >= 0, "connect-context");
    }

    void openStream() {
      stream = pa_stream_new(context, "Media playback", &sampleSpec, nullptr);
      check(stream != nullptr, "allocate-stream");
      pa_stream_set_underflow_callback(
          stream, [](pa_stream*, void* data) { static_cast<Impl*>(data)->underflow = true; }, this
      );
      constexpr std::uint32_t serverDefault = std::uint32_t(-1);
      const pa_buffer_attr attributes{
          audioBytes(outputBuffer * 2), audioBytes(outputBuffer), audioBytes(prebuffer), audioBytes(outputRequest),
          serverDefault
      };
      const auto initialVolume = volume(gain);
      const auto flags = pa_stream_flags_t(
          PA_STREAM_START_CORKED
          | PA_STREAM_ADJUST_LATENCY
          | PA_STREAM_INTERPOLATE_TIMING
          | PA_STREAM_AUTO_TIMING_UPDATE
      );
      check(
          pa_stream_connect_playback(stream, nullptr, &attributes, flags, &initialVolume, nullptr) >= 0,
          "connect-stream"
      );
    }

    bool ready() const { return stream && pa_stream_get_state(stream) == PA_STREAM_READY; }

    void start() {
      release(pa_stream_cork(stream, 0, nullptr, nullptr), "uncork-initial");
      release(pa_stream_trigger(stream, nullptr, nullptr), "trigger-initial");
      started = true;
      underflow = false;
    }
  };

  AudioOutput::AudioOutput(bool silent, double gain) : m(std::make_unique<Impl>(silent)) {
    m->gain = gain;
    if (!silent)
      m->connect();
  }
  AudioOutput::~AudioOutput() = default;

  void AudioOutput::tick(Clock::time_point now, bool playing, double gain) {
    const auto elapsed = std::chrono::duration<double>(now - m->lastTick).count();
    m->lastTick = now;
    if (m->silent) {
      if (m->running && m->consumed < m->submitted) {
        const auto frames = elapsed * sampleRate + m->fraction;
        const auto advance = std::int64_t(frames);
        m->consumed = std::min(m->submitted, m->consumed + advance);
        m->fraction = m->consumed < m->submitted ? frames - advance : 0;
      }
      m->running = playing;
      return;
    }
    for (int handled = 0; handled < 32; ++handled) {
      const int result = pa_mainloop_iterate(m->loop, 0, nullptr);
      check(result >= 0, "iterate");
      if (!result)
        break;
    }
    const auto context = pa_context_get_state(m->context);
    check(PA_CONTEXT_IS_GOOD(context) && !m->failed, "context-status");
    if (!m->stream && context == PA_CONTEXT_READY) {
      m->gain = gain;
      m->openStream();
    }
    if (!m->ready()) {
      check(now < m->deadline && (!m->stream || PA_STREAM_IS_GOOD(pa_stream_get_state(m->stream))), "stream-status");
      return;
    }
    if (m->gain != gain) {
      const auto changed = volume(gain);
      release(
          pa_context_set_sink_input_volume(m->context, pa_stream_get_index(m->stream), &changed, nullptr, nullptr),
          "volume"
      );
      m->gain = gain;
    }
    const bool wasPlaying = m->running;
    if (m->started && wasPlaying != playing) {
      release(pa_stream_cork(m->stream, !playing, nullptr, nullptr), "cork");
      if (playing && m->consumed < m->submitted)
        release(pa_stream_trigger(m->stream, nullptr, nullptr), "trigger");
    }
    m->running = playing;
    if (!m->started && playing && m->submitted > 0)
      m->start();
    if (m->started && now - m->lastTiming >= timingInterval) {
      release(pa_stream_update_timing_info(m->stream, nullptr, nullptr), "timing");
      m->lastTiming = now;
    }
    pa_usec_t streamTime = 0;
    const auto previous = m->consumed;
    if (m->started && pa_stream_get_time(m->stream, &streamTime) == 0) {
      const auto frames = std::int64_t(pa_usec_to_bytes(streamTime, &sampleSpec) / sampleBytes);
      m->consumed = std::clamp(frames, m->consumed, m->submitted);
    }
    // Pulse can freeze its interpolator on an underrun even after handing the
    // last buffers to the device. Let only that confirmed audio tail run out.
    const auto* timing = pa_stream_get_timing_info(m->stream);
    if (m->underflow
        && wasPlaying
        && playing
        && timing
        && !timing->read_index_corrupt
        && timing->read_index >= m->submitted * sampleBytes) {
      const auto tail = std::min(m->submitted, previous + std::int64_t(elapsed * sampleRate));
      m->consumed = std::max(m->consumed, tail);
    }
  }

  std::int64_t AudioOutput::played() const { return m->consumed; }
  std::int64_t AudioOutput::written() const { return m->submitted; }

  int AudioOutput::writable() const {
    if (m->silent)
      return int(std::clamp<std::int64_t>(outputFrames - (m->submitted - m->consumed), 0, outputFrames));
    if (!m->ready())
      return 0;
    const auto bytes = pa_stream_writable_size(m->stream);
    check(bytes != std::size_t(-1), "writable-size");
    return int(std::min<std::size_t>(bytes / sampleBytes, outputFrames));
  }

  void AudioOutput::write(std::span<const float> samples) {
    if (!m->silent) {
      check(
          pa_stream_write(m->stream, samples.data(), samples.size_bytes(), nullptr, 0, PA_SEEK_RELATIVE) >= 0, "write"
      );
      if (m->underflow && m->running) {
        release(pa_stream_trigger(m->stream, nullptr, nullptr), "trigger");
        m->underflow = false;
      }
    }
    m->submitted += samples.size() / channels;
  }

  bool AudioOutput::drained() {
    if (!m->submitted || m->silent)
      return m->consumed == m->submitted;
    if (!m->started)
      return false;
    if (!m->drainPending) {
      release(pa_stream_trigger(m->stream, nullptr, nullptr), "trigger");
      release(
          pa_stream_drain(
              m->stream,
              [](pa_stream*, int success, void* data) {
                auto& self = *static_cast<Impl*>(data);
                self.failed = !success;
                self.drainComplete = success;
                if (success)
                  self.consumed = self.submitted;
              },
              m.get()
          ),
          "drain"
      );
      m->drainPending = true;
    }
    return m->drainComplete;
  }
} // namespace media::playback
