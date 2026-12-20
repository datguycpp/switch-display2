#!/bin/sh
# Run against the actual viewer's portable network, video and audio code.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
: "${JPEG_PREFIX:=/opt/homebrew/opt/jpeg-turbo}"
: "${OPUS_PREFIX:=/opt/homebrew/opt/opus}"
c++ -std=c++17 tests/h264.cpp $(pkg-config --cflags --libs libavcodec libavutil libswscale) -o build/h264
c++ -std=c++17 tests/live.cpp -I"$JPEG_PREFIX/include" -L"$JPEG_PREFIX/lib" -ljpeg -o build/live
c++ -std=c++17 tests/audio.cpp -I"$OPUS_PREFIX/include" -L"$OPUS_PREFIX/lib" -lopus -o build/audio
app="${HOST_APP:-desktop/target/release/switch-display}"
host_path=$PATH
case "$app" in
    *.app/Contents/MacOS/switch-display)
        test -x "$(dirname "$app")/ffmpeg"
        host_path=/usr/bin:/bin
        ;;
esac
check_stream() {
    client=$1
    mode=$2
    port=$3
    shift 3
    env PATH="$host_path" "$app" --serve --port "$port" "$@" &
    pid=$!
    trap 'kill "$pid" 2>/dev/null || true' EXIT
    sleep 1
    kill -0 "$pid"
    "build/$client" "$mode"
    kill "$pid"
    wait "$pid"
    trap - EXIT
}
check_stream h264 h264 18091
check_stream live mjpeg 18090 --mjpeg
check_stream audio h264 8090 --audio
check_stream audio mjpeg 8090 --mjpeg --audio
