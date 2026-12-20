"""Exercise both HTTP endpoints with synthetic video and stereo tone packets."""
import subprocess
import sys
import time
import socket
from contextlib import closing
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
import sound

assert sound.prepare(SimpleNamespace(audio=False)) is None
handler = SimpleNamespace(server=SimpleNamespace(sound=None),
                          headers={"X-Switch-Opus": "1234567890abcdef"})
assert sound.start(handler) is None
handler.server.sound = True
for token in ("", "invalid", "0"*17):
    handler.headers["X-Switch-Opus"] = token
    assert sound.start(handler) is None

for script, path, flags in [("h264", "h264", ["--encoder", "x264"]),
                            ("switchdisplay", "mjpeg", [])]:
    cmd = [sys.executable, "host/"+script+".py", "--preset", "test", "--audio",
           "--bind", "127.0.0.1", "--port", "8090", *flags]
    with subprocess.Popen(cmd) as proc:
        try:
            for _ in range(50):
                assert proc.poll() is None
                try:
                    with closing(socket.create_connection(("127.0.0.1", 8090), timeout=1)):
                        break
                except ConnectionRefusedError:
                    time.sleep(0.1)
            assert proc.poll() is None
            subprocess.run(["build/audio", path], timeout=12, check=True)
            time.sleep(0.25)
        finally:
            proc.terminate()
            proc.wait(timeout=5)
