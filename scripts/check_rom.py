"""Check a user-supplied ROM without copying it or extracting assets."""
import argparse
import hashlib
from pathlib import Path

REGIONS = {
    "usa": (b"AMCE", "691e00d9a5dd80b04f80cc7559503e8b06848785"),
    "eur": (b"AMCP", "ce97d9b43f0d3ca0d48b781983e8a16f6393378f"),
}

def inspect(path):
    digest = hashlib.sha1()
    with Path(path).open("rb") as src:
        header = src.read(0x200)
        digest.update(header)
        for block in iter(lambda: src.read(1024 * 1024), b""):
            digest.update(block)
    code = header[12:16]
    return code, digest.hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--region", choices=REGIONS, default="usa", help="Must match MKDS_REGION used to build the executable")
    args = parser.parse_args()
    code, digest = inspect(args.rom)
    print(f"Game code: {code.decode('ascii', errors='replace')}; SHA-1: {digest}")
    if (code, digest) != REGIONS[args.region]:
        raise SystemExit(f"Dump does not match the selected {args.region} build. No files were changed.")
    print(f"Exact {args.region} dump matches the selected build. This check does not prove gameplay compatibility. Keep it outside Git.")

if __name__ == "__main__":
    main()
