#pragma once
#include <cstdint>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace api {
  struct Message;
  struct UnreadCursor {
    std::string after, latest;
    int mentions = 0;
    // Bounded live mention journal, used to filter counts during a local ACK.
    std::vector<std::string> mentionMessages;
    bool operator==(const UnreadCursor&) const = default;
  };
  // Channel read state. Numeric snowflakes compare without overflow.
  class ReadState {
  public:
    void ready(const nlohmann::json& value);
    void channels(const nlohmann::json& value, const std::string& guild = {});
    void context(std::string_view type, const nlohmann::json& value, const std::string& self);
    void message(const nlohmann::json& value, const std::string& self, bool blocked = false, bool muted = false);
    void removed(const nlohmann::json& value);
    void acknowledge(const nlohmann::json& value);
    std::uint64_t historyRevision(const std::string& channel) const;
    bool reconcileLatest(const std::string& channel, std::uint64_t revision, std::span<const Message> messages);
    std::map<std::string, std::string> unread() const;
    std::map<std::string, UnreadCursor> unreadCursors() const;

  private:
    struct Entry {
      std::string latest, acknowledged, guild, processed;
      std::string latestHint; // Highest Gateway hint, even after history corrects it.
      std::uint64_t historyRevision = 0;
      int mentions = 0;
      bool latestDeleted = false;
    };
    std::uint64_t m_historyRevision = 0;
    std::map<std::string, Entry> m_channels;
    struct GuildContext {
      std::set<std::string> roles;
      bool suppressRoles = false, suppressEveryone = false;
    };
    std::map<std::string, GuildContext> m_guilds;
    std::map<std::string, std::string> m_mentions;
  };
} // namespace api
