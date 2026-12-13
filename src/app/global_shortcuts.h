#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace app {
  enum class VoiceShortcut { ToggleMute, Mute, Unmute, ToggleDeafen, Deafen, Undeafen, PushToTalk, Disconnect };

  struct ShortcutDefinition {
    VoiceShortcut action;
    const char* id;
    const char* description;
    const char* preferred = nullptr;
  };
  inline constexpr std::array voiceShortcuts{
      ShortcutDefinition{VoiceShortcut::ToggleMute, "toggle-mute", "Toggle microphone mute", "CTRL+SHIFT+m"},
      ShortcutDefinition{VoiceShortcut::ToggleDeafen, "toggle-deafen", "Toggle deafen", "CTRL+SHIFT+d"},
      ShortcutDefinition{VoiceShortcut::PushToTalk, "push-to-talk", "Push to talk", "CTRL+SHIFT+space"},
      ShortcutDefinition{VoiceShortcut::Mute, "mute", "Mute microphone"},
      ShortcutDefinition{VoiceShortcut::Unmute, "unmute", "Unmute microphone"},
      ShortcutDefinition{VoiceShortcut::Deafen, "deafen", "Deafen"},
      ShortcutDefinition{VoiceShortcut::Undeafen, "undeafen", "Undeafen"},
      ShortcutDefinition{VoiceShortcut::Disconnect, "disconnect", "Disconnect voice"},
  };

  struct ShortcutEvent {
    VoiceShortcut action;
    bool pressed;
  };
  struct ShortcutStatus {
    enum class State { Off, Waiting, Ready, Denied, Unavailable, Closed };
    State state = State::Off;
    std::array<std::string, voiceShortcuts.size()> triggers;
    bool configurable = false;
  };
  struct ShortcutUpdate {
    ShortcutStatus status;
    std::vector<ShortcutEvent> events;
  };

  class GlobalShortcuts {
  public:
    GlobalShortcuts();
    ~GlobalShortcuts();
    void start();
    void stop();
    void configure();
    int eventFd() const;
    std::optional<ShortcutUpdate> poll();

  private:
    struct Worker;
    std::unique_ptr<Worker> m_worker;
  };
} // namespace app
