"""Opt-in stereo Opus for the lifetime of one native video request."""
import ctypes as c
import ctypes.util
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import threading

SAMPLES = 960  # 20 ms per channel
PORT = 8093
_active = threading.Lock()


def library():
    for name in (ctypes.util.find_library("opus"), "/opt/homebrew/opt/opus/lib/libopus.dylib",
                 "/usr/local/opt/opus/lib/libopus.dylib"):
        if not name:
            continue
        try:
            lib = c.CDLL(name)
            break
        except OSError:
            continue
    else:
        raise SystemExit("Install libopus for --audio (brew install opus)")
    lib.opus_encoder_create.argtypes = [c.c_int, c.c_int, c.c_int, c.POINTER(c.c_int)]
    lib.opus_encoder_create.restype = c.c_void_p
    lib.opus_encoder_destroy.argtypes = [c.c_void_p]
    lib.opus_encoder_destroy.restype = None
    lib.opus_encode_float.argtypes = [c.c_void_p, c.POINTER(c.c_float), c.c_int, c.c_char_p, c.c_int]
    return lib


def prepare(args):
    if not args.audio:
        return None
    if args.port != 8090 or getattr(args, "source", None) or getattr(args, "tiles", None):
        raise SystemExit("--audio requires a native preset on port 8090")
    lib = library()
    if args.preset in (None, "test"):
        cmd = ["ffmpeg", "-nostdin", "-loglevel", "error", "-re", "-f", "lavfi", "-i",
               "aevalsrc=0.04*sin(440*2*PI*t)|0.04*sin(660*2*PI*t):s=48000",
               "-f", "f32le", "pipe:1"]
    elif sys.platform == "darwin" and args.preset in ("mac", "mac-mirror", "mac-extended"):
        source = Path(__file__).resolve().with_name("SystemAudio.swift")
        helper = source.parent.parent / "build" / "SystemAudio"
        helper.parent.mkdir(exist_ok=True)
        if not helper.exists() or source.stat().st_mtime > helper.stat().st_mtime:
            subprocess.run(["swiftc", "-parse-as-library", "-O", str(source), "-o", str(helper)],
                           check=True)
        cmd = [str(helper)]
    else:
        raise SystemExit("System audio requires a Mac preset or use --preset test")
    print("Audio enabled on request (UDP 8093, trusted LAN only)", flush=True)
    return lib, cmd


class Audio:
    def __init__(self, config, ip, token):
        self.lib, cmd = config
        self.dest = ip, PORT
        self.prefix = b"SDO1" + bytes.fromhex(token)
        self.proc = subprocess.Popen(cmd, stdout=subprocess.PIPE)
        self.thread = threading.Thread(target=self.send, daemon=True)
        self.thread.start()

    def send(self):
        error = c.c_int()
        encoder = self.lib.opus_encoder_create(48000, 2, 2049, c.byref(error))
        if not encoder:
            print("Opus encoder unavailable", file=sys.stderr)
            return
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                output = c.create_string_buffer(1200)
                seq = 0
                while True:
                    raw = self.proc.stdout.read(SAMPLES * 8)
                    if len(raw) != SAMPLES * 8:
                        return
                    pcm = (c.c_float * (SAMPLES * 2)).from_buffer_copy(raw)
                    size = self.lib.opus_encode_float(encoder, pcm, SAMPLES, output, len(output))
                    if size <= 0:
                        print(f"Opus encode error {size}", file=sys.stderr)
                        return
                    packet = self.prefix + struct.pack("!H", seq) + output.raw[:size]
                    sock.sendto(packet, self.dest)
                    seq = (seq + 1) & 65535
        finally:
            self.lib.opus_encoder_destroy(encoder)

    def stop(self):
        try:
            if self.proc.poll() is None:
                self.proc.terminate()
                try:
                    self.proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    self.proc.kill()
                    self.proc.wait()
            self.thread.join()
            self.proc.stdout.close()
        finally:
            _active.release()


def start(handler):
    config = getattr(handler.server, "sound", None)
    token = handler.headers.get("X-Switch-Opus", "")
    if not config or not re.fullmatch("[0-9a-f]{16}", token) or not _active.acquire(False):
        return None
    try:
        return Audio(config, handler.client_address[0], token)
    except OSError as exc:
        _active.release()
        print(f"Audio unavailable: {exc}", file=sys.stderr)
        return None
