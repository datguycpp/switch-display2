"""Opt-in native mouse input on the trusted LAN. One controller at a time."""
import ctypes
import secrets
import socketserver
import struct
import threading
import time

REPORT = struct.Struct("!hhBb")  # x,y (absolute touch or relative), buttons + touch flag, wheel


class Quartz:
    def __init__(self, api):
        self.api = api
        self.q = api._coregraphics()
        self.wheel = self.q.cg.CGEventCreateScrollWheelEvent
        self.wheel.restype = ctypes.c_void_p
        self.wheel.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32]

    def position(self):
        point = self.api._pointer_location(self.q)
        return round(point.x), round(point.y)

    def post(self, kind, x, y, button=0):
        q = self.q
        if kind == 22:
            event = self.wheel(None, 1, 1, ctypes.c_int32(button))
        else:
            event = q.cg.CGEventCreateMouseEvent(None, kind, q.CGPoint(x, y), button)
        if not event:
            raise OSError("Cannot create mouse event")
        q.cg.CGEventPost(0, event)
        q.cf.CFRelease(event)


class Pointer:
    def __init__(self, device, bounds):
        self.device = device
        self.bounds = bounds
        self.held = 0
        self.pos = None

    def release(self):
        if self.held:
            self.device.post(2 if self.held == 1 else 4, *self.pos, self.held - 1)
            self.held = 0

    def apply(self, x, y, flags, wheel):
        if flags not in (0, 1, 2, 5) or abs(wheel) > 3:
            raise ValueError("Invalid mouse state")
        bx, by, w, h = self.bounds
        if flags == 5:
            if not (0 <= x < 1280 and 0 <= y < 720):
                raise ValueError("Invalid touch")
            # Fit the captured display inside the Switch framebuffer.
            fw, fh = min(1280, 720*w//h), min(720, 1280*h//w)
            x, y = x-(1280-fw)//2, y-(720-fh)//2
            if not (0 <= x < fw and 0 <= y < fh):
                self.release()
                return
            pos = bx+x*(w-1)//max(1, fw-1), by+y*(h-1)//max(1, fh-1)
        else:
            if abs(x) > 128 or abs(y) > 128:
                raise ValueError("Invalid movement")
            if not (x or y or flags or wheel):
                self.release()
                return
            px, py = self.pos if self.held else self.device.position()
            pos = min(max(px+x, bx), bx+w-1), min(max(py+y, by), by+h-1)
        button = flags & 3
        if button != self.held:
            self.release()
        if button and not self.held:
            self.device.post(1 if button == 1 else 3, *pos, button-1)
            self.held = button
        elif x or y or flags == 5:
            if pos != self.pos or not self.held:
                self.device.post((5, 6, 7)[button], *pos, max(0, button-1))
        self.pos = pos
        if wheel:
            self.device.post(22, *pos, wheel)


class Handler(socketserver.StreamRequestHandler):
    timeout = 1.5

    def handle(self):
        server = self.server
        try:
            if not secrets.compare_digest(self.rfile.read(8), server.pin):
                time.sleep(0.25)
                return
            self.wfile.write(b'K')
            while not server.stopping.is_set():
                data = self.rfile.read(REPORT.size)
                if server.stopping.is_set() or len(data) != REPORT.size:
                    break
                server.pointer.apply(*REPORT.unpack(data))
        except (OSError, ValueError):
            pass
        finally:
            server.pointer.release()


class Server(socketserver.TCPServer):
    allow_reuse_address = True

    def __init__(self, *args):
        super().__init__(*args)
        self.stopping = threading.Event()

    def stop(self):
        self.stopping.set()
        self.shutdown()
        self.server_close()


def start(api, bind, screen):
    displays = api.mac_displays()
    if not 0 <= screen < len(displays):
        raise SystemExit("Mouse control needs an active Mac display")
    if not api.accessibility_trusted():
        raise SystemExit(api.ACCESSIBILITY_HELP)
    screen = displays[screen]
    server = Server((bind, 8091), Handler)
    server.pointer = Pointer(Quartz(api), (*screen["origin"], *screen["size"]))
    server.pin = f"{secrets.randbelow(100000000):08d}".encode()
    print(f"Native mouse PIN {server.pin.decode()} (TCP 8091, trusted LAN only)", flush=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server
