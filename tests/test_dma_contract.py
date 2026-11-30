"""Keep generated device tree and the package license reference consistent."""
from pathlib import Path
import hashlib
import unittest

ROOT = Path(__file__).resolve().parents[1]

class DmaPackagingTests(unittest.TestCase):
    def test_recipe_license_checksum(self):
        recipe = ROOT / 'linux/recipes-modules/zybo-rix-dma'
        line = (recipe / 'files/zybo_rix_dma.c').read_bytes().splitlines(keepends=True)[0]
        self.assertIn('md5=' + hashlib.md5(line).hexdigest(), (recipe / 'zybo-rix-dma.bb').read_text())

    def test_device_tree_uses_project_driver(self):
        dts = (ROOT / 'linux/system-user.dtsi').read_text()
        driver = (ROOT / 'linux/recipes-modules/zybo-rix-dma/files/zybo_rix_dma.c').read_text()
        self.assertIn('"zybo,rasterix-dma"', dts)
        self.assertIn('"zybo,rasterix-dma"', driver)
        self.assertIn('dma-names = "tx", "rx";', dts)

if __name__ == '__main__': unittest.main()
