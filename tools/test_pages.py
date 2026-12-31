"""Local regression checks for the combined static site."""
import http.client
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import pages
import local_manuals


class SiteTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.job = Path(tmp.name).resolve()
        current = patch.object(pages, 'CURRENT', self.job/'active')
        current.start()
        self.addCleanup(current.stop)
        self.site = self.job/'site'
        src = self.job/'src'
        registry = src/'shared/kit/docs/products.json'
        registry.parent.mkdir(parents=True)
        registry.write_bytes((pages.ROOT/'shared/kit/docs/products.json').read_bytes())
        for route in ['shared', 'audio', 'audio/plate', *pages.MANUALS]:
            product, _, folder = route.partition('/')
            sub = src/product/'_site'/folder
            sub.mkdir(parents=True, exist_ok=True)
            (sub/'index.html').write_text(route)

    def test_module_shortcuts(self):
        config = self.job/'src/shared/build/module-shortcuts.json'
        config.parent.mkdir()
        pages.save(config, {'audio/drift.html': 'audio/drift/#all', 'video/shader-rite.html': 'video/#ShaderRite'})
        pages.assemble(self.job)
        self.assertNotIn('.html', (self.site/'sitemap.txt').read_text())
        self.assertIn('location.search', (self.site/'audio/drift.html').read_text())
        rules = (self.job/'module-shortcuts.caddy').read_text()
        self.assertIn('redir /audio/drift.html "' + pages.PUBLIC_HOME + 'audio/drift/{sc_module_qmark}{query}#all" 302', rules)
        self.assertFalse((self.site/'module-shortcuts.caddy').exists())
        with pages.serving(self.job) as origin:
            conn = http.client.HTTPConnection(origin.split('//')[1],timeout=5)
            try:
                for url, target in [('/audio/drift.html', '/audio/drift/#all'),
                                    ('/video/shader-rite.html?q=a%20b&lang=en', '/video/?q=a%20b&lang=en#ShaderRite')]:
                    conn.request('GET', url)
                    response = conn.getresponse()
                    self.assertEqual(response.status, 302)
                    self.assertEqual(response.getheader('Location'), target)
                    response.read()
                conn.request('GET', '/audio/missing.html')
                self.assertEqual(conn.getresponse().status, 404)
            finally:
                conn.close()

    def test_conflict(self):
        duplicate = self.job/'src/shared/_site/Link'
        duplicate.mkdir()
        (duplicate/'index.html').write_text('legacy')
        with self.assertRaisesRegex(SystemExit, 'Duplicate'):
            pages.assemble(self.job)
        self.assertFalse(pages.CURRENT.exists())

    def test_payload(self):
        pages.assemble(self.job)
        for name, body in [('plugin.dll','binary'), ('Drift.html','offline'),
                           ('.env','private'), ('sample.png','version https://git-lfs.github.com/spec/v1'),
                           ('personal.vcv',json.dumps({'modules':[]})),
                           ('test-123456789abc.vcv',json.dumps({'modules':[
                               {'model':'AudioInterface2','data':{'deviceName':'local'}}]}))]:
            with self.subTest(name=name):
                path = self.site/name
                path.write_text(body)
                with self.assertRaises(SystemExit):
                    pages.inventory(self.site)
                path.unlink()

    def test_manifest(self):
        pages.assemble(self.job)
        manifest = pages.verify(self.job)
        self.assertEqual((self.site/'CNAME').read_text('ascii'), pages.CUSTOM_DOMAIN)
        self.assertEqual(pages.changes(manifest,manifest)['uniqueNewBytes'],0)
        (self.site/'index.html').write_text('changed')
        (self.site/'old.png').write_text('extra')
        (self.site/'link/index.html').unlink()
        with self.assertRaisesRegex(SystemExit,'Stale'):
            pages.verify(self.job)
        diff = pages.changes(pages.inventory(self.site),manifest)
        self.assertEqual(diff['modified'],['index.html'])
        self.assertEqual(diff['added'],['old.png'])
        self.assertEqual(diff['removed'],['link/index.html'])

    def test_domain_links(self):
        registry_path = self.job/'src/shared/kit/docs/products.json'
        registry = pages.read(registry_path)
        self.assertEqual(registry['homeUrl'], pages.PUBLIC_HOME)
        self.assertEqual(registry['legacyHomeUrl'], pages.LEGACY_HOME)
        landing = self.job/'src/shared/_site/index.html'
        landing.write_text(
            f'<link rel="canonical" href="{pages.PUBLIC_HOME}">'
            f'<a href="{pages.PUBLIC_HOME}audio/?from=rack#plate">Audio</a>'
            f'<a href="{pages.LEGACY_HOME}link/#start-de">Link</a>', 'utf8')
        pages.assemble(self.job)
        output = (self.site/'index.html').read_text('utf8')
        self.assertIn(f'rel="canonical" href="{pages.PUBLIC_HOME}"', output)
        self.assertIn('href="/audio/?from=rack#plate"', output)
        self.assertIn('href="/link/#start-de"', output)

    def test_historical_registry_home(self):
        registry_path = self.job/'src/shared/kit/docs/products.json'
        registry = pages.read(registry_path)
        registry['homeUrl'] = registry.pop('legacyHomeUrl')
        pages.save(registry_path, registry)
        landing = self.job/'src/shared/_site/index.html'
        landing.write_text(f'<link rel="canonical" href="{pages.LEGACY_HOME}">'
                           f'<a href="{pages.LEGACY_HOME}video/#Fractal">Video</a>', 'utf8')
        pages.assemble(self.job)
        output = (self.site/'index.html').read_text('utf8')
        self.assertIn(f'rel="canonical" href="{pages.PUBLIC_HOME}"', output)
        self.assertIn('href="/video/#Fractal"', output)

    def test_http(self):
        audio = self.job/'src/audio/_site/score/assets/keynote-body-123456789abc.mp3'
        audio.parent.mkdir(parents=True)
        audio.write_bytes(b'ID3 test audio')
        pages.assemble(self.job)
        with pages.serving(self.job) as origin:
            conn = http.client.HTTPConnection(origin.split('//')[1],timeout=5)
            try:
                for url, code in [('/link/',200),('/signal-cult-rack/link/?from=rack',302),('/signal-cult-link-vcv/?from=rack',302),
                                  ('/signal-cult-vcv/link/?from=rack',302),
                                  ('/signal-cult-rack/%2e%2e/source.json',400),
                                  ('/signal-cult-rack/%5cprivate',400),('/src/',404),
                                  ('/manifest.json',404)]:
                    conn.request('GET',url)
                    response = conn.getresponse()
                    body = response.read()
                    self.assertEqual(response.status,code,url)
                    if code == 302:
                        self.assertEqual(response.getheader('Location'),'/link/?from=rack')
                    if code == 200:
                        self.assertEqual(body,b'link')
                    if code == 404:
                        self.assertIn(b'Page not found',body)
                conn.request('GET', '/audio/score/assets/keynote-body-123456789abc.mp3')
                response = conn.getresponse()
                self.assertEqual(response.status, 200)
                self.assertEqual(response.getheader('Content-Type'), 'audio/mpeg')
                self.assertEqual(response.read(), audio.read_bytes())
            finally:
                conn.close()

    def test_capture_lfs(self):
        src = self.job/'src'
        folder = src/'video/docs/captures'
        folder.mkdir(parents=True)
        (folder/'examples.json').write_text('{}')
        media = [folder/name for name in ('panel.png', 'look.webp', 'demo.webm')]
        for path in media:
            path.write_bytes(b'capture')
        listing = '\n'.join(f'{pages.digest(p)} * {p.relative_to(src).as_posix()}' for p in media)
        with patch.object(pages, 'git', return_value=listing):
            pages.verify_lfs(src, 'revision')
            extra = folder/'unstaged.png'
            extra.write_bytes(b'not in LFS')
            with self.assertRaisesRegex(SystemExit, 'unstaged.png'):
                pages.verify_lfs(src, 'revision')
            extra.unlink()
            media[0].write_bytes(b'version https://git-lfs.github.com/spec/v1')
            with self.assertRaisesRegex(SystemExit, 'panel.png'):
                pages.verify_lfs(src, 'revision')
            media[0].unlink()
            with self.assertRaisesRegex(SystemExit, 'panel.png'):
                pages.verify_lfs(src, 'revision')

    def test_historical_capture_archive(self):
        src = self.job/'src'
        archive = src/'video/docs/captures.zip'
        archive.parent.mkdir(parents=True)
        archive.write_bytes(b'legacy media')
        with patch.object(pages, 'git', return_value=f'{pages.digest(archive)} - video/docs/captures.zip'):
            pages.verify_lfs(src, 'revision')

    def test_output_modes(self):
        for product in ('audio','video','link','patchport'):
            with self.subTest(product=product), patch.object(local_manuals,'run') as run:
                local_manuals.build(product,False,offline=False)
                run.assert_called_once()
                self.assertIn('--site',run.call_args.args)
                self.assertNotIn('--offline',run.call_args.args)
                run.reset_mock()
                local_manuals.build(product,False,web=False)
                run.assert_called_once()
                self.assertNotIn('--site',run.call_args.args)
                self.assertTrue({'--preview','--offline','--manuals-only'}.intersection(run.call_args.args))
        with patch.object(local_manuals,'run') as run:
            local_manuals.build('shared',False)
            self.assertNotIn('--combined',run.call_args.args)
            local_manuals.build('shared',False,combined=True)
            self.assertIn('--combined',run.call_args.args)

    def test_no_deployment(self):
        with self.assertRaisesRegex(SystemExit, 'Run check first'):
            pages.simulate(self.job,None)
        for args, env in [(['publish'],{}), (['preview'],{'GITHUB_ACTIONS':'true'})]:
            result = subprocess.run([sys.executable,pages.__file__,*args],capture_output=True,
                                    env={**os.environ,**env},timeout=5)
            self.assertNotEqual(result.returncode,0)


if __name__ == '__main__':
    unittest.main()
