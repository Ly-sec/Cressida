#include "app/spell_checker.h"

#include "app/composer_format.h"
#include "app/controls/chat_input.h"
#include "app/spelling_dictionary.h"
#include "core/process/wake_event.h"

#include <condition_variable>
#include <filesystem>
#include <glib.h>
#include <hunspell.hxx>
#include <map>
#include <mutex>
#include <thread>

namespace app {
  namespace {
    namespace fs = std::filesystem;
    using Dictionaries = std::map<std::string, fs::path>;
    using Engines = std::vector<std::unique_ptr<Hunspell>>;

    Dictionaries discover() {
      Dictionaries found;
      const auto scan = [&](const fs::path& directory) {
        std::error_code error;
        for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
          auto path = it->path();
          if (path.extension() != ".dic" || !it->is_regular_file(error))
            continue;
          const auto name = path.stem().string();
          if (name.empty()
              || name.size() > SpellingPreferences::maxWordBytes
              || !std::ranges::all_of(name, [](unsigned char ch) {
                   return g_ascii_isalnum(ch) || ch == '_' || ch == '-';
                 }))
            continue;
          if (fs::is_regular_file(path.replace_extension(".aff"), error))
            found.try_emplace(name, path);
        }
      };
      if (const char* paths = g_getenv("DICPATH")) {
        auto dirs = g_strsplit(paths, G_SEARCHPATH_SEPARATOR_S, -1);
        for (auto dir = dirs; *dir; ++dir)
          if (**dir)
            scan(*dir);
        g_strfreev(dirs);
      }
      scan(fs::path(g_get_user_data_dir()) / "hunspell");
      for (auto dir = g_get_system_data_dirs(); *dir; ++dir)
        scan(fs::path(*dir) / "hunspell");
      scan("/usr/share/hunspell");
      scan("/run/current-system/sw/share/hunspell");
      for (const auto& pack : spelling::catalogue())
        scan(spelling::dictionaryRoot() / pack.language);
      return found;
    }

    std::set<std::string> automaticLanguage(const Dictionaries& found) {
      std::vector<std::string> locales;
      for (auto locale = g_get_language_names(); *locale; ++locale)
        locales.emplace_back(*locale);
      // Some launchers force a neutral LC_ALL while retaining the user's LANG.
      if (const auto* lang = g_getenv("LANG"))
        locales.emplace_back(lang);
      for (auto name : locales) {
        if (const auto suffix = name.find_first_of(".@"); suffix != std::string::npos)
          name.resize(suffix);
        std::ranges::replace(name, '-', '_');
        if (found.contains(name))
          return {name};
        auto hyphenated = name;
        std::ranges::replace(hyphenated, '_', '-');
        if (found.contains(hyphenated))
          return {hyphenated};
        const auto base = name.substr(0, name.find('_'));
        if (found.contains(base))
          return {base};
        // Prefer the general regional variant over an alphabetic match for bare language codes.
        for (const auto* common : {"en_US", "de_DE", "es_ES", "pt_BR"}) {
          if (std::string_view(common).starts_with(base + "_") && found.contains(common))
            return {common};
        }
        const auto prefix = base + "_";
        const auto match = found.lower_bound(prefix);
        if (match != found.end() && match->first.starts_with(prefix))
          return {match->first};
      }
      return {};
    }

    std::string convert(const std::string& text, const char* to, const char* from) {
      if (!g_ascii_strcasecmp(to, from))
        return text;
      auto* converted = g_convert(text.data(), text.size(), to, from, nullptr, nullptr, nullptr);
      std::string result = converted ? converted : "";
      g_free(converted);
      return result;
    }

    std::vector<std::string> suggest(const Engines& engines, const std::string& word) {
      std::vector<std::string> result;
      for (const auto& engine : engines) {
        const auto encoding = engine->get_dic_encoding();
        auto encoded = convert(word, encoding, "UTF-8");
        if (encoded.empty())
          continue;
        for (const auto& candidate : engine->suggest(encoded)) {
          auto value = convert(candidate, "UTF-8", encoding);
          if (!value.empty()
              && value.size() <= SpellingPreferences::maxWordBytes
              && g_utf8_validate(value.data(), value.size(), nullptr)
              && !value.contains('\n')
              && value != word
              && !std::ranges::contains(result, value))
            result.push_back(std::move(value));
          if (result.size() == SpellChecker::maxSuggestions)
            return result;
        }
      }
      return result;
    }

