#include "media/video_player.h"

#include "core/log.h"
#include "media/playback_audio.h"
#include "media/playback_decoder.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace media {
  namespace {
    using namespace playback;
    using Clock = AudioOutput::Clock;
    constexpr Logger logger{"playback"};
    constexpr auto playbackTick = std::chrono::milliseconds(10);
    constexpr auto pausedAudioTick = std::chrono::milliseconds(50);
    constexpr auto playheadInterval = std::chrono::milliseconds(40);
    constexpr double minimumPlaybackSpeed = .5, maximumPlaybackSpeed = 2;
    constexpr std::size_t maximumPictures = 16;
    constexpr std::size_t maximumPictureBytes = 96 * 1024 * 1024;
    constexpr std::size_t maximumAudioChunks = 48;
    constexpr int silenceFrames = sampleRate / 20;

    class MemoryInput final : public VideoInput {
      std::vector<std::uint8_t> m_bytes;
      std::atomic_bool m_cancelled = false;

    public:
      explicit MemoryInput(std::span<const std::uint8_t> bytes) : m_bytes(bytes.begin(), bytes.end()) {}
      std::int64_t read(std::uint64_t offset, std::span<char> output) override {
        if (m_cancelled || offset > m_bytes.size())
          return -1;
        const auto count = std::min(output.size(), m_bytes.size() - offset);
        if (count)
          std::memcpy(output.data(), m_bytes.data() + offset, count);
        return count;
      }
      std::int64_t size() override { return m_cancelled ? -1 : std::int64_t(m_bytes.size()); }
      void cancel() noexcept override { m_cancelled = true; }
    };

    struct Transport {
      std::uint64_t revision = 1;
      double target = 0;
      double speed = 1;
    };

    // Decoding can block on a range read. Presentation and the audio clock
    // run independently so pause, buffering and cancellation remain responsive.
    struct Session {
      process::WakeEvent& wake;
      const std::shared_ptr<VideoInput> input;
      const bool audioOnly;
      const bool silent;
      std::atomic_bool cancelled = false;
      std::mutex mutex;
      std::condition_variable changed;
      std::thread decoderThread, playbackThread;
      std::uint64_t activity = 0;
      Transport requested;
      bool playing = false, muted = false;
      double volume;
      std::optional<VideoState> metadata;
      std::string error;
      std::deque<Picture> pictures;
      std::deque<Samples> samples;
      std::size_t pictureBytes = 0;
      double videoEnd = 0;
      bool pictureBlocked = false, eof = false;
      std::uint64_t publishedRevision = 0;
      VideoState published;
      std::shared_ptr<const VideoFrame> frame;

      Session(process::WakeEvent& event, std::shared_ptr<VideoInput> source, bool audio, bool quiet, double gain)
          : wake(event), input(std::move(source)), audioOnly(audio), silent(quiet), volume(gain) {
        published.loading = true;
      }
      ~Session() {
        cancelled = true;
        input->cancel();
        {
          std::lock_guard lock(mutex);
          notify();
        }
        if (decoderThread.joinable())
          decoderThread.join();
        if (playbackThread.joinable())
          playbackThread.join();
      }

      void notify() {
        ++activity;
        changed.notify_all();
      }

      bool current(std::uint64_t revision) const {
        return !cancelled && error.empty() && revision == requested.revision;
      }

      void reset(double target, double speed) {
        requested = {requested.revision + 1, target, speed};
        pictures.clear();
        samples.clear();
        pictureBytes = 0;
        videoEnd = target;
        pictureBlocked = false;
        eof = false;
        notify();
      }

      void fail(std::string message) {
        logger.debug("playback failed mode={}", audioOnly ? "audio" : "video");
        error = std::move(message);
        playing = false;
        notify();
        (void)wake.signal();
      }

      bool queue(std::uint64_t revision, Picture picture) {
        std::unique_lock lock(mutex);
        const auto room = [&] {
          return pictures.size() < maximumPictures
              && (pictures.empty() || pictureBytes + picture.bytes <= maximumPictureBytes);
        };
        if (current(revision) && !room()) {
          pictureBlocked = true;
          notify();
          changed.wait(lock, [&] { return !current(revision) || room(); });
        }
        if (!current(revision))
          return false;
        pictureBlocked = false;
        videoEnd = std::max(videoEnd, picture.end);
        pictureBytes += picture.bytes;
        pictures.push_back(std::move(picture));
        notify();
        return true;
      }

      bool queue(std::uint64_t revision, Samples audio) {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] { return !current(revision) || samples.size() < maximumAudioChunks; });
        if (!current(revision))
          return false;
        samples.push_back(std::move(audio));
        notify();
        return true;
      }

      void decode() {
        std::uint64_t revision = 0;
        try {
          Decoder decoder(*input, audioOnly, cancelled);
          const auto info = decoder.open();
          {
            std::lock_guard lock(mutex);
            metadata = info;
            notify();
          }
          bool seek = false;
          for (;;) {
            Transport next;
            {
              std::unique_lock lock(mutex);
              changed.wait(lock, [&] { return cancelled || !error.empty() || requested.revision != revision; });
              if (cancelled || !error.empty())
                return;
              next = requested;
            }
            revision = next.revision;
            try {
              decoder.decode(
                  next.target, next.speed, seek || next.target > 0,
                  [&](Picture picture) { return queue(revision, std::move(picture)); },
                  [&](Samples audio) { return queue(revision, std::move(audio)); },
                  [&] {
                    std::lock_guard lock(mutex);
                    return current(revision);
                  }
              );
              std::lock_guard lock(mutex);
              if (current(revision)) {
                eof = true;
                notify();
              }
            } catch (const std::exception& exception) {
              std::lock_guard lock(mutex);
              if (current(revision)) {
                fail(exception.what());
                return;
              }
            }
            seek = true;
          }
        } catch (const std::exception& exception) {
          std::lock_guard lock(mutex);
          if (!cancelled)
            fail(exception.what());
        }
      }

      static std::int64_t audioFrame(double position, const Transport& transport) {
        return std::llround((position - transport.target) * sampleRate / transport.speed);
      }

      // Audio timestamps share the same origin as video timestamps. Write
      // silence for known gaps, and wait when the decoder has provided neither
      // samples nor a timestamp that establishes a gap.
      void feed(AudioOutput& output, const Transport& transport) {
        constexpr std::array<float, silenceFrames * channels> silence{};
        int remaining = output.writable();
        while (remaining > 0) {
          const auto cursor = output.written();
          const auto next = samples.empty() ? (eof || pictureBlocked ? audioFrame(videoEnd, transport) : cursor)
                                            : audioFrame(samples.front().start, transport);
          if (cursor < next) {
            const auto count = int(std::min<std::int64_t>(next - cursor, std::min(remaining, silenceFrames)));
            output.write(std::span(silence).first(count * channels));
            remaining -= count;
          } else if (samples.empty()) {
            break;
          } else {
            const auto& values = samples.front().values;
            const auto size = std::int64_t(values.size() / channels);
            const auto offset = std::min(cursor - next, size);
            const auto count = std::min<std::int64_t>(size - offset, remaining);
            if (count) {
              output.write(std::span(values).subspan(offset * channels, count * channels));
              remaining -= int(count);
            }
            if (offset + count == size) {
              samples.pop_front();
              changed.notify_all();
            }
          }
        }
      }

      void publish(
          const Transport& transport, double position, bool buffering, bool ended,
          std::shared_ptr<const VideoFrame> displayed, Clock::time_point now, Clock::time_point& lastPosition
      ) {
        const bool updatePosition = !playing
            || published.loading
            || buffering != published.buffering
            || ended
            || now - lastPosition >= playheadInterval
            || transport.revision != publishedRevision;
        auto state = *metadata;
        state.buffering = buffering;
        state.ended = ended;
        state.position = updatePosition ? position : published.position;
        if (displayed) {
          frame = std::move(displayed);
          state.width = frame->width;
          state.height = frame->height;
        } else {
          if (frame) {
            state.width = frame->width;
            state.height = frame->height;
          }
          if (published == state && publishedRevision == transport.revision)
            return;
        }
        if (updatePosition)
          lastPosition = now;
        published = std::move(state);
        publishedRevision = transport.revision;
        (void)wake.signal();
      }

      void play() {
        Transport transport{0};
        PictureConverter converter;
        std::unique_ptr<AudioOutput> output;
        double position = 0;
        bool preroll = false, ended = false, previouslyPlaying = false;
        auto lastTick = Clock::now(), lastPosition = lastTick;
        std::unique_lock lock(mutex);
        while (!cancelled && error.empty()) {
          try {
            changed.wait(lock, [&] { return cancelled || !error.empty() || metadata.has_value(); });
            if (cancelled || !error.empty())
              break;
            const bool fresh = transport.revision != requested.revision;
            const auto now = Clock::now();
            if (fresh) {
              transport = requested;
              position = transport.target;
              preroll = audioOnly;
              ended = false;
              output.reset();
            }
            const bool run = playing;
            const auto gain = muted ? 0 : volume / maximumPlaybackVolume;
            const bool hasAudio = metadata->hasAudio;
            lock.unlock();
            if (hasAudio && run && !output)
              output = std::make_unique<AudioOutput>(silent, gain);
            if (output)
              output->tick(now, run, gain);
            lock.lock();
            if (!current(transport.revision))
              continue;

            bool buffering = false;
            if (run && output) {
              feed(*output, transport);
              position = transport.target + output->played() * transport.speed / sampleRate;
              const bool allWritten = eof && samples.empty() && output->written() >= audioFrame(videoEnd, transport);
              ended = allWritten && output->drained();
              buffering = !allWritten && output->played() == output->written();
            } else if (output) {
              position = transport.target + output->played() * transport.speed / sampleRate;
            } else if (run && !fresh) {
              const auto elapsed = std::chrono::duration<double>(now - lastTick).count();
              if (previouslyPlaying)
                position = std::min(videoEnd, position + elapsed * transport.speed);
              ended = eof && position >= videoEnd;
              buffering = !ended && position >= videoEnd;
            }
            lastTick = now;
            previouslyPlaying = run;

            std::optional<Picture> due;
            while (!pictures.empty() && (!preroll || pictures.front().start <= position)) {
              due = std::move(pictures.front());
              pictureBytes -= due->bytes;
              pictures.pop_front();
              preroll = true;
            }
            std::shared_ptr<const VideoFrame> displayed;
            if (due) {
              changed.notify_all();
              lock.unlock();
              displayed = converter.convert(*due);
              lock.lock();
              if (!current(transport.revision))
                continue;
            }
            if (!preroll && eof && !frame)
              throw std::runtime_error("This media has no playable video frames.");
            if (ended) {
              playing = false;
              position = std::max(position, metadata->duration);
            }
            const bool waitingForFrame = !preroll && !eof;
            publish(
                transport, position, buffering || (run && waitingForFrame), ended, std::move(displayed), now,
                lastPosition
            );

            const auto updated = activity;
            const auto idle = [&] { return cancelled || updated != activity; };
            if (playing)
              changed.wait_until(lock, now + playbackTick, idle);
            else if (output)
              changed.wait_for(lock, pausedAudioTick, idle);
            else
              changed.wait(lock, idle);
          } catch (const std::exception& exception) {
            if (!lock.owns_lock())
              lock.lock();
            if (current(transport.revision)) {
              fail(exception.what());
              break;
            }
          }
        }
      }
    };
  } // namespace

  std::shared_ptr<VideoInput> memoryVideoInput(std::span<const std::uint8_t> bytes) {
    return std::make_shared<MemoryInput>(bytes);
  }

  struct VideoPlayer::Impl {
    process::WakeEvent wake;
    std::unique_ptr<Session> session;
    VideoState state;
    std::shared_ptr<const VideoFrame> frame;
  };

  VideoPlayer::VideoPlayer() : m(std::make_unique<Impl>()) {}
  VideoPlayer::~VideoPlayer() { close(); }

  bool VideoPlayer::open(std::shared_ptr<VideoInput> input, bool silent, double initialVolume) {
    return openInternal(std::move(input), false, silent, initialVolume);
  }
  bool VideoPlayer::openAudio(std::shared_ptr<VideoInput> input, bool silent) {
    return openInternal(std::move(input), true, silent, defaultPlaybackVolume);
  }
  bool VideoPlayer::openSound(std::shared_ptr<VideoInput> input, double volume, bool silent) {
    return openInternal(std::move(input), true, silent, volume);
  }

  bool VideoPlayer::openInternal(std::shared_ptr<VideoInput> input, bool audioOnly, bool silent, double volume) {
    close();
    const auto fail = [&] {
      m->state.error = audioOnly ? "Could not initialize the sound preview." : "Could not initialize video playback.";
      return false;
    };
    if (!input || !m->wake.valid() || !std::isfinite(volume) || volume < 0 || volume > maximumPlaybackVolume)
      return fail();
    try {
      m->session = std::make_unique<Session>(m->wake, std::move(input), audioOnly, silent, volume);
      auto& session = *m->session;
      session.decoderThread = std::thread([&session] { session.decode(); });
      session.playbackThread = std::thread([&session] { session.play(); });
      m->state.loading = true;
      m->state.volume = volume;
      return true;
    } catch (const std::exception&) {
      close();
      return fail();
    }
  }

  void VideoPlayer::close() {
    m->session.reset();
    m->state = {};
    m->frame.reset();
    m->wake.drain();
  }

  bool VideoPlayer::drain() {
    m->wake.drain();
    if (!m->session)
      return false;
    const auto& session = *m->session;
    std::lock_guard lock(m->session->mutex);
    auto state = m->state;
    if (session.publishedRevision == session.requested.revision)
      state = session.published;
    state.playing = session.playing;
    state.volume = session.volume;
    state.muted = session.muted;
    state.speed = session.requested.speed;
    if (!session.error.empty()) {
      state.loading = state.buffering = false;
      state.error = session.error;
    }
    const bool changed = state != m->state || m->frame != session.frame;
    m->state = std::move(state);
    m->frame = session.frame;
    return changed;
  }

  void VideoPlayer::pause(bool paused) {
    if (!m->session)
      return;
    auto& session = *m->session;
    std::lock_guard lock(session.mutex);
    if (!session.error.empty())
      return;
    if (!paused && session.publishedRevision == session.requested.revision && session.published.ended) {
      session.reset(0, session.requested.speed);
      m->state.ended = false;
    }
    if (session.playing == !paused)
      return;
    m->state.playing = session.playing = !paused;
    session.notify();
  }

  void VideoPlayer::seek(double seconds) {
    if (!m->session || !std::isfinite(seconds))
      return;
    auto& session = *m->session;
    std::lock_guard lock(session.mutex);
    session.reset(std::clamp(seconds, 0.0, m->state.duration), session.requested.speed);
    m->state.ended = false;
  }

  void VideoPlayer::volume(double percent) {
    if (!m->session || !std::isfinite(percent))
      return;
    std::lock_guard lock(m->session->mutex);
    m->state.volume = m->session->volume = std::clamp<double>(percent, 0, maximumPlaybackVolume);
    m->session->notify();
  }

  void VideoPlayer::mute(bool muted) {
    if (!m->session)
      return;
    std::lock_guard lock(m->session->mutex);
    m->state.muted = m->session->muted = muted;
    m->session->notify();
  }

  void VideoPlayer::speed(double rate) {
    if (!m->session || !std::isfinite(rate))
      return;
    auto& session = *m->session;
    std::lock_guard lock(session.mutex);
    rate = std::clamp(rate, minimumPlaybackSpeed, maximumPlaybackSpeed);
    if (session.requested.speed == rate)
      return;
    const auto target =
        session.publishedRevision == session.requested.revision ? session.published.position : session.requested.target;
    session.reset(target, rate);
    m->state.speed = rate;
  }

  const VideoState& VideoPlayer::state() const { return m->state; }
  const std::shared_ptr<const VideoFrame>& VideoPlayer::frame() const { return m->frame; }
  int VideoPlayer::eventFd() const noexcept { return m->wake.fd(); }
} // namespace media
