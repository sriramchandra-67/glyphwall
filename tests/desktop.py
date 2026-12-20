#!/usr/bin/env python3
"""Run in a dedicated session. Starts and stops only its own foreground daemon."""
from pathlib import Path
import json, os, shutil, subprocess, sys, tempfile, time

exe, fixtures, backend = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3]
env = os.environ.copy()
def cmd(*args, good=True):
    p = subprocess.run([exe,*args], env=env, capture_output=True, text=True, timeout=12)
    assert (p.returncode == 0) == good, (args,p.returncode,p.stdout,p.stderr)
    return p.stdout
def status():
    return json.loads(cmd("status","--json"))
def first():
    return status()["outputs"][0]
def wait(check,timeout=6):
    start = time.monotonic()
    while time.monotonic()-start < timeout:
        if check():
            return
        time.sleep(.025)
    raise AssertionError(status())
def usage():
    base = Path("/proc")/str(proc.pid)
    return [len(list((base/"fd").iterdir())), int((base/"statm").read_text().split()[1])*os.sysconf("SC_PAGE_SIZE")//1024]

with tempfile.TemporaryDirectory() as tmp:
    home=Path(tmp)
    # Separate control socket, config and state. Preserve the test compositor address.
    if backend=="wayland":
        env["WAYLAND_DISPLAY"]=str(Path(env["XDG_RUNTIME_DIR"])/env["WAYLAND_DISPLAY"])
    env.update(XDG_CONFIG_HOME=tmp,XDG_STATE_HOME=tmp,XDG_RUNTIME_DIR=tmp)
    config=home/"glyphfall"
    config.mkdir()
    (config/"config.json").write_text('{"cols":191,"duration-ms":220}')
    folder=home/"path with spaces"
    folder.mkdir()
    old=folder/"1 blue.png"
    new=folder/"2 red.png"
    shutil.copyfile(fixtures/"landscape.png",old)
    shutil.copyfile(fixtures/"scarlet.png",new)
    video=fixtures/"motion.mp4"
    bad=home/"bad.jpg"
    bad.write_text("invalid")
    cmd("status",good=False)
    proc=subprocess.Popen([exe,"daemon","--backend",backend],env=env)
    try:
        wait(lambda: (home/"glyphfall.sock").is_socket() or proc.poll() is not None)
        assert proc.poll() is None
        wait(lambda:status()["outputs"])
        print(status(),flush=True)
        cmd("set",old)
        wait(lambda:first()["phase"]=="steady")
        initial=first()
        assert initial["width"]==191
        cmd("set",old)
        time.sleep(.25)
        assert first()["frames"]==initial["frames"]
        for args in [(bad,), (folder/"missing.jpg",), (new,"--cols","-2"),(new,"--output","absent")]:
            cmd("set",*args,good=False)
            assert first()["source"]==str(old)
        cmd("set",new,"--output",initial["output"],"--cols","201","--transition","none")
        wait(lambda:first()["width"]==201)
        cmd("playlist",folder)
        cmd("next")
        assert first()["source"]==str(new)
        cmd("prev")
        assert first()["source"]==str(old)
        cmd("set",video,"--transition","wipe","--duration-ms","400")
        wait(lambda:first()["phase"]=="steady")
        cmd("pause")
        paused=first()
        time.sleep(.25)
        assert first()["frames"]==paused["frames"] and status()["paused"]
        cmd("resume")
        wait(lambda:first()["pts"]!=paused["pts"])
        print("resume",first(),flush=True)
        readings=[]
        for n in range(4):
            for i in range(12):
                cmd("set",[old,new,video][i%3],"--duration-ms","240")
                if i==4:
                    cmd("set",bad,good=False)
            cmd("set",old,"--transition","none")
            wait(lambda:first()["phase"]=="steady")
            time.sleep(.1)
            readings.append(usage())
        print("fd, resident KiB after each batch", readings,flush=True)
        assert readings[-1][0]<=readings[0][0]+2
        assert readings[-1][1] < readings[0][1]+96*1024
        # Burst packets use a single client stream of requests in known order.
        import socket
        sockets=[]
        for i in range(26):
            sock=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)
            sock.settimeout(8)
            sock.connect(str(home/"glyphfall.sock"))
            source=[video,old,new][i%3] if i<24 else [new,home/"missing"][i-24]
            sock.send(json.dumps({"version":1,"args":["set",str(source),"--replay"]}).encode())
            sockets.append(sock)
        replies=[json.loads(s.recv(65536)) for s in sockets]
        for sock in sockets:sock.close()
        assert "ok" in replies[-2] and "error" in replies[-1],replies
        wait(lambda:first()["phase"]=="steady")
        assert first()["source"]==str(new)
        print("burst superseded",sum("Superseded" in r.get("error","") for r in replies), "final",first(),flush=True)
        cmd("stop")
        assert proc.wait(5)==0
        assert not (home/"glyphfall.sock").exists()
        print("PASS",backend,flush=True)
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(5)
