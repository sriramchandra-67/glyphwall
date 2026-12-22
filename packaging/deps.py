"""Extract hash-pinned MSYS2 UCRT64 packages privately. Python 3.14+."""
import concurrent.futures
import hashlib
import json
import pathlib
import re
import subprocess
import sys
import tarfile

root = pathlib.Path("build-deps")
root.mkdir(exist_ok=True)
lock = pathlib.Path("packaging/ucrt64.json")
prefix = "mingw-w64-ucrt-x86_64-"
base = "https://repo.msys2.org/mingw/ucrt64/"

def download(name, digest=None):
    target = root / name
    if not target.exists() or (digest and hashlib.file_digest(target.open("rb"),"sha256").hexdigest()!=digest):
        subprocess.run(["curl.exe","-fsSL","--retry","3","--retry-all-errors","--max-time","180","-o",target,base+name],check=True)
    if digest and hashlib.file_digest(target.open("rb"),"sha256").hexdigest()!=digest:
        raise ValueError(name)
    return target

def resolve():
    packages = {}
    with tarfile.open(download("ucrt64.db")) as db:
        for file in db:
            if file.name.endswith("/desc"):
                parts = db.extractfile(file).read().decode().strip().split("\n\n")
                fields = {part.splitlines()[0]:part.splitlines()[1:] for part in parts}
                packages[fields["%NAME%"][0]] = fields
    queue = [prefix+x for x in "pkgconf ninja cmake libepoxy nlohmann-json freetype libpng ffmpeg qt6-base qt6-declarative qt6-svg nsis sdl2-compat libgfortran libgomp vulkan-loader".split()]
    seen = set()
    result = {}
    for key in queue:
        if key in seen:
            continue
        seen.add(key)
        if key not in packages:
            print("virtual:",key)
            continue
        fields = packages[key]
        result[fields["%FILENAME%"][0]] = fields["%SHA256SUM%"][0]
        queue.extend(re.split("[<>=]",name)[0] for name in fields.get("%DEPENDS%",[]))
    lock.write_text(json.dumps(result,indent=2)+"\n")

def install(name, archive):
    marker = root/(name+".done")
    if marker.exists():
        return
    with tarfile.open(archive) as package:
        for file in package:
            if file.name.startswith("ucrt64/") and file.isfile():
                package.extract(file,root,filter="data")
    marker.touch()
    print(name,flush=True)

if __name__ == "__main__":
    if "--resolve" in sys.argv:
        resolve()
    packages = json.loads(lock.read_text())
    print(len(packages),flush=True)
    # Download independent archives concurrently, but only one worker may
    # validate and create paths under the shared extraction root at a time.
    # Concurrent tar extraction can race Windows reparse-point checks.
    archives = {}
    with concurrent.futures.ThreadPoolExecutor(12) as workers:
        tasks = {workers.submit(download, name, digest): name
                 for name, digest in packages.items()}
        for task in concurrent.futures.as_completed(tasks):
            name = tasks[task]
            try:
                archives[name] = task.result()
            except Exception as error:
                print("FAILED", name, error, flush=True)
    if len(archives) != len(packages):
        sys.exit(1)
    for name in packages:
        try:
            install(name, archives[name])
        except Exception as error:
            print("FAILED", name, error, flush=True)
            sys.exit(1)
