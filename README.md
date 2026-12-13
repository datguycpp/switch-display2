# Switch Display 2

A native Nintendo Switch homebrew viewer and Python desktop streaming host.
The first version is view-only. It decodes baseline MJPEG in software and
fits the picture to 1280×720. No browser, DNS changes or elevated host ports
are needed. It does not stream audio or forward controls to the desktop.

## First connection

Use a trusted private network. Anyone who can reach the host port can
view the stream. HTTP is unencrypted. Do not forward this port to the internet.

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

Run `make test` with a C++17 compiler, Python, FFmpeg and libjpeg-turbo.
Set JPEG_PREFIX for nonstandard library locations. The live test uses
loopback port 18090 and synthetic video, with no desktop capture.

Build with Docker Desktop from the project root. The pinned devkitPro image
includes devkitA64, libnx and the Switch port of libjpeg-turbo.

```sh
docker run --rm --network none -v "$PWD:/work" -w /work devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282 make -B
python3 tests/package.py
```

The output is `build/SwitchDisplay.nro`. The checks exercise the portable
code on the host and inspect the NRO file. The keyboard, controller, network
and display still require an on-console smoke test.
