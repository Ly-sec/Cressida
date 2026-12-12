---
title: Spell check
description: Correct spelling in a draft and choose local Hunspell dictionaries.
---

Spell check is off by default for each account. To turn it on, right-click the
composer and select **Spell Check**, or go to **Settings > Text & Images >
Spelling**. Automatic dictionary downloads only start when spell check is on.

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

Go to **Settings > Text & Images > Spelling** and open **Spell check language**.
You can choose a language while spell check is off. Cressida saves the choice
for your account and waits until you turn on spell check before downloading
anything.

- **System language** uses one dictionary matching your system language.
- Choose a specific language, such as **English (UK)**, to use it instead.
- After choosing a specific language, use **Add language** to check up to five
  languages together. Cressida accepts a word if any selected dictionary
  recognizes it. Turn off individual languages to remove them.

Choosing a single language or **System language** replaces the current
selection.

## Get a dictionary

When spell check is on, Cressida uses installed dictionaries first. It
automatically fetches a missing system dictionary if available, or any selected
dictionaries marked **(download)**. If no dictionary is active, right-click the
composer and select **Choose a dictionary…** to open settings.

Cressida downloads the dictionary, affix rules and license from the
[Hunspell dictionary collection on GitHub](https://github.com/wooorm/dictionaries).
It verifies the files against a built-in SHA-256 checksum before installing
them. The dictionary works offline without restarting. If a download fails,
choose **Retry**. Turning off **Spell Check** stops downloads.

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
