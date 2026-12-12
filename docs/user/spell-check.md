---
title: Spell check
description: Correct spelling in a draft and choose local Hunspell dictionaries.
---

Cressida underlines possible spelling mistakes in red as you type a message or
edit one you sent. Right-click an underlined word and choose a suggestion to
replace just that word. Press **Ctrl+Z** to undo the correction.

- **Ignore Word** skips that spelling for this session.
- **Add to Dictionary** remembers the word for this account on this device. To
  remove a word, choose it under **Settings > Text & Images > Spelling >
  Personal dictionary**. You can save up to 128 words.
- **Spell Check** turns checking on or off for this account.

Checking runs locally. Cressida never sends drafts to a spelling service or
changes words automatically. It skips code, links, mentions, custom emoji and
Markdown markers. Drafts longer than 8,000 UTF-8 bytes are not checked.

## Choose a language

Go to **Settings > Text & Images > Spelling**. By default, Cressida uses one
installed dictionary matching your system language. If none matches and spell
check is on, Cressida automatically downloads one matching dictionary when
available. Choose installed dictionaries under **Add language**. You can select
up to five dictionaries. A word is accepted if any selected dictionary
recognizes it.

Turn off a language to remove it. Remove all selections to return to automatic
language selection.

## Get a dictionary

When no dictionary is active, right-click the composer and select **Choose a
dictionary…**. In **Settings > Text & Images > Spelling**, open **Download
dictionary** and choose your language. For example, choose **English (UK)** for
British spelling. The dictionary becomes available without restarting.

Automatic and manual downloads contact GitHub. Cressida requests the dictionary,
affix rules and license from the
[Hunspell dictionary collection](https://github.com/wooorm/dictionaries). It
verifies the files against a built-in SHA-256 checksum before installing them.
The dictionary works offline after that. If the download fails, select the
language under **Download dictionary** to retry. Turning off **Spell Check**
stops automatic downloads.

Downloaded dictionaries are shared by accounts on this device. Removing a
language from your selections leaves the files in place. To delete a download,
close Cressida and remove its language folder under
`$XDG_DATA_HOME/cressida/dictionaries/` (usually
`~/.local/share/cressida/dictionaries/`). For Flatpak, look under
`~/.var/app/dev.lysec.Cressida/data/cressida/dictionaries/`.

## Install a dictionary yourself

Install a Hunspell dictionary for your language and restart Cressida. For
example, on NixOS you can add `hunspellDicts.en_US` to your system packages for
US English. The Hunspell library alone does not provide any words.

You can also put matching `.aff` and `.dic` files from a trusted source in
`$XDG_DATA_HOME/hunspell/` (usually `~/.local/share/hunspell/`). Both files must
have the same base name, such as `en_US.aff` and `en_US.dic`. For Flatpak, use
`~/.var/app/dev.lysec.Cressida/data/hunspell/` if the dictionary is missing from
the runtime. Cressida also looks in the directories listed in `DICPATH` and in
the `hunspell` subdirectory of each system data directory.
