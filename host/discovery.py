"""Answer Switch Display discovery requests over LAN UDP."""
import ipaddress
import re
import socket
import threading
import time


def options(parser):
    parser.add_argument("--no-discovery", action="store_true", help="disable LAN discovery")
    parser.add_argument("--name", help="computer name shown on Switch")


def reply(data, mode, mouse, name):
    if not re.fullmatch(rb"SD2\?1 [0-9a-f]{16}", data):
        return None
    label = re.sub(r"[^a-zA-Z0-9 ._-]", "_", name).strip()[:28].strip() or "Computer"
    return b"SD2!1 " + data[6:] + f" {mode} {int(mouse)} {label}".encode()


class Responder:
    def __init__(self, bind, mode, mouse, name, port=8092):
        self.done = threading.Event()
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            # Wildcard binding lets us receive LAN broadcasts.
            self.sock.bind(("", port))
            self.sock.settimeout(0.25)
        except OSError:
            self.sock.close()
            raise
        self.thread = threading.Thread(target=self.run, args=(bind, mode, mouse, name), daemon=True)
        self.thread.start()

    def run(self, bind, mode, mouse, name):
        next_reply = 0
        while not self.done.is_set():
            try:
                data, peer = self.sock.recvfrom(128)
                message = reply(data, mode, mouse, name)
                if not message or time.monotonic() < next_reply:
                    continue
                address = ipaddress.ip_address(peer[0])
                if not address.is_private or address.is_unspecified or address.is_multicast:
                    continue
                # Only reply if the video IP is on the return route.
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
                    route.connect(peer)
                    if bind != "0.0.0.0" and route.getsockname()[0] != bind:
                        continue
                self.sock.sendto(message, peer)
                next_reply = time.monotonic() + 0.05
            except OSError:
                continue

    def stop(self):
        self.done.set()
        self.thread.join()
        self.sock.close()


def start(args, server, mode):
    bind, port = server.server_address[:2]
    if (args.no_discovery or port != 8090 or ipaddress.ip_address(bind).is_loopback
            or getattr(args, "tiles", None)):
        return None
    name = args.name or socket.gethostname().split(".")[0]
    try:
        return Responder(bind, mode, args.mouse, name)
    except OSError as exc:
        print(f"Discovery unavailable ({exc}). Enter IP manually with X.", flush=True)
        return None
