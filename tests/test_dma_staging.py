from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DmaStagingTests(unittest.TestCase):
    @unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("c++"), "Linux C++ compiler required")
    def test_real_transport_with_mock_kernel(self):
        rix = ROOT / "third_party/RasterIX/lib"
        if not (rix / "gl/IBusConnector.hpp").exists():
            self.skipTest("Fetch pinned dependencies first")
        with tempfile.TemporaryDirectory(prefix="zybo-dma-") as directory:
            binary = Path(directory) / "test"
            includes = [ROOT / "software/src", ROOT / "linux/recipes-modules/zybo-rix-dma/files",
                        rix / "gl", rix / "3rdParty/span/include"]
            args = ["c++", "-O2", "-std=c++17", str(ROOT / "tests/test_dma_staging.cpp"), "-o", str(binary)]
            for path in includes:
                args += ["-I", str(path)]
            args += [f"-Wl,--wrap={name}" for name in ("open", "close", "mmap", "munmap", "ioctl")]
            subprocess.run(args, check=True)
            subprocess.run([str(binary)], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()
