#!/usr/bin/env bash
# Run as root inside a disposable Arch base-devel environment.
set -euo pipefail

output=$(realpath "${1:?Pass the directory containing the rendered PKGBUILD}")
pacman -Syu --needed --noconfirm base-devel namcap desktop-file-utils
useradd -m aurbuild
build_as_user() {
    runuser -u aurbuild -- "$@"
}

# rlottie is only in the AUR. Pin the reviewed recipe and its patches from
# Arch's read-only mirror. makepkg verifies the upstream tarball separately.
if ! pacman -Qq rlottie >/dev/null 2>&1; then
    pacman -S --needed --noconfirm cmake git ninja
    install -d -o aurbuild -g aurbuild /home/aurbuild/rlottie
    cd /home/aurbuild/rlottie
    mirror=https://raw.githubusercontent.com/archlinux/aur/a2626790d5b26b9fde8c6da62c93929e6652fba6
    for file in PKGBUILD 0001-add-missing-include.patch 0002-cmake-3.5.patch; do
        build_as_user curl -fsSL --retry 3 "$mirror/$file" -o "$file"
    done
    build_as_user sha256sum --check <<'SUMS'
f19406daa5fc8f915b8d25889e3ada40a307f05cba7272940958bd624c09121c  PKGBUILD
6dd2d214beecf74347102b0f4481cfc3a4faa5d8a8ac19d4d03a1ddfd0744d00  0001-add-missing-include.patch
42d5b07836d08927bf6a211fd36f1bee7122ccc96ae9ddc47267ebac47d680e2  0002-cmake-3.5.patch
SUMS
    build_as_user makepkg --noconfirm
    pacman -U --noconfirm ./rlottie-0.2-5-x86_64.pkg.tar.zst
fi

install -d -o aurbuild -g aurbuild /home/aurbuild/cressida
cd /home/aurbuild/cressida
install -m644 "$output/PKGBUILD" .
build_as_user makepkg --printsrcinfo > "$output/.SRCINFO"
mapfile -t packages < <(awk '
    $1 ~ /^(depends|makedepends|checkdepends)$/ && $3 != "rlottie" {
        sub(/[<>=].*/, "", $3)
        print $3
    }' "$output/.SRCINFO")
pacman -S --needed --noconfirm -- "${packages[@]}"
build_as_user makepkg --noconfirm --check
build_as_user namcap PKGBUILD ./cressida-*.pkg.tar.zst
pacman -U --noconfirm ./cressida-*.pkg.tar.zst
desktop-file-validate /usr/share/applications/cressida.desktop
cd /tmp
build_as_user cressida --version
build_as_user cressida --help
