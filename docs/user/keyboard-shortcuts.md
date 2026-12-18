---
title: Keyboard shortcuts
description:
  Useful shortcuts for composing messages, completion and media viewing.
---

Shortcuts act on the current field, picker or viewer. An open overlay takes
priority over the chat behind it.

## Window

| Shortcut | Action                                                       |
| -------- | ------------------------------------------------------------ |
| Ctrl+W   | Close the window, the same as its close button.              |
| Ctrl+Q   | Quit Cressida completely, including voice and the tray icon. |

Change these and other application shortcuts under **Keybinds**.

## Chat

| Shortcut    | Action                                                                   |
| ----------- | ------------------------------------------------------------------------ |
| Page Up     | Page the message list toward older messages by one viewport.             |
| Page Down   | Page the message list toward newer messages by one viewport.             |

When the composer holds more text than it can show, Page Up and Page Down page
the draft instead. An open overlay takes priority over the chat.

## Composer

When no control has focus in a chat, pressing a key focuses the composer. Your
first character is included in the draft. Shortcuts, Tab navigation and Escape
keep their usual actions, and open overlays or editors take priority.

| Shortcut                 | Action                                                          |
| ------------------------ | --------------------------------------------------------------- |
| Enter                    | Send the message.                                               |
| Shift+Enter              | Insert a new line.                                              |
| Ctrl+Shift+V             | Paste plain text without creating a link.                       |
| Ctrl+K                   | Insert a link with separate text and address fields.            |
| Ctrl+V                   | Paste text or an available clipboard image.                     |
| Ctrl+A                   | Select text in the active input.                                |
| Ctrl+C / Ctrl+X          | Copy or cut selected input text.                                |
| Ctrl+Z                   | Undo an edit in the input.                                      |
| Ctrl+Shift+Z / Ctrl+Y    | Redo an input edit.                                             |
| Ctrl+B / Ctrl+I / Ctrl+U | Toggle bold, italic or underline on selected draft/editor text. |
| Shift+F10 / Menu         | Open the input editing menu.                                    |
| Escape                   | Cancel a reply, after dismissing any open overlay.              |

## Suggestions and controls

| Shortcut        | Action                                    |
| --------------- | ----------------------------------------- |
| Up / Down       | Move through open completion suggestions. |
| Enter / Tab     | Choose a suggestion without sending.      |
| Escape          | Dismiss completion.                       |
| Tab / Shift+Tab | Move between focusable native controls.   |

## Slash commands

Type `/` at the start of the composer to open the command picker.

| Shortcut     | Action                                         |
| ------------ | ---------------------------------------------- |
| Up / Down    | Highlight a command or argument suggestion.    |
| Left / Right | Switch apps in the command picker.             |
| Enter        | Choose a suggested value, or send the command. |
| Tab          | Add an option, accept a value or move forward. |
| Shift+Tab    | Move to the previous argument.                 |
| Shift+Enter  | Add a line in a text argument.                 |
| Ctrl+Enter   | Send the command from the composer.            |
| Escape       | Dismiss suggestions, then cancel the command.  |

See [Slash commands](slash-commands.md) for app browsing and argument controls.

## Message search

| Shortcut    | Action                                         |
| ----------- | ---------------------------------------------- |
| Ctrl+F      | Open message search.                           |
| Up / Down   | Highlight a search filter or value.            |
| Enter / Tab | Accept the highlighted suggestion.             |
| Enter       | Search when no suggestion is highlighted.      |
| Escape      | Dismiss search suggestions and keep the query. |

See [Search messages](chat.md#search-messages) for filters and examples.

## Inbox

| Shortcut            | Action                                         |
| ------------------- | ---------------------------------------------- |
| Ctrl+I              | Open or close the inbox.                       |
| Left / Right        | Change inbox tabs.                             |
| Up / Down           | Scroll the inbox.                              |
| Page Up / Page Down | Scroll a page.                                 |
| Escape              | Cancel reminder choices, then close the inbox. |

With text selected in the composer or inline editor, **Ctrl+I** applies italic
formatting. Otherwise it opens the inbox.

See [Inbox](inbox.md) for unread conversations, mentions, bookmarks and
reminders.

## Voice chat

| Shortcut         | Action                                          |
| ---------------- | ----------------------------------------------- |
| Ctrl+Shift+Space | Hold to transmit when Push to talk is selected. |

Change this shortcut under **Keybinds**. Switching windows or hiding Cressida
releases the focused shortcut.

### Global voice shortcuts

To use voice controls from another window or the tray, open **Keybinds**, turn
on **Global voice shortcuts** and approve the desktop request. This is off by
default for each account. Your desktop needs the GlobalShortcuts portal and
manages assignments for the application. Check **Desktop assignments** for the
keys it accepted. Choose **Configure** when available or use your desktop's
shortcut settings.

| Action                 | Suggested keys   | Shortcut ID     |
| ---------------------- | ---------------- | --------------- |
| Toggle microphone mute | Ctrl+Shift+M     | `toggle-mute`   |
| Toggle deafen          | Ctrl+Shift+D     | `toggle-deafen` |
| Push to talk           | Ctrl+Shift+Space | `push-to-talk`  |
| Mute microphone        | Unassigned       | `mute`          |
| Unmute microphone      | Unassigned       | `unmute`        |
| Deafen                 | Unassigned       | `deafen`        |
| Undeafen               | Unassigned       | `undeafen`      |
| Disconnect voice       | Unassigned       | `disconnect`    |

Mute controls your microphone. Deafen blocks both input and output and keeps
your microphone mute choice when you undeafen. For push to talk, select **Push
to talk** in [Voice & Video](voice.md) and hold the assigned key during a call.
The focused shortcut and the desktop shortcut are independent.

On Umbriel, run `umbriel global-shortcuts` to see the application ID, active
keys and conflicts. With the shortcut editor installed, run
`umbriel global-shortcuts-configure` to change them. You can also use the IDs
above in your Umbriel configuration. For example, if the application ID is
`cressida`, these bindings give mute and unmute separate keys.

```toml
[global_shortcuts."cressida"]
"mute" = "Ctrl+F9"
"unmute" = "Ctrl+F10"
```

Turning the setting off or signing out ends the shortcut session. Your desktop
may remember previous approvals and assignments.

## Image viewer

| Shortcut     | Action                  |
| ------------ | ----------------------- |
| Left / Right | Previous or next image. |
| + / -        | Zoom in or out.         |
| 0            | Reset zoom to 100%.     |
| Ctrl+C       | Copy the current image. |
| Escape       | Close the viewer.       |

## Video player

| Shortcut     | Action                                       |
| ------------ | -------------------------------------------- |
| Space        | Play or pause.                               |
| Left / Right | Seek backward or forward.                    |
| M            | Mute or unmute.                              |
| F            | Toggle the expanded view.                    |
| Escape       | Leave the expanded view or close the player. |
