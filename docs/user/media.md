---
title: Images and video
description:
  Send files and images, browse galleries and use the native image and video
  viewers.
---

## Send files and images

Choose **+ > Upload Files** beside the composer to open your desktop file
chooser. The chooser opens as a dialog of the Cressida window where the
desktop supports it. You can also drag local files from your file manager
onto the conversation or composer. Dropping copies them into the draft and
keeps the original files on disk. Neither choosing nor dropping files sends
them.

Documents, archives, audio, video and other nonempty files are supported. A
draft accepts up to ten files with a combined size of 20 MiB. The service may
apply lower account or channel limits. Directories and remote file URLs are not
accepted. The chooser needs a working desktop FileChooser portal; drag and drop
uses native Wayland file offers.

Review staged files before pressing **Send**. Images use thumbnails when a
preview is available; other files show their names. Hover for the full filename
and byte count. Click **×** to remove a file, or click an image thumbnail to
inspect its preview. Existing text, replies and selected stickers stay in the
draft. Changing conversations or losing attachment permission discards an
unfinished selection. Unconfirmed sends offer **Restore** to recover the
original draft and files.

To paste files, copy them in your file manager, focus the composer and press
**Ctrl+V**, or choose **+ > Paste from Clipboard**. Videos, documents and mixed
file selections use the same limits and review flow as the chooser. Pasting
always keeps the original files, including files marked for cutting.

PNG, JPEG and WebP images copied from an image app can also be pasted directly.
Use **Ctrl+Shift+V** or **Paste as plain text** in the composer's right-click
menu to request text instead. Pasting ordinary path text does not upload a file.

Long text can be sent as a generated `message.txt` attachment; see
[Send a message](chat.md#send-a-message). This file counts toward the same
limits.

Apps can also request files through attachment arguments in a
[slash command](slash-commands.md). To record microphone audio, use
[Voice messages](voice-messages.md). Selected audio files remain ordinary
attachments and do not become recorded voice messages.

## Randomize outgoing filenames

Open settings, then **Cressida > General > Uploads** and enable **Randomize
media filenames**. It is off by default and saved per account.

When enabled, supported outgoing media get a random filename. The extension and
media contents stay the same, and a spoiler prefix is preserved. This changes
the upload name, not metadata inside the image or the original file on disk.

## View an image

Click an image to open the viewer. Multiple images in a message use a shared
gallery layout. In the viewer:

- **Left / Right** moves between images.
- **+ / -** zooms in or out; **0** restores 100% zoom.
- **Ctrl+C** copies the current image.
- **Escape** closes the viewer.

Right-click an enlarged image for **Copy Image**, **Save Image**, **Copy Media
Link** and **Open Media Link**. Saving uses your desktop's file selection
service where available. Opening a media link uses your external browser.

For Klipy, Tenor and Giphy GIFs, **Open Media Link** opens the provider's page.
**Copy Media Link** keeps the direct media URL. Other images and clips open
their original media URL; your browser and the server's response determine
whether it displays or downloads that file.

If a JPEG or PNG fails to open, Cressida automatically tries a second decoder on
your device. This can recover images with minor damage, such as a JPEG missing
its end marker. The original file stays unchanged. Some damaged images may still
appear incomplete or fail to load.

## Memory use

Cressida stores larger animation frames with lossless compression, preserving
their resolution, colors and playback timing. Older media is released as the
image caches fill. Revisiting it may download it again. Visible images and local
upload previews stay available.

GIF, animated WebP and GIF-video clips can retain up to 128 MiB of decoded
animation data each. Clips that exceed the memory, frame or decoding-time limits
show a still frame instead of a shortened loop. Several visible animations can
use more memory than the background cache target.

If many images load at once, some may appear a little later to keep memory use
bounded. Their animation data stays intact while they wait.

## Play video

YouTube and other previews without a supported direct video source open in your
browser. Their external-link control shows **Watch in browser** on hover. They
do not play inside Cressida.

Received video attachments can play in the native player. Use its controls to
play, pause, seek, adjust volume, mute or enter its expanded view. Ordinary
videos do not start automatically.

Set **Default video volume** in **Settings > Text & Images** to choose how loud
each new video starts. The slider ranges from 0% (silent) to 100% and starts at
25%. Cressida saves this setting for your account on this device. Adjusting the
volume or muting a video in the player affects only that video.

While the player is active, **Space** toggles playback, **M** toggles mute,
**F** toggles its expanded view or, from the expanded view, its fullscreen
presentation and **Left / Right** seeks. **Escape** steps back out of the
fullscreen presentation, exits the expanded view or closes the player.
Background chat controls stay covered while a media viewer is open.

Video attachment playback is separate from calls. [Voice chat](voice.md) and
experimental [screen sharing](screen-sharing.md) are available. Camera calls are
not supported.
