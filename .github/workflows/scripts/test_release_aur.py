"""Exercise AUR preparation and version checks without publishing or using credentials."""

import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from release_aur import main, render, should_update, verify


class AurReleaseTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.current = self.root / "current"
        self.candidate = self.root / ".SRCINFO"
        self.checksum = "a" * 64
        self.source = "cressida-0.10.0.tar.xz"
        self.sums = f"{self.checksum}  {self.source}\n".encode()
        self.release = {
            "tag_name": "v0.10.0", "prerelease": False, "draft": False,
            "assets": [
                {"name": self.source, "state": "uploaded", "digest": "sha256:" + self.checksum},
                {"name": "SHA256SUMS", "state": "uploaded",
                 "digest": "sha256:" + hashlib.sha256(self.sums).hexdigest()},
            ],
        }
        self.urlopen = self.enterContext(patch("release_aur.urlopen", side_effect=lambda *a, **k: io.BytesIO(self.sums)))

    def info(self, version, checksum=None, pkgrel=1):
        return (f"pkgbase = cressida\n\tpkgver = {version}\n\tpkgrel = {pkgrel}\n"
                f"\tsha256sums = {checksum or self.checksum}\n\npkgname = cressida\n")

    def test_release_recipe_and_verified_artifact(self):
        recipe, version, digest = render(self.release)
        self.urlopen.assert_called_once_with(
            "https://github.com/Ly-sec/Cressida/releases/download/v0.10.0/SHA256SUMS", timeout=30)
        self.assertIn("pkgname=cressida\npkgver=0.10.0\npkgrel=1\n", recipe)
        self.assertIn(f"sha256sums=('{self.checksum}')", recipe)
        self.assertIn('source=("$url/releases/download/v$pkgver/$pkgname-$pkgver.tar.xz")', recipe)
        self.assertNotIn("SKIP", recipe)
        pkgbuild = self.root / "PKGBUILD"
        pkgbuild.write_text(recipe)
        self.candidate.write_text(self.info(version))
        verify(self.root, recipe, version, digest)
        self.candidate.write_text(self.info("0.11.0"))
        with self.assertRaisesRegex(ValueError, "SRCINFO"):
            verify(self.root, recipe, version, digest)
        pkgbuild.write_text(recipe + "unexpected")
        with self.assertRaisesRegex(ValueError, "PKGBUILD"):
            verify(self.root, recipe, version, digest)

    def test_stale_tag_skips_download_and_build(self):
        with (patch.object(sys, "argv", ["release_aur", "prepare", str(self.root), "--tag", "v0.9.9"]),
              patch("sys.stdin", io.StringIO(json.dumps(self.release))),
              patch("sys.stdout", new_callable=io.StringIO) as output, patch("sys.stderr", io.StringIO())):
            main()
            self.assertEqual(output.getvalue(), "")
        self.urlopen.assert_not_called()
        self.assertFalse((self.root / "PKGBUILD").exists())

    def test_only_stable_completed_releases(self):
        for change in ({"draft": True}, {"prerelease": True}, {"tag_name": "v1.0.0-beta.1"},
                       {"tag_name": "v1.0.0\nother"}, {"assets": []},
                       {"assets": self.release["assets"] * 2}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                render(self.release | change)
        self.release["assets"][0]["state"] = "new"
        with self.assertRaises(ValueError):
            render(self.release)
        self.urlopen.assert_not_called()

    def test_bad_checksums_do_not_generate_a_recipe(self):
        self.sums += b"changed"
        with self.assertRaisesRegex(ValueError, "published digest"):
            render(self.release)
        for sums in (b"", self.sums.replace(b"a" * 64, b"b" * 64), self.sums + b"\n" + self.sums):
            self.sums = sums
            self.release["assets"][1]["digest"] = "sha256:" + hashlib.sha256(sums).hexdigest()
            with self.assertRaisesRegex(ValueError, "source archive"):
                render(self.release)

    def test_only_newer_versions_replace_the_current_package(self):
        self.candidate.write_text(self.info("0.10.0"))
        for version, update in (("0.9.9", True), ("0.10.0", False), ("0.10.1", False)):
            self.current.write_text(self.info(version, pkgrel=3))
            self.assertEqual(should_update(self.current, self.candidate), update)
        self.current.write_text(self.info("0.10.0", "b" * 64))
        with self.assertRaisesRegex(ValueError, "source changed"):
            should_update(self.current, self.candidate)

    def test_invalid_remote_identity_and_versions_fail_closed(self):
        self.candidate.write_text(self.info("0.10.0"))
        base = self.info("0.9.9")
        for text in (base.replace("cressida", "cressida-git"), base + "epoch = 1\n",
                     base + "pkgver = 0.1.0\n", self.info("invalid"), self.info("0.9.9", "SKIP")):
            self.current.write_text(text)
            with self.assertRaises(ValueError):
                should_update(self.current, self.candidate)
        self.current.unlink()
        self.current.symlink_to(self.candidate)
        with self.assertRaises(ValueError):
            should_update(self.current, self.candidate)
