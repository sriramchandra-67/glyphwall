"""Interactive Explorer regression test. No screen images or desktop names are saved."""
import ctypes as ct
from ctypes import wintypes as wt
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageGrab, ImageChops

if not __debug__ or len(sys.argv) != 3 or sys.argv[2] != "--change-live-wallpaper-and-click":
    raise SystemExit("Requires executable and --change-live-wallpaper-and-click")
exe = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
folder = Path(tempfile.mkdtemp(prefix="click-", dir=root / "build-logs"))
print("Evidence", folder)
env = dict(os.environ, GF_TEST_HOME=str(folder), GLYPHFALL_TRACE=str(folder / "frames.csv"))
config = dict.fromkeys(["maximized", "focused", "fullscreen", "covered", "saver", "battery"], 0)
(folder / "performance.json").write_text(json.dumps(config))
u = ct.windll.user32
u.SetThreadDpiAwarenessContext(ct.c_void_p(-4))
width, height = u.GetSystemMetrics(0), u.GetSystemMetrics(1)


def shell(script):
    return subprocess.check_output(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                                    script], creationflags=subprocess.CREATE_NO_WINDOW,
                                   timeout=6, text=True).strip()


def name(hwnd):
    buf = ct.create_unicode_buffer(128)
    u.GetClassNameW(hwnd, buf, len(buf))
    return buf.value


def run(*args):
    return subprocess.check_output([exe, *args], env=env, timeout=4, creationflags=subprocess.CREATE_NO_WINDOW)


def desktop_point():
    # Check that the pointer would land on the list background, never on a file.
    for x in (width // 2, width * 2 // 3, width * 3 // 4):
        point = wt.POINT(x, height // 2)
        target = u.WindowFromPoint(point)
        if name(target) != "SysListView32" or name(u.GetParent(target)) != "SHELLDLL_DefView":
            continue
        child, obj, hwnd = (wt.LONG * 6)(), ct.c_void_p(), wt.HWND()
        acc = ct.windll.oleacc
        if acc.AccessibleObjectFromPoint(point, ct.byref(obj), ct.byref(child)) or not obj:
            continue
        try:
            # VARIANT VT_I4 with CHILDID_SELF means list background.
            if (child[0] == 3 and child[2] == 0 and
                    not acc.WindowFromAccessibleObject(obj, ct.byref(hwnd)) and
                    hwnd.value == u.WindowFromPoint(point)):
                return point
        finally:
            table = ct.cast(obj, ct.POINTER(ct.POINTER(ct.c_void_p)))[0]
            ct.WINFUNCTYPE(wt.ULONG, ct.c_void_p)(table[2])(obj)
    raise RuntimeError("No exposed empty desktop point. Click skipped.")


def click():
    point = desktop_point()
    target = u.WindowFromPoint(point)
    assert name(target) == "SysListView32" and name(u.GetParent(target)) == "SHELLDLL_DefView"
    assert name(u.GetAncestor(target, 2)) in ("Progman", "WorkerW")
    assert not any(u.GetAsyncKeyState(k) & 0x8000 for k in (1, 2, 16, 17, 18, 91, 92))
    cursor = wt.POINT()
    u.GetCursorPos(ct.byref(cursor))
    try:
        assert u.SetCursorPos(point.x, point.y)
        assert u.WindowFromPoint(point) == target
        u.mouse_event(2 | 4, 0, 0, 0, 0)
    finally:
        u.SetCursorPos(cursor.x, cursor.y)


def snapshot(stage):
    state = wt.DWORD()
    assert ct.windll.shell32.SHQueryUserNotificationState(ct.byref(state)) == 0
    hit = u.WindowFromPoint(wt.POINT(width // 2, height - 8))
    bar = u.FindWindowW("Shell_TrayWnd", None)
    view = u.WindowFromPoint(wt.POINT(width // 2, height // 2))
    print(stage, "foreground", name(u.GetForegroundWindow()), "center", name(view),
          "bar", name(hit), "notification state", state.value)
    assert state.value != 3, f"{stage}: Windows reports fullscreen graphics (QUNS_RUNNING_D3D_FULL_SCREEN)"
    assert u.IsWindowVisible(bar) and u.GetAncestor(hit, 2) == bar
    assert name(view) == "SysListView32"
    if stage.startswith("clicked"):
        assert name(u.GetForegroundWindow()) in ("Progman", "WorkerW"), "Desktop did not gain focus"
    return ImageGrab.grab(include_layered_windows=True).convert("RGB")


def delta(before, after):
    diff = ImageChops.difference(before, after)
    def changes(rect):
        region = diff.crop(rect)
        return round(100 * (1 - region.convert("L").histogram()[0] / (region.width * region.height)), 2)
    print("Changed % desktop, icon strip, taskbar", changes((0, 0, width, height - 96)),
          changes((0, 0, 160, height - 96)), changes((0, height - 80, width, height)))


photo = root / "examples/media/landscape.png"
reference = folder / "reference"
run("capture", "--to", photo, "--max-cols", "300", "--size", f"{width}x{height}",
    "--dir", reference, "--times", "6")
expected = Image.open(reference / "000000.png").convert("RGB")
area = (width//3, height//3, width*2//3, height*2//3)

daemon = subprocess.Popen([exe, "daemon", "--backend", "windows"], env=env,
                          creationflags=subprocess.CREATE_NO_WINDOW)
minimized = False
try:
    time.sleep(1)
    assert daemon.poll() is None
    shell("(New-Object -ComObject Shell.Application).MinimizeAll()")
    minimized = True
    time.sleep(.65)
    before = snapshot("baseline")
    run("set", photo, "--max-cols", "300")
    time.sleep(.8)
    click()
    time.sleep(1.6)
    delta(before, snapshot("clicked in transition"))
    time.sleep(3.2)
    current = snapshot("settled")
    print("host", json.loads(run("status", "--json"))["host_error"])
    delta(before, current)
    assert ImageChops.difference(before, current).crop(area).getbbox()
    click()
    time.sleep(.85)
    after = snapshot("clicked")
    delta(current, after)
    delta(before, after)
    # Compare the unobstructed middle against the real capture, not the shell background.
    for image in (current, after):
        mismatch = ImageChops.difference(expected, image).crop(area).getbbox()
        print("Center RGB difference bounds", mismatch)
        assert not mismatch, "Center differs from capture. Check for open windows, icons or color transforms."
    run("set", root / "examples/media/motion.mp4", "--transition", "none")
    time.sleep(.6)
    click()
    time.sleep(1.8)
    movie = snapshot("clicked in video")
    delta(before, movie)
    assert ImageChops.difference(after, movie).crop(area).getbbox()
    info = json.loads(run("status", "--json"))
    print("visible", info["visible"], info["host_error"], "frames", info["outputs"][0]["frames"])
    assert info["visible"] and not info["host_error"]
    print("Desktop clicks, fullscreen state, pixels and taskbar passed")
finally:
    try:
        if daemon.poll() is None:
            try:
                run("stop")
                daemon.wait(timeout=4)
            finally:
                if daemon.poll() is None:
                    daemon.terminate()
                    daemon.wait()
    finally:
        if minimized:
            shell("(New-Object -ComObject Shell.Application).UndoMinimizeAll()")
