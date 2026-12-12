#pragma once

#include "ui/style.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// Application geometry extends the shared control style. Measurements and hit
// regions must use these same values; changing density must not move them apart.
namespace app::layout {
  struct Frame {
    float x, y, width, height;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + width && py < y + height; }
  };
  struct ComposerFormatting {
    static constexpr float padding = Style::spaceXs;
    static constexpr float gap = Style::spaceXxs;
    static constexpr float cell = Style::controlHeightSm;
    static constexpr float height = cell + padding * 2;
    static constexpr float glyph = Style::glyphSizeSmall;
    static constexpr float margin = Style::spaceSm;
  };
  struct VoiceMessage {
    static constexpr float padding = Style::spaceSm;
    static constexpr float height = Style::controlHeight + padding * 2;
    static constexpr float rowGap = Style::spaceSm;
    static constexpr float gap = Style::spaceSm;
    static constexpr float button = Style::controlHeight;
    static constexpr float timeWidth = Style::spaceGroup;
    static constexpr float waveformWidth = Style::spaceGroup + Style::spaceLg;
    static constexpr float width = padding * 2 + button * 3 + timeWidth + waveformWidth + gap * 4;
    static constexpr float waveformHeight = Style::glyphSizeLarge;
    static constexpr float barWidth = Style::spaceXxs;
    static constexpr float minimumBarHeight = Style::spaceXs;
    static constexpr float volumeHeight = Style::spaceGroup * 3;
  };
  struct VoiceMessageFrames {
    Frame card, play, waveform, time, speed, volume;
  };
  inline VoiceMessageFrames voiceMessageFrames(float available) {
    using V = VoiceMessage;
    const float width = std::min(available, V::width);
    const float waveX = V::padding + V::button + V::gap;
    const bool controls = width >= V::padding * 2 + V::button * 3 + V::timeWidth + V::gap * 4;
    const float volumeX = width - V::padding - (controls ? V::button : 0);
    const float speedX = controls ? volumeX - V::gap - V::button : volumeX;
    const float timeX = std::max(waveX, speedX - V::gap - V::timeWidth);
    return {
        {0, 0, width, V::height},
        {V::padding, V::padding, V::button, V::button},
        {waveX, (V::height - V::waveformHeight) / 2, std::max(0.0F, timeX - waveX - V::gap), V::waveformHeight},
        {timeX, V::padding, std::max(0.0F, speedX - V::gap - timeX), V::button},
        {speedX, V::padding, controls ? V::button : 0, V::button},
        {volumeX, V::padding, controls ? V::button : 0, V::button}
    };
  }
  struct PollCard {
    static constexpr float maximumWidth = Style::profileCardWidth + Style::spaceSection * 5;
    static constexpr float padding = Style::spaceLg;
    static constexpr float gap = Style::spaceSm;
    static constexpr float resultWidth = Style::spaceGroup * 2;
    static constexpr float emojiWidth = Style::glyphSizeMedium + Style::spaceSm;
    static constexpr float rowMinimum = Style::controlHeightLg;
    static constexpr float line = Style::fontSizeBody + Style::spaceSm;
    static Frame result(const Frame& row) {
      return {row.x + row.width - resultWidth, row.y, resultWidth - gap, row.height};
    }
  };
  struct PollCardFrames {
    Frame card, question, subtitle, status, results, vote;
    std::vector<Frame> answers;
    void translate(float dy) {
      for (auto* frame : {&card, &question, &subtitle, &status, &results, &vote})
        frame->y += dy;
      for (auto& answer : answers)
        answer.y += dy;
    }
  };
  inline PollCardFrames pollCardFrames(float available, float questionHeight, std::span<const float> answerHeights) {
    using P = PollCard;
    PollCardFrames f{};
    const float width = std::min(available, P::maximumWidth);
    const float content = std::max(0.0F, width - P::padding * 2);
    f.question = {P::padding, P::padding, content, questionHeight};
    f.subtitle = {P::padding, f.question.y + questionHeight + P::gap, content, P::line};
    float y = f.subtitle.y + f.subtitle.height + P::gap;
    for (const float height : answerHeights) {
      const float h = std::max(P::rowMinimum, height + P::gap * 2);
      f.answers.push_back({P::padding, y, content, h});
      y += h + P::gap;
    }
    f.status = {P::padding, y, content, P::line * 2};
    y += f.status.height + P::gap;
    const float half = std::max(0.0F, (content - P::gap) / 2);
    f.results = {P::padding, y, half, Style::controlHeightSm};
    f.vote = {P::padding + half + P::gap, y, half, Style::controlHeightSm};
    f.card = {0, 0, width, y + Style::controlHeightSm + P::padding};
    return f;
  }
  struct PollDialog {
    static constexpr float toggleWidth = Style::toggleThumbSizeSm + Style::toggleInsetSm * 2 + Style::toggleTravelSm;
    static constexpr float toggleHeight = Style::toggleThumbSizeSm + Style::toggleInsetSm * 2;
    static constexpr float maximumWidth = PollCard::maximumWidth + Style::spaceXl;
    static constexpr float padding = Style::spaceXl;
    static constexpr float heading = Style::fontSizeHeading + Style::spaceXl;
    static constexpr float label = Style::fontSizeBody + Style::spaceSm;
    static constexpr float answerStep = Style::controlHeightLg + Style::spaceXs;
    static constexpr float footer = Style::controlHeight + Style::spaceLg * 2 + label * 2;
    static constexpr float maximumHeight = Style::spaceGroup * 16;
    static constexpr float questionHeight = Style::controlHeightLg + Style::spaceSm;
    static float formHeight(std::size_t answers) {
      return label
          + questionHeight
          + label
          + Style::spaceLg
          + label
          + answers * answerStep
          + Style::controlHeight
          + Style::spaceLg
          + label
          + Style::controlHeightLg
          + Style::spaceLg
          + Style::controlHeight;
    }
  };
  inline Frame composerFormattingFrame(float width, float height, float anchorX, float fieldY, std::size_t count) {
    using F = ComposerFormatting;
    const float available = std::max(0.0F, width - F::margin * 2);
    const float barWidth = std::min(available, count * F::cell + (count - 1) * F::gap + F::padding * 2);
    return {
        std::clamp(anchorX - barWidth / 2, F::margin, std::max(F::margin, width - F::margin - barWidth)),
        std::clamp(
            fieldY - F::height - F::margin, Style::windowTitlebarHeight + F::margin,
            std::max(Style::windowTitlebarHeight + F::margin, height - F::height - F::margin)
        ),
        barWidth, F::height
    };
  }
  struct ComposerLink {
    static constexpr float maximumWidth = Style::profileCardWidth + Style::spaceSection * 4;
    static constexpr float padding = Style::spaceXl;
    static constexpr float heading = Style::fontSizeHeading + Style::spaceLg;
    static constexpr float fieldLabel = Style::fontSizeCaption + Style::spaceSm;
    static constexpr float fieldStep = fieldLabel + Style::controlHeight + Style::spaceLg;
    static constexpr float errorHeight = Style::fontSizeDescription * 2 + Style::spaceSm;
    static constexpr float height = padding * 2 + heading + fieldStep * 2 + errorHeight + Style::controlHeightSm;
  };
  struct ComposerLinkFrames {
    Frame dialog, close, label, url, error, cancel, insert;
  };
  inline ComposerLinkFrames composerLinkFrames(float width, float height) {
    using L = ComposerLink;
    const float w = std::max(0.0F, std::min(L::maximumWidth, width - L::padding * 2));
    const float x = (width - w) / 2;
    const float y = std::max(Style::windowTitlebarHeight + Style::spaceSm, (height - L::height) / 2);
    const float content = std::max(0.0F, w - L::padding * 2);
    const float first = y + L::padding + L::heading + L::fieldLabel;
    const float footer = y + L::height - L::padding - Style::controlHeightSm;
    const float half = (content - Style::spaceSm) / 2;
    return {
        {x, y, w, L::height},
        {x + w - L::padding - Style::controlHeightSm, y + L::padding / 2, Style::controlHeightSm,
         Style::controlHeightSm},
        {x + L::padding, first, content, Style::controlHeight},
        {x + L::padding, first + L::fieldStep, content, Style::controlHeight},
        {x + L::padding, footer - L::errorHeight, content, L::errorHeight},
        {x + L::padding, footer, half, Style::controlHeightSm},
        {x + L::padding + half + Style::spaceSm, footer, half, Style::controlHeightSm}
    };
  }
  struct MediaGallery {
    static constexpr float maximumWidth = Style::mediaGalleryMaximumWidth;
    static constexpr float maximumHeight = Style::mediaGalleryMaximumHeight;
    static constexpr float preferredCellWidth = Style::mediaGalleryPreferredCellWidth;
    static constexpr float gap = Style::spaceXs;
    static constexpr float contentGap = Style::spaceSm;
    static float aspect(float value) {
      return std::isfinite(value) && value > 0
          ? std::clamp(value, 1 / Style::mediaGalleryAspectLimit, Style::mediaGalleryAspectLimit)
          : 1;
    }
  };
  struct MediaGalleryFrame {
    std::vector<Frame> cells;
    float width = 0, height = 0;
  };
  inline MediaGalleryFrame mediaGalleryFrame(float available, std::span<const float> aspects) {
    MediaGalleryFrame result;
    if (aspects.empty() || !std::isfinite(available) || available <= 0)
      return result;
    const float width = std::min(available, MediaGallery::maximumWidth), gap = MediaGallery::gap;
    result.width = width;
    result.cells.resize(aspects.size());
    const auto row = [&](std::size_t start, std::size_t count, float y, float height) {
      const float usable = width - gap * (count - 1);
      const float minimum = std::min(MediaGallery::preferredCellWidth, usable / count);
      float sum = 0;
      for (auto i = start; i < start + count; ++i)
        sum += MediaGallery::aspect(aspects[i]);
      float x = 0;
      for (std::size_t i = 0; i < count; ++i) {
        const float cellWidth = i + 1 == count
            ? width - x
            : minimum + (usable - minimum * count) * MediaGallery::aspect(aspects[start + i]) / sum;
        result.cells[start + i] = {x, y, cellWidth, height};
        x += cellWidth + gap;
      }
    };
    auto columns = std::max<std::size_t>(
        1,
        std::min<std::size_t>(
            Style::mediaGalleryMaximumColumns,
            static_cast<std::size_t>((width + gap) / (MediaGallery::preferredCellWidth + gap))
        )
    );
    if (aspects.size() == 3 && columns >= 2) {
      const float first = MediaGallery::aspect(aspects[0]), second = MediaGallery::aspect(aspects[1]),
                  third = MediaGallery::aspect(aspects[2]);
      if (first <= 1) {
        const float stackAspect = 1 / (1 / second + 1 / third);
        const float height =
            std::min(MediaGallery::maximumHeight, (width - gap + gap * stackAspect) / (first + stackAspect));
        const float minimum = std::min(MediaGallery::preferredCellWidth, (width - gap) / 2);
        const float left = std::clamp(height * first, minimum, width - gap - minimum);
        const float minimumHeight = std::min(MediaGallery::preferredCellWidth / 2, (height - gap) / 2);
        const float upper = std::clamp(
            (height - gap) * (1 / second) / (1 / second + 1 / third), minimumHeight, height - gap - minimumHeight
        );
        result.cells = {
            {0, 0, left, height},
            {left + gap, 0, width - left - gap, upper},
            {left + gap, upper + gap, width - left - gap, height - upper - gap}
        };
        result.height = height;
      } else {
        const float lead = width / first, lower = (width - gap) / (second + third);
        const float height = std::min(MediaGallery::maximumHeight, lead + gap + lower);
        const float leadHeight = (height - gap) * lead / (lead + lower);
        result.cells[0] = {0, 0, width, leadHeight};
        row(1, 2, leadHeight + gap, height - leadHeight - gap);
        result.height = height;
      }
      return result;
    }
    if (aspects.size() == 4)
      columns = std::min<std::size_t>(columns, 2);
    const auto rows = (aspects.size() + columns - 1) / columns;
    const auto base = aspects.size() / rows, extra = aspects.size() % rows;
    std::vector<float> heights;
    std::vector<std::size_t> counts;
    float total = 0;
    std::size_t start = 0;
    for (std::size_t r = 0; r < rows; ++r) {
      const auto count = base + (r >= rows - extra ? 1 : 0);
      float sum = 0;
      for (auto i = start; i < start + count; ++i)
        sum += MediaGallery::aspect(aspects[i]);
      const float height = (width - gap * (count - 1)) / sum;
      heights.push_back(height);
      counts.push_back(count);
      total += height;
      start += count;
    }
    const float heightBudget = std::max(0.0F, MediaGallery::maximumHeight - gap * (rows - 1));
    const float scale = total > heightBudget ? heightBudget / total : 1;
    float y = 0;
    start = 0;
    for (std::size_t r = 0; r < rows; ++r) {
      const float height = heights[r] * scale;
      row(start, counts[r], y, height);
      start += counts[r];
      y += height + gap;
    }
    result.height = y - gap;
    return result;
  }
  struct Floating {
    static constexpr float inset = Style::spaceXs;
    static constexpr float gap = inset * 2;
  };
  inline Frame floatingFrame(float x, float y, float width, float height) {
    return {
        x + Floating::inset, y + Floating::inset, std::max(0.0F, width - Floating::gap),
        std::max(0.0F, height - Floating::gap)
    };
  }
  struct Composer {
    static constexpr float actionSize = Style::controlHeightSm;
    static constexpr float actionStep = actionSize + Style::spaceXs;
    static constexpr float actionRightInset = Style::spaceXl + Style::spaceCompact;
    static Frame actionFrame(float right, float top, int index) {
      return {right - actionRightInset - actionSize - actionStep * index, top, actionSize, actionSize};
    }
    static constexpr float bottomInset = Floating::inset;
    static constexpr float minimumTextHeight = Style::fontSizeBody + Style::spaceSm;
    static constexpr float verticalPadding = Style::spaceXl;
    static constexpr float minimumHeight = minimumTextHeight + verticalPadding;
    static constexpr int maximumReasonLines = 2;
    static constexpr float readOnlyTextInset = Style::spaceXs + Style::inputTextInnerInset;
    static float readOnlyInputWidth(float width) { return std::max(0.0F, width - Style::spaceLg * 2); }
    static float readOnlyReasonWidth(float width) {
      return std::max(0.0F, readOnlyInputWidth(width) - readOnlyTextInset * 2);
    }
    static float reasonReserve(float height) { return height > 0 ? height + Style::spaceSm : 0; }
  };
  struct VoiceRecorder {
    static constexpr float padding = Style::spaceSm;
    static constexpr float gap = Style::spaceSm;
    static constexpr float button = Composer::actionSize;
    static constexpr float height = Composer::minimumHeight;
  };
  struct VoiceRecorderFrames {
    Frame discard, status, record, send;
  };
  inline VoiceRecorderFrames voiceRecorderFrames(Frame frame) {
    using R = VoiceRecorder;
    const float y = frame.y + (R::height - R::button) / 2;
    const float send = frame.x + frame.width - R::padding - R::button;
    const float record = send - R::gap - R::button;
    const float status = frame.x + R::padding + R::button + R::gap;
    return {
        {frame.x + R::padding, y, R::button, R::button},
        {status, y, std::max(0.0F, record - R::gap - status), R::button},
        {record, y, R::button, R::button},
        {send, y, R::button, R::button}
    };
  }
  struct ReadOnlyComposerFrames {
    Frame input, reason;
  };
  inline ReadOnlyComposerFrames readOnlyComposerFrames(Frame composer, float contentTop, float reasonHeight) {
    const float x = composer.x + Style::spaceLg;
    const float reasonTop = composer.y + composer.height - Style::spaceXs - reasonHeight;
    const float inputBottom = reasonTop - (reasonHeight > 0 ? Style::spaceSm : 0);
    return {
        {x, contentTop, Composer::readOnlyInputWidth(composer.width), std::max(0.0F, inputBottom - contentTop)},
        {x + Composer::readOnlyTextInset, reasonTop, Composer::readOnlyReasonWidth(composer.width), reasonHeight}
    };
  }
  struct ComposerReply {
    static constexpr float controlSize = Style::spaceXl;
    static constexpr float padding = Style::spaceSm;
    static constexpr float inset = Style::spaceLg;
    static constexpr float gap = Style::spaceSm;
    static constexpr float height = controlSize + padding * 2;
    static constexpr float captionSize = Style::fontSizeDescription;
  };
  struct ComposerReplyFrame {
    Frame label, mention, close;
  };
  inline ComposerReplyFrame
  composerReplyFrame(float x, float y, float width, float mentionTextWidth, float labelHeight) {
    const float controlY = y + (ComposerReply::height - ComposerReply::controlSize) / 2;
    const Frame close{
        x + width - ComposerReply::inset - ComposerReply::controlSize, controlY, ComposerReply::controlSize,
        ComposerReply::controlSize
    };
    const float mentionWidth = mentionTextWidth + Style::spaceMd * 2;
    const Frame mention{
        close.x - ComposerReply::gap - mentionWidth, controlY, mentionWidth, ComposerReply::controlSize
    };
    const float labelX = x + ComposerReply::inset;
    return {
        {labelX, y + (ComposerReply::height - labelHeight) / 2, std::max(0.0F, mention.x - ComposerReply::gap - labelX),
         labelHeight},
        mention,
        close
    };
  }
  struct Sidebar {
    static constexpr float railWidth = 78;
    static constexpr float preferredWidth = 248;
    static constexpr float minimumWidth = 200;
    static constexpr float maximumWidth = 480;
    static constexpr float minimumConversation = 360;
    static constexpr float resizeSlop = Style::spaceXs;
    static constexpr float headerTop = Style::windowTitlebarHeight + Style::spaceMd;
    static constexpr float headerHeight = Style::controlHeightLg;
    static constexpr float channelsTop = headerTop + headerHeight + Style::spaceLg;
    static constexpr float categoryHeight = 24;
    static constexpr float rowHeight = Style::spaceWide;
    static constexpr float rowGap = Style::spaceXs;
    static constexpr float rowStep = rowHeight + rowGap;
    static constexpr float rowInset = Style::spaceMd;
    static constexpr float unreadWidth = Style::spaceXs;
    static constexpr float unreadHeight = Style::spaceCompact;
    static constexpr float unreadX = railWidth + Floating::inset + Style::spaceXs;
    static constexpr float accountHeight = Composer::minimumHeight;
    static constexpr float accountReserve = accountHeight + Composer::bottomInset;
    static constexpr float accountStatusSize = Style::spaceDense + Style::borderWidth;
    static constexpr float accountSettingsSize = Style::controlHeightSm + Style::spaceXs;
    static constexpr float accountOffset(float size) { return (accountHeight - size) / 2; }
    static constexpr float iconSize = 20;
    static constexpr float threadIconSize = Style::baseGlyphSize;
    static constexpr float threadBranchWidth = threadIconSize - Style::spaceXs;
    static constexpr float threadBranchHeight = rowHeight / 2;
    static constexpr float threadBranchStroke = Style::borderWidth;
    static constexpr float lockSize = 8;
    static constexpr float lockOffset = iconSize - lockSize;
    static constexpr float panelPreferredWidth = 380;
    static constexpr float panelMinimumWidth = 250;
  };
  struct SidebarActivity {
    static constexpr float height = Style::spaceXl;
    static constexpr float inset = Style::spaceXs;
    static constexpr float padding = Style::spaceSm;
    static constexpr float gap = Style::spaceXs;
    static constexpr float glyphSize = Style::glyphSizeTiny;
    static constexpr float halo = Style::borderWidth + Style::spaceXxs;
    static constexpr float revealClearance = height + inset + halo;
    static constexpr float captionSize = Style::fontSizeMini;
  };
  inline Frame sidebarChannelViewport(float channelTop, float accountTop, float sidebarWidth) {
    const float top = channelTop - Style::spaceXs;
    return {
        Sidebar::railWidth + Sidebar::rowInset, top, std::max(0.0F, sidebarWidth - Sidebar::rowInset * 2),
        std::max(0.0F, accountTop - Floating::gap - top)
    };
  }
  inline Frame sidebarActivityFrame(const Frame& viewport, float captionWidth, bool above) {
    using A = SidebarActivity;
    const float width = std::min(viewport.width, std::ceil(captionWidth) + A::glyphSize + A::gap + A::padding * 2);
    const float height = std::max(0.0F, std::min(A::height, viewport.height / 2 - A::inset));
    return {
        viewport.x + (viewport.width - width) / 2,
        above ? viewport.y + A::inset : viewport.y + viewport.height - A::inset - height, width, height
    };
  }
  inline float sidebarActivityReveal(
      float rowTop, float rowHeight, float channelTop, const Frame& viewport, float offset, float maximum
  ) {
    const float first = viewport.y - channelTop + SidebarActivity::revealClearance;
    const float last = viewport.y + viewport.height - channelTop - SidebarActivity::revealClearance;
    if (rowTop - offset < first)
      offset = rowTop - first;
    else if (rowTop + rowHeight - offset > last)
      offset = rowTop + rowHeight - last;
    return std::clamp(offset, 0.0F, std::max(0.0F, maximum));
  }
  struct Window {
    static constexpr float titlebarHeight = Style::windowTitlebarHeight;
    static constexpr int minimumWidth = Style::windowMinimumWidth;
    static constexpr int minimumHeight = Style::windowMinimumHeight;
  };
  struct DmSidebar {
    static constexpr float contentInset = Style::spaceXs;
    static constexpr float identityHeight = Style::spaceRelaxed;
    static constexpr float statusHeight = Style::spaceMd + Style::spaceXxs;
    static constexpr float conversationHeight = contentInset * 2 + identityHeight + statusHeight;
    static constexpr float conversationStep = conversationHeight + Style::spaceXs;
    static constexpr float pinSize = Style::spaceRelaxed + Style::spaceCompact;
    static constexpr float inset = Style::spaceLg;
    static constexpr float searchTop = Window::titlebarHeight + Style::spaceLg;
    static constexpr float searchHeight = Style::controlHeight;
    static constexpr float rowHeight = Style::controlHeight;
    static constexpr float friendsTop = searchTop + searchHeight + Style::spaceMd;
    static constexpr float requestsTop = friendsTop + rowHeight + Style::spaceXs;
    static constexpr float headingTop = requestsTop + rowHeight + Style::spaceMd;
    static constexpr float headingHeight = Style::spaceRelaxed + Style::spaceCompact;
    static constexpr float channelsTop = headingTop + headingHeight + Style::spaceMd;
  };
  inline float sidebarWidth(float preferred, float windowWidth) {
    if (!std::isfinite(preferred))
      preferred = Sidebar::preferredWidth;
    const float maximum = std::max(
        Sidebar::minimumWidth,
        std::min(Sidebar::maximumWidth, windowWidth - Sidebar::railWidth - Sidebar::minimumConversation)
    );
    return std::clamp(preferred, Sidebar::minimumWidth, maximum);
  }
  struct Chat {
    static constexpr auto jumpHighlightDuration = std::chrono::seconds{2};
    static constexpr float jumpHighlightOpacity = .18F;
    static constexpr float pendingStatusHeight = Style::controlHeightSm + Style::spaceXs;
    static constexpr float inset = 24;
    static constexpr float avatarSize = 40;
    static constexpr float authorGutter = 50;
    static constexpr float topPadding = Style::spaceMd;
    static constexpr float bottomPadding = Style::spaceXs;
    static constexpr float composerGap = Style::spaceSm;
    static constexpr float headerHeight = 18;
    static constexpr float footerGap = 6;
    static constexpr float reactionTailGap = Style::spaceXs;
    static constexpr float maximumCompactGroupGap = Style::spaceSm;
    static constexpr float defaultGroupGap = Style::spaceLg;
    static constexpr float minimumBodyHeight = Style::fontSizeBody + Style::spaceSm;
    static constexpr float continuationTimestampWidth = Style::spaceSection + Style::spaceXxs;
    static constexpr float centeredTextTop(float center, float logicalTop, float inkTop, float inkBottom) {
      return center + logicalTop - (inkTop + inkBottom) / 2;
    }
    static constexpr float timelineTop = 122;
    static constexpr float unreadTimelineTop = 166;
    static constexpr float minimumHistoryFetchDistance = 240;
  };
  struct MessageVisibility {
    static constexpr float hiddenHeight = Style::controlHeightSm + Style::spaceXs;
    static constexpr float buttonWidth = Style::spaceWide;
    static constexpr float buttonHeight = Style::spaceXl + Style::spaceXxs;
    static constexpr float actionStep = buttonWidth + Style::spaceXxs;
    static constexpr Frame hiddenButton(float y) {
      return {(Chat::authorGutter - buttonWidth) / 2, y + (hiddenHeight - buttonHeight) / 2, buttonWidth, buttonHeight};
    }
    static constexpr Frame toolbarButton(float width, float y, float toolbarWidth) {
      return {
          width - Chat::authorGutter - Style::spaceMd - toolbarWidth, y - Style::spaceXs, buttonWidth, buttonHeight
      };
    }
  };
  struct Reactions {
    static constexpr float maximumWidth = Style::embedMaximumWidth + Style::spaceSection * 4;
    static constexpr float maximumHeight = Style::profileCardWidth * 2 + Style::spaceSection * 2;
    static constexpr float margin = Style::spaceLg;
    static constexpr float padding = Style::spaceLg;
    static constexpr float headerHeight = Style::controlHeightLg + padding;
    static constexpr float rowHeight = Style::spaceGroup;
    static constexpr float emojiRowHeight = Style::spaceSection;
    static constexpr float avatarSize = Style::space2Xl;
    static constexpr float emojiSize = Style::spaceXl;
    static constexpr float scrollbarGutter = Style::scrollbarHoverWidth + Style::scrollbarHitSlop + Style::scrollbarGap;
    static constexpr float filterHeight = Style::controlHeightSm + Style::spaceSm;
    static constexpr float tooltipWidth = Style::embedMaximumWidth;
    static constexpr float tooltipIcon = Style::spaceSection;
    static constexpr float tooltipPadding = Style::spaceMd;
    static constexpr float tooltipGap = Style::spaceXs;
    static constexpr float tooltipLinkHeight = Style::fontSizeDescription + Style::spaceSm;
  };
  inline float reactionTooltipWidth(float width, float caption, float link) {
    using R = Reactions;
    return std::max(
        0.0F,
        std::min(
            {R::tooltipWidth, width - R::margin * 2,
             std::max(caption, link) + R::tooltipIcon + Style::spaceMd + R::tooltipPadding * 2}
        )
    );
  }
  struct ReactionTooltipFrames {
    Frame card, icon, text, link;
  };
  inline ReactionTooltipFrames
  reactionTooltipFrames(float width, float height, const Frame& anchor, float w, float captionHeight) {
    using R = Reactions;
    const float h = std::max(
        0.0F,
        std::min(
            height - Window::titlebarHeight - R::margin * 2,
            std::max(R::tooltipIcon, captionHeight + R::tooltipGap + R::tooltipLinkHeight) + R::tooltipPadding * 2
        )
    );
    const float x =
        std::clamp(anchor.x + anchor.width / 2 - w / 2, R::margin, std::max(R::margin, width - w - R::margin));
    const float top = Window::titlebarHeight + R::margin;
    const float preferred = anchor.y - h - Style::spaceSm >= top ? anchor.y - h - Style::spaceSm
                                                                 : anchor.y + anchor.height + Style::spaceSm;
    const float y = std::clamp(preferred, top, std::max(top, height - h - R::margin));
    const float textX = x + R::tooltipPadding + R::tooltipIcon + Style::spaceMd;
    const float textWidth = std::max(0.0F, x + w - R::tooltipPadding - textX);
    const float textHeight =
        std::max(0.0F, std::min(captionHeight, h - R::tooltipPadding * 2 - R::tooltipGap - R::tooltipLinkHeight));
    return {
        {x, y, w, h},
        {x + R::tooltipPadding, y + R::tooltipPadding, R::tooltipIcon, R::tooltipIcon},
        {textX, y + R::tooltipPadding, textWidth, textHeight},
        {textX, y + R::tooltipPadding + textHeight + R::tooltipGap, textWidth, R::tooltipLinkHeight}
    };
  }
  inline Frame reactionTooltipBridge(const Frame& badge, const Frame& card) {
    if (card.width <= 0 || card.height <= 0)
      return {};
    const float left = std::max(badge.x, card.x);
    const float right = std::min(badge.x + badge.width, card.x + card.width);
    if (right <= left)
      return {};
    if (card.y + card.height <= badge.y)
      return {left, card.y + card.height, right - left, badge.y - card.y - card.height};
    if (badge.y + badge.height <= card.y)
      return {left, badge.y + badge.height, right - left, card.y - badge.y - badge.height};
    return {};
  }
  inline bool reactionTooltipContainsPointer(const Frame& badge, const Frame& card, float x, float y) {
    return badge.contains(x, y) || card.contains(x, y) || reactionTooltipBridge(badge, card).contains(x, y);
  }
  struct ReactionBrowserFrames {
    Frame dialog, close, emojis, people, normal, super;
  };
  inline ReactionBrowserFrames reactionBrowserFrames(float width, float height, bool filters = true) {
    using R = Reactions;
    const float availableHeight = std::max(0.0F, height - Window::titlebarHeight - R::margin * 2);
    const float w = std::max(0.0F, std::min(R::maximumWidth, width - R::margin * 2));
    const float h = std::min(R::maximumHeight, availableHeight);
    const float x = (width - w) / 2;
    const float y = Window::titlebarHeight + R::margin + (availableHeight - h) / 2;
    const float emojiWidth = std::min(Style::spaceSection * 3 + Style::spaceSm, w / 3);
    const float filterHeight = filters ? R::filterHeight : 0;
    const float listTop = y + R::headerHeight;
    const float listHeight = std::max(0.0F, h - R::headerHeight - R::padding);
    const float peopleX = x + R::padding + emojiWidth + Style::spaceSm;
    const float peopleWidth = std::max(0.0F, x + w - R::padding - peopleX);
    return {
        {x, y, w, h},
        {x + w - R::padding - Style::controlHeightSm, y + R::padding / 2, Style::controlHeightSm,
         Style::controlHeightSm},
        {x + R::padding, listTop, emojiWidth, listHeight},
        {peopleX, listTop + filterHeight, peopleWidth, std::max(0.0F, listHeight - filterHeight)},
        {peopleX, listTop, peopleWidth / 2 - Style::spaceXxs, Style::controlHeightSm},
        {peopleX + peopleWidth / 2 + Style::spaceXxs, listTop, peopleWidth / 2 - Style::spaceXxs,
         Style::controlHeightSm}
    };
  }
  struct Typing {
    static constexpr float height = Style::spaceXl;
    static constexpr std::size_t dotCount = 3;
    static constexpr float dotSize = Style::spaceXs;
    static constexpr float dotStep = dotSize + Style::spaceXxs;
    static constexpr float dotsWidth = dotSize + (dotCount - 1) * dotStep;
    static constexpr float textInset = dotsWidth + Style::spaceSm;
    static constexpr auto cycle = std::chrono::milliseconds{Style::animSlow * 3};
  };
  struct ComposerFrame {
    float top, panelBottom, typingTop, viewportBottom;
  };
  inline ComposerFrame composerFrame(float windowHeight, float composerHeight) {
    const float top = windowHeight - Composer::bottomInset - composerHeight;
    const float panelBottom = top - Floating::gap;
    const float typingTop = panelBottom - Style::spaceSm - Typing::height;
    return {top, panelBottom, typingTop, typingTop - Chat::composerGap};
  }
  struct TypingBadge {
    static constexpr float height = Style::spaceMd;
    static constexpr float width = height * 2;
    static constexpr float inset = Style::spaceXxs;
    static constexpr float dotSize = Style::spaceXxs;
    static constexpr float dotStep = dotSize + Style::spaceXxs;
    static constexpr float dotsWidth = dotSize + (Typing::dotCount - 1) * dotStep;
  };
  struct Reply {
    static constexpr float height = Style::spaceRelaxed;
    static constexpr float avatarSize = Style::spaceLg;
    static constexpr float avatarGap = Style::spaceXs;
    static constexpr float step = Style::spaceXl;
  };
  struct ChannelHeader {
    static constexpr float height = 66;
    static constexpr float centerY = Window::titlebarHeight + height / 2;
    static constexpr float textTop(float textHeight) { return centerY - textHeight / 2; }
    static constexpr float iconTop = 58;
    static constexpr float searchBreakpoint = 690;
    static constexpr float searchMinimumWidth = 180;
    static constexpr float searchMaximumWidth = 260;
    static constexpr float searchWidthFraction = .28F;
    static constexpr float controlTop = 52;
    static constexpr float controlHeight = 32;
    static constexpr float actionWidth = 30;
    static constexpr float actionStep = 35;
    static constexpr float actionsReserve = 146;
  };

  struct Inbox {
    static constexpr float width = Style::spaceSection * 16;
    static constexpr float maximumHeight = Style::spaceSection * 18;
    static constexpr float header = Style::spaceGroup, tabs = Style::controlHeightLg;
    static constexpr float cardHeader = Style::controlHeightLg + Style::spaceMd;
    static constexpr float padding = Style::spaceLg, gap = Style::spaceLg;
    static constexpr float avatar = Style::spaceSection;
    static constexpr float bodyLeft = padding + avatar + Style::spaceMd;
    static constexpr float previewHeight = Style::spaceSection * 5;
    static constexpr float footer = Style::controlHeightLg;
    static constexpr float emptyArtWidth = Style::spaceSection * 4;
    static constexpr float emptyArtHeight = Style::spaceSection * 3;
    static constexpr float emptyTextWidth = Style::embedMaximumWidth;
    static constexpr float emptyGuideWidth = Style::spaceSection * 9;
    static constexpr float emptyGuideHeight = Style::spaceSection * 2;
    static constexpr float emptyGap = Style::spaceXl;
    static constexpr float top = ChannelHeader::controlTop + ChannelHeader::controlHeight + Style::spaceSm;
    static constexpr std::size_t unreadPageSize = 25, maximumPreviews = 12, previewConcurrency = 3;
    static constexpr std::chrono::hours reminderWakeLimit{24};
  };
  struct SearchMenu {
    static constexpr float width = Style::spaceSection * 9;
    static constexpr float rowHeight = Style::controlHeightLg + Style::spaceSm;
    static constexpr float headingHeight = Style::space2Xl;
    static constexpr float inset = Style::spaceSm;
    static constexpr float textLeft = Style::spaceGroup;
    static constexpr float iconSize = Style::glyphSizeLarge;
    static constexpr float maximumHeight = rowHeight * 9 + headingHeight * 2 + inset;
    static constexpr std::size_t maximumSuggestions = 50, maximumRecent = 5, maximumHistory = 20;
  };
  struct SearchResult {
    static constexpr float headerHeight = Style::space2Xl;
    static constexpr float cardHeight = Style::spaceGroup + Style::spaceSection + Style::space2Xl + Style::spaceLg;
    static constexpr std::size_t pageMessages = 25, maximumPages = 400;
  };
  struct Titlebar {
    static constexpr float height = Window::titlebarHeight;
    static constexpr float defaultButtonWidth = Style::windowButtonWidth;
    static float buttonWidth(float preferred) {
      return std::isfinite(preferred)
          ? std::clamp(preferred, Style::windowButtonMinimumWidth, Style::windowButtonMaximumWidth)
          : defaultButtonWidth;
    }
    static constexpr float iconSize = Style::glyphSizeMedium;
    static constexpr float dotSize = Style::glyphSizeTiny;
    static constexpr float labelInset = Style::spaceLg + Style::spaceXxs;
    static constexpr float pathFieldHeight = Style::controlHeightSm;
    static Frame buttons(float width, std::size_t count, bool left, float preferred = defaultButtonWidth) {
      const float size = static_cast<float>(count) * buttonWidth(preferred);
      return {left ? 0 : width - size, 0, size, height};
    }
    static Frame
    button(float width, std::size_t count, bool left, std::size_t index, float preferred = defaultButtonWidth) {
      const auto area = buttons(width, count, left, preferred);
      const auto cell = buttonWidth(preferred);
      return {area.x + static_cast<float>(index) * cell, 0, cell, height};
    }
    static bool
    dragContains(float x, float y, float width, std::size_t count, bool left, float preferred = defaultButtonWidth) {
      const auto area = buttons(width, count, left, preferred);
      return y >= 0 && y < height && x >= 0 && x < width && (x < area.x || x >= area.x + area.width);
    }
  };
  struct Members {
    static constexpr float width = Style::spaceSection * 6;
    static constexpr float minimumWindowWidth = Style::windowMinimumWidth + width;
    static constexpr float minimumAvailableWidth = Sidebar::minimumConversation + width;
    static constexpr float rowHeight = Style::controlHeightLg;
    static constexpr float groupHeight = Style::spaceXl;
    static constexpr float top = Window::titlebarHeight + ChannelHeader::height + Floating::inset + Style::spaceSm;
    static constexpr float bottomInset = Composer::bottomInset + Style::spaceXs;
    static constexpr float groupTextTop = (groupHeight - Style::fontSizeDescription) / 2 - Style::spaceXxs;
    static constexpr float groupIconTop = (groupHeight - Style::baseGlyphSize) / 2;
    static constexpr float rowHitHeight = rowHeight - Style::spaceXxs;
    static float viewportHeight(float windowHeight) { return std::max(0.0F, windowHeight - bottomInset - top); }
  };
  struct DraftAttachment {
    static constexpr float size = 82;
    static constexpr float topInset = Style::spaceXxs;
    static constexpr float step = 96;
    static constexpr float removeSize = 28;
    static constexpr float removeLeft = size - removeSize + Style::spaceXs;
    static constexpr float height = size + topInset * 2;
    static constexpr float composerReserve = height + Style::spaceLg + Style::spaceXs;
    static constexpr float fileInset = Style::spaceXs;
    static constexpr float fileGlyphSize = Style::glyphSizeLarge;
    static constexpr float fileGlyphTop = Style::spaceMd;
    static constexpr float filenameTop = size - Style::fontSizeDescription - Style::spaceSm;
  };
  struct WaveGreeting {
    static constexpr float left = Style::spaceLg;
    static constexpr float top = Style::spaceSection * 3;
    static constexpr float width = Style::controlHeightLg * 5;
    static constexpr float height = Style::controlHeight;
  };
  struct ChannelIntro {
    static constexpr float badgeSize = 58;
    static constexpr float badgeTop = Style::spaceXs;
    static constexpr float iconInset = Style::spaceMd;
    static constexpr float iconSize = badgeSize - iconInset * 2;
    static constexpr float descriptionTop = Style::spaceGroup * 3 - Style::spaceXxs;
  };
  struct Forum {
    static constexpr float previewInset = Style::spaceMd + Style::spaceXxs;
    static constexpr float previewTop = Style::spaceGroup + Style::spaceXl + Style::spaceXxs + Style::borderWidth;
    static constexpr float previewHeight = Style::fontSizeDescription + Style::spaceSm - Style::borderWidth;
  };
  struct Markdown {
    static constexpr float subtextScale = Style::fontSizeDescription / Style::fontSizeBody;
    static constexpr float lineGap = Style::spaceSm;
    static constexpr float strikeThickness(float size) { return Style::borderWidth * size / Style::fontSizeBody; }
  };
  struct Embed {
    static constexpr float removeSize = Style::spaceXl;
    static constexpr float removeGap = Style::spaceXs;
    static constexpr float maximumWidth = Style::embedMaximumWidth;
    static constexpr float padding = Style::spaceLg;
    static constexpr float verticalPadding = Style::spaceMd;
    static constexpr float gap = Style::spaceXs;
    static constexpr float bodySize = Style::fontSizeDescription;
    static constexpr float titleSize = Style::fontSizeBody;
    static constexpr float detailSize = Style::fontSizeMini;
    static constexpr float authorIconSize = Style::spaceXl;
    static constexpr float footerIconSize = Style::spaceLg;
    static constexpr float iconGap = Style::spaceSm;
    static constexpr float thumbnailSize = Style::embedThumbnailSize;
    static constexpr float thumbnailReserve = thumbnailSize + padding;
    static constexpr float thumbnailMinimumWidth = thumbnailReserve * 2 + Style::spaceXl;
  };
  struct ServerInvite {
    static constexpr float width = Style::profileCardWidth + Style::spaceSection;
    static constexpr float padding = Style::spaceLg;
    static constexpr float bannerHeight = Style::spaceGroup + Style::spaceWide;
    static constexpr float avatarSize = Style::spaceGroup + Style::spaceSm;
    static constexpr float nameTop = bannerHeight + avatarSize / 2 + Style::spaceLg;
    static constexpr float detailTop = nameTop + Style::spaceXl;
    static constexpr float buttonTop = detailTop + Style::spaceWide;
    static constexpr float height = buttonTop + Style::controlHeight + padding;
  };
  struct ServerAccess {
    static constexpr float padding = Style::spaceXl;
    static constexpr float introTop = padding + Style::controlHeight;
    static constexpr float listTop = introTop + Style::controlHeight + Style::spaceMd;
    static constexpr float rowHeight = Style::controlHeightLg;
    static constexpr float rowStep = rowHeight + Style::spaceSm;
    static float formHeight(float errorHeight) {
      const float error = errorHeight > 0 ? Style::spaceMd + errorHeight : 0;
      return listTop + Style::controlHeight + error + padding + Style::controlHeight * 2 + Style::spaceSm + padding;
    }
    static Frame dialog(float width, float height, float desiredHeight = Style::spaceGroup * 13) {
      const float w = std::min(Style::embedMaximumWidth, width - padding * 2);
      const float h = std::min(desiredHeight, height - Window::titlebarHeight - padding * 2);
      return {(width - w) / 2, Window::titlebarHeight + (height - Window::titlebarHeight - h) / 2, w, h};
    }
  };
  struct SignIn {
    static constexpr float maximumWidth = Style::signInMaximumWidth;
    static constexpr float padding = Style::spaceXl;
    static constexpr float gap = Style::spaceLg;
    static constexpr float detailGap = Style::spaceSm;
    static constexpr float brandHeight = Style::space2Xl;
    static constexpr float qrSize = Style::signInQrSize;
    static constexpr float rowHeight = Style::spaceGroup;
    static constexpr float actionHeight = Style::controlHeightLg;
    static constexpr float footerHeight = Style::controlHeightSm;
    static constexpr float sectionHeight = Style::spaceXl;
    static constexpr float tokenHeight = Style::controlHeightLg;
    static constexpr float tokenBodyHeight = Style::spaceGroup * 2 + tokenHeight;
  };
  struct SignInFrame {
    Frame viewport, card, brand, qr, details, separator, browser, status, footer, token;
    float contentHeight = 0, maximumScroll = 0;
    bool stacked = false;
  };
  struct StartupFrame {
    Frame logo;
  };
  inline StartupFrame startupFrame(float width, float height) {
    const float side = Style::spaceGroup * 3;
    return {{(width - side) / 2, (height - side) / 2, side, side}};
  }
  inline SignInFrame signInFrame(
      float width, float height, bool token, bool loading, float statusHeight, float detailHeight = SignIn::rowHeight
  ) {
    SignInFrame result{};
    const float outer = Style::spaceLg;
    const float viewportTop = Window::titlebarHeight + outer;
    result.viewport = {
        outer, viewportTop, std::max(0.0F, width - outer * 2), std::max(0.0F, height - viewportTop - outer)
    };
    const float cardWidth = std::min(SignIn::maximumWidth, result.viewport.width);
    const float inner = std::max(0.0F, cardWidth - SignIn::padding * 2);
    result.stacked = true;
    float y = SignIn::padding;
    result.brand = {SignIn::padding, y, inner, SignIn::brandHeight};
    y += SignIn::brandHeight + SignIn::gap;
    if (token) {
      result.token = {SignIn::padding, y, inner, SignIn::tokenBodyHeight};
      y += SignIn::tokenBodyHeight;
    } else if (loading) {
      result.details = {SignIn::padding, y, inner, SignIn::rowHeight};
      y += SignIn::rowHeight;
    } else {
      const float qrSide = std::min(SignIn::qrSize, inner);
      result.qr = {(cardWidth - qrSide) / 2, y, qrSide, qrSide};
      result.details = {SignIn::padding, y + qrSide + SignIn::gap, inner, std::max(SignIn::rowHeight, detailHeight)};
      y = result.details.y + result.details.height;
      result.separator = {SignIn::padding, y + SignIn::detailGap, inner, SignIn::sectionHeight};
      y = result.separator.y + result.separator.height;
      result.browser = {SignIn::padding, y, inner, SignIn::actionHeight};
      y += SignIn::actionHeight;
    }
    result.status = {SignIn::padding, y + SignIn::detailGap, inner, statusHeight};
    y = result.status.y + statusHeight;
    result.footer = {SignIn::padding, y + SignIn::detailGap, inner, SignIn::footerHeight};
    y = result.footer.y + result.footer.height + SignIn::padding;
    result.contentHeight = y;
    result.maximumScroll = std::max(0.0F, y - result.viewport.height);
    result.card = {
        (result.viewport.width - cardWidth) / 2, std::max(0.0F, (result.viewport.height - y) / 2), cardWidth, y
    };
    return result;
  }
  inline Frame embedRemoveFrame(const Frame& embed) {
    return {embed.x + embed.width + Embed::removeGap, embed.y, Embed::removeSize, Embed::removeSize};
  }
  inline float embedContentWidth(float width) { return std::max(0.0F, width - Embed::removeSize - Embed::removeGap); }
  struct EmbedRemoval {
    static constexpr float maximumWidth = Embed::maximumWidth + Style::spaceXl * 2;
    static constexpr float padding = Style::spaceXl;
    static constexpr float gap = Style::spaceMd;
    static constexpr float footerGap = Style::spaceGroup;
    static constexpr float buttonHeight = Style::spaceSection;
    float title, description, hint, error;
    Frame dialog, cancel, remove;
  };
  struct MessageSecurityFrames {
    Frame dialog, title, description, open, resume, close;
  };
  inline MessageSecurityFrames messageSecurityLayout(float width, float height) {
    const float padding = Style::spaceXl;
    const float w = std::min(Style::embedMaximumWidth, width - padding * 2);
    const float h = std::min(Style::spaceGroup * 8, height - Window::titlebarHeight - padding * 2);
    const float x = (width - w) / 2, y = Window::titlebarHeight + (height - Window::titlebarHeight - h) / 2;
    const float footer = y + h - padding - Style::controlHeight;
    const float cell = (w - padding * 2 - Style::spaceSm) / 2;
    const float bodyTop = y + padding + Style::controlHeight;
    return {
        {x, y, w, h},
        {x + padding, y + padding, w - padding * 2 - Style::spaceXl, Style::spaceWide},
        {x + padding, bodyTop, w - padding * 2, footer - bodyTop - Style::spaceMd},
        {x + padding, footer, cell, Style::controlHeight},
        {x + padding + cell + Style::spaceSm, footer, cell, Style::controlHeight},
        {x + w - padding - Style::spaceXl, y + padding, Style::spaceXl, Style::spaceXl}
    };
  }
  inline EmbedRemoval embedRemovalLayout(
      float width, float height, float titleHeight, float descriptionHeight, float hintHeight, float errorHeight,
      float cancelWidth, float removeWidth
  ) {
    EmbedRemoval result{};
    const float dialogWidth = std::min(EmbedRemoval::maximumWidth, width - Style::space2Xl);
    const float contentWidth = dialogWidth - EmbedRemoval::padding * 2;
    result.title = EmbedRemoval::padding;
    result.description = result.title + titleHeight + EmbedRemoval::gap;
    result.hint = result.description + descriptionHeight + EmbedRemoval::gap;
    result.error = result.hint + hintHeight + EmbedRemoval::gap;
    const float footer = result.error + errorHeight + EmbedRemoval::footerGap;
    const bool stacked = cancelWidth + removeWidth + EmbedRemoval::gap > contentWidth;
    const float dialogHeight = footer
        + EmbedRemoval::buttonHeight * (stacked ? 2 : 1)
        + (stacked ? EmbedRemoval::gap : 0)
        + EmbedRemoval::padding;
    result.dialog = {
        (width - dialogWidth) / 2, std::max(Window::titlebarHeight + Style::spaceSm, (height - dialogHeight) / 2),
        dialogWidth, dialogHeight
    };
    result.remove = {
        dialogWidth - EmbedRemoval::padding - (stacked ? contentWidth : removeWidth),
        footer + (stacked ? EmbedRemoval::buttonHeight + EmbedRemoval::gap : 0), stacked ? contentWidth : removeWidth,
        EmbedRemoval::buttonHeight
    };
    result.cancel = {
        stacked ? EmbedRemoval::padding : result.remove.x - EmbedRemoval::gap - cancelWidth, footer,
        stacked ? contentWidth : cancelWidth, EmbedRemoval::buttonHeight
    };
    return result;
  }
  struct AutoModeration {
    static constexpr float avatarSize = Style::space2Xl;
    static constexpr float indent = avatarSize + Style::spaceSm;
    static constexpr float gap = Style::spaceSm;
    static constexpr float bodySize = Style::fontSizeBody;
    static constexpr float detailSize = Style::fontSizeDescription;
    static constexpr float actionSize = Style::fontSizeDetail;
    static constexpr float actionHeight = Style::spaceXl;
    static constexpr float actionPadding = Style::spaceXs;
    static constexpr float actionGap = Style::spaceMd;
    static constexpr float actionGlyph = Style::baseGlyphSize;
  };
  struct AutoModerationActions {
    std::array<Frame, 3> controls;
    float height;
  };
  inline AutoModerationActions autoModerationActions(float width, const std::array<float, 3>& captions) {
    AutoModerationActions result{};
    float x = 0, y = 0;
    for (std::size_t i = 0; i < captions.size(); ++i) {
      const float controlWidth = std::min(
          width,
          captions[i] + AutoModeration::actionPadding * 2 + (i == 0 ? AutoModeration::actionGlyph + Style::spaceXs : 0)
      );
      if (x > 0 && x + controlWidth > width) {
        x = 0;
        y += AutoModeration::actionHeight;
      }
      result.controls[i] = {x, y, controlWidth, AutoModeration::actionHeight};
      x += controlWidth + AutoModeration::actionGap;
    }
    result.height = y + AutoModeration::actionHeight;
    return result;
  }
  struct Tooltip {
    static constexpr float maximumWidth = 480;
    static constexpr float horizontalPadding = Style::spaceDense;
    static constexpr float verticalPadding = Style::spaceSm;
    static constexpr float top = Window::titlebarHeight + Style::spaceXs;
    static constexpr float belowAnchor = 38;
  };
  struct ForwardDialog {
    static constexpr float maximumWidth = Style::embedMaximumWidth + Style::spaceGroup;
    static constexpr float maximumHeight = Style::profileCardWidth * 2 + Style::spaceGroup;
    static constexpr float padding = Style::spaceLg;
    static constexpr float heading = Style::controlHeight + Style::spaceXl;
    static constexpr float rowHeight = Style::controlHeightLg + Style::spaceMd;
    static constexpr float avatar = Style::space2Xl;
    static constexpr float previewHeight = Style::controlHeightLg;
    static constexpr float errorHeight = Style::fontSizeDescription * 2 + Style::spaceMd;
    static constexpr float footer = previewHeight + Style::controlHeightLg + errorHeight + padding * 2;
  };
  struct Cosmetics {
    static Frame profileFrameBody(const Frame& bounds, float overflowHorizontal) {
      return {bounds.x - overflowHorizontal, bounds.y, bounds.width + overflowHorizontal * 2, bounds.height};
    }
    static Frame profileFrameOuter(const Frame& body, float overflowTop, float overflowBottom) {
      return {body.x, body.y - overflowTop, body.width, body.height + overflowTop + overflowBottom};
    }
    static bool responsiveFrameRail(const Frame& body) {
      return body.height > 0 && body.width / body.height <= Style::profileFrameResponsiveAspect;
    }
    static Frame avatarDecoration(float x, float y, float size) {
      const float extent = size * Style::avatarDecorationScale;
      return {x + (size - extent) / 2, y + (size - extent) / 2, extent, extent};
    }
  };
  struct Profile {
    static constexpr float radius = Style::radiusXl + Style::radiusSm;
    static constexpr float width = Style::profileCardWidth;
    static constexpr float inset = 18;
    static constexpr float maximumBioHeight = 63;
    static constexpr float compactHeight = 510;
    static constexpr float compactBannerHeight = 76;
    static constexpr float bannerHeight = 108;
    static constexpr float identityHeight = 112;
    static constexpr float pronounIdentityHeight = 136;
    static constexpr float footerHeight = 70;
    static constexpr float viewportReserve = 64;
    static constexpr float anchorOffset = 96;
    static constexpr float roleChipHeight = 26;
    static constexpr float roleChipStep = 28;
    static constexpr float collapsedRoles = 6;
  };
  struct Settings {
    static constexpr float frameWidth = 1100;
    static constexpr float narrowWidth = 760;
    static constexpr float navigationWidth = 216;
    static constexpr float narrowNavigationWidth = 180;
    static constexpr float navigationTop = 124;
    static constexpr float navigationBottom = 78;
    static constexpr float navigationRowHeight = 30;
    static constexpr float navigationHeadingHeight = 26;
    // Native bars expand inward and add hit slop. Keep all of that outside
    // the clipped navigation/content panes, with a stationary visible gap.
    static constexpr float scrollbarWidth = Style::scrollbarWidth;
    static constexpr float scrollbarInwardExtent =
        Style::scrollbarHoverWidth - Style::scrollbarWidth + Style::scrollbarHitSlop;
    static constexpr float scrollbarLane = Style::scrollbarHoverWidth + Style::scrollbarHitSlop + Style::scrollbarGap;
    static constexpr float contentGutter = 28;
    static constexpr float contentInset = Style::cardPadding;
    static constexpr float contentMaximumWidth = 730;
    static constexpr float rightReserve = 68;
    static constexpr float viewportTop = 108;
    static constexpr float actionHeight = 26;
    static constexpr float actionRadius = Style::controlRadius;
    static constexpr float stackThreshold = 420;
    static constexpr float toggleWidth = Style::toggleThumbSizeSm + Style::toggleInsetSm * 2 + Style::toggleTravelSm;
    static constexpr float toggleHeight = Style::toggleThumbSizeSm + Style::toggleInsetSm * 2;
    static constexpr float saveHeight = 48;
    static constexpr float stackedSaveHeight = 82;
  };
  struct SettingsFrame {
    float x, navigationWidth, contentLeft, contentWidth, contentX, innerWidth;
    float navigationContentWidth, navigationScrollbarX, contentScrollbarX;
  };
  inline SettingsFrame settingsFrame(float windowWidth) {
    const float x = std::max(Style::spaceLg, (windowWidth - Settings::frameWidth) / 2);
    const float navigation =
        windowWidth < Settings::narrowWidth ? Settings::narrowNavigationWidth : Settings::navigationWidth;
    const float left = x + navigation + Settings::contentGutter;
    const float width = std::max(
        Settings::narrowNavigationWidth,
        std::min(windowWidth - left - Settings::rightReserve, Settings::contentMaximumWidth)
    );
    const auto viewportWidth = width - Settings::scrollbarLane;
    return {
        x,
        navigation,
        left,
        viewportWidth,
        left + Settings::contentInset,
        viewportWidth - Settings::contentInset * 2,
        navigation - Settings::scrollbarLane,
        x + navigation - Settings::scrollbarWidth,
        left + width - Settings::scrollbarWidth
    };
  }
  struct Picker {
    static constexpr float emojiWidth = 552;
    static constexpr float gifWidth = 440;
    static constexpr float maximumHeight = 520;
    static constexpr float minimumHeight = 240;
    static constexpr float emojiMinimumHeight = 250;
    static constexpr float stickerInfoHeight = 430;
    static constexpr float composerReserve = 64;
    static constexpr float memberBreakpoint = 1000;
    static constexpr float memberWidth = 240;
    static constexpr float searchTop = 52;
    static constexpr float contentTop = 104;
    static constexpr float railWidth = 64;
    static constexpr float railItemSize = 36;
    static constexpr float railStep = 44;
    static constexpr float emojiRowStep = 48;
    static constexpr float emojiCellHeight = 44;
    static constexpr float emojiImageSize = 36;
    static constexpr float favoriteSize = 17;
    static constexpr float gifMinimumTileHeight = 80;
    static constexpr float gifMaximumTileHeight = 220;
    static constexpr float gifFallbackTileHeight = 140;
  };
  struct Expression {
    static constexpr float padding = Style::spaceMd;
    static constexpr float gap = Style::spaceSm;
    static constexpr float preview = Style::spaceSection;
    static constexpr float detailPreview = Style::space2Xl * 2;
    static constexpr float tooltipWidth = Style::spaceGroup * 6;
    static constexpr float detailWidth = Style::spaceGroup * 8;
    static constexpr float tooltipHeight = preview + padding * 2;
    static constexpr float detailHeight = detailPreview + padding * 3 + Style::controlHeightSm;
  };
  inline Frame expressionFrame(Frame anchor, float width, float height, bool detail, float contentHeight = 0) {
    using E = Expression;
    const float cardWidth = std::min(detail ? E::detailWidth : E::tooltipWidth, width - E::padding * 2);
    const float cardHeight = detail ? std::max(E::detailHeight, contentHeight + E::padding * 3 + Style::controlHeightSm)
                                    : std::max(E::tooltipHeight, contentHeight + E::padding * 2);
    const float preferredY = anchor.y - cardHeight - E::gap >= Window::titlebarHeight + E::padding
        ? anchor.y - cardHeight - E::gap
        : anchor.y + anchor.height + E::gap;
    return {
        std::clamp(anchor.x, E::padding, std::max(E::padding, width - cardWidth - E::padding)),
        std::clamp(
            preferredY, Window::titlebarHeight + E::padding,
            std::max(Window::titlebarHeight + E::padding, height - cardHeight - E::padding)
        ),
        cardWidth, cardHeight
    };
  }
  inline Frame pickerFrame(
      float windowWidth, float composerTop, bool members, float desiredWidth,
      float minimumHeight = Picker::minimumHeight, float maximumHeight = Picker::maximumHeight
  ) {
    const float width = std::min(desiredWidth, windowWidth - Style::spaceLg * 2);
    const float height = std::min(maximumHeight, std::max(minimumHeight, composerTop - Picker::composerReserve));
    const float memberReserve = members && windowWidth >= Picker::memberBreakpoint ? Picker::memberWidth : 0;
    const float x = std::clamp(
        windowWidth - memberReserve - width - Style::spaceXl, Style::spaceLg,
        std::max(Style::spaceLg, windowWidth - width - Style::spaceLg)
    );
    const float y = std::max(Window::titlebarHeight + Style::spaceSm, composerTop - height - Style::spaceSm);
    return {x, y, width, height};
  }
  struct Avatar {
    static constexpr float tiny = 20, compact = 24, dm = 28, member = 30, small = 32, account = 34;
    static constexpr float chat = Chat::avatarSize, rail = Style::spaceSection, preview = 56, large = 64;
    static constexpr float request = 72, profile = 84, hero = 96;
  };
  struct DmIdentity {
    static constexpr float textX = Sidebar::railWidth + Style::spaceXl + Avatar::dm + Style::spaceMd;
  };
  struct MemberIdentity {
    static Frame name(float rowY, float width, bool activity) {
      const float left = Style::spaceLg + Avatar::small + Style::spaceMd;
      const float nameHeight = Style::fontSizeCaption + Style::spaceXs;
      const float detailHeight = activity ? Style::fontSizeMini + Style::spaceXs : 0;
      return {
          left, rowY + (Members::rowHitHeight - nameHeight - detailHeight) / 2,
          std::max(0.0F, width - left - Style::spaceLg - Style::spaceXxs), nameHeight
      };
    }
    static Frame activity(float rowY, float width) {
      const auto identity = name(rowY, width, true);
      return {identity.x, identity.y + identity.height, identity.width, Style::fontSizeMini + Style::spaceXs};
    }
  };
  struct DmProfile {
    static constexpr float width = Style::spaceSection * 8;
    static constexpr float inset = Style::spaceLg;
    static constexpr float bannerHeight = Style::spaceGroup * 2;
    static constexpr float avatarSize = Avatar::profile;
    static constexpr float avatarTop = bannerHeight - avatarSize / 2;
    static constexpr float identityTop = avatarTop + avatarSize + Style::spaceLg;
    static constexpr float nameHeight = Style::spaceWide;
    static constexpr float metaHeight = Style::spaceRelaxed;
    static constexpr float statusHeight = Style::spaceXl;
    static constexpr float gap = Style::spaceSm;
    static constexpr float sectionGap = Style::spaceLg;
    static constexpr float footerHeight = Style::controlHeight + inset * 2;
    static constexpr float statusScale = avatarSize / Avatar::rail;
    static constexpr float headerAvatar = Avatar::compact;
    static constexpr float headerGap = Style::spaceSm;
  };
  struct AccountFrame {
    float x, y, width, height, avatarX, avatarY, nameX, nameWidth, settingsX, settingsY, presenceWidth;
    std::array<Frame, 4> voice;
  };
  inline AccountFrame accountFrame(float windowHeight, float sidebarRight) {
    const float x = Floating::inset, y = windowHeight - Sidebar::accountReserve;
    const float width = sidebarRight - x * 2;
    const float avatarX = x + Style::spaceSm;
    const float nameX = avatarX + Avatar::account + Style::spaceSm;
    const float settingsX = x + width - Style::spaceXs - Sidebar::accountSettingsSize;
    const float toggle = Style::controlHeightSm, menu = Style::glyphSizeMedium;
    const float controlsX = settingsX - Style::spaceXs * 2 - (toggle + menu) * 2;
    const float controlsY = y + Sidebar::accountOffset(toggle);
    return {
        x,
        y,
        width,
        Sidebar::accountHeight,
        avatarX,
        y + Sidebar::accountOffset(Avatar::account),
        nameX,
        std::max(0.0F, controlsX - Style::spaceSm - nameX),
        settingsX,
        y + Sidebar::accountOffset(Sidebar::accountSettingsSize),
        controlsX - x,
        {Frame{controlsX, controlsY, toggle, toggle}, Frame{controlsX + toggle, controlsY, menu, toggle},
         Frame{controlsX + toggle + menu + Style::spaceXs, controlsY, toggle, toggle},
         Frame{controlsX + toggle * 2 + menu + Style::spaceXs, controlsY, menu, toggle}}
    };
  }
  struct Voice {
    static constexpr float height = Style::controlHeight + Style::spaceSection + Style::spaceMd;
    static constexpr float reserve = height + Floating::gap;
    static constexpr float padding = Style::spaceSm;
    static constexpr float memberStep = Style::controlHeightSm + Style::spaceXxs;
    static constexpr float memberHeight = Style::controlHeightSm;
    static constexpr float memberAvatar = Avatar::tiny;
    static constexpr float memberSpeakingStroke = Style::borderWidth * 2;
    static constexpr float memberAvatarX = memberSpeakingStroke;
    static constexpr float memberIndent = Sidebar::rowInset * 2 + Sidebar::iconSize;
    static constexpr float memberStatus = Style::baseGlyphSize;
    static constexpr float memberTail = Style::spaceXs;
    static constexpr float membersHeight(std::size_t count) { return count ? count * memberStep + memberTail : 0; }
    static Frame frame(float windowHeight, float sidebarRight) {
      const auto account = accountFrame(windowHeight, sidebarRight);
      return {
          Sidebar::railWidth + Floating::inset, account.y - reserve,
          sidebarRight - Sidebar::railWidth - Floating::inset * 2, height
      };
    }
    static std::array<Frame, 5> controls(const Frame& bar) {
      std::array<Frame, 5> frames;
      const float width =
          std::max(0.0F, (bar.width - padding * 2 - Style::spaceXs * (frames.size() - 2)) / (frames.size() - 1));
      const float y = bar.y + bar.height - padding - Style::controlHeightSm;
      for (std::size_t i = 0; i + 1 < frames.size(); ++i)
        frames[i] = {bar.x + padding + i * (width + Style::spaceXs), y, width, Style::controlHeightSm};
      frames.back() = {
          bar.x + bar.width - padding - Style::controlHeightSm, bar.y + padding, Style::controlHeightSm,
          Style::controlHeightSm
      };
      return frames;
    }
    static Frame connectionIcon(const Frame& bar) {
      return {bar.x + padding, bar.y + padding, Style::controlHeightSm, Style::controlHeightSm};
    }
    static Frame connectionText(const Frame& bar) {
      const auto icon = connectionIcon(bar), disconnect = controls(bar).back();
      const float x = icon.x + icon.width + Style::spaceSm;
      return {x, icon.y, std::max(0.0F, disconnect.x - Style::spaceXs - x), icon.height};
    }
  };
  struct VoiceJoinDialog {
    static constexpr float maximumWidth = Style::signInMaximumWidth;
    static constexpr float padding = Style::spaceLg;
    static constexpr float gap = Style::spaceSm;
    static constexpr float buttonGap = Style::spaceSm;
    static constexpr float closeSize = Style::controlHeightSm;
    static constexpr float buttonHeight = Style::controlHeightSm;
    static constexpr float buttonPadding = Style::spaceLg;
  };
  struct VoiceJoinDialogFrames {
    Frame dialog, title, channel, detail, close, cancel, join;
  };
  inline VoiceJoinDialogFrames voiceJoinDialogFrames(
      float windowWidth, float windowHeight, float width, float titleHeight, float channelHeight, float detailHeight,
      float cancelWidth, float joinWidth
  ) {
    using D = VoiceJoinDialog;
    const float boundedWidth = std::clamp(width, 0.0F, std::min(D::maximumWidth, windowWidth - Style::space2Xl));
    const float contentWidth = std::max(0.0F, boundedWidth - D::padding * 2);
    const float height =
        D::padding * 2 + titleHeight + D::gap + channelHeight + D::gap + detailHeight + D::gap + D::buttonHeight;
    const float x = (windowWidth - boundedWidth) / 2;
    const float y = std::max(Style::windowTitlebarHeight + Style::spaceSm, (windowHeight - height) / 2);
    const float titleY = y + D::padding;
    const float channelY = titleY + titleHeight + D::gap;
    const float detailY = channelY + channelHeight + D::gap;
    const float footerY = detailY + detailHeight + D::gap;
    return {
        {x, y, boundedWidth, height},
        {x + D::padding, titleY, std::max(0.0F, contentWidth - D::closeSize - D::gap), titleHeight},
        {x + D::padding, channelY, contentWidth, channelHeight},
        {x + D::padding, detailY, contentWidth, detailHeight},
        {x + boundedWidth - D::padding - D::closeSize, titleY, D::closeSize, D::closeSize},
        {x + boundedWidth - D::padding - cancelWidth - D::buttonGap - joinWidth, footerY, cancelWidth, D::buttonHeight},
        {x + boundedWidth - D::padding - joinWidth, footerY, joinWidth, D::buttonHeight}
    };
  }
  struct ActivityCard {
    static constexpr float inset = Style::spaceMd;
    static constexpr float gap = Style::spaceSm;
    static constexpr float image = Avatar::large;
    static constexpr float smallImage = Avatar::compact;
    static constexpr float row = Style::fontSizeCaption + Style::spaceXs;
    static constexpr float header = Style::fontSizeDetail + Style::spaceSm;
    static constexpr float progressHeight = Style::spaceXs;
    struct Timeline {
      Frame elapsed, total, track;
      float height = 0;
    };
    static Timeline timeline(Frame bounds, float elapsedWidth, float totalWidth) {
      Timeline result;
      const bool stacked = bounds.width < elapsedWidth + totalWidth + gap * 2 + Style::space2Xl;
      const float clockWidth = std::min(bounds.width / 2, std::max(elapsedWidth, totalWidth));
      result.elapsed = {bounds.x, bounds.y, clockWidth, row};
      result.total = {bounds.x + bounds.width - clockWidth, bounds.y, clockWidth, row};
      result.track = stacked ? Frame{bounds.x, bounds.y + row + gap / 2, bounds.width, progressHeight}
                             : Frame{
                                   bounds.x + elapsedWidth + gap, bounds.y + (row - progressHeight) / 2,
                                   std::max(0.0F, bounds.width - elapsedWidth - totalWidth - gap * 2), progressHeight
                               };
      result.height = stacked ? row + gap + progressHeight : row;
      return result;
    }
    static float height(float contentHeight, std::size_t buttons) {
      return inset * 2
          + header
          + std::max(image, contentHeight)
          + (buttons ? gap + buttons * (Style::controlHeightSm + gap) : 0);
    }
    static float height(std::size_t lines, std::size_t buttons) { return height(lines * row, buttons); }
  };
  struct VoiceMenu {
    Frame panel, viewport, scrollbar, deviceLabel, device, modeLabel, mode, volumeLabel, volume, settings;
    std::array<Frame, 2> separators;
    float contentHeight = 0;
    static VoiceMenu frame(Frame anchor, float windowWidth, float windowHeight, bool input, bool error) {
      VoiceMenu result;
      const float inset = Style::spaceMd, label = Style::fontSizeBody + Style::spaceSm;
      const float width = std::min(Style::profileCardWidth, std::max(0.0F, windowWidth - Style::spaceLg * 2));
      const float inner = std::max(0.0F, width - inset * 2);
      float y = inset;
      result.deviceLabel = {inset, y, inner, label};
      y += label;
      result.device = {inset, y, inner, Style::controlHeightSm};
      y += Style::controlHeightSm + Style::spaceMd;
      if (input) {
        result.modeLabel = {inset, y, inner, label};
        y += label;
        result.mode = {inset, y, inner, Style::controlHeightSm};
        y += Style::controlHeightSm + Style::spaceMd;
      }
      result.separators[0] = {inset, y, inner, Style::borderWidth};
      y += Style::borderWidth + Style::spaceMd;
      result.volumeLabel = {inset, y, inner, label};
      y += label;
      result.volume = {inset, y, inner, Style::controlHeightSm};
      y += Style::controlHeightSm + Style::spaceMd;
      result.separators[1] = {inset, y, inner, Style::borderWidth};
      y += Style::borderWidth + Style::spaceSm;
      result.settings = {inset, y, inner, Style::controlHeight};
      y += Style::controlHeight + inset;
      if (error)
        y += Style::fontSizeCaption * 2 + Style::spaceSm;
      result.contentHeight = y;
      const float top = Window::titlebarHeight + Style::spaceSm;
      const float height = std::min(y, std::max(0.0F, windowHeight - top - Style::spaceSm));
      const float left = std::clamp(
          anchor.x + anchor.width - width, Style::spaceSm,
          std::max(Style::spaceSm, windowWidth - width - Style::spaceSm)
      );
      const float above =
          std::clamp(anchor.y - Style::spaceSm - height, top, std::max(top, windowHeight - height - Style::spaceSm));
      result.panel = result.viewport = {left, above, width, height};
      result.scrollbar = {
          left + width - Style::scrollbarWidth, above + inset, Style::scrollbarWidth, std::max(0.0F, height - inset * 2)
      };
      return result;
    }
  };
  struct Sharing {
    static constexpr float preferredWidth = Style::embedMaximumWidth + Style::spaceSection * 6;
    static constexpr float pickerHeight = Style::spaceGroup * 15;
    static constexpr float viewerHeight = Style::spaceGroup * 15;
    static constexpr float header = Style::controlHeightLg + Style::spaceSm;
    static constexpr float footer = Style::controlHeight + Style::spaceLg * 2;
    static constexpr float row = Style::controlHeightSm + Style::spaceSm;
    static constexpr float previewMaximumHeight = Style::spaceGroup * 3;
    static constexpr float liveWidth = Style::spaceWide + Style::spaceXs;
    static constexpr float liveHeight = Style::fontSizeDetail + Style::spaceSm;
    static Frame liveBadge(float width, float rowY) {
      return {width - liveWidth, rowY + (Voice::memberHeight - liveHeight) / 2, liveWidth, liveHeight};
    }
    static constexpr std::size_t visibleStreams = 8;
    struct PreviewTooltip {
      Frame panel, title, image;
    };
    static PreviewTooltip previewTooltip(float width, float height, Frame anchor) {
      const float margin = Style::spaceSm, padding = Style::spaceMd;
      const float top = Window::titlebarHeight + margin;
      const float titleHeight = Style::fontSizeBody + Style::spaceSm;
      const float availableHeight = std::max(0.0F, height - top - margin);
      const float maximumImageHeight = std::max(0.0F, availableHeight - padding * 2 - titleHeight - Style::spaceSm);
      const float panelWidth = std::min(
          {Style::profileCardWidth + padding * 2, std::max(0.0F, width - margin * 2),
           maximumImageHeight * 16 / 9 + padding * 2}
      );
      const float imageWidth = std::max(0.0F, panelWidth - padding * 2), imageHeight = imageWidth * 9 / 16;
      const float panelHeight = std::min(availableHeight, padding * 2 + titleHeight + Style::spaceSm + imageHeight);
      const float preferredX = anchor.x + anchor.width + margin;
      const float x = std::clamp(
          preferredX + panelWidth <= width - margin ? preferredX : anchor.x - panelWidth - margin, margin,
          std::max(margin, width - panelWidth - margin)
      );
      const float y =
          std::clamp(anchor.y + (anchor.height - panelHeight) / 2, top, std::max(top, height - panelHeight - margin));
      return {
          {x, y, panelWidth, panelHeight},
          {x + padding, y + padding, imageWidth, std::min(titleHeight, std::max(0.0F, panelHeight - padding * 2))},
          {x + padding, y + padding + titleHeight + Style::spaceSm, imageWidth, imageHeight}
      };
    }
    struct Stage {
      Frame video, chat;
    };
    static Stage stage(float left, float right, float height, float chatMinimumHeight = 0) {
      const float top = Window::titlebarHeight + ChannelHeader::height;
      const float width = std::max(0.0F, right - left), available = std::max(0.0F, height - top);
      if (width < Style::profileCardWidth * 2) {
        float videoHeight = std::min(
            std::max(Style::spaceGroup * 4, width * 9 / 16),
            std::min(available / 2, std::max(0.0F, available - chatMinimumHeight))
        );
        if (videoHeight < Style::controlHeightSm * 3 + Style::spaceGroup + Style::spaceMd * 2)
          videoHeight = 0;
        return {{left, top, width, videoHeight}, {left, top + videoHeight, width, available - videoHeight}};
      }
      const float chatWidth = std::min(Style::profileCardWidth, width / 2);
      return {{left, top, width - chatWidth, available}, {right - chatWidth, top, chatWidth, available}};
    }
    struct StageTile {
      Frame title, video, error;
      std::array<Frame, 5> controls;
    };
    static Frame stageArea(Frame frame) {
      return {
          frame.x + Style::spaceMd, frame.y + Style::spaceMd + row, std::max(0.0F, frame.width - Style::spaceMd * 2),
          std::max(0.0F, frame.height - Style::spaceMd * 2 - row)
      };
    }
    static std::size_t stagePageSize(Frame frame) {
      const auto area = stageArea(frame);
      const auto columns = area.width >= Style::profileCardWidth * 2 ? std::size_t{2} : std::size_t{1};
      const float minimumTile = Style::controlHeightSm * 2 + Style::spaceGroup;
      const auto rows = std::max(
          std::size_t{1}, static_cast<std::size_t>((area.height + Style::spaceSm) / (minimumTile + Style::spaceSm))
      );
      return std::min(visibleStreams, columns * rows);
    }
    static StageTile stageTile(Frame area, std::size_t index, std::size_t count, bool multiple = true) {
      const auto columns = count > 1 && area.width >= Style::profileCardWidth * 2 ? std::size_t{2} : std::size_t{1};
      const auto rows = (count + columns - 1) / columns;
      const float gap = Style::spaceSm, w = (area.width - gap * (columns - 1)) / columns,
                  h = std::max(0.0F, (area.height - gap * (rows - 1)) / rows);
      const float x = area.x + (index % columns) * (w + gap), y = area.y + (index / columns) * (h + gap);
      StageTile result{
          {x, y, w, Style::controlHeightSm},
          {x, y + Style::controlHeightSm, w, std::max(0.0F, h - Style::controlHeightSm * 2 - Style::spaceSm)},
          {x + Style::spaceMd, y + Style::controlHeightSm + Style::spaceMd, std::max(0.0F, w - Style::spaceMd * 2),
           Style::fontSizeCaption * 3},
          {}
      };
      result.error.height = std::min(result.error.height, std::max(0.0F, result.video.height - Style::spaceMd * 2));
      const std::size_t first = multiple ? 0 : 1, actions = result.controls.size() - first;
      const float cell = (w - Style::spaceXs * (actions - 1)) / actions;
      for (std::size_t i = first; i < result.controls.size(); ++i)
        result.controls[i] = {
            x + (i - first) * (cell + Style::spaceXs), y + h - Style::controlHeightSm, cell, Style::controlHeightSm
        };
      return result;
    }
    struct Picker {
      Frame sourceTitle, change, preview, settingsTitle, settings, resolutionLabel, rateLabel, contentLabel, hint,
          audioLabel, audio, refresh, audioSettings, status;
      std::array<Frame, 5> resolutions;
      std::array<Frame, 3> rates;
      std::array<Frame, 2> content;
      float bottom = 0;
    };
    static Picker picker(float width, bool status, float availableHeight = 0) {
      Picker result;
      const float titleHeight = Style::fontSizeBody + Style::spaceMd, inset = Style::spaceMd;
      const float smallLabel = Style::fontSizeCaption + Style::spaceSm;
      const float changeWidth = Style::spaceGroup * 2 + Style::spaceMd;
      result.sourceTitle = {0, 0, width - changeWidth - Style::spaceSm, titleHeight};
      result.change = {width - changeWidth, 0, changeWidth, titleHeight};
      result.preview = {0, titleHeight, width, std::min(Style::spaceGroup * 5, width * 9 / 16)};
      if (availableHeight > 0) {
        const auto base = picker(width, false);
        result.preview.height = std::max(
            std::min(result.preview.height, Style::spaceGroup * 2),
            result.preview.height - std::max(0.0F, base.bottom - availableHeight)
        );
      }
      float y = titleHeight + result.preview.height + Style::spaceLg;
      result.settingsTitle = {0, y, width, titleHeight};
      y += titleHeight;
      const float top = y, inner = std::max(0.0F, width - inset * 2);
      const bool split = inner >= Style::embedMaximumWidth;
      const float column = split ? (inner - Style::spaceMd) / 2 : inner;
      y += inset;
      result.resolutionLabel = {inset, y, column, smallLabel};
      result.rateLabel = {split ? inset + column + Style::spaceMd : inset, y, column, smallLabel};
      y += smallLabel;
      const float preset = (column - Style::borderWidth * (result.resolutions.size() - 1)) / result.resolutions.size();
      for (std::size_t i = 0; i < result.resolutions.size(); ++i)
        result.resolutions[i] = {inset + i * (preset + Style::borderWidth), y, preset, Style::controlHeightSm};
      if (!split) {
        y += row;
        result.rateLabel.y = y;
        y += smallLabel;
      }
      const float rate = (column - Style::borderWidth * (result.rates.size() - 1)) / result.rates.size();
      for (std::size_t i = 0; i < result.rates.size(); ++i)
        result.rates[i] = {result.rateLabel.x + i * (rate + Style::borderWidth), y, rate, Style::controlHeightSm};
      y += row;
      result.contentLabel = {inset, y, inner, smallLabel};
      y += smallLabel;
      const float half = (inner - Style::borderWidth) / 2;
      result.content = {
          Frame{inset, y, half, Style::controlHeightSm},
          Frame{inset + half + Style::borderWidth, y, half, Style::controlHeightSm}
      };
      y += row;
      result.hint = {inset, y, inner, Style::fontSizeCaption * 2};
      y += result.hint.height + Style::spaceSm;
      result.audioLabel = {inset, y, inner, smallLabel};
      y += smallLabel;
      result.audio = {inset, y, inner, Style::controlHeight};
      y += Style::controlHeight + Style::spaceSm;
      result.refresh = {inset, y, half, Style::controlHeightSm};
      result.audioSettings = {inset + half + Style::borderWidth, y, half, Style::controlHeightSm};
      y += Style::controlHeightSm + inset;
      result.settings = {0, top, width, y - top};
      if (status) {
        y += Style::spaceSm;
        result.status = {0, y, width, Style::fontSizeCaption * 3};
        y += result.status.height;
      }
      result.bottom = y;
      return result;
    }
    static Frame pickerOverflow(Frame modal) {
      return {
          modal.x + modal.width - Style::spaceSm - Style::controlHeightSm * 2 - Style::spaceXs,
          modal.y + Style::spaceSm, Style::controlHeightSm, Style::controlHeightSm
      };
    }
    struct Menu {
      Frame panel, viewport;
      float contentHeight = 0;
    };
    static Menu menu(Frame anchor, std::size_t count, float windowWidth, float windowHeight, bool matchAnchor) {
      const float margin = Style::spaceSm, padding = Style::spaceXs;
      const float top = Window::titlebarHeight + margin;
      const float maximumWidth = std::max(0.0F, windowWidth - margin * 2);
      const float width = std::min(matchAnchor ? anchor.width : Style::profileCardWidth, maximumWidth);
      const float content = count * Style::controlHeightSm;
      const float below = anchor.y + anchor.height + Style::spaceXs;
      const float belowRoom = std::max(0.0F, windowHeight - margin - below);
      const float aboveRoom = std::max(0.0F, anchor.y - Style::spaceXs - top);
      const float desired = std::min(content + padding * 2, Style::spaceGroup * 5);
      const bool down = belowRoom >= desired || belowRoom >= aboveRoom;
      const float height = std::min(desired, down ? belowRoom : aboveRoom);
      const float x = std::clamp(
          matchAnchor ? anchor.x : anchor.x + anchor.width - width, margin,
          std::max(margin, windowWidth - margin - width)
      );
      const float y = down ? below : anchor.y - Style::spaceXs - height;
      return {
          {x, y, width, height},
          {x + padding, y + padding, std::max(0.0F, width - padding * 2), std::max(0.0F, height - padding * 2)},
          content
      };
    }
    static Frame menuRow(const Menu& menu, std::size_t index, float scroll) {
      return {0, index * Style::controlHeightSm - scroll, menu.viewport.width, Style::controlHeightSm};
    }
    struct SelfPreview {
      Frame card, title, close, video, detail;
      std::array<Frame, 4> controls;
    };
    static Frame selfPreviewArea(float left, float right, float bottom) {
      const float margin = Style::spaceMd;
      const float top = Window::titlebarHeight + ChannelHeader::height + margin;
      return {left + margin, top, std::max(0.0F, right - left - margin * 2), std::max(0.0F, bottom - top - margin)};
    }
    static SelfPreview selfPreview(float left, float right, float bottom, float horizontal = 1, float vertical = 1) {
      const float margin = Style::spaceMd;
      const auto area = selfPreviewArea(left, right, bottom);
      const float fixedHeight = margin * 4 + Style::controlHeightSm * 2 + Style::fontSizeCaption;
      if (area.height <= fixedHeight || area.width <= margin * 2 + Style::controlHeightSm)
        return {};
      const float width =
          std::min({Style::profileCardWidth, area.width, (area.height - fixedHeight) * 16 / 9 + margin * 2});
      const float minimumWidth = Style::glyphSizeMedium * SelfPreview{}.controls.size()
          + Style::spaceXs * (SelfPreview{}.controls.size() - 1)
          + margin * 2;
      if (width < minimumWidth)
        return {};
      const float inner = std::max(0.0F, width - margin * 2), videoHeight = inner * 9 / 16;
      const float height = fixedHeight + videoHeight;
      const float x = area.x + std::max(0.0F, area.width - width) * std::clamp(horizontal, 0.0F, 1.0F),
                  y = area.y + std::max(0.0F, area.height - height) * std::clamp(vertical, 0.0F, 1.0F);
      SelfPreview result{
          {x, y, width, height},
          {x + margin, y + margin, inner - Style::controlHeightSm, Style::controlHeightSm},
          {x + width - margin - Style::controlHeightSm, y + margin, Style::controlHeightSm, Style::controlHeightSm},
          {x + margin, y + margin + Style::controlHeightSm, inner, videoHeight},
          {x + margin, y + margin * 2 + Style::controlHeightSm + videoHeight, inner, Style::fontSizeCaption},
          {}
      };
      const float cell = (inner - Style::spaceXs * (result.controls.size() - 1)) / result.controls.size();
      for (std::size_t i = 0; i < result.controls.size(); ++i)
        result.controls[i] = {
            x + margin + i * (cell + Style::spaceXs), y + height - margin - Style::controlHeightSm, cell,
            Style::controlHeightSm
        };
      return result;
    }
    static std::array<Frame, 4> popoutControls(float width, float height) {
      std::array<Frame, 4> frames;
      const float cell = (width - Style::spaceLg * 2) / frames.size();
      for (std::size_t i = 0; i < frames.size(); ++i)
        frames[i] = {
            Style::spaceLg + i * cell, height - footer + Style::spaceSm, cell - Style::spaceXs, Style::controlHeight
        };
      return frames;
    }
    static Frame dialog(float width, float height, bool streams = false) {
      const float margin = Style::spaceLg, top = Window::titlebarHeight;
      const float w = std::max(0.0F, std::min(streams ? preferredWidth * 2 : preferredWidth, width - margin * 2));
      const float h = std::max(0.0F, std::min(streams ? viewerHeight : pickerHeight, height - top - margin * 2));
      return {(width - w) / 2, top + (height - top - h) / 2, w, h};
    }
    static Frame body(const Frame& dialog) {
      return {
          dialog.x + Style::spaceLg, dialog.y + header, dialog.width - Style::spaceLg * 2,
          std::max(0.0F, dialog.height - header - footer)
      };
    }
    struct Tile {
      Frame title, video, focus, popout, volumeDown, volumeUp, stop, error;
      float bottom;
    };
    static std::size_t columns(float width, bool focused) {
      return !focused && width >= Style::spaceGroup * 12 ? 2 : 1;
    }
    static Tile tile(float width, float availableHeight, bool focused, std::size_t index, float top) {
      const auto count = columns(width, focused);
      const float cardWidth = (width - Style::spaceMd * (count - 1)) / count;
      const float videoHeight = std::max(
          Style::controlHeight, std::min(cardWidth * 9 / 16, focused ? availableHeight - row * 4 : previewMaximumHeight)
      );
      const float titleHeight = Style::fontSizeBody + Style::spaceMd;
      const float cardHeight =
          titleHeight + videoHeight + Style::spaceSm + row * 2 + Style::fontSizeCaption * 2 + Style::spaceLg;
      const float x = (index % count) * (cardWidth + Style::spaceMd), y = top + (index / count) * cardHeight;
      const float controls = y + titleHeight + videoHeight + Style::spaceSm;
      const float half = (cardWidth - Style::spaceXs) / 2, third = (cardWidth - Style::spaceXs * 2) / 3;
      return {
          {x, y, cardWidth, titleHeight},
          {x, y + titleHeight, cardWidth, videoHeight},
          {x, controls, half, Style::controlHeightSm},
          {x + half + Style::spaceXs, controls, half, Style::controlHeightSm},
          {x, controls + row, third, Style::controlHeightSm},
          {x + third + Style::spaceXs, controls + row, third, Style::controlHeightSm},
          {x + (third + Style::spaceXs) * 2, controls + row, third, Style::controlHeightSm},
          {x, controls + row * 2, cardWidth, Style::fontSizeCaption * 2},
          y + cardHeight
      };
    }
  };
  struct CountBadge {
    static constexpr float height = Style::glyphSizeMedium;
    static constexpr float fontSize = Style::fontSizeDescription;
    static constexpr float padding = Style::spaceDense;
    static constexpr float railHeight = Style::spaceMd + Style::spaceXxs;
    static constexpr float railFontSize = Style::fontSizeDetail;
    static constexpr float railPadding = Style::spaceCompact;
    static constexpr float ring = Style::spaceXxs;
  };
  struct ServerRail {
    static constexpr float iconX = (Sidebar::railWidth - Avatar::rail) / 2;
    static constexpr float homeTop = Window::titlebarHeight + Style::spaceLg;
    static constexpr float logoSize = Avatar::rail - Style::spaceXs * 2;
    static constexpr float logoInset = (Avatar::rail - logoSize) / 2;
    static constexpr float folderSize = Avatar::rail + Style::spaceXs;
    static constexpr float folderX = (Sidebar::railWidth - folderSize) / 2;
    static constexpr float folderAvatarSize = Style::baseGlyphSize;
    static constexpr float folderAvatarStep = folderAvatarSize + Style::spaceXxs;
    static constexpr float folderInset = (folderSize - folderAvatarSize - folderAvatarStep) / 2;
    static constexpr float folderHeaderHeight = Style::space2Xl;
    static constexpr float folderGlyphSize = Style::glyphSizeMedium;
    static constexpr float folderChildStep = Avatar::rail + Style::spaceCompact;
    static constexpr float folderGap = Style::spaceSm;
    static constexpr float dropEdgeFraction = 0.25F;
    static constexpr float dropStroke = Style::borderWidth * 2;
    static constexpr float autoScrollEdge = Avatar::rail / 2;
    static constexpr float autoScrollSpeed = (Avatar::rail + Style::spaceMd) * 1000 / Style::animNormal;
    struct FolderFrame {
      float headerHeight, childrenHeight, height;
    };
    static FolderFrame folderFrame(std::size_t children, float progress) {
      const float p = std::clamp(progress, 0.0F, 1.0F);
      const float header = std::lerp(folderSize, folderHeaderHeight, p);
      const float reveal = children * folderChildStep * p;
      return {header, reveal, header + reveal};
    }
    static constexpr float markerX = Style::spaceSm + Style::spaceXxs;
    static constexpr float badgeRight = iconX + Avatar::rail + CountBadge::ring;
    static constexpr float badgeTop(float height) { return height - CountBadge::railHeight - CountBadge::ring; }
    static constexpr float visibleTop = Window::titlebarHeight + ChannelHeader::height + Style::spaceSm;
    static constexpr float top =
        Window::titlebarHeight + ChannelHeader::height + Style::spaceDense + Style::borderWidth;
    static constexpr float step = Avatar::rail + Style::spaceMd;
    static constexpr float rowHeight = folderSize;
  };
  struct Emoji {
    static constexpr float badge = Style::baseGlyphSize, inlineSize = 22, picker = 36, preview = 32, jumbo = 48;
    static constexpr float pickerFont = 30, previewFont = 27;
  };
  struct Completion {
    static constexpr float rowHeight = 36;
    static constexpr float headingHeight = 32;
    static constexpr float inset = 6;
    static constexpr float footerInset = 6;
    static constexpr float chromeHeight = headingHeight + footerInset;
    static constexpr float maximumHeight = 326;
    static constexpr float minimumHeight = chromeHeight + rowHeight;
    static constexpr float preferredRoom = 180;
    static constexpr float topReserve = 110;
    static constexpr float composerLeadingInset = 46;
    static constexpr float composerExtraWidth = 142;
    static constexpr std::size_t maximumResults = 50;
  };
  struct SlashCommands {
    static constexpr float railWidth = Style::spaceGroup + Style::spaceSm;
    static constexpr float appSize = Style::space2Xl;
    static constexpr float appStep = appSize + Style::spaceMd;
    static constexpr float rowHeight = Style::spaceGroup + Style::spaceMd;
    static constexpr float headerHeight = Style::space2Xl + Style::spaceSm;
    static constexpr float footerHeight = Style::spaceWide;
    static constexpr float maximumHeight = Style::spaceGroup * 9;
    static constexpr float rowInset = Style::spaceMd;
    static constexpr float scrollbarGutter = Style::spaceLg;
    static constexpr float composerHeader = Style::space2Xl + Style::borderWidth;
    static constexpr float composerPadding = Style::spaceMd;
    static constexpr float chipGap = Style::spaceSm;
    static constexpr float chipMaximumWidth = Style::spaceGroup * 5;
    static constexpr float inputMinimumWidth = Style::spaceGroup * 3;
    static constexpr float inputMaximumWidth = Style::spaceGroup * 8;
    static constexpr float inputMaximumHeight = Style::controlHeight * 3;
    static constexpr float maximumComposerBody = Style::spaceGroup * 4;
    static constexpr float feedbackHeight = Style::space2Xl;
    struct ComposerLayout {
      std::vector<Frame> items;
      float height = 0, contentHeight = 0, viewportHeight = 0;
    };
    static ComposerLayout compose(float width, float windowHeight, std::span<const Frame> sizes, bool feedback) {
      ComposerLayout result;
      const float available = std::max(Style::controlHeight, width - composerPadding * 2);
      float x = 0, y = 0, rowHeight = Style::controlHeight;
      std::size_t rowBegin = 0;
      const auto finishRow = [&] {
        for (std::size_t i = rowBegin; i < result.items.size(); ++i)
          result.items[i].y += (rowHeight - result.items[i].height) / 2;
        rowBegin = result.items.size();
      };
      for (const auto& size : sizes) {
        const float itemWidth = std::min(available, size.width);
        if (x && x + itemWidth > available) {
          finishRow();
          x = 0;
          y += rowHeight + chipGap;
          rowHeight = Style::controlHeight;
        }
        result.items.push_back({x, y, itemWidth, size.height});
        x += itemWidth + chipGap;
        rowHeight = std::max(rowHeight, size.height);
      }
      finishRow();
      result.contentHeight = y + rowHeight;
      result.viewportHeight = std::min(result.contentHeight, std::min(maximumComposerBody, windowHeight / 3));
      result.height = composerHeader + composerPadding * 2 + result.viewportHeight + (feedback ? feedbackHeight : 0);
      return result;
    }
    static Frame picker(float x, float composerY, float width, float count) {
      const float room = std::max(0.0F, composerY - Window::titlebarHeight - Style::spaceSm * 2);
      const float height =
          std::min({maximumHeight, room, headerHeight + footerHeight + std::max(1.0F, count) * rowHeight});
      return {x, composerY - height - Style::spaceSm, width, height};
    }
  };
  struct MemberBadge {
    static constexpr float size = Style::baseGlyphSize;
    static constexpr float gap = Style::spaceCompact;
    static constexpr float advance = size + gap;
    static constexpr float minimumNameWidth = Style::spaceSection;
  };
  struct MessageAppBadge {
    static constexpr float height = Style::spaceLg + Style::spaceXxs;
    static constexpr float padding = Style::spaceXs;
    static constexpr float gap = Style::spaceXs;
    static constexpr float fontSize = Style::fontSizeMini;
    static constexpr float radius = Style::radiusSm;
    static constexpr float width(float textWidth) { return textWidth + padding * 2; }
  };
  struct FontPicker {
    static constexpr float preferredWidth = 420;
    static constexpr float maximumViewportHeight = 600;
    static constexpr float chromeHeight = 88;
    static constexpr float rowStep = 30;
    static constexpr float rowHeight = 26;
    static constexpr float listTop = 80;
    static constexpr std::size_t maximumPreparedRows = 25;
    static constexpr std::size_t replayRows = maximumPreparedRows * 2;
  };
  struct ChannelLink {
    static constexpr float padding = Style::spaceXs;
    static constexpr float gap = Style::spaceXs;
    static constexpr float iconExtra = Style::spaceXxs;
    static constexpr float lineExtra = Style::spaceSm;
    static constexpr float breadcrumbMinimumWidth = 180;
    static constexpr float tint = .10F;
    static constexpr float hoverTint = .20F;
    static constexpr float selectionTint = .30F;
  };
} // namespace app::layout
