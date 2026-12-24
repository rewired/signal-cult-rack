"""Safety and isolation checks for the current-commit rehearsal."""
from contextlib import redirect_stderr
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

import release
from release import ci, delivery, docs, pages

SHA = 'a' * 40
VERSION = '2.2.0'


class HeadTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.assets = self.root/'assets'
        self.assets.mkdir()
        (self.root/'notes.md').write_text('Local notes', 'utf8')

    def test_command_is_exclusive(self):
        with patch.object(release, 'rehearse_head') as head, patch.object(release, 'candidate') as candidate, \
                patch.dict(os.environ, GITHUB_ACTIONS=''), redirect_stderr(io.StringIO()):
            for args in ('publish --head', 'prepare 2.2.1 --head', 'rehearse 2.2.0 --head',
                         'rehearse --head --reference uploads', 'library --head', 'install --head'):
                with patch.object(sys, 'argv', ['release.py', *args.split()]), self.assertRaises(SystemExit):
                    release.main()
            head.assert_not_called()
            with patch.object(sys, 'argv', ['release.py', 'rehearse', '--head']):
                release.main()
            head.assert_called_once_with()
            candidate.assert_not_called()

    def test_simulation_has_no_remote_client(self):
        (self.assets/'demo').write_bytes(b'data')
        checksum = pages.digest(self.assets/'demo')
        (self.assets/'SHA256SUMS.txt').write_text(checksum+'  demo\n', 'ascii')
        state = dict(sha=SHA, version=VERSION, mode='rehearsal-head',
                     notes=pages.digest(self.root/'notes.md'), files=docs.hashes(self.assets))
        with patch.object(delivery, 'api', side_effect=AssertionError), \
                patch.object(delivery, 'gh', side_effect=AssertionError), \
                patch.object(delivery, 'git', side_effect=AssertionError):
            delivery.simulate_upload(self.root, state)
            receipt = pages.read(self.root/'simulated-release.json')
            self.assertTrue(receipt['simulated'])
            self.assertEqual(delivery.remote_hashes(receipt), state['files'])
            (self.assets/'demo').write_bytes(b'changed')
            with self.assertRaises(ValueError):
                delivery.simulate_upload(self.root, state)
            self.assertTrue(pages.read(self.root/'simulated-release.json')['draft'])

    def test_failed_collection_never_dispatches_or_activates(self):
        state = dict(sha=SHA, version=VERSION, mode='rehearsal-head')
        with patch.object(ci, 'collect', side_effect=ValueError('no build')) as collect, \
                patch.object(docs, 'build'), patch.object(release, 'BASE', self.root):
            with self.assertRaisesRegex(ValueError, 'no build'):
                release.assemble(self.root, state, dispatch=False)
            collect.assert_called_once_with(SHA, self.root, False)
            self.assertFalse((self.root/'current.json').exists())

    @unittest.skipUnless(os.name == 'nt' and shutil.which('pwsh') and shutil.which('zstd'),
                         'Requires Windows release tools')
    def test_disposable_install_and_backup(self):
        archive = io.BytesIO()
        data = json.dumps(dict(slug='SignalCult', version=VERSION)).encode()
        with tarfile.open(fileobj=archive, mode='w') as package:
            entry = tarfile.TarInfo('SignalCult/plugin.json')
            entry.size = len(data)
            package.addfile(entry, io.BytesIO(data))
        file = self.assets/f'SignalCult-{VERSION}-win-x64.vcvplugin'
        file.write_bytes(subprocess.check_output(['zstd', '-qc'], input=archive.getvalue()))
        outer = self.root/'outer'
        outer.mkdir()
        with patch.dict(os.environ, LOCALAPPDATA=str(outer)):
            delivery.install(self.root, VERSION, docs.hashes(self.assets), rehearsal=True)
            self.assertEqual(os.environ['LOCALAPPDATA'], str(outer))
        self.assertFalse(list(outer.iterdir()))
        self.assertFalse(list(self.root.rglob('Rack2')))
        self.assertTrue(pages.read(self.root/'test-install.json')['backup_verified'])

    @unittest.skipUnless(os.name == 'nt' and shutil.which('pwsh'), 'Requires PowerShell on Windows')
    def test_installer_rejects_wrong_test_profile(self):
        result = subprocess.run(['pwsh', '-NoProfile', '-File', release.ROOT/'tools/release_install.ps1',
                                 VERSION, '-Rehearsal'], cwd=self.root, capture_output=True,
                                env=dict(os.environ, LOCALAPPDATA=str(self.root)))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'Rehearsal requires', result.stderr)
        self.assertFalse((self.root/'Rack2').exists())
