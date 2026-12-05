---
title: Servers, folders and threads
description:
  Preview invites, join or create servers and organize channels and threads.
---

## Join or create a server

Click the **+** button at the end of the server rail to open **Add a Server**.
Scroll the rail if the button is below your current view.

- Choose **Create My Own** or a starter preset, enter a server name, then choose
  **Create Server**. Starter presets add a small set of text channels and a
  voice channel; you can customize them afterward.
- Choose **Join a Server**, paste an invite link or code, then choose **Preview
  Invite**. Review the server and choose **Join Server** to join explicitly.

Invite links in chat also show a server card when link previews are enabled. The
card shows the server name, available artwork and approximate member and online
counts. **View Invite** opens the native preview without joining. **Go to
Server** opens a server you already belong to. Unavailable previews have an
explicit **Retry Preview** action.

Joined and created servers appear in the rail when the service acknowledges
them. Live membership changes also update the rail when you join or leave in
another client. Temporary server outages do not remove a server from the list.

Some servers require additional verification in the official app. Account
security checks also belong there; see
[Security checks](troubleshooting.md#account-restrictions-or-security-checks).
Take particular care with new server joins and read the
[account-risk notice](faq.md#can-my-account-be-restricted).

## Channels and unread activity

Choose a server from the rail, then a channel from its sidebar. Threads appear
under their parent channel with an L-shaped branch. Forum channels provide a
place to browse posts and their conversations.

Some channels allow you to read without posting. Their composer explains the
missing permission and keeps your draft intact. See
[Read-only channels](chat.md#read-only-channels) for permission loading and live
access changes.

By default, text channels appear before voice and Stage channels within each
category and in the uncategorized list, keeping the server's saved order within
each group.

Unread markers sit inside the channel sidebar. Mention counts appear on rail
icons and folders. Large counts use `99+`; hover a count to see its full value.
Muted channels and categories appear dimmer, while hovered, selected and
mentioned items remain readable. Voice and Stage channels never show an ordinary
unread marker, but mentions in their chat still show a count. Opening a forum or
media channel in a focused window marks its new post activity as read.

Server mute and channel mute work separately. Muting a server hides its ordinary
unread dot in the rail; unread channel names still use the brighter text color.
Mute a channel or category to suppress its ordinary unread styling. Mention
counts remain available when a server or channel is muted.

To turn a mute off, right-click the server, channel or category and choose its
**Unmute** action. Cressida waits for the service to confirm the change. If it
cannot confirm the save, the previous state remains and an error appears.

When unread channels are above or below the visible sidebar, a **NEW UNREAD
MESSAGES** pill appears at that edge. Mentions take priority and show a count,
including mentions in muted channels. Click the pill to reveal the nearest
channel with that activity. This scrolls the sidebar without opening the channel
or marking it as read. Channels hidden by a collapsed category or **Hide Muted**
do not contribute ordinary unread activity.

Unread markers, mention counts, inbox entries, notifications and search
suggestions only include channels you can view. While Cressida is still loading
your server roles, it hides that activity rather than guessing.

Automatic read receipts are grouped while you read active conversations. Local
unread indicators update immediately. Explicit **Mark as Read** actions are sent
immediately.

Click a voice channel to open its chat without joining. Double-click it or use
the phone button in the channel header to start joining, then confirm. The
sidebar provides mute, deafen and disconnect controls. See
[Voice chat](voice.md) for audio settings and current limits.

The member list shows names, avatars, activity summaries and presence
indicators, with role or status group headings. These details update as changes
arrive. Large lists load in sections as you scroll.

Use the header's member-list toggle to show or hide the list. Cressida saves
this choice per account across restarts, separately from the
[DM profile panel](direct-messages.md#read-a-profile-beside-your-chat).

## Use folders

Click a folder to expand or collapse it. An expanded folder keeps its servers
together on a shared background. Folder opening and closing follow the reduced
motion preference.

Right-click a folder and choose **Mark Folder as Read** to clear unread activity
across its servers without opening each one. Large folders are handled in
batches. Mentions that arrive after you click remain unread. If the action
fails, Cressida shows an error so you can try again.

## Rearrange servers

Drag a server or folder in the rail to rearrange it:

- Drop near an item's edge to place it before or after that item.
- Drop a server onto the middle of another server to create a folder.
- Drop a server into a folder to group it there.
- Drag a server outside a folder's group to take it out.
- Drag a folder to move the whole group.

Insertion and highlight feedback show the target. Pause over a closed folder
while dragging to open it. Move toward a scrollable rail's edge to scroll. Press
**Escape** to cancel a drag.

Allow an organization change to finish saving before starting another drag.

## Threads and forum posts

Select a thread beneath its parent or open a forum post to read its
conversation. Available creation and management actions depend on the channel
and your access. Some management features are still incomplete; see
[Current capabilities](faq.md).

Forum cards show the post owner and an opening-message preview. Missing previews
load for visible cards without opening their conversations. If a preview cannot
be read, choose **Retry** on that card. Deleted or inaccessible opening messages
remain unavailable; the post can still be opened when you have access.
