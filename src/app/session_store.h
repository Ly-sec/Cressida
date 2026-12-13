#pragma once
#include "app/layout_metrics.h"
#include "app/notification_sounds.h"
#include "app/spell_checker.h"
#include "app/window_controls.h"
#include "media/video_player.h"
#include "rpc/activity.h"
#include "voice/audio.h"
#include "voice/video_codec.h"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace app {
  struct Preferences {
    std::string theme = "dark";
    float messageSize = Style::fontSizeBody;
    bool compact = false, showEmbeds = true, showImages = true;
    bool showMembers = true, showDmProfile = true;
    bool autoplayGifs = true;
    SpellingPreferences spelling;
    int videoVolume = media::defaultPlaybackVolume;
    bool emojiImageLinks = false;
    bool replyMention = false;
    bool roleColors = true, animateRoleColors = true;
    bool showGuildTags = true;
    bool showAvatarDecorations = true;
    bool showNameplates = true;
    bool showProfileEffects = true;
    bool showProfileFrames = true;
    bool showProfileBanners = true;
    bool showProfileThemes = true;

    float channelSidebarWidth = layout::Sidebar::preferredWidth;
    bool logDeletedMessages = false, logEditHistory = false;
    std::string fontFamily;
    std::string colorTheme = "cressida";
    bool reducedMotion = false, animateEmoji = true, animateAvatars = true;
    bool gifsWithReducedMotion = false, emojiWithReducedMotion = false;
    int saturation = 100, spoilerMode = 0, roleColorMode = 0;
    bool developerMode = false, convertEmoticons = true, showReactions = true, showRoleIcons = true;
    int messageGroupSpacing = 16;
    bool desktopNotifications = true, notificationSounds = true;
    SoundSettings sounds;
    int notificationPrivacy = 0;
    bool globalVoiceShortcuts = false;
    std::map<std::string, std::string> keybinds;
    bool desktopDecorations = true;
    WindowControlPreferences windowControls;
    int cornerRadius = Style::cornerRadiusDefaultPercent;
    bool randomizeMediaFilenames = false;
    bool twelveHourClock = false;
    bool updateChecks = false, updateDownloads = false, updatePrereleases = false;
    bool confirmVoiceJoin = true;
    voice::AudioSettings voice;
    voice::ShareSettings sharing;
    bool sharingCursor = true;
    bool rpcEnabled = true;
    std::vector<std::string> rpcBlocked;
    std::optional<rpc::Activity> customActivity;
  };
  struct LastChannel {
    std::string guild, channel;
    float scale = 1;
  };
  struct ChannelListPreferences {
    bool hideMuted = false;
    std::vector<std::string> pinned;
  };
  // UI state only, keyed by account ID. Never stores tokens or passwords.
  class SessionStore {
  public:
    explicit SessionStore(std::filesystem::path path = {});
    std::optional<LastChannel> load(const std::string& account) const;
    void save(const std::string& account, const LastChannel& channel) const;
    std::string channelForGuild(const std::string& account, const std::string& guild) const;
    Preferences preferences(const std::string& account) const;
    // Only color mode/palette are shared with the signed-out UI.
    Preferences startupPreferences() const;
    void saveAppearance(const Preferences& preferences) const;
    ChannelListPreferences channelList(const std::string& account, const std::string& guild) const;
    void saveChannelList(
        const std::string& account, const std::string& guild, const ChannelListPreferences& preferences
    ) const;
    void savePreferences(const std::string& account, const Preferences& preferences) const;
    std::optional<std::set<std::string>> expandedFolders(const std::string& account) const;
    void saveExpandedFolders(const std::string& account, const std::set<std::string>& folders) const;
    std::vector<std::string> frequentReactions(const std::string& account) const;
    void recordReaction(const std::string& account, const std::string& emoji) const;
    std::vector<std::string> frequentEmojis(const std::string& account) const;
    void recordEmoji(const std::string& account, const std::string& key) const;
    std::vector<std::string> frequentStickers(const std::string& account) const;
    void recordSticker(const std::string& account, const std::string& key) const;

  private:
    std::filesystem::path m_path, m_legacyPath;
  };
} // namespace app
