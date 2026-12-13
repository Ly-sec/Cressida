#pragma once

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace app {
  struct SpellingPreferences {
    static constexpr std::size_t maxLanguages = 5, maxWords = 128, maxWordBytes = 64;
    bool enabled = false;
    std::set<std::string> languages, words;
  };

  struct SpellingResult {
    struct Range {
      std::size_t begin, end;
      bool operator==(const Range&) const = default;
    };
    std::string source;
    std::vector<Range> mistakes;
  };

  std::optional<SpellingResult::Range> spellingWordAtCaret(const std::string& text, std::size_t caret);

  class SpellChecker {
  public:
    static constexpr int maxSuggestions = 5;
    struct Languages {
      std::vector<std::string> available, active;
    };
    SpellChecker();
    ~SpellChecker();
    int eventFd() const;
    bool poll();
    void reset();
    void configure(const SpellingPreferences& preferences);
    Languages languages() const;
    struct Download {
      std::string language;
      bool pending = false;
    };
    void fetchMissing();
    void retryMissing();
    Download downloadStatus() const;
    void ignore(const std::string& word);
    std::shared_ptr<const SpellingResult> check(
        const std::string& field, const std::string& source, bool keepPrevious = false,
        std::optional<SpellingResult::Range> activeWord = std::nullopt
    );
    std::optional<std::vector<std::string>> suggestions(const std::string& word);

  private:
    struct Worker;
    std::unique_ptr<Worker> m_worker;
  };
} // namespace app
