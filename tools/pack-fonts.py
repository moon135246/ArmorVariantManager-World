"""Build only the WorldDiff offline Chinese font supplement from the original OTFs."""
from pathlib import Path
import argparse
import hashlib
import zipfile

ROOT = Path(__file__).resolve().parents[1]
FONTS = ROOT / "third_party" / "noto"
PATH = "nativePC/plugins/WorldDiff/Fonts/"
EXPECTED = {
    "Regular": "faa6c9df652116dde789d351359f3d7e5d2285a2b2a1f04a2d7244df706d5ea9",
    "Bold": "c6cb5a93abaa9edc8ee7463b7ebb7f42d618d40e6ed2f7a5371c97b0b64767c0",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="New absolute output ZIP path")
    dest = parser.parse_args().output
    if not dest.is_absolute() or dest.suffix.lower() != ".zip":
        parser.error("Use a new absolute .zip path")
    items = {}
    for weight, digest in EXPECTED.items():
        data = (FONTS / f"NotoSansSC-{weight}.otf").read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError("Unexpected OTF " + weight)
        items[weight + ".otf"] = data
    items["OFL.txt"] = (FONTS / "LICENSE").read_bytes()
    items["README.md"] = (ROOT / "docs" / "OPTIONAL_FONTS.md").read_bytes()
    items["SHA256.txt"] = "".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in items.items()
    ).encode()
    with zipfile.ZipFile(dest, "x") as archive:
        for name, data in items.items():
            info = zipfile.ZipInfo(PATH + name, (2026, 12, 26, 0, 0, 0))
            info.create_system = 0
            info.external_attr = 32
            archive.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(dest) as archive:
        for name, data in items.items():
            if archive.read(PATH + name) != data:
                raise ValueError("Readback failed " + name)
    print(hashlib.sha256(dest.read_bytes()).hexdigest(), dest.stat().st_size, dest)


if __name__ == "__main__":
    main()
