import socket
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
import discovery

probe = b"SD2?1 0123456789abcdef"
for invalid in [b"", probe[:-1], probe+b"x", probe.replace(b"1 ", b"2 "), probe[:-1]+b"g"]:
    assert discovery.reply(invalid, "H", False, "test") is None
assert discovery.reply(probe, "J", True, "A\nB") == b"SD2!1 0123456789abcdef J 1 A_B"
args = SimpleNamespace(no_discovery=False, tiles=None)
server = SimpleNamespace(server_address=("127.0.0.1", 8090))
assert discovery.start(args, server, "H") is None
server.server_address = ("0.0.0.0", 8090)
args.tiles = (4, 4)
assert discovery.start(args, server, "J") is None
args.tiles = None
args.no_discovery = True
assert discovery.start(args, server, "H") is None
for mode in ("H", "J"):
    responder = discovery.Responder("127.0.0.1", mode, True, "Test Mac", 0)
    port = responder.sock.getsockname()[1]
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
            client.settimeout(2)
            client.sendto(probe, ("127.0.0.1", port))
            data, peer = client.recvfrom(128)
            assert data == discovery.reply(probe, mode, True, "Test Mac")
            assert peer == ("127.0.0.1", port)
        if len(sys.argv) > 1:
            subprocess.run([sys.argv[1], str(port), mode], check=True, timeout=5)
    finally:
        responder.stop()
