#include "app/unread_timeline.h"

#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>

int main() {
  auto require = [](bool value, const char* message) {
    if (!value)
      throw std::runtime_error(message);
  };
  try {
    app::UnreadTimeline timeline;
    std::vector<api::Message> messages(4);
    for (std::size_t i = 0; i < messages.size(); ++i)
      messages[i].id = std::to_string(98 + i);
    timeline.open("10");
    require(timeline.waiting() && timeline.positionPending(), "Wait for READY before positioning or acknowledging");
    timeline.snapshot({{"10", {"99", "101"}}, {"20", {"100", "101"}}});
    require(!timeline.waiting() && timeline.first(messages) == 2, "Import numeric read cursors across digit lengths");
    messages[2].flags = 64;
    require(timeline.first(messages) == 3, "Ephemeral messages cannot become the public unread boundary");
    messages[2].flags = 0;
    require(!timeline.estimated(messages), "A loaded read boundary gives an exact loaded unread count");
    timeline.positioned();
    timeline.acknowledged("10", "100");
    require(timeline.first(messages) == 3, "A partial acknowledgement advances the divider");
    timeline.snapshot({{"10", {"99", "101"}}});
    require(timeline.first(messages) == 3, "A stale server snapshot cannot undo a local read");
    timeline.acknowledged("10", "101");
    require(!timeline.unread() && !timeline.first(messages), "Catching up clears both banner and divider immediately");
    timeline.snapshot({{"10", {"99", "101"}}});
    timeline.open("10");
    require(!timeline.unread(), "Reopening or scrolling back cannot resurrect read messages");
    messages.push_back({.id = "102"});
    timeline.snapshot({{"10", {"99", "102"}}});
    require(timeline.first(messages) == 4, "A newer arrival starts a fresh unread batch after the local read cursor");
    timeline.snapshot({{"10", {"100", "102"}}}, "10");
    require(timeline.first(messages) == 3, "Explicit manual mark-unread can rewind local state");
    timeline.snapshot({{"10", {"101", "102"}}});
    require(timeline.first(messages) == 4, "Another device's partial read moves the boundary forward");
    messages.pop_back();
    require(timeline.unread() && !timeline.first(messages), "An unloaded new message still retains its unread banner");
    timeline.snapshot({});
    require(
        !timeline.unread() && !timeline.first(messages),
        "A complete other-device acknowledgement clears both indicators"
    );
    timeline.snapshot({{"20", {"99", "101"}}});
    timeline.open("20");
    require(timeline.first(messages) == 2, "Navigation uses the selected channel's current cursor");
    messages.erase(messages.begin() + 2);
    require(timeline.first(messages) == 2, "Deleting the first unread row advances to the next loaded row");
    timeline.snapshot({{"20", {"2", "101"}}});
    require(timeline.first(messages) == 0 && timeline.estimated(messages), "Truncated history reports a lower bound");
    timeline.snapshot({{"20", {"", "101"}}});
    require(
        timeline.first(messages) == 0 && timeline.estimated(messages),
        "Never-read history starts at the first loaded row"
    );
    timeline.acknowledged("20", "101");
    timeline.failed("20", "100");
    require(!timeline.unread(), "A stale failed request cannot undo a newer acknowledgement");
    timeline.failed("20", "101");
    require(timeline.unread(), "A failed acknowledgement restores unread indicators for explicit retry");
    timeline.acknowledged("20", "101");
    timeline.snapshot({{"20", {"99", "101"}}}, "reset");
    require(timeline.unread(), "A fresh READY is authoritative after reconnect");
    timeline.snapshot({{"20", {"99", "101", 12}}}, "reset");
    require(timeline.mentions("20") == 12, "Channel badge imports the authoritative mention count");
    timeline.acknowledged("20", "101");
    require(timeline.mentions("20") == 0, "Local reads clear badge counts immediately");
    timeline.snapshot({{"20", {"99", "102", 13, {"102"}}}});
    require(timeline.mentions("20") == 1, "New live ping cannot resurrect locally read imported mentions");
    timeline.snapshot({{"20", {"99", "103", 13, {"102"}}}});
    require(timeline.mentions("20") == 1, "Ordinary arrivals do not change the mention badge");
    timeline.snapshot({{"20", {"101", "103", 1, {"102"}}}});
    require(timeline.mentions("20") == 1, "Server confirmation reconciles a pending local ACK");
    timeline.acknowledged("20", "103");
    timeline.failed("20", "103");
    require(timeline.mentions("20") == 1, "Failed ACK restores the count along with the unread indicators");
    timeline.snapshot({{"20", {"99", "103", 4}}}, "20");
    require(timeline.mentions("20") == 4, "Manual unread rewind restores authoritative badge counts");
    timeline.reset();
    require(!timeline.unread() && !timeline.first(messages), "Account reset drops all read state");

    using nlohmann::json;
    api::ReadState readState;
    const auto channel = json::array({{{"id", "10"}, {"last_message_id", "202"}}});
    readState.ready(json{{"private_channels", channel}, {"read_state", {{{"id", "10"}, {"last_message_id", "200"}}}}});
    const std::vector<api::Message> latest{
        {.id = "201", .channelId = "10"},
        {.id = "200", .channelId = "10"},
        {.id = "203", .channelId = "10", .flags = 64}
    };
    timeline.open("10");
    timeline.snapshot(readState.unreadCursors());
    timeline.acknowledged("10", "201");
    readState.acknowledge({{"channel_id", "10"}, {"message_id", "201"}, {"mention_count", 0}});
    timeline.snapshot(readState.unreadCursors());
    require(
        timeline.unread() && !timeline.first(latest), "A stale Gateway hint can leave a banner without an unread row"
    );
    const auto staleRevision = readState.historyRevision("10");
    require(!readState.reconcileLatest("10", staleRevision, {}), "An empty page without a known deletion is ambiguous");
    require(readState.reconcileLatest("10", staleRevision, latest), "Latest history corrects a missing public message");
    readState.channels(channel);
    timeline.snapshot(readState.unreadCursors());
    require(!timeline.unread() && !timeline.first(latest), "Reading the actual last message clears the banner");

    const auto beforeArrival = readState.historyRevision("10");
    readState.message({{"channel_id", "10"}, {"id", "204"}, {"author", {{"id", "2"}}}}, "1");
    require(
        !readState.reconcileLatest("10", beforeArrival, latest), "An in-flight history page cannot hide a new arrival"
    );
    timeline.snapshot(readState.unreadCursors());
    require(timeline.unread(), "The newer arrival remains unread");

    const auto beforeDeletion = readState.historyRevision("10");
    readState.removed({{"channel_id", "10"}, {"ids", json::array({"204", "201", "200"})}});
    require(
        !readState.reconcileLatest("10", beforeDeletion, latest), "A pre-deletion page cannot restore deleted messages"
    );
    require(
        readState.reconcileLatest("10", readState.historyRevision("10"), {}),
        "An empty page after a known deletion can clear the obsolete unread cursor"
    );
    require(readState.unreadCursors().empty(), "Deleting the last public messages clears the read cursor and count");

    readState.channels(channel);
    const auto beforeReady = readState.historyRevision("10");
    readState.ready({{"private_channels", channel}});
    require(
        !readState.reconcileLatest("10", beforeReady, latest), "A page from before READY cannot change the new snapshot"
    );
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
