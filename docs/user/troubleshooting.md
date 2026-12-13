---
title: Troubleshooting
description: Resolve common startup, tray, sign-in, theme and media problems.
---

## The window does not open

- Confirm you are in a Wayland session with working graphics drivers. There is
  no X11 window backend.
- If Cressida is in the tray, choose **Open** or launch `cressida` again.
- With `--start-minimized`, allow five seconds for the missing-tray fallback.
- Run `cressida --version` to confirm that the executable can be found.

For an isolated interface check, try `cressida --demo`. It needs a Wayland
compositor but does not need account access.

## Closing the window exits instead of hiding

Cressida needs a compatible tray host to stay reachable after hiding. Enable
your desktop's StatusNotifier-compatible tray support or extension. Without a
host, window close intentionally exits. Tray **Close** always exits.

## Launching again does not focus the client

A repeat launch asks the running client to open and requests desktop activation.
The compositor decides whether to grant focus. Check that both launches use the
same user session and runtime directory, and that you are not passing
`--new-instance` or `-n`.

Do not delete runtime coordination files while an instance is running. Quit it
normally before investigating leftover files.

## Sign-in is not remembered

Check that a Secret Service provider is running and unlocked. GNOME Keyring or
KeePassXC with Secret Service enabled can provide it. Installing `libsecret`
alone is insufficient. See [Sign in](sign-in.md).

If the browser does not open for sign-in or links, check your default browser
and `xdg-open` installation.

## System colors do not change

Select **System** under Appearance. Fixed Light or Dark choices override the
desktop preference. Ensure an XDG desktop portal with a working Settings backend
is available. An absent or unknown desktop preference falls back to dark.

## A custom theme does not load

