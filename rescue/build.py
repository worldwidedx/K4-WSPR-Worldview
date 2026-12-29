"""Wrap the existing signed release. Never repack or resign the radio ZIP."""
import hashlib
from pathlib import Path
import sys
import tempfile
import zipfile

here = Path(__file__).resolve().parent
root = here.parent
sys.path.insert(0, str(root))
import offline


def build():
    host = root.parent / "K4 Firmware/K4-FT8" / offline.HOST.name
    target = root / "dist/K4-WSPR-SystemRescue.zip"
    target.parent.mkdir(exist_ok=True)
    inputs = [here / "Install-K4-WSPR", here / "offline.py", root / "wspr_admin.py",
              root / "wspr_update.py", host, root / "build/K4-WSPR-Install.zip"]
    contents = {p.name: p.read_bytes() for p in inputs}
    for name in ("Install-K4-WSPR", "offline.py", "wspr_admin.py", "wspr_update.py"):
        contents[name] = contents[name].replace(b"\r\n", b"\n")
    contents["SHA256SUMS"] = "".join(
        f"{offline.sha(data)}  {name}\n" for name, data in contents.items()).encode()
    with tempfile.TemporaryDirectory() as tmp:
        archive = Path(tmp) / target.name
        with zipfile.ZipFile(archive, "w") as z:
            for name, data in contents.items():
                info = zipfile.ZipInfo("K4-WSPR/" + name)
                info.external_attr = 0o100644 << 16
                z.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(archive) as z:
            z.extractall(tmp)
        offline.package(Path(tmp) / "K4-WSPR")
        target.write_bytes(archive.read_bytes())
    checksum = hashlib.sha256(target.read_bytes()).hexdigest()
    target.with_suffix(".zip.sha256").write_bytes(f"{checksum}  {target.name}\n".encode())
    print(target, checksum)


if __name__ == "__main__":
    build()
