"""Stage the x64 Release build in a fresh directory and compile the NSIS installer."""
from pathlib import Path
import argparse
import gzip
import hashlib
import json
import os
import re
import shutil
import subprocess
import tarfile
import tempfile

from windows_release import CACHE_VERSION, one_match, write_source_notice

root = Path(__file__).resolve().parents[1]
build = root / "build-windows"
deps = root / "build-deps"
prefix = deps / "ucrt64"
logs = root / "build-logs"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def deploy():
    for name in ("glyphfall.exe", "glyphfall-gui.exe"):
        shutil.copy2(build / name, stage)
    for directory in ("shaders", "fonts"):
        shutil.copytree(root / directory, stage / directory)
    shutil.copy2("LICENSE", stage)
    shutil.copy2("THIRD_PARTY_NOTICES.md", stage)
    shutil.copytree("packaging/notices", stage / "licenses" / "additional")
    subprocess.run([prefix / "bin/windeployqt.exe", "--release", "--no-translations",
                    "--no-opengl-sw", "--no-system-d3d-compiler", "--no-system-dxc-compiler",
                    "--no-compiler-runtime", "--no-third-party-libraries",
                    "--skip-plugin-types", "qmltooling,generic", "--qmldir", root / "gui",
                    "--dir", stage, stage / "glyphfall-gui.exe"], check=True)
    for file in stage.rglob("*.qmltypes"):
        file.unlink()
    (stage / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\n")
    for name in ("platforms/qwindows.dll", "imageformats/qsvg.dll", "qml/QtQuick/Controls/qmldir"):
        if not (stage / name).is_file():
            raise FileNotFoundError(name)


def deploy_imports():
    import pefile

    available = {p.name.lower(): p for p in (prefix / "bin").glob("*.dll")}
    system = Path(os.environ["SystemRoot"]) / "System32"
    queue = [*stage.rglob("*.dll"), *stage.glob("*.exe")]
    for binary in queue:
        with pefile.PE(str(binary), fast_load=True) as image:
            if image.FILE_HEADER.Machine != 0x8664:
                raise ValueError(binary)
            image.parse_data_directories(directories=[1, 13])
            for entry in [*getattr(image, "DIRECTORY_ENTRY_IMPORT", []),
                          *getattr(image, "DIRECTORY_ENTRY_DELAY_IMPORT", [])]:
                name = entry.dll.decode("ascii").lower()
                if name.startswith(("api-ms-", "ext-ms-")) or (stage / name).exists():
                    continue
                if name in available:
                    source = available[name]
                    target = stage / source.name
                    shutil.copy2(source, target)
                    queue.append(target)
                elif not (system / name).exists():
                    raise FileNotFoundError(f"{binary.name} needs {name}")


def inventory():
    # Map deployed files to the MSYS2 package manifests, including compiler runtimes.
    owners = {}
    packages = {}
    for archive in json.loads(Path("packaging/ucrt64.json").read_text()):
        with tarfile.open(deps / archive, "r|*") as pkg:
            files = info = None
            for member in pkg:
                if member.name == ".PKGINFO":
                    info = pkg.extractfile(member).read().decode()
                    name = re.search(r"(?m)^pkgname = (.+)", info)[1].removeprefix("mingw-w64-ucrt-x86_64-")
                    base = re.search(r"(?m)^pkgbase = (.+)", info)[1]
                    version = re.search(r"(?m)^pkgver = (.+)", info)[1]
                    source = f"https://repo.msys2.org/mingw/sources/{base}-{version}.src.tar.zst"
                    packages[name] = dict(archive=archive, source=source, licenses=re.findall(r"(?m)^license = (.+)", info))
                if member.name == ".MTREE":
                    files = gzip.decompress(pkg.extractfile(member).read()).decode()
                if files and info:
                    for dll in re.findall(r"(?im)^\./ucrt64/(\S+\.dll) ", files):
                        owners[Path(dll).name.lower()] = name
                    break
    used = {"nlohmann-json"}
    inventory = {}
    for binary in sorted(stage.rglob("*.dll")):
        name = owners[binary.name.lower()]
        used.add(name)
        inventory[binary.relative_to(stage).as_posix()] = dict(package=name, sha256=digest(binary))
    for name in sorted(used):
        folder = {"nlohmann-json": "json", "openjpeg2": "openjpeg"}.get(name, name)
        notices = prefix / "share/licenses" / folder
        if notices.is_dir():
            shutil.copytree(notices, stage / "licenses" / name)
    with (stage / "licenses/FFmpeg.txt").open("wb") as ffmpeg_notice:
        subprocess.run([prefix / "bin/ffmpeg.exe", "-hide_banner", "-L"], check=True,
                       stdout=ffmpeg_notice)
    manifest = dict(packages={key: packages[key] for key in sorted(used)}, dlls=inventory)
    (stage / "dependencies.json").write_text(json.dumps(manifest, indent=2))
    print("Runtime DLLs", len(inventory), flush=True)


def installer(version):
    with (logs / "uninstall.nsh").open("w", encoding="utf-8-sig") as stream:
        for file in sorted(stage.rglob("*"), reverse=True):
            operation = "RMDir" if file.is_dir() else "Delete"
            relative = str(file.relative_to(stage)).replace("$", "$$")
            print(f'{operation} "$INSTDIR\\{relative}"', file=stream)
    target = build / f"Glyphfall-{version}-x64-Setup.exe"
    subprocess.run([prefix / "bin/makensis.exe", "-V2", f"-DStage={stage}", f"-DVersion={version}",
                    f"-DOutput={target}", f"-DUninstallList={logs / 'uninstall.nsh'}",
                    root / "packaging/glyphfall.nsi"], check=True)
    print(target, digest(target))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", action="store_true",
                        help="Require a matching GitHub release tag and source commit")
    args = parser.parse_args()
    os.chdir(root)
    cache = (build / "CMakeCache.txt").read_text()
    for setting in ("CMAKE_BUILD_TYPE:STRING=Release", "GLYPHFALL_DIAGNOSTICS:BOOL=OFF"):
        if setting not in cache.splitlines():
            parser.exit(1, "Required build setting: " + setting + "\n")
    version = one_match(CACHE_VERSION, cache, "configured project version")
    logs.mkdir(exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix="stage-", dir=logs))
    try:
        write_source_notice(stage, version, release_build=args.release)
    except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as failure:
        parser.exit(1, f"Windows source notice failed: {failure}\n")
    print("Stage", stage, flush=True)
    deploy()
    deploy_imports()
    inventory()
    installer(version)
