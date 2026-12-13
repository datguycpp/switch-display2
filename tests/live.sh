#!/bin/sh
set -eu
mkdir -p build
c++ -std=c++17 -Wall -Wextra tests/live.cpp -o build/live
python3 host/switchdisplay.py --bind 127.0.0.1 --port 18090 --source 'ffmpeg -loglevel error -re -f lavfi -i testsrc2=size=960x540:rate=15 -c:v mjpeg -f mjpeg -' &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
sleep 1
kill -0 "$pid"
build/live
