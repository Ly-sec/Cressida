#include "app/client_application.h"
#include "render/core/texture_manager.h"

#include <limits>

namespace app {
  namespace {
    constexpr std::uint64_t composerFileRequestTag = 1ULL << 62;
  }
  bool ClientApplication::canChooseFiles() const {
    return (m_connected || m_demo)
        && !m_channelId.empty()
        && m_dialogKind.empty()
        && !m_settingsOpen
        && !slashComposerActive()
        && m_voiceMessageChannel.empty()
        && selectedChannelWriteAccess() == api::MessageWriteAccess::Allowed
        && messageActionAllowed(can::attachFiles);
  }
  void ClientApplication::cancelComposerFiles() {
    if (m_composerFileRequest)
      m_filePicker.cancel();
    m_composerFileRequest = 0;
    m_composerFileChannel.clear();
    m_composerFileGuild.clear();
  }
  void ClientApplication::pickComposerFiles(bool chooser) {
    cancelComposerFiles();
    closeContext();
    if (!canChooseFiles()) {
      m_status = "You cannot attach files in this channel right now.";
      m_window.invalidate();
      return;
    }
    auto& attachments = m_attachments[m_channelId];
    std::size_t bytes = 0;
    for (const auto& attachment : attachments)
      bytes += attachment.upload.bytes.size();
    if (attachments.size() >= api::maximumUploads || bytes >= api::maxUploadBytes) {
      m_status = "A draft accepts up to ten files totaling 20 MiB. Remove a file first.";
      m_window.invalidate();
      return;
    }
    m_composerFileSession = m_session;
    m_composerFileChannel = m_channelId;
    m_composerFileGuild = m_dmMode ? "" : m_guildId;
    m_composerFileRequest = composerFileRequestTag | ++m_serverUploadSerial;
    if (!chooser)
      return;
    if (!m_demo)
      openFileChooser(
          m_composerFileRequest, "Choose message attachments", {"*/*"}, api::maxUploadBytes - bytes, true,
          api::maximumUploads - attachments.size(), api::maxUploadBytes - bytes
      );
    else if (!m_demoOverlay.starts_with("outgoing-cycle")) {
      m_composerFileRequest = 0;
      m_status = "The desktop file chooser is unavailable in this offline preview.";
    }
    m_window.invalidate();
  }
  bool ClientApplication::composerFilesResult(PickedFile& result) {
    if (!m_composerFileRequest || result.request != m_composerFileRequest || result.saving)
      return false;
    m_composerFileRequest = 0;
    if (result.cancelled
        || m_composerFileSession != m_session
        || m_composerFileChannel != m_channelId
        || m_composerFileGuild != (m_dmMode ? "" : m_guildId)
        || !canChooseFiles())
      return true;
    auto files = std::move(result.files);
    if (files.empty())
      files.push_back(std::move(result));
    std::vector<api::Upload> checked;
    for (const auto& attachment : m_attachments[m_channelId])
      checked.push_back(attachment.upload);
    if (!result.error.empty()) {
      m_status = result.error;
      m_window.invalidate();
      return true;
    }
    for (const auto& file : files) {
      if (file.cancelled || !file.error.empty()) {
        m_status = file.error.empty() ? "File selection was cancelled." : file.error;
        m_window.invalidate();
        return true;
      }
      checked.push_back({file.name, file.mime, file.bytes});
    }
    if (!api::validUploads(checked))
      m_status = "Choose up to ten nonempty files with valid names, totaling no more than 20 MiB.";
    else {
      for (auto& file : files) {
        TextureHandle texture;
        if (file.raster)
          texture = m_window.context().textureManager().loadFromRgba(
              file.raster->pixels.data(), file.raster->width, file.raster->height
          );
        m_attachments[m_channelId].push_back(
            {{std::move(file.name), std::move(file.mime), std::move(file.bytes)},
             texture,
             std::to_string(++m_attachmentSerial)}
        );
      }
      m_attachmentScroll = std::numeric_limits<float>::max();
      m_status.clear();
    }
    m_window.invalidate();
    return true;
  }
  void ClientApplication::receiveComposerFiles(std::uint64_t request, std::string files, std::string mime) {
    if (!request || request != m_composerFileRequest)
      return;
    if (!canChooseFiles()
        || m_composerFileSession != m_session
        || m_composerFileChannel != m_channelId
        || m_composerFileGuild != (m_dmMode ? "" : m_guildId)) {
      cancelComposerFiles();
      return;
    }
    std::size_t bytes = 0;
    for (const auto& attachment : m_attachments[m_channelId])
      bytes += attachment.upload.bytes.size();
    if (m_attachments[m_channelId].size() >= api::maximumUploads || bytes >= api::maxUploadBytes) {
      PickedFile result{.request = request, .error = "Remove an attachment before adding more files."};
      composerFilesResult(result);
      return;
    }
    m_filePicker.receiveFiles(
        request, std::move(files), api::maximumUploads - m_attachments[m_channelId].size(), api::maxUploadBytes - bytes,
        std::move(mime)
    );
  }
  void ClientApplication::openFileChooser(
      std::uint64_t request, std::string title, std::vector<std::string> types, std::size_t maximum, bool multiple,
      std::size_t maximumFiles, std::size_t maximumBytes
  ) {
    m_filePicker.cancel();
    const auto generation = m_filePicker.cancelGeneration();
    m_window.portalParent([this, request, title = std::move(title), types = std::move(types), maximum, multiple,
                           maximumFiles, maximumBytes, generation](std::string parentWindow) mutable {
      if (m_filePicker.cancelGeneration() != generation)
        return;
      m_filePicker.open(
          request, std::move(title), std::move(types), maximum, multiple, maximumFiles, maximumBytes,
          std::move(parentWindow)
      );
    });
  }
  void ClientApplication::saveFileChooser(
      std::uint64_t request, std::string name, std::string mime, std::vector<std::uint8_t> bytes,
      FilePicker::Writer writer
  ) {
    m_filePicker.cancel();
    const auto generation = m_filePicker.cancelGeneration();
    m_window.portalParent([this, request, name = std::move(name), mime = std::move(mime), bytes = std::move(bytes),
                           writer = std::move(writer), generation](std::string parentWindow) mutable {
      if (m_filePicker.cancelGeneration() != generation)
        return;
      m_filePicker.save(
          request, std::move(name), std::move(mime), std::move(bytes), std::move(parentWindow), std::move(writer)
      );
    });
  }
  std::string ClientApplication::serverSettingsScope() const {
    if (!m_serverSettings.open)
      return {};
    return std::to_string(m_serverSettings.generation)
        + ":"
        + m_serverSettings.guild
        + ":"
        + m_serverSettings.page
        + ":"
        + m_serverSettings.resource;
  }
  void ClientApplication::startServerSettingsUpload(const std::string& field) {
    if (!m_serverSettings.open || m_serverSettings.saving)
      return;
    if (m_demo) {
      m_serverSettings.error = "The desktop file chooser is unavailable in this offline preview.";
      m_window.invalidate();
      return;
    }
    m_serverUploadField = field;
    m_serverUploadGuild = m_serverSettings.guild;
    m_serverUploadPage = m_serverSettings.page;
    m_serverUploadResource = m_serverSettings.resource;
    m_serverUploadGeneration = m_serverSettings.generation;
    m_serverUploadSession = m_session;
    std::vector<std::string> types{"image/png", "image/jpeg", "image/gif", "image/webp"};
    std::size_t maximum = 10 * 1024 * 1024;
    if (m_serverSettings.page == "emoji" || m_serverSettings.page == "roles")
      maximum = 256 * 1024;
    if (m_serverSettings.page == "stickers") {
      types = {"image/png", "image/gif", "application/json"};
      maximum = 512 * 1024;
    }
    if (m_serverSettings.page == "soundboard") {
      types = {"audio/ogg", "audio/mpeg"};
      maximum = 512 * 1024;
    }
    m_serverSettings.error.clear();
    openFileChooser(
        ++m_serverUploadSerial, "Choose a server upload", std::move(types), maximum,
        m_serverSettings.page == "emoji" && m_serverSettings.creating && field == "image"
    );
  }
  void ClientApplication::drainServerSettingsUploads() {
    while (auto result = m_filePicker.poll()) {
      if (composerFilesResult(*result))
        continue;
      if (slashAttachmentResult(*result))
        continue;
      if (imageSaved(*result))
        continue;
      if (userAccountPickedFile(*result))
        continue;
      if (result->request != m_serverUploadSerial
          || result->cancelled
          || !m_serverSettings.open
          || m_session != m_serverUploadSession
          || m_serverSettings.guild != m_serverUploadGuild
          || m_serverSettings.page != m_serverUploadPage
          || m_serverSettings.resource != m_serverUploadResource
          || m_serverSettings.generation != m_serverUploadGeneration)
        continue;
      if (!result->error.empty())
        m_serverSettings.error = result->error;
      else if (!result->files.empty() && m_serverSettings.page == "emoji" && m_serverSettings.creating)
        stageServerEmojiUploads(std::move(result->files));
      else if (m_serverSettings.page == "guide" && result->raster) {
        const auto& raster = *result->raster;
        replaceCachedImageTexture(
            m_images["server-guide-upload:" + m_serverSettings.guild + ":" + m_serverUploadField],
            m_window.context().textureManager(),
            m_window.context().textureManager().loadFromRgba(raster.pixels.data(), raster.width, raster.height)
        );
        serverSettingsUpload(m_serverUploadField, result->mime, std::move(result->bytes));
      } else if (
          result->raster
          && (m_serverSettings.page == "profile"
              || m_serverSettings.page == "general"
              || m_serverSettings.page == "events"
              || m_serverSettings.page == "roles"
              || m_serverSettings.page == "webhooks")
      )
        beginServerImageCrop(m_serverUploadField, result->mime, std::move(result->bytes), std::move(*result->raster));
      else
        serverSettingsUpload(m_serverUploadField, result->mime, std::move(result->bytes));
      m_window.invalidate();
    }
  }
} // namespace app
