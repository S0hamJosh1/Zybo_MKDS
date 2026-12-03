import copy
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("generator", ROOT / "scripts/generate_config.py")
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)

class MemoryLayoutTests(unittest.TestCase):
    def setUp(self):
        self.config = json.loads((ROOT / "config/zybo_z7_10.json").read_text())

    def test_generated_files_are_current(self):
        for name, text in generator.generate(self.config).items():
            self.assertEqual((ROOT / name).read_text(), text, name)

    def test_framebuffer_parent_translates_physical_addresses(self):
        # Without the parent bus description, simplefb probes without a memory
        # resource on the Zynq kernel even though the framebuffer reg is present.
        tree = generator.generate(self.config)['linux/system-user.dtsi']
        parent = tree.split('    chosen {', 1)[1].split('        framebuffer@', 1)[0]
        self.assertIn('#address-cells = <1>;', parent)
        self.assertIn('#size-cells = <1>;', parent)
        self.assertIn('ranges;', parent)

    def test_rejects_overlapping_render_and_scanout_buffers(self):
        self.config["memory"]["scanout"] = self.config["memory"]["color0"]
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            generator.generate(self.config)

    def test_rejects_buffer_outside_reserved_ddr(self):
        self.config["memory"]["scanout"] = "0x02000000"
        with self.assertRaisesRegex(ValueError, "out-of-bounds"):
            generator.generate(self.config)

    def test_rejects_texture_overlap(self):
        self.config["memory"]["texture_bytes"] = "0x01800000"
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            generator.generate(self.config)

    def test_stencil_metadata_is_four_bytes_per_pixel(self):
        # This would fit with two-byte stencil allocation but overlaps the
        # current 32-bit stencil/fog metadata plane.
        self.config["memory"]["scanout"] = "0x018e1000"
        with self.assertRaisesRegex(ValueError, "Overlapping"):
            generator.generate(self.config)

if __name__ == "__main__":
    unittest.main()
