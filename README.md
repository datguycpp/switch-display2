# Switch Display 2

A native Nintendo Switch homebrew viewer with a Rust desktop host.
Choose H.264 (default) or MJPEG with **Y** in the viewer. Both modes are
view-only by default. Both support optional Mac mouse control and stereo audio. No DNS changes are needed.

## Rust desktop host

The [Rune](https://github.com/anomalyco/rune) app in `desktop/` hosts one
native Switch viewer. It runs without Python. The original Python servers
remain available for the browser viewer, multiple MJPEG viewers and legacy
command lines below. Run one host at a time.

### Mac quick start

Open the DMG and drag **Switch Display.app** into Applications. The updated
Mac package includes FFmpeg for video and audio. No separate installation
is needed. If you have the original v0.5.0 DMG, that earlier build requires
FFmpeg on the Mac (`brew install ffmpeg`).
Choose **Test pattern**, click **Start sharing** and check the IP shown in
the window. On the Switch press **R**, select your computer, then press **A**.
The app binds to the default IPv4 route. If a VPN selects the wrong interface,
use the explicit CLI bind option below.

Stop sharing to change options. Choose **Desktop** for live capture and
click the display button again to cycle screens. Allow screen recording
for the app when prompted. macOS uses VideoToolbox for H.264. For **Mouse**,
grant Accessibility permission, note the PIN before sharing, and enter it
with **L** on the Switch. The PIN changes on stop. Enable **Audio** on the
host and use Minus on the Switch (viewer 0.5.0 or later). Test mode sends
synthetic tones. Mac system audio uses the bundled Swift ScreenCaptureKit
helper and includes sound from other apps.

Use a trusted network. Anyone who can reach the stream can view it and
request enabled audio. Mouse input uses a plaintext PIN. Keep TCP 8090,
TCP 8091, UDP 8092 and UDP 8093 off the public internet.

### Build and test

Use rustup, Xcode Command Line Tools and CMake. Rust and Rune
are pinned in `desktop/`. Run these commands from the repository root.

```sh
sh desktop/package-mac.sh
(cd desktop && cargo test --locked)
sh desktop/test-native.sh
```

The first package build downloads FFmpeg 9.1 from ffmpeg.org, checks its
SHA-256 digest and builds a standalone executable with Apple frameworks.
The source archive, LGPL text and build recipe are in the app under
`Contents/Resources/FFmpeg`. Standalone Cargo runs, Python hosts, developer
tests and the optional `--x264` CLI encoder still use external FFmpeg.

The script produces a locally signed, unnotarized `build/Switch Display.app`
plus a ZIP and a versioned macOS DMG in `build/`. The native tests also need the development
libraries listed below. Tests exercise local streaming, discovery, Rune
controls and coordinate mapping. Physical Switch playback, live Mac capture
and actual pointer events still need hardware verification.

The same binary can run without a window. Use `--help` for all options.

```sh
cd desktop
cargo run --locked -- --serve --bind 192.168.1.42 --screen 0 --audio --mouse
```

Omit `--screen` for synthetic video. Use `--mjpeg` for JPEG or `--x264`
for software H.264. The Rust host targets macOS first. Other platforms
have not been built or tested.

## Find a computer (0.5.0)

Start an updated host on the computer’s LAN IPv4 address using one of the
commands below. Open the Switch viewer on the same Wi-Fi. It searches for
three seconds and selects the first computer that replies. Verify the name
and IP before connecting or entering a mouse PIN. Discovery is unauthenticated.

| Button | Action |
| --- | --- |
| D-pad up/down | Select a computer and match its video mode |
| A | Connect to the selected computer |
| R | Clear the selection and search again |
| X | Enter an IP manually |
| Y | Override the video mode |
| L | Enter or clear the optional mouse PIN |

The menu shows up to 16 computers with their IP, video mode and mouse
availability. Changing computers or refreshing clears the PIN. If a host
starts after the search finishes, press **R**.

Both host scripts answer local IPv4 broadcast queries on UDP 8092 by default
when serving on TCP 8090. The default label is the first part of the computer
hostname. Add `--name "Studio Mac"` to customize it or `--no-discovery` to
disable replies. Localhost-only servers and tiled MJPEG streams stay hidden.
Discovery sends no mouse PIN. Keep the network private and avoid forwarding
these ports. If your router blocks broadcasts or the firewall blocks UDP
8092, use **X** and **Y** to connect manually. Wi-Fi client isolation can also
prevent video connections.

## H.264 first connection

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

3. Select the computer, confirm **H.264 / NVDEC**, then press **A**. Check for a moving test pattern.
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

## Stereo audio (optional)

Update the host scripts and the viewer together. Audio is off by default.
Use a trusted private LAN. Anyone who can request video can also request audio
when the host has `--audio` enabled. System audio can include calls, alerts
and apps on other displays. The microphone is never selected. Neither the
mouse PIN nor the audio session ID encrypts the stream.

1. Install libopus (`brew install opus` on macOS). For live system sound use
   macOS 13 or newer with the Xcode Command Line Tools (`swiftc`). Grant the
   host permission to record screen and system audio in Privacy & Security.
   The first live run compiles `host/SystemAudio.swift` into `build/SystemAudio`.
2. Start with a test pattern and quiet stereo tones. Substitute your computer's
   LAN IP and keep the Switch volume low at first.

   ```sh
   python3 host/h264.py --preset test --bind 192.168.1.42 --audio
   ```

3. Select the host. Press **− (Minus)** in the menu to enable audio, then
   **A** to connect. Expect 440 Hz on the left and 660 Hz on the right.
   During playback **−** mutes or unmutes locally. Muting keeps capture
   running. Disconnect with **B** and disable audio in the menu to stop
   requesting it. Restart the host without `--audio` to disable sharing.
4. Stop the test with Ctrl+C. Run one live host command below. Add `--mouse`
   if needed.

   ```sh
   python3 host/h264.py --preset mac --bind 192.168.1.42 --audio
   python3 host/switchdisplay.py --preset mac-mirror --bind 192.168.1.42 --audio
   ```

One native viewer at a time receives 48 kHz stereo Opus in 20 ms packets.
Allow UDP 8093 from the host to the Switch alongside TCP 8090 for video.
If video plays silently, check both toggles, permissions, firewall and host
logs. The viewer reports missing audio on disconnect. Live capture and
on-console playback remain unverified. Audio and video have independent
timing, so synchronization can vary with Wi-Fi and video decoding latency.

## Touchscreen and Joy-Con mouse on macOS

Use the updated host and viewer together. Grant the terminal Screen Recording
and Accessibility permissions in System Settings → Privacy & Security, then
restart the terminal. Start one of these commands with your Mac's LAN IP.

```sh
# H.264
python3 host/h264.py --preset mac --bind 192.168.1.42 --screen 0 --mouse

# MJPEG
python3 host/switchdisplay.py --preset mac-mirror --bind 192.168.1.42 --screen 0 --mouse
```

1. Select your computer in the Switch menu and check its IP and Mouse label.
2. Press **L** and enter the eight-digit PIN printed by the Mac, including any
   leading zeros. Press **A** to connect. Editing the IP clears the PIN.
3. Test on an empty desktop area before trying a drag. Press **B** to
   disconnect. Press **L** again in the menu to clear the PIN for view-only use.

| Input | Action |
| --- | --- |
| One finger | Touch down to press left, slide to drag, lift to release |
| Left stick | Move the pointer, with faster movement at larger deflections |
| ZR | Left click, or hold while moving to drag |
| ZL | Right click |
| Right stick up/down | Scroll vertically |
| B / + | Disconnect / exit |

The mouse follows the selected display. Touching a black bar releases a drag.
Multiple fingers cancel touch until all fingers lift. If the input connection
drops or goes idle for 1.5 seconds, the host releases held buttons. The PIN
lasts until the host restarts. Restart the host without `--mouse` to disable
control for everyone.

Keep TCP 8090 (video) and 8091 (mouse) on a trusted private network. The PIN
protects mouse access only. Both channels, including the PIN, travel in
plaintext. Mouse mode requires live Mac capture. It is unavailable for test
patterns, custom sources, tiled or stretched video, and browser dry runs.

## MJPEG compatibility mode

Select **MJPEG** with **Y** before connecting to the original Python host.

1. Copy `build/SwitchDisplay.nro` to `sdmc:/switch/SwitchDisplay/SwitchDisplay.nro`.
2. On the computer, install Python 3.10+ and FFmpeg. From this repo, start a
   test pattern, replacing the example address with the computer's LAN IPv4.

   ```sh
   python3 host/switchdisplay.py --preset test --bind 192.168.1.42 --port 8090 --width 960 --height 540 --fps 15
   ```

3. Open Switch Display, select the MJPEG host and press **A**. Look for moving color bars. Press **B**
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
libjpeg-turbo, libopus and pkg-config for libavcodec, libavutil and libswscale.
On macOS, `ENCODER=videotoolbox make test` checks hardware encoding.
Both desktop tests use software decoding and two connections to port 18091.
Switch NVDEC playback has not been verified on a console.
The synthetic stereo tests use TCP 8090 and UDP 8093 on loopback. Stop any
other host first. Set JPEG_PREFIX and OPUS_PREFIX for custom library paths. The live test uses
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
