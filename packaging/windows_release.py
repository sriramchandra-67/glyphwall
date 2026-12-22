"""Validate the source for a Windows preview and stage its release bundle."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
LOCK = ROOT / "packaging/ucrt64.json"
BUILD = ROOT / "build-windows"
VERSION = r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
CMAKE_VERSION = re.compile(
    r"(?im)^\s*project\s*\(\s*glyphfall\s+VERSION\s+(" + VERSION + r")(?=\s|\))"
)
CACHE_VERSION = re.compile(r"(?m)^CMAKE_PROJECT_VERSION:STATIC=(" + VERSION + r")$")


def git(*args):
    return subprocess.check_output(("git", *args), cwd=ROOT, text=True).strip()


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def one_match(pattern, text, label):
    matches = re.findall(pattern, text)
    if len(matches) != 1:
        raise ValueError(f"Expected exactly one {label}")
    return matches[0]


def validate(ref, event_sha):
    version = one_match(r"^refs/tags/v(" + VERSION + r")$", ref, "vMAJOR.MINOR.PATCH tag")
    source_version = one_match(CMAKE_VERSION, (ROOT / "CMakeLists.txt").read_text(), "CMake project version")
    if version != source_version:
        raise ValueError(f"Tag v{version} does not match CMake project version {source_version}")
    if not re.fullmatch(r"[0-9a-f]{40}", event_sha):
        raise ValueError("Expected a full GitHub event SHA")
    commit = git("rev-parse", "HEAD")
    for name in (ref, event_sha):
        if git("rev-parse", "--verify", name + "^{commit}") != commit:
            raise ValueError(f"{name} does not resolve to checked-out commit {commit}")
    if git("status", "--porcelain", "--untracked-files=no"):
        raise ValueError("Tracked source files differ from the release commit")
    return version, commit


def bundle(output, version, commit, compiler_package, compiler_version):
    cache_version = one_match(CACHE_VERSION, (BUILD / "CMakeCache.txt").read_text(), "configured project version")
    if cache_version != version:
        raise ValueError(f"Configured version {cache_version} does not match tag version {version}")

    name = f"Glyphfall-{version}-x64-Setup.exe"
    installer = BUILD / name
    if not installer.is_file() or installer.stat().st_size == 0:
        raise ValueError(f"Missing or empty installer: {installer}")
    digest = sha256(installer)
    run_url = f"{os.environ['GITHUB_SERVER_URL']}/{os.environ['GITHUB_REPOSITORY']}/actions/runs/{os.environ['GITHUB_RUN_ID']}"
    provenance = {
        "tag": f"v{version}",
        "version": version,
        "source_commit": commit,
        "build_run": run_url,
        "build_attempt": int(os.environ["GITHUB_RUN_ATTEMPT"]),
        "installer": name,
        "installer_sha256": digest,
        "compiler_package": compiler_package,
        "compiler_version": compiler_version,
        "compiler_archive_sha256": os.environ.get("GCC_ARCHIVE_SHA256"),
        "runner_image": os.environ.get("ImageOS"),
        "runner_image_version": os.environ.get("ImageVersion"),
        "dependency_lock_sha256": sha256(LOCK),
        "signature": "unsigned",
        "validation": "Hosted Windows non-GPU tests only; interactive desktop acceptance is separate.",
    }
    output.mkdir(parents=True, exist_ok=False)
    shutil.copy2(installer, output / name)
    if sha256(output / name) != digest:
        raise ValueError("Staged copy does not match source installer digest")
    (output / "SHA256SUMS").write_text(f"{digest}  {name}\n", encoding="utf-8", newline="\n")
    (output / "provenance.json").write_text(
        json.dumps(provenance, indent=2) + "\n", encoding="utf-8", newline="\n"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    steps = parser.add_subparsers(dest="step", required=True)
    steps.add_parser("verify-tag")
    pack = steps.add_parser("bundle")
    pack.add_argument("--output", type=Path, required=True)
    pack.add_argument("--compiler-package", required=True)
    pack.add_argument("--compiler-version", required=True)
    args = parser.parse_args()
    try:
        version, commit = validate(os.environ["GITHUB_REF"], os.environ["GITHUB_SHA"])
        print(f"Validated v{version} at {commit}")
        if args.step == "bundle":
            bundle(args.output, version, commit, args.compiler_package, args.compiler_version)
        else:
            with Path(os.environ["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as output:
                print(f"version={version}", file=output)
    except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as failure:
        parser.exit(1, f"Windows release validation failed: {failure}\n")


if __name__ == "__main__":
    main()
