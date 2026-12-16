#!/bin/sh
set -eu
mkdir -p build
c++ -std=c++17 -Wall -Wextra tests/h264.cpp $(pkg-config --cflags --libs libavcodec libavutil libswscale) -o build/h264
python3 host/h264.py --port 18091 --encoder "${ENCODER:-x264}" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$pid"
build/h264
# The single-viewer host accepts another request once the encoder has exited.
python3 - <<'PY'
import http.client
conn = http.client.HTTPConnection("127.0.0.1", 18091, timeout=5)
conn.request("GET", "/")
assert conn.getresponse().status == 404
conn.close()
PY
