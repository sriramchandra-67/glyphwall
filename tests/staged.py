"""Exercise an unpacked per-user payload with only Windows system folders on PATH."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import time

stage = Path(sys.argv[1]).resolve()
windows = Path(os.environ["SystemRoot"])
env = {k: v for k, v in os.environ.items() if not k.startswith(("QT_", "QML", "GLYPHFALL_"))}
env["PATH"] = os.pathsep.join(map(str, [windows / "System32", windows]))
env["QT_FORCE_STDERR_LOGGING"] = "1"
photo = Path(__file__).resolve().parents[1] / "examples/media/scarlet.png"
with tempfile.TemporaryDirectory(prefix="Glyphfall 夜 ") as directory:
    env["GF_TEST_HOME"] = directory
    gui = stage / "glyphfall-gui.exe"
    cli = stage / "glyphfall.exe"

    def run(*args):
        subprocess.run(args, cwd=directory, env=env, check=True, timeout=25)

    run(cli, "--version")
    if "--gpu" in sys.argv:
        run(cli, "capture", "--to", photo, "--dir", directory, "--size", "640x360", "--times", "0,5")
        assert (Path(directory) / "000001.png").stat().st_size
    picker = subprocess.Popen([gui, photo], cwd=directory, env=env)
    try:
        time.sleep(4)
        assert picker.poll() is None, picker.returncode
        run(gui)
        run(gui, "--shutdown")
        assert picker.wait(timeout=12) == 0
        assert not (Path(directory) / "session.json").exists()
    finally:
        if picker.poll() is None:
            picker.terminate()
            picker.wait()
    print("Staged launch, singleton and shutdown passed")
