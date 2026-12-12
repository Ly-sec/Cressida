#include "app/spelling_dictionary.h"

#include <algorithm>
#include <array>
#include <curl/curl.h>
#include <glib.h>
#include <memory>
#include <string>

namespace app::spelling {
  namespace fs = std::filesystem;
  namespace {
    constexpr std::string_view source =
        "https://raw.githubusercontent.com/wooorm/dictionaries/8cfea406b505e4d7df52d5a19bce525df98c54ab/dictionaries/";
    constexpr std::size_t maximumBytes = 12 * 1024 * 1024;
    constexpr long connectSeconds = 5, transferSeconds = 30;
    // SHA-256 over index.aff, index.dic and license in order, each followed by a zero byte.
    constexpr Dictionary dictionaries[] = {
        {"cs_CZ", "Czech", "cs", "eccb2b7849f57a666de36e2b39ca76f7f43cb9dea71a417237f8883cc9356de2"},
        {"da_DK", "Danish", "da", "fc74a1e8275c274770c71c93701dec399c44dfb2f866806b55c227fe18a2aa54"},
        {"de_AT", "German (Austria)", "de-AT", "462649c76781ff911cc17903584265e125b8780d820cd5c355d1b601ae6e994f"},
        {"de_CH", "German (Switzerland)", "de-CH", "ce7736a8cbf7df9fd294ac83440eef53a104bdfa4c6ec54f30838a54d1ec3058"},
        {"de_DE", "German (Germany)", "de", "7a2971605f0e14b7717c4a472b32e5e6bfe722723fc175fb1548b8f613c5a5ed"},
        {"en_AU", "English (Australia)", "en-AU", "051aa6768c3e41183b835d5866dfa344435836558232ced5600c5571bbedb9d4"},
        {"en_CA", "English (Canada)", "en-CA", "8c2bc97806b7c5d8b847b33b2ab63e10d220edb03ffb3e83698521a324fb1047"},
        {"en_GB", "English (UK)", "en-GB", "f12b6041fc723cca02f9c1b79402ecf65e02fc8b17fb560775d23b4917f5054d"},
        {"en_US", "English (US)", "en", "6ea1631f88eaeb56045fd6866a6dc26ec6b269aac074d391ba6c7c8b18c608d7"},
        {"es_ES", "Spanish (Spain)", "es", "c8e0a6ed109a5c0af8cd2ad6c0d8b5f911ab13ef5c71f0f497cfcdc3fe9e8a62"},
        {"es_MX", "Spanish (Mexico)", "es-MX", "3dcb406475f06ce0c27ccd3bebad4db9ef1ca6b3e8fc5b2b36739759a3c3e961"},
        {"fr_FR", "French", "fr", "f68a347ef781b0ce9a202a41644aa9513e8e768c159feb7b53a1bc1aceb3e996"},
        {"it_IT", "Italian", "it", "ced6ee435a60f7dd524a3a897b17b273f53e65b7797cbba50a45459a576603d7"},
        {"nb_NO", "Norwegian Bokmål", "nb", "e4f2d0c81ab5d44d70c2c77980cb46f37f3d206c60838cc61f0cc8cfa77f077f"},
        {"nl_NL", "Dutch", "nl", "28558e0e84d2d6c4111cafe85028c9793c4a70f877b6f5b6ed07cccdd0784f11"},
        {"pl_PL", "Polish", "pl", "c6370e7671264f9ba612cd2a5b51078eecf3fa31464b4f9d23c0648f3a3b16c3"},
        {"pt_BR", "Portuguese (Brazil)", "pt", "22b8d082b9e603ed30a2d90b1f0f3991a052b448ca5cc11e23323c0a1aaa72c1"},
        {"pt_PT", "Portuguese (Portugal)", "pt-PT", "d8688aafb8babf8c773fd90293e590311a8482cfa0cc66778119b0aab20166cd"},
        {"ro_RO", "Romanian", "ro", "a1ea82557939964588ca95f21683f71ccfaf330c02f1b885d6a6efa6e00c888d"},
        {"ru_RU", "Russian", "ru", "6b4e48355a8592603d119a1c8984591c66c1b7fb3a98e64f4536c22ba4bf9a78"},
        {"sv_SE", "Swedish", "sv", "32686651792f9ba6f6f2190bfac9a3b632e28328c2a50bb79860e815c8109c42"},
        {"tr_TR", "Turkish", "tr", "3da55dea8a83c508c6a5be07d395bcc0999d36b339d4a6a20d71dec8a0499371"},
        {"uk_UA", "Ukrainian", "uk", "7e1beaa927cc3e8d4da9858b335674e6496e99d5d57999b67abf127ff79b691b"},
    };

    bool fetch(const std::string& url, std::string& data, std::stop_token stop) {
      std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
      if (!curl || stop.stop_requested())
        return false;
      curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
      curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
      curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, connectSeconds);
      curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, transferSeconds);
      curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
      curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(curl.get(), CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(maximumBytes));
      curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
      curl_easy_setopt(
          curl.get(), CURLOPT_XFERINFOFUNCTION,
          +[](void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int {
            return static_cast<std::stop_token*>(context)->stop_requested();
          }
      );
      curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &stop);
      curl_easy_setopt(
          curl.get(), CURLOPT_WRITEFUNCTION,
          +[](char* bytes, std::size_t size, std::size_t count, void* context) -> std::size_t {
            auto& body = *static_cast<std::string*>(context);
            const auto length = size * count;
            if (length > maximumBytes - body.size())
              return 0;
            body.append(bytes, length);
            return length;
          }
      );
      curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &data);
      return curl_easy_perform(curl.get()) == CURLE_OK && !data.empty();
    }
  } // namespace

  std::span<const Dictionary> catalogue() { return dictionaries; }

  fs::path dictionaryRoot() { return fs::path(g_get_user_data_dir()) / "cressida" / "dictionaries"; }

  bool downloadDictionary(std::string_view language, std::stop_token stop) {
    const auto entry = std::ranges::find(dictionaries, language, &Dictionary::language);
    if (entry == std::end(dictionaries))
      return false;
    const auto base = std::string(source) + std::string(entry->directory) + "/";
    constexpr std::array filenames{"index.aff", "index.dic", "license"};
    std::array<std::string, filenames.size()> files;
    std::unique_ptr<GChecksum, decltype(&g_checksum_free)> sum(g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
    for (std::size_t i = 0; i < files.size(); ++i) {
      if (!fetch(base + filenames[i], files[i], stop))
        return false;
      g_checksum_update(sum.get(), reinterpret_cast<const guchar*>(files[i].c_str()), files[i].size() + 1);
    }
    if (entry->digest != g_checksum_get_string(sum.get()) || stop.stop_requested())
      return false;

    const auto root = dictionaryRoot();
    const auto target = root / language;
    auto temporary = (root / ".download-XXXXXX").string();
    if (g_mkdir_with_parents(root.c_str(), 0700) || !g_mkdtemp(temporary.data()))
      return false;
    const fs::path staging(temporary);
    const auto name = std::string(language);
    const std::array local{name + ".aff", name + ".dic", std::string("license")};
    bool complete = true;
    for (std::size_t i = 0; i < files.size() && complete; ++i)
      complete = g_file_set_contents((staging / local[i]).c_str(), files[i].data(), files[i].size(), nullptr);
    std::error_code error;
    if (complete && !stop.stop_requested()) {
      fs::rename(staging, target, error);
      if (!error)
        return true;
    }
    fs::remove_all(staging, error);
    return false;
  }
} // namespace app::spelling
