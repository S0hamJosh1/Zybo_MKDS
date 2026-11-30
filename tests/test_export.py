from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class ExportTests(unittest.TestCase):
    def test_publishing_does_not_truncate_an_open_executable(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp); build = folder/'build'; out = folder/'export'
            (build/'mkds-upstream').mkdir(parents=True)
            (build/'CMakeCache.txt').write_text('ZYBO_HEADLESS:BOOL=OFF\n')
            (build/'zybo_diagnostics').write_bytes(b'diagnostic')
            source = build/'mkds-upstream/mkds-zybo'
            source.write_bytes(b'old executable with a longer mapped image')
            command = ['bash', str(ROOT/'scripts/export_arm.sh'), str(build), str(out)]
            subprocess.run(command, check=True, capture_output=True)
            published = out/'reference/mkds-zybo/mkds-zybo'
            with published.open('rb') as running:
                source.write_bytes(b'new')
                subprocess.run(command, check=True, capture_output=True)
                self.assertEqual(running.read(), b'old executable with a longer mapped image')
                self.assertEqual(published.read_bytes(), b'new')
            subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=published.parent,
                           check=True, capture_output=True)
