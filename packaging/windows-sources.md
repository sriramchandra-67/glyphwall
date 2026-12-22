# Windows 1.0.2 source packages

Glyphfall is licensed under the GNU General Public License, version 3 or any later
version. See LICENSE for the terms. Glyphfall comes without warranty.

The [Windows release](https://github.com/tetsuyakaito/glyphfall/releases/tag/v1.0.2)
links the exact application source used to build the installer. See README.md for build
instructions and packaging/ucrt64.json for the dependency archive hashes.

The installer uses unmodified MSYS2 UCRT64 libraries. Their respective licenses apply.
The installed dependencies.json identifies each DLL by SHA-256 and package. These links
provide the matching source archives, including MSYS2 build recipes and patches.
Open the .src.tar.zst archives with an archive manager that supports Zstandard.
The artwork shown in documentation and demos is separate from the application.

| Component | MSYS2 source and build recipe |
| --- | --- |
| aom | [mingw-w64-aom-3.15.3-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-aom-3.15.3-1.src.tar.zst) |
| brotli | [mingw-w64-brotli-1.2.1-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-brotli-1.2.1-2.src.tar.zst) |
| bzip2 | [mingw-w64-bzip2-1.0.8-4.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-bzip2-1.0.8-4.src.tar.zst) |
| cairo | [mingw-w64-cairo-1.18.6-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-cairo-1.18.6-2.src.tar.zst) |
| dav1d | [mingw-w64-dav1d-1.5.5-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-dav1d-1.5.5-1.src.tar.zst) |
| double-conversion | [mingw-w64-double-conversion-3.4.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-double-conversion-3.4.0-1.src.tar.zst) |
| expat | [mingw-w64-expat-2.11.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-expat-2.11.0-1.src.tar.zst) |
| ffmpeg | [mingw-w64-ffmpeg-9.1-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-ffmpeg-9.1-3.src.tar.zst) |
| fontconfig | [mingw-w64-fontconfig-2.18.4-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-fontconfig-2.18.4-1.src.tar.zst) |
| freetype | [mingw-w64-freetype-2.15.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-freetype-2.15.0-1.src.tar.zst) |
| fribidi | [mingw-w64-fribidi-1.0.18-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-fribidi-1.0.18-1.src.tar.zst) |
| gdk-pixbuf2 | [mingw-w64-gdk-pixbuf2-2.44.8-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gdk-pixbuf2-2.44.8-1.src.tar.zst) |
| gettext-runtime | [mingw-w64-gettext-1.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gettext-1.0-1.src.tar.zst) |
| glib2 | [mingw-w64-glib2-2.90.3-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-glib2-2.90.3-1.src.tar.zst) |
| gmp | [mingw-w64-gmp-6.3.0-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gmp-6.3.0-3.src.tar.zst) |
| gnutls | [mingw-w64-gnutls-3.8.14-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gnutls-3.8.14-3.src.tar.zst) |
| graphite2 | [mingw-w64-graphite2-1.3.15-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-graphite2-1.3.15-1.src.tar.zst) |
| gsm | [mingw-w64-gsm-1.0.24-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gsm-1.0.24-1.src.tar.zst) |
| harfbuzz | [mingw-w64-harfbuzz-15.2.0-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-harfbuzz-15.2.0-2.src.tar.zst) |
| highway | [mingw-w64-highway-1.4.0-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-highway-1.4.0-3.src.tar.zst) |
| icu | [mingw-w64-icu-79.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-icu-79.1-1.src.tar.zst) |
| jbigkit | [mingw-w64-jbigkit-2.2-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-jbigkit-2.2-1.src.tar.zst) |
| lame | [mingw-w64-lame-4.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-lame-4.1-1.src.tar.zst) |
| lcms2 | [mingw-w64-lcms2-2.20-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-lcms2-2.20-1.src.tar.zst) |
| leancrypto | [mingw-w64-leancrypto-1.9.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-leancrypto-1.9.1-1.src.tar.zst) |
| lerc | [mingw-w64-lerc-4.3.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-lerc-4.3.1-1.src.tar.zst) |
| libb2 | [mingw-w64-libb2-0.98.1-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libb2-0.98.1-3.src.tar.zst) |
| libbluray | [mingw-w64-libbluray-1.5.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libbluray-1.5.0-1.src.tar.zst) |
| libdatrie | [mingw-w64-libdatrie-0.2.14-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libdatrie-0.2.14-1.src.tar.zst) |
| libdeflate | [mingw-w64-libdeflate-1.27-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libdeflate-1.27-1.src.tar.zst) |
| libepoxy | [mingw-w64-libepoxy-1.5.10-7.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libepoxy-1.5.10-7.src.tar.zst) |
| libffi | [mingw-w64-libffi-3.8.3-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libffi-3.8.3-1.src.tar.zst) |
| libgcc | [mingw-w64-gcc-16.2.0-7.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gcc-16.2.0-7.src.tar.zst) |
| libgme | [mingw-w64-libgme-0.6.6-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libgme-0.6.6-1.src.tar.zst) |
| libgomp | [mingw-w64-gcc-16.2.0-7.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gcc-16.2.0-7.src.tar.zst) |
| libiconv | [mingw-w64-libiconv-1.19.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libiconv-1.19.1-1.src.tar.zst) |
| libidn2 | [mingw-w64-libidn2-2.3.8-5.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libidn2-2.3.8-5.src.tar.zst) |
| libjpeg-turbo | [mingw-w64-libjpeg-turbo-3.2.2-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libjpeg-turbo-3.2.2-1.src.tar.zst) |
| libjxl | [mingw-w64-libjxl-0.13.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libjxl-0.13.0-1.src.tar.zst) |
| liblc3 | [mingw-w64-liblc3-1.1.3-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-liblc3-1.1.3-1.src.tar.zst) |
| libmodplug | [mingw-w64-libmodplug-0.8.9.2-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libmodplug-0.8.9.2-1.src.tar.zst) |
| libogg | [mingw-w64-libogg-1.3.6-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libogg-1.3.6-1.src.tar.zst) |
| libpng | [mingw-w64-libpng-1.6.59-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libpng-1.6.59-2.src.tar.zst) |
| librsvg | [mingw-w64-librsvg-2.63.5-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-librsvg-2.63.5-1.src.tar.zst) |
| libsoxr | [mingw-w64-libsoxr-0.1.3-6.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libsoxr-0.1.3-6.src.tar.zst) |
| libssh | [mingw-w64-libssh-0.12.2-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libssh-0.12.2-2.src.tar.zst) |
| libstdc++ | [mingw-w64-gcc-16.2.0-7.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-gcc-16.2.0-7.src.tar.zst) |
| libtasn1 | [mingw-w64-libtasn1-4.21.0-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libtasn1-4.21.0-2.src.tar.zst) |
| libthai | [mingw-w64-libthai-0.1.30-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libthai-0.1.30-1.src.tar.zst) |
| libtheora | [mingw-w64-libtheora-1.2.0-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libtheora-1.2.0-2.src.tar.zst) |
| libtiff | [mingw-w64-libtiff-4.7.2-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libtiff-4.7.2-2.src.tar.zst) |
| libunistring | [mingw-w64-libunistring-1.5-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libunistring-1.5-1.src.tar.zst) |
| libva | [mingw-w64-libva-2.24.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libva-2.24.1-1.src.tar.zst) |
| libvorbis | [mingw-w64-libvorbis-1.3.7-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libvorbis-1.3.7-3.src.tar.zst) |
| libvpl | [mingw-w64-libvpl-2.17.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libvpl-2.17.0-1.src.tar.zst) |
| libvpx | [mingw-w64-libvpx-1.17.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libvpx-1.17.0-1.src.tar.zst) |
| libwebp | [mingw-w64-libwebp-1.6.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libwebp-1.6.0-1.src.tar.zst) |
| libwinpthread | [mingw-w64-winpthreads-14.0.0.r777.g38da246f8-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-winpthreads-14.0.0.r777.g38da246f8-2.src.tar.zst) |
| libx264 | [mingw-w64-x264-0.165.r3222.b35605a-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-x264-0.165.r3222.b35605a-3.src.tar.zst) |
| libxml2 | [mingw-w64-libxml2-2.15.4-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-libxml2-2.15.4-3.src.tar.zst) |
| md4c | [mingw-w64-md4c-0.6.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-md4c-0.6.0-1.src.tar.zst) |
| mpg123 | [mingw-w64-mpg123-1.34.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-mpg123-1.34.1-1.src.tar.zst) |
| nettle | [mingw-w64-nettle-4.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-nettle-4.0-1.src.tar.zst) |
| nlohmann-json | [mingw-w64-nlohmann-json-3.12.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-nlohmann-json-3.12.0-1.src.tar.zst) |
| opencore-amr | [mingw-w64-opencore-amr-0.1.6-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-opencore-amr-0.1.6-1.src.tar.zst) |
| openjpeg2 | [mingw-w64-openjpeg2-2.5.4-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-openjpeg2-2.5.4-2.src.tar.zst) |
| openssl | [mingw-w64-openssl-4.1.1-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-openssl-4.1.1-3.src.tar.zst) |
| opus | [mingw-w64-opus-1.6.1-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-opus-1.6.1-2.src.tar.zst) |
| p11-kit | [mingw-w64-p11-kit-0.26.6-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-p11-kit-0.26.6-1.src.tar.zst) |
| pango | [mingw-w64-pango-1.59.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-pango-1.59.0-1.src.tar.zst) |
| pcre2 | [mingw-w64-pcre2-10.50-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-pcre2-10.50-2.src.tar.zst) |
| pixman | [mingw-w64-pixman-0.46.4-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-pixman-0.46.4-3.src.tar.zst) |
| qt6-base | [mingw-w64-qt6-base-6.12.1-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-qt6-base-6.12.1-3.src.tar.zst) |
| qt6-declarative | [mingw-w64-qt6-declarative-6.12.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-qt6-declarative-6.12.1-1.src.tar.zst) |
| qt6-svg | [mingw-w64-qt6-svg-6.12.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-qt6-svg-6.12.1-1.src.tar.zst) |
| rav1e | [mingw-w64-rav1e-0.8.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-rav1e-0.8.1-1.src.tar.zst) |
| rtmpdump | [mingw-w64-rtmpdump-2.6-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-rtmpdump-2.6-2.src.tar.zst) |
| speex | [mingw-w64-speex-1.2.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-speex-1.2.1-1.src.tar.zst) |
| srt | [mingw-w64-srt-1.5.7-2.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-srt-1.5.7-2.src.tar.zst) |
| svt-av1 | [mingw-w64-svt-av1-4.3.1-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-svt-av1-4.3.1-1.src.tar.zst) |
| x265 | [mingw-w64-x265-4.4-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-x265-4.4-1.src.tar.zst) |
| xvidcore | [mingw-w64-xvidcore-1.3.7-5.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-xvidcore-1.3.7-5.src.tar.zst) |
| xz | [mingw-w64-xz-5.8.5-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-xz-5.8.5-1.src.tar.zst) |
| zlib | [mingw-w64-zlib-1.4-3.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-zlib-1.4-3.src.tar.zst) |
| zstd | [mingw-w64-zstd-1.6.0-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-zstd-1.6.0-1.src.tar.zst) |
| zvbi | [mingw-w64-zvbi-0.2.46-1.src.tar.zst](https://repo.msys2.org/mingw/sources/mingw-w64-zvbi-0.2.46-1.src.tar.zst) |
