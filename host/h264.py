"""Single-viewer 720p H.264 host for Switch Display."""
import argparse
import http.server
import select
import signal
import socket
import subprocess
import sys
import time


def command(args):
    rate = str(args.fps)
    cmd = ["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error"]
    if args.preset == "test":
        cmd += ["-re", "-f", "lavfi", "-i", f"testsrc2=size=1280x720:rate={rate}"]
    else:
        cmd += ["-f", "avfoundation", "-framerate", rate, "-pixel_format", "nv12",
                "-capture_cursor", "1", "-i", f"Capture screen {args.screen}:none"]
    cmd += ["-an", "-vf", "scale=1280:720:force_original_aspect_ratio=decrease:"
            "force_divisible_by=2,pad=1280:720:(ow-iw)/2:(oh-ih)/2,setsar=1",
            "-fps_mode", "passthrough"]
    if args.encoder == "videotoolbox":
        cmd += ["-pix_fmt", "nv12", "-c:v", "h264_videotoolbox", "-allow_sw", "0",
                "-realtime", "1", "-prio_speed", "1"]
    else:
        cmd += ["-pix_fmt", "yuv420p", "-c:v", "libx264", "-preset", "ultrafast",
                "-tune", "zerolatency"]
    return cmd + ["-bf", "0", "-g", rate, "-b:v", f"{args.mbps}M",
                  "-bsf:v", "h264_metadata=aud=insert", "-flush_packets", "1",
                  "-f", "h264", "pipe:1"]


class Viewer(http.server.BaseHTTPRequestHandler):
    def setup(self):
        self.request.settimeout(5)
        super().setup()

    def do_GET(self):
        if self.path != "/h264":
            self.send_error(404)
            return
        self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        try:
            proc = subprocess.Popen(self.server.command, stdout=subprocess.PIPE, bufsize=0)
        except OSError:
            self.send_error(503, "Cannot start FFmpeg")
            return
        audio = None
        started = False
        last = time.monotonic()
        try:
            while time.monotonic() - last < 10:
                ready, _, _ = select.select([proc.stdout, self.connection], [], [], 0.5)
                if self.connection in ready:
                    return
                if proc.stdout not in ready:
                    continue
                chunk = proc.stdout.read(65536)
                if not chunk:
                    break
                if not started:
                    self.send_response(200)
                    self.send_header("Content-Type", "video/h264")
                    self.send_header("Cache-Control", "no-store")
                    self.end_headers()
                    started = True
                    import sound
                    audio = sound.start(self)
                self.wfile.write(chunk)
                last = time.monotonic()
            if not started:
                self.send_error(503, "No encoder output")
        except (ConnectionError, TimeoutError):
            pass
        finally:
            if audio:
                audio.stop()
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.communicate(timeout=2)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            proc.stdout.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    import discovery
    discovery.options(parser)
    parser.add_argument("--audio", action="store_true", help="offer Mac system audio or synthetic test tones")
    parser.add_argument("--mouse", action="store_true", help="enable PIN-protected native Mac mouse control")
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8090)
    parser.add_argument("--preset", choices=["test", "mac"], default="test")
    parser.add_argument("--screen", type=int, default=0)
    parser.add_argument("--fps", type=int, choices=[30, 60], default=30)
    parser.add_argument("--mbps", type=int, choices=range(1, 31), default=6)
    parser.add_argument("--encoder", choices=["videotoolbox", "x264"], default="videotoolbox")
    args = parser.parse_args()
    if args.preset == "mac" and (sys.platform != "darwin" or args.screen < 0):
        parser.error("Mac capture requires macOS and a nonnegative display index")
    with http.server.HTTPServer((args.bind, args.port), Viewer) as server:
        import sound
        server.sound = sound.prepare(args)
        controls = None
        if args.mouse:
            if args.preset != "mac" or args.port != 8090:
                parser.error("--mouse requires --preset mac on port 8090")
            import mouse
            import switchdisplay
            controls = mouse.start(switchdisplay, args.bind, args.screen)
        server.command = command(args)
        print(f"http://{args.bind}:{server.server_port}/h264 | {args.encoder} | "
              f"{args.preset} | trusted networks only", flush=True)
        def stop(signum, frame):
            raise KeyboardInterrupt

        signal.signal(signal.SIGTERM, stop)
        responder = discovery.start(args, server, "H")
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            if responder:
                responder.stop()
            if controls:
                controls.stop()


if __name__ == "__main__":
    main()
