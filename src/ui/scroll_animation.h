#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>

// Integrate wheel events between frames, but publish positions only on tick.
// A reversal starts from the last visible position. Precise scrolling is direct.
class ScrollAnimation {
public:
  using Clock = std::chrono::steady_clock;

  bool active() const { return m_active; }
  float target() const { return m_target; }

  void rebase(float& offset, float delta) {
    synchronize(offset);
    const bool toBottom = m_active && m_target <= 1;
    offset += delta;
    m_last = offset;
    m_position += delta;
    m_target = toBottom ? 0 : m_target + delta;
  }

  void limit(float& offset, float maximum) {
    synchronize(offset);
    m_maximum = std::max(0.0F, maximum);
    offset = std::clamp(offset, 0.0F, m_maximum);
    m_position = std::clamp(m_position, 0.0F, m_maximum);
    m_target = std::clamp(m_active ? m_target : offset, 0.0F, m_maximum);
    m_last = offset;
  }

  void scroll(float& offset, float delta, bool immediate, Clock::time_point now = Clock::now()) {
    if (!std::isfinite(delta) || delta == 0)
      return;
    synchronize(offset);
    if (immediate) {
      offset = std::clamp(offset + delta, 0.0F, m_maximum);
      stop(offset);
      return;
    }
    advance(now);
    const bool reversing = delta * (m_target - offset) < 0 || delta * m_velocity < 0;
    const float base = reversing ? offset : m_target;
    if (reversing) {
      m_position = offset;
      m_velocity = 0;
    }
    m_target = std::clamp(base + delta, 0.0F, m_maximum);
    m_sampled = now;
    m_active = std::abs(m_target - m_position) >= 0.01F;
    if (!m_active) {
      m_position = m_target;
      m_velocity = 0;
    }
  }

  bool tick(float& offset, Clock::time_point now = Clock::now()) {
    synchronize(offset);
    advance(now);
    offset = m_last = m_position;
    return m_active;
  }

  void stop(float offset) {
    m_active = false;
    m_velocity = 0;
    m_target = m_last = m_position = offset;
  }

private:
  void synchronize(float offset) {
    if (offset != m_last)
      stop(offset);
  }

  void advance(Clock::time_point now) {
    if (!m_active)
      return;
    const float elapsed = std::max(0.0F, std::chrono::duration<float>(now - m_sampled).count());
    m_sampled = now;
    // Analytical integration gives identical motion across refresh rates.
    // ~95% of a notch is travelled in 132 milliseconds.
    constexpr float frequency = 36;
    const float displacement = m_position - m_target;
    const float coefficient = m_velocity + frequency * displacement;
    const float decay = std::exp(-frequency * elapsed);
    const float next = m_target + (displacement + coefficient * elapsed) * decay;
    m_velocity = (m_velocity - frequency * coefficient * elapsed) * decay;
    m_position = std::clamp(next, std::min(m_position, m_target), std::max(m_position, m_target));
    if (next != m_position)
      m_velocity = 0;
    if (m_position == m_target || (std::abs(m_target - m_position) < 0.05F && std::abs(m_velocity) < 0.5F)) {
      m_active = false;
      m_velocity = 0;
      m_position = m_target;
    }
  }

  float m_maximum = 0, m_target = 0, m_last = 0, m_position = 0, m_velocity = 0;
  Clock::time_point m_sampled{};
  bool m_active = false;
};
