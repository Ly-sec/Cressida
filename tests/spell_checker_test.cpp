#include "app/composer_format.h"
#include "app/spell_checker.h"
#include "app/spelling_dictionary.h"

#include <filesystem>
#include <fstream>
#include <glib.h>
#include <iostream>
#include <poll.h>
#include <stdexcept>

namespace {
  void require(bool value, const char* message) {
    if (!value)
      throw std::runtime_error(message);
  }

  template <typename Predicate> void waitFor(app::SpellChecker& checker, Predicate ready) {
    constexpr int timeoutMs = 5000;
    while (!ready()) {
      pollfd fd{checker.eventFd(), POLLIN, 0};
      require(poll(&fd, 1, timeoutMs) == 1 && checker.poll(), "Timed out waiting for spelling worker");
    }
  }

  auto check(app::SpellChecker& checker, const std::string& text) {
    std::shared_ptr<const app::SpellingResult> result;
    waitFor(checker, [&] {
      result = checker.check("composer", text);
      return result != nullptr;
    });
    require(result->source == text, "Only the latest draft is returned");
    std::vector<std::string> words;
    for (const auto& range : result->mistakes)
      words.push_back(text.substr(range.begin, range.end - range.begin));
    return words;
  }
} // namespace

int main() {
  using namespace app;
  namespace fs = std::filesystem;
  char directory[] = "/tmp/cressida-spelling-XXXXXX";
  if (!mkdtemp(directory))
    return 1;
  const fs::path root(directory);
  int status = 0;
  try {
    std::ofstream(root / "zz_ZZ.aff") << "SET UTF-8\nTRY abcdefghijklmnopqrstuvwxyz\n";
    std::ofstream(root / "zz_ZZ.dic") << "3\nhello\nworld\ncan't\n";
    std::ofstream(root / "xx_XX.aff") << "SET ISO8859-1\n";
    std::ofstream(root / "xx_XX.dic") << "1\nGr\xfc\xdf"
                                         "e\n";
    std::ofstream(root / "orphan.dic") << "1\nmissing\n";
    g_setenv("XDG_DATA_HOME", directory, true);
    g_setenv("DICPATH", directory, true);
    g_setenv("LANGUAGE", "zz_ZZ.UTF-8", true);
    std::stop_source cancelled;
    cancelled.request_stop();
    require(
        !spelling::downloadDictionary("en_GB", cancelled.get_token())
            && !spelling::downloadDictionary("../unlisted", {})
            && !fs::exists(spelling::dictionaryRoot()),
        "Unknown or cancelled downloads create no files"
    );
    const auto managed = spelling::dictionaryRoot() / "fr_FR";
    fs::create_directories(managed);
    fs::copy_file(root / "zz_ZZ.aff", managed / "fr_FR.aff");
    fs::copy_file(root / "zz_ZZ.dic", managed / "fr_FR.dic");
    SpellChecker checker;
    SpellingPreferences preferences;
    checker.configure(preferences);
    waitFor(checker, [&] { return !checker.languages().available.empty(); });
    checker.fetchMissing();
    require(
        checker.languages().active.empty()
            && checker.downloadStatus().language.empty()
            && !checker.check("composer", "wrold Hello"),
        "A new account neither checks drafts nor requests dictionaries"
    );
    preferences.enabled = true;
    checker.configure(preferences);
    waitFor(checker, [&] { return !checker.languages().active.empty(); });
    checker.fetchMissing();
    require(checker.downloadStatus().language.empty(), "A local match never triggers a download");
    require(checker.languages().active == std::vector<std::string>{"zz_ZZ"}, "Automatic mode loads only the locale");
    require(
        std::ranges::contains(checker.languages().available, "fr_FR"), "A previously installed dictionary works offline"
    );
    require(!std::ranges::contains(checker.languages().available, "orphan"), "A dictionary requires an affix file");
    require(check(checker, "hello **wrold** can't").size() == 1, "Formatted text and contractions");
    std::optional<std::vector<std::string>> suggestions;
    waitFor(checker, [&] {
      suggestions = checker.suggestions("wrold");
      return suggestions.has_value();
    });
    require(std::ranges::contains(*suggestions, "world"), "Hunspell suggests the transposed word");

    preferences.languages = {"xx_XX"};
    checker.configure(preferences);
    require(
        check(checker, "Grüße hello") == std::vector<std::string>{"hello"},
        "An explicit language replaces the automatic dictionary"
    );
    preferences.languages.clear();
    checker.configure(preferences);
    require(
        check(checker, "Grüße hello") == std::vector<std::string>{"Grüße"},
        "Returning to the system language restores the matching dictionary"
    );
    preferences.languages = {"zz_ZZ", "xx_XX"};
    checker.configure(preferences);
    waitFor(checker, [&] { return checker.languages().active.size() == preferences.languages.size(); });
    const std::string draft =
        "Grüße 👋 hello __wrold__ <:emote:123> <a:other:234> <@123> <#345> :shortcode: @someone "
        "https://example.test/typo www.example.test test@example.test [caption](https://example.test) "
        "\n> hello `typo`\n```\nnonsense\n```\n";
    require(check(checker, draft) == std::vector<std::string>{"wrold"}, "Unicode offsets, dictionaries and exclusions");
    checker.ignore("wrold");
    require(check(checker, draft).empty(), "Ignore applies to all occurrences for this session");
    preferences.words.insert("Cressida");
    checker.configure(preferences);
    require(check(checker, "Cressida wrold").empty(), "Adding a personal word preserves the ignore list");
    for (int i = 0; i < 100; ++i)
      checker.check("composer", "stale " + std::to_string(i));
    require(check(checker, "world").empty(), "Rapid edits discard stale results");
    require(!checker.check("composer", std::string(maximumComposerBytes + 1, 'a')), "Oversized drafts stay plain");
    checker.reset();
    checker.configure({.enabled = true});
    require(check(checker, "Cressida wrold").size() == 2, "Account reset clears private words");
    preferences.enabled = false;
    checker.configure(preferences);
    waitFor(checker, [&] { return !checker.languages().available.empty(); });
    checker.fetchMissing();
    require(checker.downloadStatus().language.empty(), "Disabled checking never starts a download");
    require(
        checker.languages().active.empty() && !checker.check("composer", draft), "Disabled checking releases engines"
    );
    preferences.enabled = true;
    preferences.languages = {"missing_test_dictionary"};
    checker.configure(preferences);
    waitFor(checker, [&] { return !checker.languages().available.empty(); });
    require(checker.languages().active.empty(), "Missing dictionary never falls back to an unrelated language");
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    status = 1;
  }
  fs::remove_all(root);
  return status;
}
