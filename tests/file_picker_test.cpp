#include "app/file_picker.h"
#include "wayland/clipboard_offer.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gio/gio.h>
#include <iostream>
#include <optional>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
  using namespace std::chrono_literals;
  void require(bool value, const char* description) {
    if (!value)
      throw std::runtime_error(description);
  }
  class TemporaryDirectory {
  public:
    TemporaryDirectory() {
      std::array<char, 64> pattern{};
      std::strcpy(pattern.data(), "/tmp/cressida-file-picker-test-XXXXXX");
      const auto* path = mkdtemp(pattern.data());
      if (!path)
        throw std::runtime_error("Could not create the file picker test directory");
      m_path = path;
    }
    ~TemporaryDirectory() {
      std::error_code ignored;
      std::filesystem::remove_all(m_path, ignored);
    }
    std::filesystem::path file(const std::string& name) const { return m_path / name; }

  private:
    std::filesystem::path m_path;
  };
  class PrivateBusAddress {
  public:
    explicit PrivateBusAddress(const std::filesystem::path& socket) {
      if (const auto* previous = std::getenv("DBUS_SESSION_BUS_ADDRESS"))
        m_previous = previous;
      const auto address = "unix:path=" + socket.string();
      require(setenv("DBUS_SESSION_BUS_ADDRESS", address.c_str(), 1) == 0, "Set an isolated file picker bus address");
    }
    ~PrivateBusAddress() {
      if (m_previous)
        (void)setenv("DBUS_SESSION_BUS_ADDRESS", m_previous->c_str(), 1);
      else
        (void)unsetenv("DBUS_SESSION_BUS_ADDRESS");
    }

  private:
    std::optional<std::string> m_previous;
  };
  // Accept a private Unix connection without speaking D-Bus. This holds the
  // worker in its cancellable connection operation and never opens a real chooser.
  class UnresponsiveBus {
  public:
    explicit UnresponsiveBus(const std::filesystem::path& path) {
      const auto name = path.string();
      sockaddr_un address{};
      address.sun_family = AF_UNIX;
      require(name.size() < sizeof(address.sun_path), "Private test bus path fits a Unix socket address");
      std::memcpy(address.sun_path, name.c_str(), name.size() + 1);
      m_socket = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
      require(m_socket >= 0, "Create an isolated fake bus socket");
      require(
          bind(m_socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0, "Bind the isolated fake bus"
      );
      require(listen(m_socket, 4) == 0, "Listen for the file picker worker");
    }
    ~UnresponsiveBus() {
      if (m_peer >= 0)
        close(m_peer);
      if (m_socket >= 0)
        close(m_socket);
    }
    void connected() {
      pollfd incoming{m_socket, POLLIN, 0};
      int status;
      do {
        status = ::poll(&incoming, 1, 5000);
      } while (status < 0 && errno == EINTR);
      require(status > 0 && (incoming.revents & POLLIN), "The picker worker reaches the isolated fake bus");
      if (m_peer >= 0)
        close(m_peer);
      m_peer = accept4(m_socket, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
      require(m_peer >= 0, "Accept the worker without contacting a desktop portal");
    }

  private:
    int m_socket = -1, m_peer = -1;
  };
  std::string uri(const std::filesystem::path& path) {
    auto* encoded = g_filename_to_uri(path.c_str(), nullptr, nullptr);
    require(encoded, "Encode a temporary local file URI");
    std::string result(encoded);
    g_free(encoded);
    return result;
  }
  void write(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(bool(file), "Write a temporary upload fixture");
  }
  app::PickedFile waitForResult(app::FilePicker& picker) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    do {
      while (g_main_context_iteration(nullptr, false)) {
      }
      if (auto result = picker.poll())
        return std::move(*result);
      const auto remaining =
          std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
      if (remaining <= 0ms)
        break;
      pollfd wake{picker.eventFd(), POLLIN, 0};
      const auto status = ::poll(&wake, 1, static_cast<int>(std::min(remaining, 10ms).count()));
      if (status < 0 && errno == EINTR)
        continue;
      require(status >= 0, "Wait for the file picker wake descriptor");
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("The file picker did not publish its result");
  }
  class SavePortal {
  public:
    GTestDBus* bus = g_test_dbus_new(G_TEST_DBUS_NONE);
    GDBusConnection* connection = nullptr;
    GDBusNodeInfo* info = nullptr;
    guint object = 0;
    guint response = 0;
    bool valid = false, opening = false;
    std::string destination, parentWindow;
    std::vector<std::string> destinations;
    SavePortal() {
      g_test_dbus_up(bus);
      connection = g_dbus_connection_new_for_address_sync(
          g_test_dbus_get_bus_address(bus),
          GDBusConnectionFlags(
              G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION
          ),
          nullptr, nullptr, nullptr
      );
      require(connection, "Connect the private save portal");
      info = g_dbus_node_info_new_for_xml(
          R"XML(<node><interface name="org.freedesktop.portal.FileChooser">
        <method name="SaveFile"><arg type="s" direction="in"/><arg type="s" direction="in"/>
          <arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method>
        <method name="OpenFile"><arg type="s" direction="in"/><arg type="s" direction="in"/>
          <arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method>
        </interface></node>)XML",
          nullptr
      );
      static const GDBusInterfaceVTable handlers{
          .method_call = [](GDBusConnection* connection, const gchar* sender, const gchar*, const gchar*,
                            const gchar* method, GVariant* parameters, GDBusMethodInvocation* invocation,
                            gpointer data) {
            auto& portal = *static_cast<SavePortal*>(data);
            const gchar *parent, *title, *token = nullptr, *name = nullptr, *accept = nullptr;
            gboolean modal = false, multiple = false;
            GVariant* options;
            g_variant_get(parameters, "(&s&s@a{sv})", &parent, &title, &options);
            g_variant_lookup(options, "handle_token", "&s", &token);
            g_variant_lookup(options, "current_name", "&s", &name);
            g_variant_lookup(options, "accept_label", "&s", &accept);
            g_variant_lookup(options, "modal", "b", &modal);
            g_variant_lookup(options, "multiple", "b", &multiple);
            auto* filters = g_variant_lookup_value(options, "filters", G_VARIANT_TYPE("a(sa(us))"));
            portal.valid = parent
                && std::string_view(parent) == portal.parentWindow
                && token
                && accept
                && modal
                && filters
                && g_variant_n_children(filters) == 1;
            if (portal.opening) {
              portal.valid = portal.valid
                  && std::string_view(method) == "OpenFile"
                  && std::string_view(title) == "Choose message attachments"
                  && !name
                  && multiple
                  && accept
                  && std::string_view(accept) == "Choose Files";
              if (filters && g_variant_n_children(filters) == 1) {
                GVariant* choices = nullptr;
                const gchar* label = nullptr;
                g_variant_get_child(filters, 0, "(&s@a(us))", &label, &choices);
                guint kind = 1;
                const gchar* pattern = nullptr;
                if (g_variant_n_children(choices) == 1)
                  g_variant_get_child(choices, 0, "(u&s)", &kind, &pattern);
                portal.valid = portal.valid && kind == 0 && pattern && std::string_view(pattern) == "*";
                g_variant_unref(choices);
              }
            } else
              portal.valid = portal.valid
                  && std::string_view(method) == "SaveFile"
                  && std::string_view(title) == "Save Image"
                  && name
                  && std::string_view(name) == "original.png"
                  && accept
                  && std::string_view(accept) == "Save Image";
            if (filters)
              g_variant_unref(filters);
            std::string owner(sender);
            if (owner.starts_with(':'))
              owner.erase(0, 1);
            std::ranges::replace(owner, '.', '_');
            const auto path = "/org/freedesktop/portal/desktop/request/" + owner + "/" + (token ? token : "invalid");
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", path.c_str()));
            GVariantBuilder results;
            g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
            std::vector<const gchar*> uris;
            for (const auto& uri : portal.destinations)
              uris.push_back(uri.c_str());
            if (uris.empty())
              uris.push_back(portal.destination.c_str());
            uris.push_back(nullptr);
            g_variant_builder_add(&results, "{sv}", "uris", g_variant_new_strv(uris.data(), -1));
            g_dbus_connection_emit_signal(
                connection, sender, path.c_str(), "org.freedesktop.portal.Request", "Response",
                g_variant_new("(u@a{sv})", portal.response, g_variant_builder_end(&results)), nullptr
            );
            g_variant_unref(options);
          }
      };
      object = g_dbus_connection_register_object(
          connection, "/org/freedesktop/portal/desktop", info->interfaces[0], &handlers, this, nullptr, nullptr
      );
      require(object != 0, "Register the private save chooser");
      auto* reply = g_dbus_connection_call_sync(
          connection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
          g_variant_new("(su)", "org.freedesktop.portal.Desktop", 0U), nullptr, G_DBUS_CALL_FLAGS_NONE, 1000, nullptr,
          nullptr
      );
      require(reply, "Own the private portal service");
      g_variant_unref(reply);
    }
    ~SavePortal() {
      g_dbus_connection_unregister_object(connection, object);
      g_dbus_node_info_unref(info);
      g_dbus_connection_close_sync(connection, nullptr, nullptr);
      g_object_unref(connection);
      g_test_dbus_down(bus);
      g_object_unref(bus);
    }
  };
} // namespace