Open **Cressida > Themes** and read the reported error. Check the filename,
`version = 1`, both light and dark variants, and every required color. Unknown
keys are rejected. The last valid version remains active during invalid edits.
Use the [complete starter](custom-themes.md#complete-starter) to compare.

## Input-method text does not compose

Confirm that your input-method service is running, its language engine is
installed and selected, and composition works in another native Wayland app.
Cressida needs your compositor's text-input-v3 support and a working connection
between the compositor and input method.

For Fcitx 5, follow its
[Wayland setup guidance](https://fcitx-im.org/wiki/Using_Fcitx_5_on_Wayland). On
KDE Plasma, choose **Fcitx 5** under **Virtual Keyboard** in System Settings.
`GTK_IM_MODULE`, `QT_IM_MODULE` and `XMODIFIERS` configure other toolkits or
X11; they do not enable Cressida's native Wayland connection.

If candidates appear in the wrong place or do not appear, check the input
method's desktop integration as well as its engine configuration. Candidate
windows are supplied by that integration. The official
[Fcitx troubleshooting guide](https://fcitx-im.org/wiki/Troubleshooting)
explains how to check the service and installed engines.

When reporting a problem, include your compositor, input method and engine
versions, the affected field and a short example of the keys typed and expected
text. Use synthetic text rather than a private conversation or password.

## Account restrictions or security checks

If a message send requires a security check, Cressida pauses sending in that
conversation. The failed message shows **Security check required** and a
**Review check** button. A challenge in one DM does not pause ordinary sends in
other DMs or server channels. Account-wide verification or messaging
restrictions still apply across conversations.

Cressida cannot display or solve the CAPTCHA itself. **Review check** explains
this limitation and provides **Open official website**. Complete any check
offered there. If no check appears, complete the action in the official client;
opening the website does not guarantee that a challenge will be shown or
cleared. After completing the check, **Resume sending** clears only this
conversation's local challenge pause. It does not remove account restrictions or
resend failed messages. Use **Restore** to recover the message and send it
manually.

For other account verification or restrictions, complete the requested check or
review **Account Standing** in the official app, then reconnect Cressida. Join
restrictions and security checks pause both invite joins and public-server
joins. Reconnecting resets Cressida's local pause; it does not remove a
restriction on the account.

Queued actions that are stopped show an error. Cressida does not automatically
repeat them after the restriction clears. Check whether a message arrived before
using **Restore** to put a failed message back in an empty composer.

A rate-limit response pauses requests for the service's indicated duration. Long
waits return an error so other work can continue. Wait before trying again.

These controls do not remove account violations or establish why an account was
flagged. Include the exact warning and the action immediately before it when
reporting a problem. Never share account tokens, challenge data or private
message contents.

## Media or emoji do not display correctly

- Install a color emoji font and check your Fontconfig setup.
- Keep the complete Cressida assets directory with the executable.
- For video playback, check that the package's FFmpeg includes the decoder for
  your clip. If videos with audio fail to play, check that PulseAudio or
  PipeWire's PulseAudio-compatible service is running.
- For saving images, check that your desktop portal's FileChooser backend works.

If native playback fails, include the error shown in the player and any nearby
`playback` log lines when reporting it. Those logs can help identify whether the
problem occurred while reading, decoding, or playing the file.

## Voice does not connect or has no audio

Check that PulseAudio or PipeWire's PulseAudio-compatible service is running.
Open **Voice & Video**, use **Refresh devices** and select a working input and
output. Disconnect before using **Start test** to check your microphone locally.

Confirm that your microphone is not muted and that you are not deafened. In
voice activity mode, lower the activity threshold if speech does not transmit.
In push-to-talk mode, hold the focused shortcut while Cressida has keyboard
focus or enable
[global voice shortcuts](keyboard-shortcuts.md#global-voice-shortcuts). Server
permissions or a server mute can also prevent speaking.

If a global shortcut does nothing, check **Keybinds** for the assignment your
desktop accepted. Assign a free key if it shows **Unassigned**. If the session
ended or approval was declined, choose **Retry**. If the portal is unavailable,
check that your desktop portal backend supports GlobalShortcuts. The focused
shortcut still works without it.

**Voice connected** with **No other participants** means the channel is ready
and you are alone. Your microphone can show local activity; audio waits for
encrypted group keys before transmission. Correct audio device issues first. If
the voice transport failed, explicitly rejoin. Recoverable Gateway interruptions
retain the current call; a terminal connection failure ends it. See
[Voice chat](voice.md) for the supported call types.

## Screen sharing does not start

Join a voice conversation first. In a server, confirm that you have permission
to share video in the voice channel. The screen sharing button opens your
desktop's source chooser first. Choose a source and wait for the picker with its
preview before selecting **Go live**.

If the desktop chooser does not open, check that session D-Bus and your
compositor's ScreenCast portal backend are available. A portal backend that only
provides file selection is insufficient. If the chooser opens but no preview
arrives, check that PipeWire is running and try another source. If sharing works
but the cursor is missing, your desktop may not support including it in captured
frames. Cressida shows a warning and can continue sharing without the cursor.

A visible preview confirms local capture, not a connection to other viewers.
Check the stream's connection status and any error. **Starting screen share…**
means setup is still pending. After a failure, reopen the sharing settings and
choose **Try again** for an explicit new attempt. Do not infer publication from
the preview or viewer count alone.

For missing application audio, start playback in that application, choose
**Refresh Audio Sources** and check the selection under **Audio Sources**.
**None** sends no application audio. PulseAudio or PipeWire's compatible Pulse
service must be running. Your microphone mute and push-to-talk settings do not
control shared application audio. Deafening silences streams you are watching.

A missing hover thumbnail does not mean a stream is offline. Its owner may hide
previews, your image display preference may disable them, or a preview may not
be available yet. Select **Watch** to request the stream itself.

See [Screen sharing](screen-sharing.md) for quality settings and current limits.

## A source build fails

Use the [build dependency reference](building.md). In particular:

- The compiler **and standard library** must support the required C++23
  features.
- The linked libcurl must provide HTTPS and secure WebSockets (`wss`).
- stb must include `stb_image_resize2.h`; the older resize header is
  insufficient.
- `libzstd` is required for animation frame caching.

## Collect diagnostic logs

Cressida writes diagnostic logs automatically during startup and use. The
current file is `~/.cache/cressida/logs/cressida.log`; `cressida.log.1` contains
the previous rotation. An absolute `XDG_CACHE_HOME` changes the parent cache
location. See [Files and data](files-and-data.md#diagnostic-logs) for retention
and access.

Log files include debug details even when the terminal only shows informational
messages, warnings and errors. To also see debug details in the terminal:

1. Quit the running client using **Close** in its tray menu. If your desktop has
   no tray host, close the window.
2. Start it from a terminal:

   ```sh
   cressida --log-level debug
   ```

3. Reproduce the problem, note the approximate time, then quit normally to flush
   the log before copying it.

Launching again normally focuses the existing client. It does not change that
process's log level. If a separate instance already owns the log file, another
instance reports that it is using terminal logging instead.

Logs cover startup and shutdown, connections, window and desktop services,
credential operations, local state, media failures and cache usage. Network
entries include a local request reference, an action, an anonymized route,
status codes, timing and retry information. They omit message contents,
credentials, request bodies and raw headers.

Voice disconnect records include a local connection number, numeric close and
transport error codes, elapsed time, mute state, heartbeat acknowledgements and
UDP keepalive counters. Voice calls and stream connections have separate
records. These details help distinguish a server close from a network failure;
they do not establish an inactivity timeout. Raw server close reasons are
omitted.

Review logs and terminal captures before sharing them. Terminal startup errors
can contain additional error details. Include only the relevant period and
remove any personal information. Logging does not establish the cause of an
account restriction.

## Report a problem

[Open an issue](https://github.com/Ly-sec/Cressida/issues) with your
distribution, desktop/compositor, installation method, Cressida version, steps
to reproduce and what you expected. Add a screenshot when useful. Remove
personal conversations, account tokens and other credentials from anything you
share.
