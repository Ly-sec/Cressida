#pragma once

#include "ui/scroll_animation.h"

#include <map>

namespace app {
  class ScrollMotion {
  public:
    using Clock = ScrollAnimation::Clock;

    static float distance(float normalized, bool precise) { return precise ? normalized : normalized * 1.25F; }

    bool active(float& offset) const {
      const auto at = m_states.find(&offset);
      return at != m_states.end() && at->second.active();
    }

    void rebase(float& offset, float delta) { m_states[&offset].rebase(offset, delta); }
    void limit(float& offset, float maximum) { m_states[&offset].limit(offset, maximum); }

    void scroll(float& offset, float delta, bool precise, Clock::time_point now = Clock::now()) {
      if (std::isfinite(delta) && delta != 0)
        m_states[&offset].scroll(offset, delta, precise, now);
    }

    bool tick(Clock::time_point now = Clock::now()) {
      bool active = false;
      for (auto& [offset, state] : m_states)
        active |= state.tick(*offset, now);
      return active;
    }

    void stop(float& offset) { m_states[&offset].stop(offset); }

    void stopAll() {
      for (auto& [offset, state] : m_states)
        state.stop(*offset);
    }

    float target(float& offset) const {
      const auto found = m_states.find(&offset);
      return found == m_states.end() ? offset : found->second.target();
    }

  private:
    std::map<float*, ScrollAnimation> m_states;
  };
} // namespace app
