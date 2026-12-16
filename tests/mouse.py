import socket
import sys
import threading
import time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
import mouse


class Fake:
    events = []

    def post(self, *event):
        self.events.append(event)

    def position(self):
        return (-500, 0)


device = Fake()
p = mouse.Pointer(device, (-1000, -100, 1000, 1000))
p.apply(279, 10, 5, 0)
assert not device.events
p.apply(280, 0, 5, 0)
p.apply(999, 719, 5, 0)
p.apply(0, 0, 0, 0)
assert device.events == [(1,-1000,-100,0), (6,-1,899,0), (2,-1,899,0)]
p.apply(0, 0, 2, 0)
p.apply(5, 4, 2, 0)
p.release()
assert device.events[-3:] == [(3,-500,0,1), (7,-495,4,1), (4,-495,4,1)]
p.apply(0, 0, 0, -1)
assert device.events[-1][0] == 22
with mouse.Server(("127.0.0.1", 0), mouse.Handler) as server:
    server.pin = b"01234567"
    server.pointer = p
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with socket.create_connection(server.server_address, timeout=3) as sock:
        sock.sendall(b"99999999")
        assert sock.recv(1) == b""
    for reason in ("disconnect", "invalid", "timeout"):
        device.events.clear()
        with socket.create_connection(server.server_address, timeout=3) as sock:
            sock.sendall(server.pin)
            assert sock.recv(1) == b"K"
            sock.sendall(mouse.REPORT.pack(0, 0, 1, 0))
            if reason == "invalid":
                sock.sendall(mouse.REPORT.pack(0, 0, 255, 0))
            if reason != "disconnect":
                assert sock.recv(1) == b""
        for _ in range(100):
            if len(device.events) == 2:
                break
            time.sleep(0.01)
        assert [e[0] for e in device.events] == [1, 2]
    server.shutdown()

if len(sys.argv) > 1:
    import subprocess
    device.events.clear()
    with mouse.Server(("127.0.0.1", 0), mouse.Handler) as server:
        server.pin = b"12345678"
        server.pointer = mouse.Pointer(device, (-1280, -360, 1280, 720))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        subprocess.run([sys.argv[1], str(server.server_address[1])], check=True, timeout=5)
        server.shutdown()
        assert [e[0] for e in device.events] == [1,6,2,3,7,22,4,1,2], device.events
        assert device.events[0][1:3] == (-640, 0)
        assert device.events[3][1:3] == (-500, 0)
        assert device.events[4][1] < -500 and device.events[4][2] < 0
        assert device.events[5][-1] == -1