    std::pair<const char*, bool> spellingWordEnd(const char* begin, const char* limit) {
      bool numeric = false;
      const char* at = begin;
      while (at < limit) {
        const auto ch = g_utf8_get_char(at);
        const char* next = g_utf8_next_char(at);
        if (!g_unichar_isalnum(ch)
            && !g_unichar_ismark(ch)
            && !((ch == '\'' || ch == U'’') && next < limit && g_unichar_isalpha(g_utf8_get_char(next))))
          break;
        numeric |= g_unichar_isdigit(ch);
        at = next;
      }
      return {at, numeric};
    }

    void inspect(
        SpellingResult& result, const Engines& engines, const std::set<std::string>& words,
        std::optional<SpellingResult::Range> activeWord
    ) {
      const auto& text = result.source;
      if (engines.empty() || !g_utf8_validate(text.data(), text.size(), nullptr))
        return;
      auto styles = composerPreviewStyles(text);
      const auto skip = [&](std::size_t begin, std::size_t end) {
        std::fill(styles.begin() + begin, styles.begin() + end, ComposerMarker);
      };
      for (const auto& token : composerTokens(text))
        skip(token.begin, token.end);
      // The preview parser leaves bare addresses and unexpanded shortcodes literal.
      for (std::size_t at = 0; at < text.size();) {
        auto end = text.find_first_of(" \n\t\r<>", at);
        if (end == std::string::npos)
          end = text.size();
        const auto part = std::string_view(text).substr(at, end - at);
        if (part.contains("://") || part.starts_with("www.") || part.contains('@'))
          skip(at, end);
        at = end + 1;
      }
      for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] != ':')
          continue;
        auto end = at + 1;
        while (end < text.size() && (g_ascii_isalnum(text[end]) || text[end] == '_' || text[end] == '-'))
          ++end;
        if (end > at + 1 && end < text.size() && text[end] == ':') {
          skip(at, end + 1);
          at = end;
        }
      }
      const char* data = text.c_str();
      for (std::size_t at = 0; at < text.size();) {
        const auto begin = at;
        const auto ch = g_utf8_get_char(data + at);
        at = g_utf8_next_char(data + at) - data;
        if (!g_unichar_isalnum(ch))
          continue;
        const auto [end, numeric] = spellingWordEnd(data + begin, data + text.size());
        at = end - data;
        if (numeric
            || (activeWord && activeWord->begin < at && begin < activeWord->end)
            || at - begin > SpellingPreferences::maxWordBytes
            || (styles[begin] & (ComposerMarker | ComposerLink | ComposerCode)))
          continue;
        auto word = text.substr(begin, at - begin);
        if (!words.contains(word) && !std::ranges::any_of(engines, [&](const auto& engine) {
              const auto encoded = convert(word, engine->get_dic_encoding(), "UTF-8");
              return !encoded.empty() && engine->spell(encoded);
            }))
          result.mistakes.push_back({begin, at});
      }
    }
  } // namespace

  std::optional<SpellingResult::Range> spellingWordAtCaret(const std::string& text, std::size_t caret) {
    const char* data = text.c_str();
    for (const char* at = data; at < data + std::min(caret, text.size());) {
      const char* begin = at;
      if (!g_unichar_isalnum(g_utf8_get_char(at))) {
        at = g_utf8_next_char(at);
        continue;
      }
      at = spellingWordEnd(at, data + text.size()).first;
      // A trailing apostrophe can become part of a contraction on the next keystroke.
      if (const auto ch = g_utf8_get_char(at); ch == '\'' || ch == U'’') {
        const char* next = g_utf8_next_char(at);
        if (next == data + caret)
          at = next;
      }
      if (caret <= static_cast<std::size_t>(at - data))
        return SpellingResult::Range{static_cast<std::size_t>(begin - data), static_cast<std::size_t>(at - data)};
    }
    return std::nullopt;
  }

  struct SpellChecker::Worker {
    struct Field {
      std::string source, completedText;
      std::optional<SpellingResult::Range> activeWord;
      bool pending = false;
      std::shared_ptr<const SpellingResult> result;
    };
    process::WakeEvent wake;
    std::mutex mutex;
    std::condition_variable_any ready;
    std::optional<SpellingPreferences> settings;
    Languages languages;
    std::set<std::string> ignored;
    std::map<std::string, Field> fields;
    std::string word;
    std::optional<std::vector<std::string>> candidates;
    std::size_t generation = 0;
    bool reload = false, changed = false;
    Download transfer;
    std::set<std::string> missing, attempted;
    bool downloading = false;
    std::jthread downloader;
    std::jthread thread{[this](std::stop_token stop) { run(stop); }};

    void invalidate(bool load) {
      ++generation;
      fields.clear();
      word.clear();
      candidates.reset();
      if (load) {
        reload = true;
        languages = {};
        missing.clear();
      }
      ready.notify_one();
    }

    void startDownload() {
      if (!settings || !settings->enabled || downloading)
        return;
      const auto next = std::ranges::find_if(missing, [&](const auto& code) { return !attempted.contains(code); });
      if (next == missing.end())
        return;
      const auto language = *next;
      downloading = true;
      attempted.insert(language);
      transfer = {language, true};
      downloader = std::jthread([worker = this, language](std::stop_token stop) {
        const bool success = spelling::downloadDictionary(language, stop);
        std::lock_guard guard(worker->mutex);
        worker->downloading = false;
        if (!stop.stop_requested()) {
          worker->transfer = {};
          if (success)
            worker->invalidate(true);
        }
        worker->changed = true;
        (void)worker->wake.signal();
      });
    }

    void run(std::stop_token stop) {
      Engines engines;
      std::unique_lock lock(mutex);
      const auto pending = [&] {
        return std::ranges::find_if(fields, [](const auto& item) {
          const auto& request = item.second;
          return request.pending;
        });
      };
      while (ready.wait(lock, stop, [&] {
        return reload || (!word.empty() && !candidates) || pending() != fields.end();
      })) {
        if (stop.stop_requested())
          break;
        const auto revision = generation;
        if (reload) {
          reload = false;
          const auto preferences = settings;
          lock.unlock();
          engines.clear();
          Languages next;
          std::set<std::string> needed;
          if (preferences) {
            const auto paths = discover();
            const auto selected = preferences->languages.empty() ? automaticLanguage(paths) : preferences->languages;
            if (preferences->enabled) {
              Dictionaries choices;
              for (const auto& pack : spelling::catalogue())
                choices.emplace(pack.language, fs::path{});
              if (selected.empty())
                needed = automaticLanguage(choices);
              else
                for (const auto& code : selected)
                  if (!paths.contains(code) && choices.contains(code))
                    needed.insert(code);
            }
            for (const auto& [name, aff] : paths) {
              next.available.push_back(name);
              if (!preferences->enabled
                  || !selected.contains(name)
                  || engines.size() >= SpellingPreferences::maxLanguages)
                continue;
              auto dic = aff;
              dic.replace_extension(".dic");
              engines.push_back(std::make_unique<Hunspell>(aff.c_str(), dic.c_str()));
              next.active.push_back(name);
            }
          }
          lock.lock();
          if (reload)
            continue;
          missing = std::move(needed);
          languages = std::move(next);
        } else if (!word.empty() && !candidates) {
          const auto requested = word;
          lock.unlock();
          auto suggestions = suggest(engines, requested);
          lock.lock();
          if (generation != revision || word != requested)
            continue;
          candidates = std::move(suggestions);
        } else {
          const auto it = pending();
          const auto id = it->first;
          auto result = std::make_shared<SpellingResult>();
          result->source = it->second.source;
          const auto activeWord = it->second.activeWord;
          auto words = settings->words;
          words.insert(ignored.begin(), ignored.end());
          lock.unlock();
          inspect(*result, engines, words, activeWord);
          lock.lock();
          const auto current = fields.find(id);
          if (generation != revision
              || current == fields.end()
              || current->second.source != result->source
              || current->second.activeWord != activeWord)
            continue;
          current->second.pending = false;
          current->second.result = std::move(result);
        }
        changed = true;
        (void)wake.signal();
      }
    }
  };

  SpellChecker::SpellChecker() : m_worker(std::make_unique<Worker>()) {}
  SpellChecker::~SpellChecker() = default;
  int SpellChecker::eventFd() const { return m_worker->wake.fd(); }

  bool SpellChecker::poll() {
    std::lock_guard lock(m_worker->mutex);
    if (!m_worker->changed)
      return false;
    m_worker->wake.drain();
    m_worker->changed = false;
    return true;
  }

  void SpellChecker::reset() {
    std::lock_guard lock(m_worker->mutex);
    m_worker->downloader.request_stop();
    m_worker->attempted.clear();
    m_worker->transfer = {};
    m_worker->settings.reset();
    m_worker->ignored.clear();
    m_worker->invalidate(true);
  }

  void SpellChecker::configure(const SpellingPreferences& preferences) {
    std::lock_guard lock(m_worker->mutex);
    const auto& previous = m_worker->settings;
    const bool load =
        !previous || previous->enabled != preferences.enabled || previous->languages != preferences.languages;
    if (load) {
      m_worker->downloader.request_stop();
      m_worker->attempted.clear();
      m_worker->transfer = {};
    }
    m_worker->settings = preferences;
    m_worker->invalidate(load);
  }

  SpellChecker::Languages SpellChecker::languages() const {
    std::lock_guard lock(m_worker->mutex);
    return m_worker->languages;
  }

  void SpellChecker::fetchMissing() {
    std::lock_guard lock(m_worker->mutex);
    m_worker->startDownload();
  }

  void SpellChecker::retryMissing() {
    std::lock_guard lock(m_worker->mutex);
    if (!m_worker->downloading) {
      m_worker->attempted.clear();
      m_worker->startDownload();
    }
  }

  SpellChecker::Download SpellChecker::downloadStatus() const {
    std::lock_guard lock(m_worker->mutex);
    if (m_worker->transfer.pending)
      return m_worker->transfer;
    for (const auto& language : m_worker->missing)
      if (m_worker->attempted.contains(language))
        return {language, false};
    return {};
  }

  void SpellChecker::ignore(const std::string& word) {
    std::lock_guard lock(m_worker->mutex);
    if (m_worker->ignored.size() >= SpellingPreferences::maxWords)
      m_worker->ignored.erase(m_worker->ignored.begin());
    m_worker->ignored.insert(word);
    m_worker->invalidate(false);
  }

  std::shared_ptr<const SpellingResult> SpellChecker::check(
      const std::string& field, const std::string& source, bool keepPrevious,
      std::optional<SpellingResult::Range> activeWord
  ) {
    std::lock_guard lock(m_worker->mutex);
    if (source.empty() || source.size() > maximumComposerBytes || m_worker->languages.active.empty()) {
      m_worker->fields.erase(field);
      return {};
    }
    auto& request = m_worker->fields[field];
    auto completedText = source;
    if (activeWord)
      completedText.erase(activeWord->begin, activeWord->end - activeWord->begin);
    if (request.completedText != completedText) {
      request.source = source;
      request.completedText = std::move(completedText);
      request.activeWord = activeWord;
      request.pending = !request.completedText.empty();
      if (request.pending)
        m_worker->ready.notify_one();
      else
        request.result.reset();
    }
    return keepPrevious || (request.result && request.result->source == source && !request.pending) ? request.result
                                                                                                    : nullptr;
  }

  std::optional<std::vector<std::string>> SpellChecker::suggestions(const std::string& word) {
    std::lock_guard lock(m_worker->mutex);
    if (m_worker->word != word) {
      m_worker->word = word;
      m_worker->candidates.reset();
      m_worker->ready.notify_one();
    }
    return m_worker->candidates;
  }
} // namespace app
