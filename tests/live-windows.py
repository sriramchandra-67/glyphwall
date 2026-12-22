"""Explicit, interactive, primary desktop test. Never run from automated builds."""
from ctypes import byref, c_void_p, create_unicode_buffer, windll, wintypes
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

if len(sys.argv) != 3 or sys.argv[2] != "--change-live-wallpaper":
    raise SystemExit("Requires a CLI executable and --change-live-wallpaper")
exe = Path(sys.argv[1]).resolve()
base = Path(__file__).resolve().parents[1]
folder = Path(tempfile.mkdtemp(prefix="desktop-", dir=base / "build-logs"))
print("Evidence", folder)
env = dict(os.environ, GF_TEST_HOME=str(folder), GLYPHFALL_TRACE=str(folder / "frames.csv"))
config = dict.fromkeys(["maximized", "focused", "fullscreen", "covered", "saver", "battery"], 0)
(folder / "performance.json").write_text(json.dumps(config))
user = windll.user32
user.SetThreadDpiAwarenessContext(c_void_p(-4))


def windows(parent=0):
    current = user.GetTopWindow(parent)
    while current:
        name = create_unicode_buffer(128)
        user.GetClassNameW(current, name, len(name))
        yield current, name.value
        current = user.GetWindow(current, 2)


def shell_order():
    shell_windows = [(w, n) for w, n in windows() if n in ("WorkerW", "Progman")]
    for index, (parent, name) in enumerate(shell_windows):
        children = list(windows(parent))
        names = [c for _, c in children]
        print(name, names)
        if "Glyphfall.Presentation" not in names:
            continue
        pos = names.index("Glyphfall.Presentation")
        target = children[pos][0]
        pid = wintypes.DWORD()
        user.GetWindowThreadProcessId(target, byref(pid))
        assert pid.value == daemon.pid
        if name == "Progman":
            assert names.index("SHELLDLL_DefView") < pos < names.index("WorkerW")
        else:
            assert any(c == "SHELLDLL_DefView" for p, _ in shell_windows[:index] for _, c in windows(p))
        rect = wintypes.RECT()
        assert user.GetWindowRect(target, byref(rect))
        print("Surface", rect.left, rect.top, rect.right, rect.bottom)
        assert (rect.left, rect.top, rect.right, rect.bottom) == (0, 0, user.GetSystemMetrics(0), user.GetSystemMetrics(1))
        assert user.IsWindowVisible(target) and not user.IsWindowEnabled(target)
        assert user.GetForegroundWindow() != target
        return target
    raise AssertionError("Missing shell child")


def run(*args):
    return subprocess.check_output([exe, *args], env=env, timeout=4)


def status():
    result = json.loads(run("status", "--json"))
    output = result["outputs"][0]
    print(result["visible"], result["host_error"], output["phase"], output["frames"], output["pts"])
    return result


daemon = subprocess.Popen([exe, "daemon", "--backend", "windows"], env=env)
try:
    time.sleep(1.5)
    assert daemon.poll() is None
    run("set", base / "examples/media/landscape.png")
    time.sleep(2)
    status()
    time.sleep(4)
    photo = status()
    target = shell_order()
    time.sleep(2)
    assert status()["outputs"][0]["frames"] == photo["outputs"][0]["frames"]
    run("set", base / "examples/media/motion.mp4")
    time.sleep(3)
    status()
    time.sleep(4)
    movie = status()
    time.sleep(3)
    end = status()
    assert end["visible"] and end["outputs"][0]["phase"] == "steady"
    assert end["outputs"][0]["frames"] > movie["outputs"][0]["frames"]
    assert target == shell_order()
finally:
    if daemon.poll() is None:
        try:
            run("stop")
            daemon.wait(timeout=4)
        finally:
            if daemon.poll() is None:
                daemon.terminate()
                daemon.wait()
assert not user.IsWindow(target)
print("Shell order, geometry, playback and exit passed")
