"""Regression coverage for every tracked Rack patch and its graph references."""
import contextlib
import io
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


class VerifyPatches(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with patch.object(sys, 'argv', ['verify.py']), patch.object(sys, 'path', [str(ROOT), *sys.path]), \
                contextlib.redirect_stdout(io.StringIO()):
            cls.verify = runpy.run_path(str(ROOT / 'verify.py'))

    def test_tracked_samples(self):
        names = subprocess.check_output(['git', 'ls-files', '-z', '*.vcv'], cwd=ROOT, env=dict(os.environ)).decode().split('\0')
        checked = set(self.verify['samples']) | {self.verify['lab']}
        self.assertEqual([], [name for name in names if name and ROOT / name not in checked])

    def test_missing_references(self):
        original = (ROOT / 'audio/examples/filtercult/Chord.vcv').read_bytes()
        for case in ('duplicate', 'cable', 'Glue', 'Goto'):
            with self.subTest(case=case):
                data = json.loads(original)
                modules = data['modules']
                if case == 'duplicate':
                    modules.append(modules[0])
                elif case == 'cable':
                    data['cables'][0]['inputModuleId'] = -2
                else:
                    field = 'labels' if case == 'Glue' else 'jumpPoints'
                    target = next(m for m in modules if m['model'] == case)
                    target['data'][field][0]['moduleId'] = -2
                with self.assertRaises(ValueError):
                    self.verify['patch'](json.dumps(data), case)
