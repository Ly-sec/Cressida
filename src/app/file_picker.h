#pragma once

#include "core/process/wake_event.h"
#include "render/core/image_decoder.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

typedef struct _GCancellable GCancellable;

namespace app {
  struct PickedFile {
    std::uint64_t request = 0;
    std::string mime, name, error;
    std::vector<std::uint8_t> bytes;
    std::optional<DecodedRasterImage> raster;
    std::vector<PickedFile> files;
    bool cancelled = false;
    bool saving = false;
  };
  // Portal and bounded file reads run on a private worker, never in the UI loop.
  class FilePicker {
  public:
    FilePicker();
    ~FilePicker();
    FilePicker(const FilePicker&) = delete;
    FilePicker& operator=(const FilePicker&) = delete;
    int eventFd() const { return m_wake.fd(); }
    // `parentWindow` is the owning window's "wayland:" portal handle, empty for an unparented chooser.
    void open(
        std::uint64_t request, std::string title, std::vector<std::string> types, std::size_t maximum,
        bool multiple = false, std::size_t maximumFiles = maximumSelectedFiles,
        std::size_t maximumTotal = maximumSelectionBytes, std::string parentWindow = {}
    );
    void cancel();
    // Also advances whenever a new request starts.
    [[nodiscard]] std::uint64_t cancelGeneration();
    void receiveFiles(
        std::uint64_t request, std::string uriList, std::size_t maximumFiles, std::size_t maximumTotal,
        std::string mime = "text/uri-list"
    );
    static std::vector<std::string> parseUriList(std::string_view text, std::size_t maximumFiles);
    static PickedFile readFiles(
        const std::vector<std::string>& uris, std::span<const std::string> types, std::size_t maximum,
        std::size_t maximumTotal, GCancellable* cancellation = nullptr
    );
    using Writer = std::function<bool(int, GCancellable*)>;
    void save(
        std::uint64_t request, std::string name, std::string mime, std::vector<std::uint8_t> bytes,
        std::string parentWindow = {}, Writer writer = {}
    );
    std::optional<PickedFile> poll();
    static PickedFile readSelection(
        const std::string& uri, std::span<const std::string> types, std::size_t maximum,
        GCancellable* cancellation = nullptr
    );
    static constexpr std::size_t maximumSelectedFiles = 50;
    static constexpr std::size_t maximumSelectionBytes = maximumSelectedFiles * 256 * 1024;
    static constexpr std::size_t maximumFileBytes = 20 * 1024 * 1024;
    static PickedFile writeSelection(
        const std::string& uri, std::span<const std::uint8_t> bytes, GCancellable* cancellation = nullptr,
        const Writer& writer = {}
    );
    static constexpr std::size_t maximumSavedBytes = 20 * 1024 * 1024;

  private:
    struct Request {
      std::uint64_t id;
      std::string title, parentWindow;
      std::vector<std::string> types;
      std::size_t maximum;
      bool multiple = false;
      std::size_t maximumFiles = maximumSelectedFiles, maximumTotal = maximumSelectionBytes;
      bool saving = false;
      std::string name;
      std::vector<std::uint8_t> bytes;
      Writer writer;
      std::optional<std::string> uriList;
      std::string fileListMime;
    };
    void run(std::stop_token stop);
    process::WakeEvent m_wake;
    std::mutex m_mutex;
    std::condition_variable_any m_condition;
    std::optional<Request> m_pending;
    std::uint64_t m_cancelGeneration = 0;
    std::deque<PickedFile> m_results;
    GCancellable* m_active = nullptr;
    std::jthread m_worker;
  };
} // namespace app
