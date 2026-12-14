# Switch Display 2

A native Nintendo Switch homebrew viewer and Python desktop streaming host.
Choose H.264 (default) or MJPEG with **Y** in the viewer. Both modes are
view-only, without audio or desktop input. No DNS changes are needed.

## H.264 first connection (0.2.0 test build)

Use a trusted private LAN. Video is unencrypted and unauthenticated. Anyone
with network access to the port can view the desktop. Do not forward the port.

1. Extract the SD ZIP to the card root, or copy `build/SwitchDisplay.nro` to
   `sdmc:/switch/SwitchDisplay/SwitchDisplay.nro`. Use full-memory homebrew
   mode for testing. Keep the previous build elsewhere if you need to revert.
2. On a Mac with Python 3.10+ and FFmpeg, run the following from the project
   directory. Replace the example with the Mac's LAN IPv4 address.

   ```sh
   python3 host/h264.py --bind 192.168.1.42 --preset test
   ```

3. In Switch Display, confirm the mode is **H.264 / NVDEC**. Press **X** to
   enter the computer IP (no port), then **A**. Check for a moving test pattern.
   Press **B** to disconnect and **A** to test reconnect. Press **+** to quit.
4. Stop the pattern with Ctrl+C. Grant your terminal macOS screen recording
   permission and start desktop capture.

   ```sh
   python3 host/h264.py --bind 192.168.1.42 --preset mac --screen 0
   ```

Use `python3 host/switchdisplay.py --list-displays` to identify a separate
extended display and pass its index with `--screen`. The H.264 host accepts
one viewer on TCP 8090, starts a fresh encoder per connection, and defaults
to loopback unless given a LAN address. Stop the old MJPEG host first.

The video target is 1280×720 at 30 fps and 6 Mbps. Try `--fps 60 --mbps 10`
after verifying 30 fps. Actual throughput and latency on hardware are unknown.
VideoToolbox runs with software fallback disabled. Use `--encoder x264` for
explicit software encoding or for a synthetic test on Linux. Live H.264 screen
capture currently supports macOS only. The viewer requires Tegra NVDEC for
H.264 and converts decoded frames to RGBA on the CPU. If initialization or
playback fails, record the menu error, stop the H.264 server and try MJPEG.

## MJPEG compatibility mode

Select **MJPEG** with **Y** before connecting to the original Python host.

1. Copy `build/SwitchDisplay.nro` to `sdmc:/switch/SwitchDisplay/SwitchDisplay.nro`.
2. On the computer, install Python 3.10+ and FFmpeg. From this repo, start a
   test pattern, replacing the example address with the computer's LAN IPv4.

   ```sh
   python3 host/switchdisplay.py --preset test --bind 192.168.1.42 --port 8090 --width 960 --height 540 --fps 15
   ```

3. Open Switch Display in the Homebrew Menu. Press **X**, type the computer's
   IP only, confirm, then press **A**. Look for moving color bars. Press **B**
   to disconnect or **+** to quit. The address lasts until the app exits.
4. Stop the test host with Ctrl+C. To mirror a Mac, allow screen recording for
   the terminal when prompted, then run the following with your LAN IP.

   ```sh
   python3 host/switchdisplay.py --preset mac-mirror --bind 192.168.1.42 --port 8090
   ```

For a separate desktop, create an extended display on the computer first.
Use `python3 host/switchdisplay.py --list-displays` on macOS and select it
with `--preset mac-extended --screen N` instead of `--preset mac-mirror`.
Linux X11 and Windows hosts can use the `x11` and `windows` presets.

If the screen stays blank, check the host's /health page, firewall, and Wi-Fi
client isolation. Use port 8090 and omit `--tiles` and `--switch`. The client
expects the bundled host's /mjpeg format and frames no larger than 1920×1080
or 4 MiB. Press B to return to the menu, then A to retry.

## Development

Run `make test` with a C++17 compiler, Python, FFmpeg with libx264,
libjpeg-turbo and pkg-config for libavcodec, libavutil and libswscale.
On macOS, `ENCODER=videotoolbox make test` checks hardware encoding.
Both desktop tests use software decoding and two connections to port 18091.
Switch NVDEC playback has not been verified on a console.
Set JPEG_PREFIX for nonstandard library locations. The live test uses
loopback port 18090 and synthetic video, with no desktop capture.

Build with Docker Desktop from the project root. The pinned devkitPro image
includes devkitA64, libnx, libjpeg-turbo and FFmpeg with NVTEGRA support.

```sh
docker run --rm --network none -v "$PWD:/work" -w /work devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282 make -B
python3 tests/package.py
python3 tests/sdzip.py
```

The output is `build/SwitchDisplay.nro`. The checks exercise the portable
code on the host and inspect the NRO file. The keyboard, controller, network
and display still require an on-console smoke test.
