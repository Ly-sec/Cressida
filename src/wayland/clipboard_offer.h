#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace wayland {
  struct ClipboardOffer {
    static constexpr std::string_view uriList = "text/uri-list";
    static constexpr std::string_view copiedFiles = "x-special/gnome-copied-files";
    static constexpr std::size_t maximumFileListBytes = 256 * 1024;
    std::string text, image, files;

    static bool isFileList(std::string_view mime) { return mime == uriList || mime == copiedFiles; }
    static std::optional<std::string_view> fileList(std::string_view bytes, std::string_view mime) {
      if (bytes.size() > maximumFileListBytes || !isFileList(mime))
        return {};
      if (mime == copiedFiles) {
        const auto newline = bytes.find('\n');
        auto operation = bytes.substr(0, newline);
        if (operation.ends_with('\r'))
          operation.remove_suffix(1);
        if (newline == std::string_view::npos || (operation != "copy" && operation != "cut"))
          return {};
        bytes.remove_prefix(newline + 1);
      }
      return bytes;
    }
    void add(std::string_view mime) {
      if (mime == "text/plain;charset=utf-8" || (text.empty() && mime == "text/plain"))
        text = mime;
      if (mime == "image/png" || (image.empty() && (mime == "image/jpeg" || mime == "image/webp")))
        image = mime;
      if (mime == uriList || (files.empty() && mime == copiedFiles))
        files = mime;
    }
    std::string preferred(bool attachments) const {
      if (attachments && !files.empty())
        return files;
      return attachments && !image.empty() ? image : text;
    }
  };
} // namespace wayland
