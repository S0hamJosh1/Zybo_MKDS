import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("prepare", ROOT / "scripts/prepare_port.py")
prepare = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prepare)


class CompositorTests(unittest.TestCase):
    def test_upstream_drift(self):
        with self.assertRaisesRegex(ValueError, "Upstream drift"):
            prepare.patch_gpu2d("")

    @unittest.skipUnless(shutil.which("cc"), "native C compiler required")
    def test_matches_reference(self):
        platform = ROOT / "third_party/mkds-android/port/platform"
        source = platform / "gpu2d.c"
        if not source.exists():
            self.skipTest("Fetch pinned dependencies first")
        names = ("vram_map_build", "vram_ptr", "g_capture_done", "gpu2d_render",
                 "gpu2d_render_split", "gpu2d_render_part", "gpu2d_back_layer_2d",
                 "gpu2d_layers_on", "gpu2d_capture", "gpu2d_engine_a_on_top")
        with tempfile.TemporaryDirectory(prefix="zybo-gpu2d-") as directory:
            work = Path(directory)
            fast = work / "fast.c"
            fast.write_text(prepare.patch_gpu2d(source.read_text()))
            flags = ["cc", "-O2", "-std=c11", "-pthread", "-I", str(platform), "-I", str(platform / "include"),
                     "-I", str(ROOT / "software/include")]
            subprocess.run(flags + ["-c", str(source), "-o", str(work / "ref.o")] +
                           [f"-D{name}=ref_{name}" for name in names], check=True)
            subprocess.run(flags + [str(fast), str(ROOT / "tests/test_gpu2d.c"),
                           str(ROOT / "software/src/gpu2d_worker.c"),
                           str(work / "ref.o"), "-o", str(work / "test")], check=True)
            subprocess.run([str(work / "test")], check=True, timeout=90)


if __name__ == "__main__":
    unittest.main()
