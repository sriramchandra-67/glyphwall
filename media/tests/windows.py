"""Windows equivalent of run.sh. Pass the decoder test and visual fixture directory."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

decoder, fixtures = [Path(arg).resolve() for arg in sys.argv[1:]]
with tempfile.TemporaryDirectory() as work:
    target = Path(work)

    def convert(*args):
        subprocess.run(["ffmpeg", "-loglevel", "error", "-nostdin", *args], cwd=work, check=True)

    image = Image.new("RGBA", (71, 51), (199, 29, 43, 80))
    image.save(target / "alpha.png")
    image.save(target / "alpha.webp", lossless=True)
    image.convert("RGB").save(target / "flat.jpg", quality=95)
    exif = Image.Exif()
    exif[274] = 6
    image.convert("RGB").save(target / "exif.jpg", quality=95, exif=exif)
    convert("-f", "lavfi", "-i", "testsrc2=s=70x50:r=10:d=1", "-f", "lavfi", "-i", "sine=duration=1.5",
            "-vf", r"setpts=if(lt(N\,3)\,N\,N+2)+5,setsar=2", "-fps_mode", "vfr",
            "-c:v", "libx264", "-colorspace", "bt709", "variable frames.mp4")
    convert("-display_rotation", "90", "-i", "variable frames.mp4", "-c", "copy", "rotated.mp4")
    convert("-i", "variable frames.mp4", "-map", "0:a", "-c", "copy", "audio.mp4")
    for kind in ("pc", "tv"):
        convert("-f", "lavfi", "-i", "nullsrc=s=70x50:r=8:d=1,geq=98:85:178", "-c:v", "libx264",
                "-qp", "0", "-color_range", kind, "-colorspace", "bt709", kind + ".mp4")
        convert("-i", kind + ".mp4", "-frames:v", "1", "-pix_fmt", "rgba", "-f", "rawvideo", kind + ".mp4.rgba")
    (target / "broken.png").write_bytes((target / "alpha.png").read_bytes()[:30])
    (target / "playlist.m3u8").write_text("#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXTINF:1,\nrotated.mp4\n#EXT-X-ENDLIST\n")
    subprocess.run([decoder, fixtures], cwd=work, check=True, timeout=60)
