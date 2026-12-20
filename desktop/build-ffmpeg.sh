#!/bin/sh
# Build only the capture, conversion and encoding paths used by the Mac GUI.
set -eu
cd "$(dirname "$0")"
mkdir -p ../build/media
cd ../build/media
archive=ffmpeg-9.1.tar.xz
digest=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
if [ ! -f "$archive" ]; then
    curl -fL --retry 2 "https://ffmpeg.org/releases/$archive" -o "$archive.part"
    mv "$archive.part" "$archive"
fi
echo "$digest  $archive" | shasum -a 256 -c -
if [ ! -f ffmpeg-9.1/configure ]; then
    tar xf "$archive"
fi
mkdir -p "out-$(uname -m)"
cd "out-$(uname -m)"
if [ ! -f ffbuild/config.mak ] || [ ../../../desktop/build-ffmpeg.sh -nt ffbuild/config.mak ]; then
    ../ffmpeg-9.1/configure --disable-shared --enable-static --disable-autodetect \
      --disable-gpl --disable-nonfree --disable-network --disable-doc --disable-debug \
      --disable-everything --disable-ffplay --disable-ffprobe --enable-ffmpeg \
      --enable-avfoundation --enable-videotoolbox --enable-audiotoolbox \
      --enable-indev=avfoundation,lavfi --enable-protocol=pipe \
      --enable-decoder=wrapped_avframe,rawvideo,pcm_f32le,pcm_f64le \
      --enable-encoder=h264_videotoolbox,mjpeg,pcm_f32le \
      --enable-muxer=h264,mpjpeg,pcm_f32le --enable-bsf=h264_metadata \
      --enable-filter=scale,pad,setsar,format,testsrc2,aevalsrc,aresample,aformat
fi
make -j"$(sysctl -n hw.ncpu)" ffmpeg
otool -L ffmpeg
