import hashlib
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'scripts'))
spec = importlib.util.spec_from_file_location('package', ROOT/'scripts/package_phase2.py')
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)

class PackageGuards(unittest.TestCase):
    def test_rejects_model_hooks_stale_sources_and_corrupt_exports(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            options = '\n'.join(('ZYBO_HEADLESS:BOOL=OFF', 'ZYBO_GAME_TESTS:BOOL=OFF',
                'ZYBO_ENABLE_RASTERIX:BOOL=ON', 'ZYBO_RASTERIX_MODEL:BOOL=OFF', 'MKDS_REGION:STRING=usa'))
            (folder/'build-options.txt').write_text(options)
            (folder/'source.sha256').write_text(package.fingerprint(ROOT))
            data = bytearray(52); data[:6] = b'\x7fELF\x01\x01'; data[18] = 40
            names = ('mkds-zybo', 'zybo_diagnostics', 'zybo_rix_smoke')
            for name in names: (folder/name).write_bytes(data)
            digest = hashlib.sha256(data).hexdigest()
            (folder/'SHA256SUMS').write_text(''.join(f'{digest}  {name}\n' for name in names))
            files = package.collect(folder)
            self.assertIn('opt/zybo-mkds/mkds-zybo', files)
            for bad in ('ZYBO_GAME_TESTS', 'ZYBO_RASTERIX_MODEL', 'ZYBO_HEADLESS'):
                (folder/'build-options.txt').write_text(options.replace(f'{bad}:BOOL=OFF', f'{bad}:BOOL=ON'))
                with self.assertRaisesRegex(ValueError, 'Unsafe'): package.collect(folder)
            (folder/'build-options.txt').write_text(options)
            (folder/'mkds-zybo').write_bytes(b'corrupted')
            with self.assertRaisesRegex(ValueError, 'Hash mismatch'): package.collect(folder)
            (folder/'source.sha256').write_text('old sources')
            with self.assertRaisesRegex(ValueError, 'predate'): package.collect(folder)
