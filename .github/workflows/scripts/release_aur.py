"""Prepare the stable Arch recipe from a published release and guard AUR updates."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
from urllib.request import urlopen


TEMPLATE = Path(__file__).resolve().parents[3] / "packaging/aur/PKGBUILD.in"
STABLE_VERSION = r"[0-9]+\.[0-9]+\.[0-9]+"
SHA256 = r"[0-9a-f]{64}"
RELEASES = "https://github.com/Ly-sec/Cressida/releases/download"


def digest(release, name):
    assets = [asset for asset in release["assets"] if asset["name"] == name]
    if len(assets) != 1 or assets[0]["state"] != "uploaded":
        raise ValueError(f"Expected one published asset named {name}.")
    value = assets[0].get("digest") or ""
    if not re.fullmatch("sha256:" + SHA256, value):
        raise ValueError(f"Missing SHA-256 for {name}.")
    return value.removeprefix("sha256:")


def render(release):
    tag = release["tag_name"]
    if (release["draft"] is not False or release["prerelease"] is not False
            or not re.fullmatch("v" + STABLE_VERSION, tag)):
        raise ValueError("Expected a published stable release.")
    version = tag[1:]
    name = f"cressida-{version}.tar.xz"
    archive_digest = digest(release, name)
    sums_digest = digest(release, "SHA256SUMS")
    with urlopen(f"{RELEASES}/{tag}/SHA256SUMS", timeout=30) as response:
        sums = response.read()
    if hashlib.sha256(sums).hexdigest() != sums_digest:
        raise ValueError("SHA256SUMS differs from the published digest.")
    entries = [line.split() for line in sums.decode().splitlines() if line.endswith(" " + name)]
    if entries != [[archive_digest, name]]:
        raise ValueError("The source archive digest does not match SHA256SUMS.")
    recipe = TEMPLATE.read_text().replace("@VERSION@", version).replace("@SHA256@", archive_digest)
    return recipe, version, archive_digest


def metadata(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError("Expected a regular .SRCINFO file.")
    fields = {}
    for line in path.read_text().splitlines():
        key, _, value = line.strip().partition(" = ")
        fields.setdefault(key, []).append(value)
    if (fields.get("pkgbase") != ["cressida"] or fields.get("pkgname") != ["cressida"]
            or "epoch" in fields or len(fields.get("pkgver", [])) != 1
            or len(fields.get("sha256sums", [])) != 1):
        raise ValueError("Unexpected stable AUR package metadata.")
    version = fields["pkgver"][0]
    checksum = fields["sha256sums"][0]
    if not re.fullmatch(STABLE_VERSION, version) or not re.fullmatch(SHA256, checksum):
        raise ValueError("Invalid AUR version or source checksum.")
    return tuple(map(int, version.split("."))), checksum


def should_update(current, candidate):
    old, old_digest = metadata(current)
    new, new_digest = metadata(candidate)
    if old == new and old_digest != new_digest:
        raise ValueError("The published source changed for an existing version.")
    return new > old


def verify(directory, recipe, version, checksum):
    pkgbuild = directory / "PKGBUILD"
    if pkgbuild.is_symlink() or pkgbuild.read_text() != recipe:
        raise ValueError("The tested PKGBUILD differs from the release recipe.")
    if metadata(directory / ".SRCINFO") != (tuple(map(int, version.split("."))), checksum):
        raise ValueError("The tested .SRCINFO does not match the release.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    prepare = commands.add_parser("prepare")
    prepare.add_argument("output", type=Path)
    prepare.add_argument("--tag", help="Only prepare this tag if it is still the latest release.")
    prepare.add_argument("--verify", action="store_true", help="Check the tested recipe instead of writing it.")
    compare = commands.add_parser("compare")
    compare.add_argument("current", type=Path)
    compare.add_argument("candidate", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "compare":
            print("update" if should_update(args.current, args.candidate) else "skip")
            return
        release = json.load(sys.stdin)
        if args.tag and release["tag_name"] != args.tag:
            print("A different release is now latest. Skipping AUR update.", file=sys.stderr)
            return
        recipe, version, checksum = render(release)
        if args.verify:
            verify(args.output, recipe, version, checksum)
        else:
            args.output.mkdir(parents=True, exist_ok=True)
            (args.output / "PKGBUILD").write_text(recipe)
        print(release["tag_name"])
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
