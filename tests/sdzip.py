"""Create and check an SD card ZIP using the NRO from the latest build."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

nro = Path("build/SwitchDisplay.nro")
dest = Path("build/SwitchDisplay-0.3.0.zip")
member = "switch/SwitchDisplay/SwitchDisplay.nro"
with ZipFile(dest, "w", ZIP_DEFLATED) as archive:
    archive.write(nro, member)
with ZipFile(dest) as archive:
    assert archive.namelist() == [member]
    assert archive.read(member) == nro.read_bytes()
print(f"Verified {dest}")
