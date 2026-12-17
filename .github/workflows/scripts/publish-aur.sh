#!/usr/bin/env bash
set -euo pipefail

: "${AUR_SSH_PRIVATE_KEY:?Configure the dedicated AUR key}"
: "${RELEASE_TAG:?Missing tested release tag}"

umask 077
key=$AUR_SSH_PRIVATE_KEY
unset AUR_SSH_PRIVATE_KEY
private=$(mktemp -d)
trap 'rm -rf -- "$private"' EXIT
printf '%s\n' "$key" > "$private/key"
unset key
# AUR Ed25519 host key, verified against https://aur.archlinux.org/
printf '%s\n' 'aur.archlinux.org ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIEuBKrPzbawxA/k2g6NcyV5jmqwJ2s+zpgZGZ7tpLIcN' > "$private/known_hosts"
export GIT_SSH_COMMAND="ssh -F none -o BatchMode=yes -o IdentitiesOnly=yes -o IdentityAgent=none -o StrictHostKeyChecking=yes -o UserKnownHostsFile=$private/known_hosts -i $private/key"

# Only update an existing package. Never source the remote PKGBUILD.
git clone --single-branch --branch master ssh://aur@aur.archlinux.org/cressida.git "$private/repo"
decision=$(python3 .github/workflows/scripts/release_aur.py compare "$private/repo/.SRCINFO" aur/.SRCINFO)
if [[ "$decision" == skip ]]; then
    echo "The AUR already has this release or a newer version."
    exit 0
fi
[[ "$decision" == update ]]
for file in PKGBUILD .SRCINFO; do
    [[ -f "$private/repo/$file" && ! -L "$private/repo/$file" ]]
    install -m644 "aur/$file" "$private/repo/$file"
done
cd "$private/repo"
git add -- PKGBUILD .SRCINFO
git -c 'user.name=github-actions[bot]' -c 'user.email=41898282+github-actions[bot]@users.noreply.github.com' \
    commit -m "build(aur): update cressida to $RELEASE_TAG"
git push origin HEAD:master
