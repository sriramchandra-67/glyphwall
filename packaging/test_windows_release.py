"""Exercise the Windows release guardrails without a tag or Windows SDK."""
from pathlib import Path
import json
import os
import tempfile
import unittest
from unittest.mock import patch

import windows_release as release

COMMIT = "a" * 40
OTHER = "b" * 40
GITHUB = {
    "GITHUB_SERVER_URL": "https://github.com",
    "GITHUB_REPOSITORY": "owner/project",
    "GITHUB_RUN_ID": "100",
    "GITHUB_RUN_ATTEMPT": "1",
}


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.build = self.root / "build-windows"
        self.build.mkdir()
        self.lock = self.root / "ucrt64.json"
        self.lock.write_text("{}\n")
        (self.root / "CMakeLists.txt").write_text("project(glyphfall VERSION 1.2.3 LANGUAGES CXX)\n")
        (self.build / "CMakeCache.txt").write_text("CMAKE_PROJECT_VERSION:STATIC=1.2.3\n")
        for name, path in {"ROOT": self.root, "BUILD": self.build, "LOCK": self.lock}.items():
            scope = patch.object(release, name, path)
            scope.start()
            self.addCleanup(scope.stop)

    def test_version_match_with_clean_source(self):
        with patch.object(release, "git", side_effect=[COMMIT, COMMIT, COMMIT, ""]):
            self.assertEqual(release.validate("refs/tags/v1.2.3", COMMIT), ("1.2.3", COMMIT))

    def test_rejects_branch_and_version_mismatch(self):
        for ref in ["refs/heads/main", "refs/tags/v1.2.4", "refs/tags/v1.2.3-preview"]:
            with self.subTest(ref=ref), self.assertRaises(ValueError):
                release.validate(ref, COMMIT)

    def test_rejects_retargeted_tag_and_modified_source(self):
        for calls in [[COMMIT, OTHER], [COMMIT, COMMIT, COMMIT, " M README.md"]]:
            with self.subTest(calls=calls), patch.object(release, "git", side_effect=calls):
                with self.assertRaises(ValueError):
                    release.validate("refs/tags/v1.2.3", COMMIT)

    def test_rejects_wrong_configure_version(self):
        (self.build / "CMakeCache.txt").write_text("CMAKE_PROJECT_VERSION:STATIC=1.2.4\n")
        with self.assertRaisesRegex(ValueError, "Configured version"):
            release.bundle(self.root / "bundle", "1.2.3", COMMIT, "compiler-package", "16.2.0")

    def test_bundle_records_digest_and_build_provenance(self):
        name = "Glyphfall-1.2.3-x64-Setup.exe"
        (self.build / name).write_bytes(b"synthetic installer")
        output = self.root / "bundle"
        with patch.dict(os.environ, GITHUB):
            release.bundle(output, "1.2.3", COMMIT, "compiler-package", "16.2.0")
        provenance = json.loads((output / "provenance.json").read_text())
        digest = release.sha256(output / name)
        self.assertEqual((output / "SHA256SUMS").read_text(), f"{digest}  {name}\n")
        self.assertEqual(provenance["installer_sha256"], digest)
        self.assertEqual(provenance["source_commit"], COMMIT)
        self.assertEqual(provenance["build_run"], "https://github.com/owner/project/actions/runs/100")


if __name__ == "__main__":
    unittest.main()
