#pragma once

#include "app/message_time.h"

namespace app {
  inline constexpr std::chrono::days newMemberDuration{7};
  inline std::optional<std::chrono::sys_time<std::chrono::milliseconds>> newMemberExpiry(
      const std::optional<std::string>& joinedAt,
      std::chrono::sys_time<std::chrono::milliseconds> now =
          std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now())
  ) {
    const auto joined = joinedAt ? messageTime(*joinedAt) : std::nullopt;
    if (!joined || *joined > now || now - *joined >= newMemberDuration)
      return {};
    return *joined + newMemberDuration;
  }
} // namespace app
