"""Check a user-supplied ROM without copying it or extracting assets."""
import argparse
import hashlib
from pathlib import Path

EXPECTED_CODE = b"AMCP"
EXPECTED_SHA1 = "ce97d9b43f0d3ca0d48b781983e8a16f6393378f"
KNOWN_USA_SHA1 = "691e00d9a5dd80b04f80cc7559503e8b06848785"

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
    args = parser.parse_args()
    code, digest = inspect(args.rom)
    print(f"Game code: {code.decode('ascii', errors='replace')}; SHA-1: {digest}")
    if code == b"AMCE" and digest == KNOWN_USA_SHA1:
        raise SystemExit("Recognized original US dump. The pinned native port requires Europe (AMCP); US compatibility is not yet implemented. No files were changed.")
    if code != EXPECTED_CODE or digest != EXPECTED_SHA1:
        raise SystemExit("Not the exact European dump supported by the pinned port. No files were changed.")
    print("Supported European dump. Keep it outside Git.")

if __name__ == "__main__":
    main()
