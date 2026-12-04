from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class FrameOverlapTests(unittest.TestCase):
    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("cc"), "Linux native C compiler required")
    def test_actual_triple_buffer_stays_owned_until_acquire(self):
        platform = ROOT / "third_party/mkds-android/port/platform"
        if not (platform / "frame.c").exists():
            self.skipTest("Fetch pinned dependencies first")
        with tempfile.TemporaryDirectory(prefix="zybo-frame-") as directory:
            binary = Path(directory) / "test"
            subprocess.run(["cc", "-O2", "-std=c11", "-pthread", "-I", str(platform),
                            "-I", str(platform / "include"), str(ROOT / "tests/test_frame_overlap.c"),
                            str(platform / "frame.c"), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True, timeout=20)


if __name__ == "__main__":
    unittest.main()
