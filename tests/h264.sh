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
