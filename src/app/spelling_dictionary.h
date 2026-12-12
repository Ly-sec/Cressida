#pragma once

#include <filesystem>
#include <span>
#include <stop_token>
#include <string_view>

namespace app::spelling {
  struct Dictionary {
    std::string_view language, name, directory, digest;
  };
  std::span<const Dictionary> catalogue();
  std::filesystem::path dictionaryRoot();
  bool downloadDictionary(std::string_view language, std::stop_token stop);
} // namespace app::spelling
