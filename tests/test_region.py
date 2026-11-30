import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("prepare", ROOT / "scripts/prepare_port.py")
prepare = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prepare)

class RegionPatchTests(unittest.TestCase):
    def test_region_selects_sources_and_both_compilation_targets(self):
        path = ROOT / "third_party/mkds-android/port/CMakeLists.txt"
        if not path.exists(): self.skipTest("Fetch pinned dependencies first")
        result = prepare.patch_cmake(path.read_text())
        self.assertIn("set(DECOMP_VERSION ${MKDS_REGION})", result)
        self.assertEqual(result.count("version_${MKDS_REGION_UPPER}"), 2)
        self.assertNotIn("version_EUR", result)

    def test_loader_preserves_region_mismatch_rejection(self):
        path = ROOT / "third_party/mkds-android/port/platform/hostside/hostapi_impl.c"
        if not path.exists(): self.skipTest("Fetch pinned dependencies first")
        result = prepare.patch_rom_loader(path.read_text())
        self.assertIn('PORT_ROM_CODE "AMCE"', result)
        self.assertIn('PORT_ROM_CODE "AMCP"', result)
        self.assertIn("memcmp(s_rom + 0x0c, PORT_ROM_CODE, 4) != 0", result)
        self.assertIn('fstat(fd, &st) != 0', result)
        self.assertIn('(uint64_t) st.st_size > UINT32_MAX', result)

    def test_upstream_drift_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Upstream drift"):
            prepare.patch_cmake("set(DECOMP_VERSION unknown)")

if __name__ == "__main__": unittest.main()
