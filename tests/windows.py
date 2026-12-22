"""Non-wallpaper integration test. Requires a diagnostic build, a GPU and psutil."""
import csv
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

import psutil

exe = Path(sys.argv[1]).resolve()
media = Path(__file__).resolve().parents[1] / "examples/media"
root = Path(tempfile.mkdtemp(prefix="glyphfall-", dir=exe.parent))
env = dict(os.environ, GF_TEST_HOME=str(root), GLYPHFALL_TRACE=str(root / "trace.csv"))
movie = root / "夜 Time.mp4"
photo = root / "Day.png"
shutil.copy(media / "motion.mp4", movie)
shutil.copy(media / "landscape.png", photo)
print("Evidence", root, flush=True)


def run(*args, success=True):
    cp = subprocess.run([exe, *args], env=env, capture_output=True, timeout=12)
    assert (cp.returncode == 0) == success, (args, cp.stderr)
    return cp.stdout


def status():
    return json.loads(run("status", "--json"))


def wait(predicate, timeout=10):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        state = status()
        if predicate(state):
            return state["outputs"][0]
        time.sleep(.12)
    raise AssertionError(state)


def policy(action):
    config = dict.fromkeys(["maximized", "focused", "fullscreen", "covered", "saver", "battery"], 0)
    config["rules"] = [dict(path=Path(sys.executable).name, filenameOnly=True,
                            when=0, action=action, enabled=True)]
    tmp = root / "temp.json"
    tmp.write_text(json.dumps(config))
    tmp.replace(root / "performance.json")


def counters(label):
    print(label, dict(rss=proc.memory_info().rss, handles=proc.num_handles(),
                      threads=proc.num_threads(), cpu=proc.cpu_times()[:2]), flush=True)


def launch(*flags):
    start = time.monotonic()
    process = subprocess.Popen([exe, "daemon", "--backend", "diagnostic", *flags], env=env)
    try:
        for _ in range(60):
            assert process.poll() is None
            if subprocess.run([exe, "status"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              env=env, timeout=5).returncode == 0:
                print("Ready ms", round((time.monotonic()-start)*1000))
                return process
            time.sleep(.1)
        raise TimeoutError("daemon")
    except BaseException:
        process.terminate()
        raise


def close():
    try:
        run("stop")
        assert daemon.wait(timeout=8) == 0
    finally:
        if daemon.poll() is None:
            daemon.terminate()


def timed_rotation():
    run("set", movie, "--transition", "none", "--interval-minutes", "1")
    initial = wait(lambda s: s["visible"] and not s["paused"])
    started = time.monotonic()
    time.sleep(4)
    run("pause")
    paused = status()["outputs"][0]
    time.sleep(6)
    assert status()["outputs"][0]["frames"] == paused["frames"]
    run("resume")
    counters("running")
    time.sleep(51)
    # 61 seconds wall time but only 55 seconds of playlist time.
    assert status()["outputs"][0]["source"] == initial["source"]
    changed = wait(lambda s: s["outputs"][0]["source"] == photo.as_posix(), timeout=12)
    assert changed["phase"] == "steady"
    print("Rotation after seconds including six-second pause", time.monotonic() - started)
    counters("photo")
    time.sleep(3)
    assert status()["outputs"][0]["frames"] == changed["frames"]
    counters("idle")


policy(0)
daemon = launch()
proc = psutil.Process(daemon.pid)
print("Diagnostic PID", daemon.pid)
if "--rotation" in sys.argv:
    try:
        timed_rotation()
    finally:
        close()
    print("Rotation PASS")
    sys.exit()
try:
    assert status()["backend"] == "diagnostic"
    start = time.monotonic()
    run("set", photo, "--interval-minutes", "1", "--duration-ms", "1200")
    print("Apply ms", round((time.monotonic()-start)*1000))
    still = wait(lambda s: s["visible"] and s["outputs"][0]["phase"] == "steady")
    counters("settled")
    time.sleep(2)
    assert still["frames"] == status()["outputs"][0]["frames"]
    counters("idle")
    run("set", __file__, success=False)
    assert status()["outputs"][0]["source"] == photo.as_posix()
    run("next")
    assert status()["outputs"][0]["source"] == movie.as_posix()
    run("prev")
    assert status()["outputs"][0]["source"] == photo.as_posix()
    run("set", movie, "--interval-minutes", "1", "--fps", "60")
    wait(lambda s: s["outputs"][0]["phase"] == "steady")
    time.sleep(3.4)
    counters("playing")
    for cycle in range(3):
        run("pause")
        frozen = status()["outputs"][0]
        policy(2)
        wait(lambda s: s["unloaded"] and not s["visible"])
        counters("unloaded")
        policy(0)
        resumed = wait(lambda s: not s["unloaded"] and s["visible"])
        assert status()["manual_paused"]
        assert resumed["phase"] == "steady"
        print("Paused PTS", frozen["pts"], resumed["pts"])
        assert frozen["pts"] == resumed["pts"]
        run("resume")
        time.sleep(.5)
        assert status()["outputs"][0]["frames"] > resumed["frames"]
        counters("restored")
    for step in range(12):
        run("next")
        run("adjust", "--cols", str(100 + step))
    run("rotation", "--interval-minutes", "0")
    run("pause")
    counters("switched")
    saved = status()["outputs"][0]
finally:
    close()

with (root / "trace.csv").open() as stream:
    frames = list(csv.DictReader(stream))
steady = [float(f["interval_ms"]) for f in frames if f["phase"] == "steady" and float(f["interval_ms"]) > 0]
print("Steady intervals ms median/p95", statistics.median(steady), statistics.quantiles(steady,n=20)[18])
shutil.copy(root / "trace.csv", root / "first.csv")
daemon = launch("--restore")
try:
    output = wait(lambda s: s["visible"])
    assert output["source"] == saved["source"] and output["settings"] == saved["settings"]
    assert status()["manual_paused"] and status()["playlist_active"]
    assert output["phase"] == "steady"
finally:
    close()
print("PASS")
