#pragma once

#include "app/spell_checker.h"
#include "ui/controls/input.h"

#include <span>
#include <utility>

namespace app {
  enum ComposerInk : unsigned {
    ComposerPlain = 0,
    ComposerBold = 1 << 0,
    ComposerItalic = 1 << 1,
    ComposerUnderline = 1 << 2,
    ComposerStrike = 1 << 3,
    ComposerCode = 1 << 4,
    ComposerSpoiler = 1 << 5,
    ComposerMarker = 1 << 6,
    ComposerLink = 1 << 7,
    ComposerQuote = 1 << 8,
    ComposerMisspelled = 1 << 9,
  };

  // Styles address source bytes. Rendering projects them through token replacements.
  std::vector<unsigned> composerPreviewStyles(std::string_view source);
  std::vector<TextReplacement> composerQuoteReplacements(std::string_view source);
  std::string composerPreviewMarkup(
      std::string_view source, const TextPresentation& presentation, std::span<const unsigned> styles,
      std::size_t begin, std::size_t end
  );
  std::string composerPreviewMarkup(std::string_view source, const TextPresentation& presentation);

  class ChatInput : public Input {
  public:
    ChatInput();
    void setSpelling(
        std::shared_ptr<const SpellingResult> spelling, std::optional<SpellingResult::Range> activeWord = std::nullopt
    );
    std::optional<SpellingResult::Range> misspellingAt(std::size_t offset) const;
    using EmojiResolver = std::function<std::string(std::string_view)>;
    void setEmojiResolver(EmojiResolver resolver) { m_emojiResolver = std::move(resolver); }
    bool completeEmojiShortcodes(std::string_view inserted = ":");
    void textInputApplyEdit(const TextInputEdit& edit) override;

  private:
    EmojiResolver m_emojiResolver;
    std::shared_ptr<const SpellingResult> m_spelling;
    std::optional<SpellingResult::Range> m_activeWord;
    std::vector<SpellingResult::Range> m_misspellings;
    std::string m_styledSource;
    std::vector<unsigned> m_styles;
    bool m_styledPreedit = false;
  };
} // namespace app
