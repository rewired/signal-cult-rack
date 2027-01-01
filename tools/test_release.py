"""Offline release tests. Never access a live repository or user profile."""
import base64
import hashlib
import io
import json
import os
from pathlib import Path
import runpy
import shutil
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import release
from release import assets, ci, delivery, docs

SHA = 'a' * 40
VERSION = '2.2.0'


class ReleaseTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_module_index_follows_all_web_builds(self):
        with patch.object(docs, 'run') as run:
            docs.build_products(self.root)
        calls = [call.args for call in run.call_args_list]
        self.assertEqual({args[-1] for args in calls if '--web-only' in args},
                         {'audio', 'video', 'link', 'patchport', 'shared'})
        index = (self.root, 'shared/module_pages.py')
        self.assertEqual(calls.count(index), 1)
        self.assertEqual(calls[-1], index)

    def test_version(self):
        self.assertGreater(release.check_version('2.2.10'), release.check_version('2.2.9'))
        for invalid in ['v2.2.0', '2.02.0', '3.2.0', '../', '2.2.0-rc']:
            with self.assertRaises(ValueError):
                release.check_version(invalid)

    def test_release_zip_metadata_and_content(self):
        source = self.root/'patch.vcv'
        source.write_bytes(b'patch')

        def pack(stamp):
            os.utime(source, (stamp, stamp))
            buf = io.BytesIO()
            with assets.ReleaseZip(buf, compresslevel=2) as archive:
                archive.write(source, Path('Scenes')/'Übung.vcv')
            with zipfile.ZipFile(buf) as archive:
                info = archive.getinfo('Scenes/Übung.vcv')
                self.assertEqual(info.date_time, (1980, 1, 1, 0, 0, 0))
                self.assertEqual(info.compress_type, zipfile.ZIP_DEFLATED)
                self.assertEqual(info.external_attr >> 16, 0o100644)
                self.assertEqual(archive.read(info), source.read_bytes())
            return buf.getvalue()

        original = pack(978307200)
        self.assertEqual(original, pack(1704067200))
        source.write_bytes(b'new patch')
        self.assertNotEqual(original, pack(1704067200))

    def test_lan_download_and_desktop_ignore_checkout_times(self):
        link = release.ROOT/'link'
        prepare = runpy.run_path(str(link/'docs/prepare.py'))['prepare']
        shutil.copytree(link/'patches/LAN16', self.root/'patches/LAN16')
        for name in ('LICENSE', 'NOTICES.md'):
            shutil.copyfile(link/name, self.root/name)
        desktop = self.root/'desktop'
        desktop.mkdir()
        for name in ('SignalCultLink.exe', 'sc-link.exe', 'README.md', 'LICENSE', 'Oxanium-OFL.txt', 'Signal-Cult.txt'):
            (desktop/name).write_bytes(name.encode())

        def build(stamp):
            for path in self.root.rglob('*'):
                if path.is_file():
                    os.utime(path, (stamp, stamp))
            data = prepare({}, site=None, project_root=self.root)['LANZIP']
            embedded = base64.b64decode(data.split(',', 1)[1])
            with zipfile.ZipFile(io.BytesIO(embedded)) as archive:
                self.assertEqual(len(archive.namelist()), 7)
                self.assertIsNone(archive.testzip())
            assets.desktop(desktop, self.root/'link', 'windows-x64')
            return embedded, (self.root/'link.zip').read_bytes()

        self.assertEqual(build(978307200), build(1704067200))

    def test_notes(self):
        (self.root/'CHANGELOG.md').write_text('## 2.2.0 (unreleased)\n\n[Guide](docs/a.md)\n## 2.1.0\nold')
        body = delivery.notes(self.root, VERSION)
        for word in ('/blob/v2.2.0/docs/a.md', 'Drift.html', 'Score.html', 'FilterRite.html', 'signal cult.vcvm',
                     'Signal Cult Link.html', 'Signal Cult - Visual Manual.html', 'Extract'):
            self.assertIn(word, body)
        self.assertNotIn('old', body.splitlines())
        base = f'{ci.URL}/releases/download/v{VERSION}/'
        links = [part.split(')')[0] for part in body.split(base)[1:]]
        expected = {'SHA256SUMS.txt', f'SignalCultAudio-{VERSION}-Patches.zip',
                    f'SignalCultVideo-{VERSION}-Patches.zip', f'SignalCultLink-{VERSION}-LAN16.zip'}
        for arch in assets.TARGETS:
            ext = 'zip' if arch == 'win-x64' else 'tar.gz'
            expected.add(f'SignalCult-{VERSION}-{arch}.vcvplugin')
            expected.add(f'SignalCultLink-{VERSION}-Desktop-{arch}.{ext}')
        self.assertCountEqual(links, expected)
        self.assertLess(body.index('| Platform'), body.index('[Guide]'))
        with self.assertRaises(ValueError):
            delivery.notes(self.root, '2.2.1')

    def test_wrong_commit_and_incomplete_matrix(self):
        run = dict(head_sha=SHA, head_branch='main', event='push', conclusion='success', id=1)
        targets = assets.WORKFLOWS['plugin.yml']
        jobs = [dict(name=name, conclusion='success') for name in targets.values()]
        ci.verify_run(run, SHA, jobs, targets)
        for other, results in [(dict(run, head_sha='b'*40), jobs), (dict(run, event='pull_request'), jobs),
                               (run, jobs[:-1]), (run, jobs + jobs[:1]),
                               (run, [dict(jobs[0], conclusion='skipped'), *jobs[1:]])]:
            with self.assertRaises(ValueError):
                ci.verify_run(other, SHA, results, targets)

    def test_missing_ci_cannot_dispatch_in_rehearsal(self):
        with patch.object(ci, 'api', return_value={'workflow_runs': []}), patch.object(ci, 'gh') as gh:
            with self.assertRaises(ValueError):
                ci.wait_build('plugin.yml', SHA, self.root, False)
            gh.assert_not_called()

    def test_rehearsal_does_not_activate_candidate(self):
        with patch.object(release, 'BASE', self.root), patch.object(release, 'verify_source'), \
                patch.object(ci, 'collect') as collect, patch.object(docs, 'build', side_effect=ValueError):
            with self.assertRaises(ValueError):
                release.candidate(SHA, VERSION, True)
            collect.assert_called_once_with(SHA, self.root/'rehearsal'/SHA, False)
            self.assertFalse((self.root/'current.json').exists())

    def test_cannot_publish_rehearsal(self):
        docs.write(self.root/'current.json', dict(sha=SHA))
        folder = self.root/'candidate'/SHA
        folder.mkdir(parents=True)
        docs.write(folder/'result.json', dict(sha=SHA, version=VERSION, mode='rehearsal'))
        with patch.object(release, 'BASE', self.root), self.assertRaisesRegex(ValueError, 'rehearsal'):
            release.ready(VERSION)

    def test_zip_content_and_checksums(self):
        def make(name, year, data):
            folder = self.root/name
            folder.mkdir(exist_ok=True)
            file = folder/'desktop.zip'
            with zipfile.ZipFile(file, 'w') as archive:
                archive.writestr(zipfile.ZipInfo('link.exe', (year, 1, 1, 0, 0, 0)), data)
            (folder/'SHA256SUMS.txt').write_text(hashlib.sha256(file.read_bytes()).hexdigest()+'  desktop.zip\n')
            return folder
        a, b = make('a', 2025, b'file'), make('b', 2026, b'file')
        remote = docs.hashes(a)
        self.assertEqual(assets.compare(a, b, remote)['equivalent'], ['desktop.zip'])
        make('b', 2026, b'changed')
        with self.assertRaisesRegex(ValueError, 'link.exe'):
            assets.compare(a, b, remote)
        (b/'desktop.zip').write_bytes(b'bad')
        with self.assertRaisesRegex(ValueError, 'SHA256SUMS'):
            assets.compare(a, b, remote)

    def test_upload_retries_only_missing_assets(self):
        (self.root/'notes.md').write_text('notes')
        draft = dict(id=1, tag_name='v'+VERSION, target_commitish=SHA, draft=True,
                     prerelease=False, body='notes', assets=[])
        item = dict(name='file', state='uploaded', digest='sha256:abc')
        complete = dict(draft, assets=[item])
        for initial in (draft, complete):
            with patch.object(delivery, 'api', side_effect=[[initial], initial, complete, {'sha': SHA}]), \
                    patch.object(delivery, 'gh') as gh, \
                    patch.object(delivery, 'check_published', return_value={'html_url':'test'}):
                delivery.upload(self.root, SHA, VERSION, {'file': 'abc'})
                steps = [c.args[1] for c in gh.call_args_list]
                self.assertEqual(steps, ['edit'] if initial == complete else ['upload', 'edit'])
        with patch.object(delivery, 'api', side_effect=[[draft], complete]), patch.object(delivery, 'gh') as gh:
            with self.assertRaisesRegex(ValueError, 'Conflicting'):
                delivery.upload(self.root, SHA, VERSION, {'file': 'def'})
            gh.assert_not_called()

    def test_pages_plan_preserves_legacy_files_without_pushing(self):
        source = self.root/'remote.git'
        source.mkdir()

        def git(*args):
            return ci.command('git', *args, cwd=source)

        git('init', '-q', '-b', 'published-site')
        (source/'CNAME').write_bytes(b'docs.signal-cult.works')
        (source/'.nojekyll').touch()
        (source/'legacy.html').write_bytes(b'old')
        git('add', '.')
        git('-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
            '-c', 'commit.gpgsign=false', 'commit', '-qm', 'Fixture')
        before = git('rev-parse', 'HEAD')
        site = self.root/'site'
        site.mkdir()
        (site/'CNAME').write_bytes(b'docs.signal-cult.works')
        (site/'.nojekyll').touch()
        (site/'new page.html').write_bytes(b'new')
        docs.write(self.root/'qa.json', dict(passed=True, inputs={}))
        manifest = {n: dict(sha256=h) for n, h in docs.hashes(site).items()}
        with patch.object(delivery, 'URL', (self.root/'remote').as_uri()), \
                patch.object(delivery, 'verify', return_value=manifest), \
                patch.object(delivery, 'fingerprints', return_value={}):
            self.assertEqual(delivery.site_tree(self.root, self.root), before)
        plan = release.read(self.root/'site-plan.json')
        self.assertEqual(plan['changed'], ['new page.html'])
        self.assertEqual(plan['retained'], 1)
        self.assertEqual(git('rev-parse', 'HEAD'), before)

    def test_duplicate_library_comment(self):
        def gh(*args):
            if args[:2] == ('issue', 'view'):
                return 'SignalCult'
            if args[:2] == ('api', 'user'):
                return 'rewired'
            if args[1].startswith('repos/VCVRack/library/git/trees/'):
                return json.dumps(dict(truncated=False, tree=[]))
            if '--paginate' in args:
                return json.dumps([[dict(body='Already sent '+VERSION, html_url='existing')]])
            self.fail(args)
        with patch.object(ci, 'gh', side_effect=gh), patch.object(ci, 'git', return_value='{"slug":"SignalCult"}'), \
                patch.object(ci, 'api', return_value={'sha':SHA, 'jobs':[]}), patch.object(ci, 'verify_run'), \
                patch.object(ci, 'wait_build', return_value={'id':1}), patch.object(release, 'verify_source'), \
                patch.object(delivery, 'release_info', return_value=dict(draft=False, prerelease=False)):
            release.library(VERSION)


if __name__ == '__main__':
    unittest.main()
