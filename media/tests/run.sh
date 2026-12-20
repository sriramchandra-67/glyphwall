#!/usr/bin/env bash
# Usage: media/tests/run.sh PATH_TO_VISUAL_FIXTURES
set -euo pipefail
root=$(realpath "$(dirname "$0")/../..")
fixtures=$(realpath "${1:?Pass the output directory of visual/fixtures.py}")
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"

python3 - <<'PY'
from PIL import Image
im=Image.new('RGBA',(71,51),(199,29,43,80))
im.save('alpha.png')
im.save('alpha.webp',lossless=True)
im.convert('RGB').save('flat.jpg',quality=95)
exif=Image.Exif()
exif[274]=6
im.convert('RGB').save('exif.jpg',quality=95,exif=exif)
PY
ffmpeg -loglevel error -f lavfi -i testsrc2=s=70x50:r=10:d=1 -f lavfi -i sine=duration=1.5 \
    -vf 'setpts=if(lt(N\,3)\,N\,N+2)+5,setsar=2' -fps_mode vfr -c:v libx264 -colorspace bt709 "variable frames.mp4"
ffmpeg -loglevel error -display_rotation 90 -i "variable frames.mp4" -c copy rotated.mp4
ffmpeg -loglevel error -i "variable frames.mp4" -map 0:a -c copy audio.mp4
for range in pc tv; do
    ffmpeg -loglevel error -f lavfi -i "nullsrc=s=70x50:r=8:d=1,geq=98:85:178" \
        -c:v libx264 -qp 0 -color_range "$range" -colorspace bt709 "$range.mp4"
    ffmpeg -loglevel error -i "$range.mp4" -frames:v 1 -pix_fmt rgba -f rawvideo "$range.mp4.rgba"
done
head -c 30 alpha.png >broken.png
printf '#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXTINF:1,\nrotated.mp4\n#EXT-X-ENDLIST\n' >playlist.m3u8

"${CXX:-c++}" -std=c++20 -Wall -Wextra -O2 ${CXXFLAGS:-} -UNDEBUG -pthread -I"$root/include" \
    "$root/media/media.cpp" "$root/media/tests/decode.cpp" -o decode \
    $(pkg-config --cflags --libs libavformat libavcodec libavutil libswscale)
./decode "$fixtures"
