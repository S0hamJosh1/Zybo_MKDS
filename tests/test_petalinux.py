import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('install', ROOT/'scripts/install_petalinux.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class InstallTests(unittest.TestCase):
    def test_preserves_project_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp)
            config = project/'project-spec/configs/config'
            config.parent.mkdir(parents=True); config.write_text('existing configuration\n')
            main = project/'project-spec/meta-user/recipes-bsp/device-tree/files/system-user.dtsi'
            main.parent.mkdir(parents=True); main.write_text('/include/ "system-conf.dtsi"\n// custom node\n')
            module.install(project)
            before = {p.relative_to(project): p.read_bytes() for p in project.rglob('*') if p.is_file()}
            module.install(project)
            self.assertEqual(before, {p.relative_to(project): p.read_bytes() for p in project.rglob('*') if p.is_file()})
            self.assertIn('// custom node', main.read_text())
            self.assertIn('/include/ "zybo-project.dtsi"', main.read_text())
            self.assertIn('/include/ "zybo-z7-board.dtsi"', main.read_text())
            recipe = project/'project-spec/meta-user/recipes-bsp/device-tree/device-tree.bbappend'
            self.assertIn('file://zybo-project.dtsi', recipe.read_text())
            self.assertIn('file://zybo-z7-board.dtsi', recipe.read_text())
            generated = main.with_name('zybo-project.dtsi')
            self.assertNotIn('/include/ "system-conf.dtsi"', generated.read_text())
            self.assertIn('zybo-controls', generated.read_text())
            generated.write_text('user modified')
            with self.assertRaisesRegex(ValueError, 'differs'):
                module.install(project)

    def test_requires_actual_project_structure(self):
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ValueError): module.install(Path(temp))
