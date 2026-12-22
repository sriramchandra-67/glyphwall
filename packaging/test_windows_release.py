"""Exercise the Windows release guardrails without a tag or Windows SDK."""
from pathlib import Path
import json
import os
import subprocess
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


class SourceNoticeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.stage = self.root / "stage"
        self.stage.mkdir()
        (self.root / "packaging").mkdir()
        self.template = self.root / "packaging/windows-sources.md"
        self.marker = "<!-- Package build provenance -->"
        self.dependency = "https://repo.msys2.org/mingw/sources/mingw-w64-ffmpeg-9.1-3.src.tar.zst"
        self.template.write_bytes((release.ROOT / "packaging/windows-sources.md").read_bytes())
        (self.root / "CMakeLists.txt").write_text("project(glyphfall VERSION 1.2.3 LANGUAGES CXX)\n")
        self.git("init", "--quiet")
        self.git("add", "CMakeLists.txt", "packaging/windows-sources.md")
        self.git("commit", "--quiet", "-m", "Build sources")
        self.git("tag", "v1.2.3")
        self.commit = self.git("rev-parse", "HEAD")
        scope = patch.object(release, "ROOT", self.root)
        scope.start()
        self.addCleanup(scope.stop)
        self.environment = GITHUB | {
            "GITHUB_REPOSITORY": "tetsuyakaito/glyphwall",
            "GITHUB_REF": "refs/tags/v1.2.3",
            "GITHUB_SHA": self.commit,
        }

    def git(self, *args):
        return subprocess.check_output(("git", "-c", "user.name=Test", "-c", "user.email=test@example.com",
                                        "-c", "commit.gpgsign=false", *args), cwd=self.root, text=True).strip()

    def test_stages_validated_tag_and_immutable_source(self):
        with patch.dict(os.environ, self.environment):
            release.write_source_notice(self.stage, "1.2.3", release_build=True)
        notice = (self.stage / self.template.name).read_text(encoding="utf-8")
        project = "https://github.com/tetsuyakaito/glyphwall"
        self.assertIn(f"{project}/releases/tag/v1.2.3", notice)
        self.assertIn(f"{project}/tree/{self.commit}", notice)
        self.assertIn(f"{project}/archive/{self.commit}.tar.gz", notice)
        self.assertIn(self.dependency, notice)
        self.assertNotIn(self.marker, notice)
        self.assertNotIn("v1.0.2", notice)

    def test_local_build_never_claims_release_even_with_ci_environment(self):
        (self.root / "CMakeLists.txt").write_text("local modifications\n")
        with patch.dict(os.environ, self.environment):
            release.write_source_notice(self.stage, "1.2.9")
        notice = (self.stage / self.template.name).read_text(encoding="utf-8")
        self.assertIn("1.2.9", notice)
        self.assertIn("not a verified release", notice)
        self.assertNotIn("/releases/tag/", notice)
        self.assertNotIn(self.commit, notice)
        self.assertIn(self.dependency, notice)

    def test_rejects_unsuitable_release_inputs_before_staging(self):
        self.git("tag", "v0.0.1")
        for version, changes, reason in [
            ("1.2.3", {"GITHUB_SHA": "123"}, "full GitHub event SHA"),
            ("1.2.3", {"GITHUB_REF": "refs/tags/v0.0.1"}, "does not match CMake project version"),
            ("1.2.4", {}, "Configured version"),
            ("1.2.3", {"GITHUB_REPOSITORY": "owner/fork"}, "canonical Glyphwall repository"),
        ]:
            with self.subTest(version=version, changes=changes), patch.dict(os.environ, self.environment | changes):
                with self.assertRaisesRegex(ValueError, reason):
                    release.write_source_notice(self.stage, version, release_build=True)
                self.assertFalse((self.stage / self.template.name).exists())

    def test_release_rejects_dirty_checkout_before_staging(self):
        with self.template.open("a", encoding="utf-8") as template:
            template.write("uncommitted edits\n")
        with patch.dict(os.environ, self.environment), self.assertRaisesRegex(ValueError, "Tracked source files differ"):
            release.write_source_notice(self.stage, "1.2.3", release_build=True)
        self.assertFalse((self.stage / self.template.name).exists())

    def test_broken_template_cannot_stage_a_notice(self):
        for contents in ["no marker", f"{self.marker}\n{self.marker}\n"]:
            with self.subTest(contents=contents):
                self.template.write_text(contents, encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "exactly one.*marker"):
                    release.write_source_notice(self.stage, "1.2.3")
                self.assertFalse((self.stage / self.template.name).exists())


if __name__ == "__main__":
    unittest.main()