int main() {
  try {
    {
      wayland::ClipboardOffer offer;
      for (const auto mime :
           {"text/plain", "image/jpeg", "x-special/gnome-copied-files", "image/png", "text/uri-list",
            "text/plain;charset=utf-8"})
        offer.add(mime);
      require(
          offer.preferred(true) == "text/uri-list" && offer.preferred(false) == "text/plain;charset=utf-8",
          "File pastes prefer original file lists over thumbnails while plain-text pastes stay text"
      );
      wayland::ClipboardOffer gnome;
      gnome.add("x-special/gnome-copied-files");
      require(
          gnome.preferred(true) == "x-special/gnome-copied-files" && gnome.preferred(false).empty(),
          "A file-only clipboard works without a text or image flavor"
      );
      wayland::ClipboardOffer image;
      image.add("image/webp");
      image.add("image/png");
      require(image.preferred(true) == "image/png", "Image-only clipboard pastes retain PNG preference");
      require(
          !wayland::ClipboardOffer::fileList("move\nfile:///tmp/file", "x-special/gnome-copied-files")
              && !wayland::ClipboardOffer::fileList("file:///tmp/file", "text/plain"),
          "Unknown operations and ordinary path text cannot become file reads"
      );
    }
    TemporaryDirectory directory;
    const std::vector<std::string> images{"image/png", "image/jpeg", "image/gif", "image/webp"};
    std::vector<std::uint8_t> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 0, 0, 0, 13, 'I',  'H',  'D',  'R', 0,
                                  0,    0,   1,   0,   0,    0,    1,    8,    6, 0, 0, 0,  0x1F, 0x15, 0xC4, 0x89};
    png.resize(128);
    const auto selected = directory.file("an image #1.txt");
    write(selected, png);
    auto result = app::FilePicker::readSelection(uri(selected), images, png.size());
    require(
        result.error.empty()
            && !result.cancelled
            && result.mime == "image/png"
            && result.bytes == png
            && result.name == selected.filename().string(),
        "Use sniffed bytes instead of the extension, preserving exact bounded bytes and a decoded local filename"
    );
    const auto localhostUri = "file://localhost" + uri(selected).substr(7);
    require(
        app::FilePicker::readSelection(localhostUri, images, png.size()).bytes == png,
        "Accept a local file URI with the explicit localhost authority"
    );
    result = app::FilePicker::readSelection(uri(selected), images, png.size() - 1);
    require(
        !result.error.empty() && result.bytes.empty(),
        "Reject one byte above the requested limit without retaining content"
    );
    result = app::FilePicker::readSelection(uri(selected), images, 0);
    require(!result.error.empty() && result.bytes.empty(), "A zero-byte upload allowance rejects nonempty files");
    result = app::FilePicker::readSelection(uri(selected), std::vector<std::string>{"image/jpeg"}, 512);
    require(
        !result.error.empty() && result.bytes.empty(), "Sniffed MIME must also belong to the requested upload types"
    );
    result = app::FilePicker::readSelection(uri(selected), {}, 512);
    require(
        !result.error.empty() && result.bytes.empty(), "An empty MIME allowlist never accepts arbitrary local bytes"
    );

    const auto mislabeled = directory.file("plain-text.png");
    const std::string text = "This is plain text rather than an uploaded image.\n";
    write(mislabeled, {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    result = app::FilePicker::readSelection(uri(mislabeled), images, 512);
    require(
        !result.error.empty() && result.bytes.empty(), "An image extension cannot turn text into an accepted image"
    );
    result = app::FilePicker::readSelection(uri(mislabeled), std::vector<std::string>{"*/*"}, 512);
    require(
        result.error.empty() && result.mime == "text/plain" && result.bytes.size() == text.size(),
        "Explicit command file selection accepts content-detected text without treating its image extension as type "
        "evidence"
    );
    {
      const auto list = "# dropped files\r\n" + uri(selected) + "\r\n" + uri(mislabeled) + "\r\n";
      const auto uris = app::FilePicker::parseUriList(list, 2);
      require(
          uris == std::vector<std::string>{uri(selected), uri(mislabeled)},
          "URI lists preserve escaped local filenames, CRLF boundaries and comments"
      );
      require(
          app::FilePicker::parseUriList(list, 1).empty()
              && app::FilePicker::parseUriList("https://example.test/file\r\n", 2).empty()
              && app::FilePicker::parseUriList(std::string("file:///tmp/a\0b", 15), 2).empty(),
          "Drop lists reject excess files, remote URLs and embedded NUL bytes"
      );
      const std::vector<std::string> allTypes{"*/*"};
      auto batch =
          app::FilePicker::readFiles(uris, allTypes, app::FilePicker::maximumFileBytes, png.size() + text.size() - 1);
      require(
          !batch.error.empty() && batch.files.empty(),
          "Aggregate drop limits reject a whole batch without partial staging"
      );
      app::FilePicker dropped;
      dropped.receiveFiles(17, list, 2, png.size() + text.size());
      auto received = waitForResult(dropped);
      require(
          received.request == 17
              && received.error.empty()
              && received.files.size() == 2
              && received.files[0].bytes == png
              && received.files[1].bytes == std::vector<std::uint8_t>(text.begin(), text.end()),
          "The real drop worker reads exact image and text bytes without opening a desktop portal"
      );
      for (const auto operation : {"copy\n", "cut\n"}) {
        dropped.receiveFiles(
            19, std::string(operation) + uri(selected) + "\n" + uri(mislabeled), 2, png.size() + text.size(),
            "x-special/gnome-copied-files"
        );
        received = waitForResult(dropped);
        require(
            received.request == 19
                && received.error.empty()
                && received.files.size() == 2
                && received.files[0].bytes == png
                && received.files[1].name == "plain-text.png"
                && std::filesystem::exists(selected)
                && std::filesystem::exists(mislabeled),
            "File-manager copy and cut lists read exact local files without removing their sources"
        );
      }
      dropped.receiveFiles(18, "file://remote.invalid/tmp/file\n", 2, 512);
      received = waitForResult(dropped);
      require(
          received.request == 18 && !received.error.empty() && received.files.empty(),
          "A remote file authority is rejected without fetching content"
      );
      auto* cancellation = g_cancellable_new();
      g_cancellable_cancel(cancellation);
      received = app::FilePicker::readSelection(uri(selected), allTypes, 512, cancellation);
      g_object_unref(cancellation);
      require(
          received.cancelled && received.bytes.empty(), "Cancelled file reads never retain bytes for a later draft"
      );
    }
    const auto jpeg = directory.file("a-jpeg.png");
    const std::array<std::uint8_t, 20> jpegHeader{0xFF, 0xD8, 0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F',
                                                  0,    1,    1,    0,    0, 1,  0,   1,   0,   0};
    write(jpeg, jpegHeader);
    result = app::FilePicker::readSelection(uri(jpeg), std::vector<std::string>{"image/png"}, 512);
    require(
        !result.error.empty() && result.bytes.empty(), "A substituted JPEG header is rejected by a PNG-only upload"
    );
    result = app::FilePicker::readSelection(uri(jpeg), images, 512);
    require(result.error.empty() && result.mime == "image/jpeg", "Recognize JPEG content despite a PNG filename");

    const auto empty = directory.file("empty.png");
    write(empty, {});
    result = app::FilePicker::readSelection(uri(empty), images, 512);
    require(!result.error.empty() && result.bytes.empty(), "Reject an empty selected file");
    const auto oversized = directory.file("oversized.png");
    write(oversized, png);
    std::filesystem::resize_file(oversized, app::FilePicker::maximumFileBytes + 1);
    result = app::FilePicker::readSelection(uri(oversized), images, 20 * 1024 * 1024);
    require(
        !result.error.empty() && result.bytes.empty(), "The hard file-read ceiling overrides larger caller allowances"
    );
    result = app::FilePicker::readSelection(uri(directory.file("missing.png")), images, 512);
    require(
        !result.error.empty() && result.bytes.empty(), "Return a normal error when the selected file has disappeared"
    );
    result = app::FilePicker::readSelection(uri(directory.file(".")), images, 512);
    require(!result.error.empty() && result.bytes.empty(), "Directories cannot be uploaded as files");
    const auto fifo = directory.file("named-pipe.png");
    require(mkfifo(fifo.c_str(), 0600) == 0, "Create a non-regular local file fixture");
    const auto readStart = std::chrono::steady_clock::now();
    result = app::FilePicker::readSelection(uri(fifo), images, 512);
    require(
        !result.error.empty() && result.bytes.empty() && std::chrono::steady_clock::now() - readStart < 1s,
        "A named pipe cannot block bounded local file reads or application shutdown"
    );

    const std::vector<std::string> rejectedUris{
        "https://example.invalid/image.png",
        "data:image/png;base64,iVBORw0K",
        "file://remote.invalid/tmp/image.png",
        "file://localhost.invalid/tmp/image.png",
        "file://127.0.0.1/tmp/image.png",
        "file://relative-path",
        "file:///tmp/image%00.png",
        std::string("file:///tmp/image\0.png", 22),
        "file:///" + std::string(16384, 'x')
    };
    for (const auto& rejected : rejectedUris) {
      result = app::FilePicker::readSelection(rejected, images, 512);
      require(
          !result.error.empty() && result.bytes.empty(),
          "Reject remote, malformed, embedded-NUL and overlong selection URIs"
      );
      require(
          !app::FilePicker::writeSelection(rejected, png).error.empty(),
          "Saving also rejects remote, malformed, embedded-NUL and overlong destinations"
      );
    }

    const auto saved = directory.file("saved image #1.png");
    result = app::FilePicker::writeSelection(uri(saved), png);
    require(
        result.saving
            && result.error.empty()
            && !result.cancelled
            && result.bytes.empty()
            && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == png,
        "Saving writes exact original bytes and returns completion metadata without upload content"
    );
    auto replacement = png;
    replacement.back() = 42;
    result = app::FilePicker::writeSelection(uri(saved), replacement);
    require(
        result.error.empty() && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == replacement,
        "Confirmed overwrites replace the complete destination atomically"
    );
    auto* cancellation = g_cancellable_new();
    g_cancellable_cancel(cancellation);
    result = app::FilePicker::writeSelection(uri(saved), png, cancellation);
    g_object_unref(cancellation);
    require(
        result.cancelled && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == replacement,
        "Cancellation preserves the previous complete destination"
    );
    require(
        !app::FilePicker::writeSelection(uri(fifo), png).error.empty()
            && !app::FilePicker::writeSelection(uri(directory.file(".")), png).error.empty(),
        "Save destinations cannot be named pipes or directories"
    );
    const auto link = directory.file("symlink.png");
    std::filesystem::create_symlink(saved, link);
    require(
        !app::FilePicker::writeSelection(uri(link), png).error.empty()
            && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == replacement,
        "Saving never follows a destination symlink or modifies its target"
    );
    require(
        !app::FilePicker::writeSelection(uri(saved), {}).error.empty(), "Empty images cannot erase an existing file"
    );
    const std::vector<std::uint8_t> tooLarge(app::FilePicker::maximumSavedBytes + 1);
    require(
        !app::FilePicker::writeSelection(uri(saved), tooLarge).error.empty()
            && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == replacement,
        "Oversized images fail without truncating existing content"
    );
    bool started = false;
    result = app::FilePicker::writeSelection(uri(link), {}, nullptr, [&](int, GCancellable*) {
      started = true;
      return false;
    });
    require(!result.error.empty() && !started, "Reject a symlink destination before starting a download");

    for (bool cancel : {false, true}) {
      bool wrotePartial = false;
      auto* token = g_cancellable_new();
      result = app::FilePicker::writeSelection(uri(saved), {}, token, [&](int fd, GCancellable* active) {
        wrotePartial = ::write(fd, png.data(), 16) == 16;
        if (cancel)
          g_cancellable_cancel(active);
        return false;
      });
      g_object_unref(token);
      require(
          wrotePartial
              && result.cancelled == cancel
              && result.error.empty() == cancel
              && app::FilePicker::readSelection(uri(saved), images, png.size()).bytes == replacement,
          "Failed and cancelled streams preserve the previous file and report distinct outcomes"
      );
    }
    const auto streamed = directory.file("streamed.png");
    result = app::FilePicker::writeSelection(uri(streamed), {}, nullptr, [&](int fd, GCancellable*) {
      for (std::size_t at = 0; at < tooLarge.size();) {
        const auto count = ::write(fd, tooLarge.data() + at, std::min<std::size_t>(64 * 1024, tooLarge.size() - at));
        if (count < 0 && errno == EINTR)
          continue;
        if (count <= 0)
          return false;
        at += static_cast<std::size_t>(count);
      }
      return true;
    });
    require(
        result.saving
            && result.error.empty()
            && !result.cancelled
            && result.bytes.empty()
            && std::filesystem::file_size(streamed) == tooLarge.size(),
        "Streamed saves can exceed the in-memory image limit"
    );
    for (const auto& file : std::filesystem::directory_iterator(directory.file(".")))
      require(
          !file.path().filename().string().starts_with(".cressida-image-"), "Saves do not leave partial temporary files"
      );

    const auto busPath = directory.file("private-bus");
    PrivateBusAddress isolated(busPath);
    {
      app::FilePicker picker;
      picker.open(11, "Unavailable private test chooser", images, 512);
      result = waitForResult(picker);
      require(
          result.request == 11 && !result.cancelled && !result.error.empty() && result.bytes.empty() && !picker.poll(),
          "A missing portal publishes one request-scoped error through the owning event-loop wake descriptor"
      );
      picker.save(14, "original.png", "image/png", png);
      result = waitForResult(picker);
      require(
          result.request == 14 && result.saving && !result.error.empty() && result.bytes.empty(),
          "Unavailable save portals publish scoped errors without writing files"
      );
    }
    UnresponsiveBus bus(busPath);
    {
      app::FilePicker picker;
      picker.open(12, "Cancelled private test chooser", images, 512);
      bus.connected();
      picker.cancel();
      result = waitForResult(picker);
      require(
          result.request == 12 && result.cancelled && result.bytes.empty() && result.error.empty(),
          "Cancellation interrupts an in-flight bus connection and returns only its scoped cancellation result"
      );
    }
    const auto destructionStart = std::chrono::steady_clock::now();
    {
      app::FilePicker picker;
      picker.open(13, "Shutdown private test chooser", images, 512);
      bus.connected();
    }
    require(
        std::chrono::steady_clock::now() - destructionStart < 2s,
        "Destroying a picker cancels an unresponsive chooser connection promptly"
    );
    {
      SavePortal portal;
      const auto target = directory.file("portal-saved.png");
      portal.destination = uri(target);
      app::FilePicker picker;
      picker.save(15, "original.png", "image/png", png);
      result = waitForResult(picker);
      require(
          portal.valid
              && result.request == 15
              && result.saving
              && result.error.empty()
              && !result.cancelled
              && app::FilePicker::readSelection(uri(target), images, png.size()).bytes == png,
          "A private SaveFile portal receives the suggested filename/filter and writes the selected destination"
      );
      picker.save(18, "original.png", "image/png", {}, {}, [&](int fd, GCancellable*) {
        return ::write(fd, replacement.data(), replacement.size()) == static_cast<ssize_t>(replacement.size());
      });
      result = waitForResult(picker);
      require(
          portal.valid
              && result.request == 18
              && result.saving
              && result.error.empty()
              && !result.cancelled
              && app::FilePicker::readSelection(uri(target), images, replacement.size()).bytes == replacement,
          "The save portal passes the selected destination to the writer and publishes its exact bytes"
      );
      portal.opening = true;
      portal.destinations = {uri(selected), uri(mislabeled)};
      picker.open(20, "Choose message attachments", {"*/*"}, 512, true, 2, 1024);
      result = waitForResult(picker);
      require(
          portal.valid
              && result.request == 20
              && result.error.empty()
              && result.files.size() == 2
              && result.files[0].bytes == png
              && result.files[1].mime == "text/plain",
          "The real OpenFile portal accepts the multiple-file wildcard filter and returns exact files"
      );
      picker.open(21, "Choose message attachments", {"*/*"}, 512, true, 1, 1024);
      result = waitForResult(picker);
      require(
          result.request == 21 && !result.error.empty() && result.files.empty(),
          "An over-limit native chooser response cannot stage a partial selection"
      );
      portal.response = 1;
      picker.open(22, "Choose message attachments", {"*/*"}, 512, true, 2, 1024);
      result = waitForResult(picker);
      require(
          result.request == 22 && result.cancelled && result.files.empty(),
          "Cancelling OpenFile publishes no selected files"
      );
      portal.response = 0;
      portal.parentWindow = "wayland:picker-handle";
      picker.open(23, "Choose message attachments", {"*/*"}, 512, true, 2, 1024, "wayland:picker-handle");
      result = waitForResult(picker);
      require(
          portal.valid && result.request == 23 && result.error.empty() && result.files.size() == 2,
          "OpenFile carries the window's portal parent handle"
      );
      portal.parentWindow.clear();
      const auto generation = picker.cancelGeneration();
      picker.cancel();
      require(picker.cancelGeneration() != generation, "A cancel advances the cancel generation");
      portal.opening = false;
      portal.destinations.clear();
      std::filesystem::remove(target);
      portal.response = 1;
      picker.save(16, "original.png", "image/png", png);
      result = waitForResult(picker);
      require(
          result.request == 16 && result.saving && result.cancelled && !std::filesystem::exists(target),
          "Cancelling the native save chooser never creates the destination"
      );
      portal.response = 0;
      portal.parentWindow = "wayland:picker-handle";
      picker.save(17, "original.png", "image/png", png, "wayland:picker-handle");
      result = waitForResult(picker);
      require(
          portal.valid && result.request == 17 && result.saving && !result.cancelled,
          "SaveFile carries the window's portal parent handle"
      );
    }
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
