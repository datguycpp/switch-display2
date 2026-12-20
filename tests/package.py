"""Check the packaged NRO's segment bounds, icon and menu metadata."""
from pathlib import Path
from struct import unpack_from

data = Path("build/SwitchDisplay.nro").read_bytes()
assert data[16:20] == b"NRO0"
size, = unpack_from("<I", data, 24)
assert 0x80 < size <= len(data) - 56
for offset in (32, 40, 48):
    start, length = unpack_from("<II", data, offset)
    assert length and start + length <= size

assets = data[size:]
assert assets[:4] == b"ASET"
icon, icon_size, nacp, nacp_size = unpack_from("<4Q", assets, 8)
assert icon_size and icon + icon_size <= len(assets)
assert assets[icon:icon+2] == b"\xff\xd8"
assert nacp_size == 0x4000 and nacp+nacp_size <= len(assets)
assert assets[nacp:].startswith(b"Switch Display\0")
assert assets[nacp+0x3060:].startswith(b"0.5.0\0")
print(f"Verified Switch Display 0.5.0 NRO ({len(data):,} bytes)")
