"""Local Signal Cult Pages staging. No remote writes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from threading import Lock

from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import quote, urlsplit, unquote
from threading import Thread
from contextlib import contextmanager

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/pages'
CURRENT = OUT / 'current.txt'
REGISTRY = json.loads((ROOT / 'shared/kit/docs/products.json').read_bytes())
PUBLIC_HOME = REGISTRY['homeUrl']
LEGACY_HOME = REGISTRY['legacyHomeUrl']
CUSTOM_DOMAIN = urlsplit(PUBLIC_HOME).hostname


def read(path):
    return json.loads(path.read_bytes())


def save(path, obj):
    path.write_text(json.dumps(obj, indent=2, ensure_ascii=False), 'utf8')


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1048576), b''):
            h.update(chunk)
    return h.hexdigest()


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def verify_lfs(src, sha):
    # Inspect the exported revision, never the active checkout's attributes.
    objects = {}
    for line in git('lfs', 'ls-files', '--long', sha).splitlines():
        oid, _, name = line.split(' ', 2)
        objects[name] = oid
        path = src / name
        if not path.is_file() or digest(path) != oid:
            sys.exit(f'Missing or incorrect LFS content for {name}. Run git lfs fetch origin {sha} '
                     'and enable LFS smudging for git archive.')
    captures = src / 'video/docs/captures'
    if captures.is_dir():  # Older revisions use the original single LFS archive.
        for path in captures.iterdir():
            if path.suffix.lower() in {'.png', '.webp', '.webm'}:
                name = path.relative_to(src).as_posix()
                if name not in objects:
                    sys.exit(f'Video capture is not tracked by Git LFS: {name}')


def generate(ref, mode, *, builder=None):
    if ref and not re.fullmatch('[0-9a-f]{40}', ref):
        sys.exit('Use a full trusted source SHA')
    sha = git('rev-parse', '--verify', (ref or 'HEAD') + '^{commit}')
    OUT.mkdir(parents=True, exist_ok=True)
    job = Path(tempfile.mkdtemp(prefix=sha[:8]+'-', dir=OUT))
    print(job, flush=True)
    src = job / 'src'
    src.mkdir()
    with subprocess.Popen(['git', 'archive', sha], cwd=ROOT, stdout=subprocess.PIPE) as archive:
        subprocess.run(['tar', '-xf', '-'], stdin=archive.stdout, cwd=src, check=True)
        if archive.wait():
            sys.exit('Source export failed')
    verify_lfs(src, sha)
    # Use the local staging driver even for revisions predating combined mode.
    drivers = ['tools/local_manuals.py', 'shared/build_site.py']
    for name in drivers:
        if b'--combined' not in (src/name).read_bytes():
            shutil.copyfile(ROOT / name, src / name)
    save(job / 'source.json', dict(source=sha, explicit=bool(ref), mode=mode,
         drivers={name:digest(src / name) for name in drivers},
         rack=read(src/'plugin.json')['version'], patchport=read(src/'patchport/plugin.json')['version']))
    if builder:
        builder(src)
    else:
        subprocess.run([sys.executable, '-X', 'utf8', 'tools/local_manuals.py', '--combined',
                        *([] if mode == 'both' else ['--'+mode+'-only'])], cwd=src, check=True)
    return job

MANUALS = {
    'audio/drift': 'Drift.html',
    'audio/score': 'Score.html',
    'audio/filtercult': 'FilterRite.html',
    'audio/overchoir': 'Overchoir.html',
    'audio/drums': 'Drums.html',
    'audio/ampcone': 'AmpCone.html',
    'audio/strange-pact': 'Strange Pact.html',
    'audio/tape': 'Tape.html',
    'audio/tension': 'Tension.html',
    'audio/revenant': 'Revenant.html',
    'audio/nixie': 'Cold Cathode.html',
    'audio/hot-cathode': 'Hot Cathode.html',
    'audio/rotor': 'rotor.html',
    'audio/analog': 'Analog Suite.html',
    'audio/particles': 'Particles.html',
    'video': 'Signal Cult - Visual Manual.html', 'link': 'Signal Cult Link.html',
    'patchport': 'Patchport.html',
}
TYPES = dict(zip(
    'html css js svg jpg png webp ttf mp4 webm wav flac mp3 mid txt vcv vcvm'.split(),
    ('text/html text/css application/javascript image/svg+xml image/jpeg image/png image/webp '
     'font/ttf video/mp4 video/webm audio/wav audio/flac audio/mpeg audio/midi text/plain '
     'application/octet-stream application/octet-stream').split(), strict=True))


TOUR_TYPES = {
    'glb': 'model/gltf-binary', 'hdr': 'image/vnd.radiance', 'wasm': 'application/wasm',
    'bin': 'application/octet-stream', 'json': 'application/json', 'md': 'text/markdown',
}
TYPES.update(TOUR_TYPES)


def routes(job):
    registry = read(job/'src/shared/kit/docs/products.json')
    home = registry['homeUrl']
    prefix = '/'
    mapping = {home:prefix}
    for key, product in registry['products'].items():
        if not re.fullmatch('[a-z]+', key) or key != product['id']:
            sys.exit('Invalid product path')
        mapping[product.get('legacySiteUrl', product['siteUrl'])] = prefix + key + '/'
    if len(mapping) != len(registry['products']) + 1 or not re.fullmatch('/(?:[a-z0-9-]+/)?', urlsplit(home).path):
        sys.exit('Duplicate or invalid project URLs')
    return mapping


def files(root):
    if root.is_symlink() or not root.is_dir():
        sys.exit(f'Missing or linked site: {root}')
    for p in root.rglob('*'):
        if p.is_symlink() or getattr(p.lstat(), 'st_file_attributes', 0) & 0x400:
            sys.exit(f'Unsafe output: {p}')
        if p.is_file():
            yield p.relative_to(root).as_posix(), p


def shortcut_html(target):
    """Static hosting fallback for the HTTP redirect served by the preview."""
    if not re.fullmatch(r'/(?:audio|video|link|patchport)/(?:[a-z0-9-]+/)?#[A-Za-z0-9_-]+', target):
        raise ValueError(f'Invalid chapter URL: {target}')
    folder, chapter = target.split('#')
    return (f'<!doctype html><html lang="en"><meta charset="utf-8"><title>Signal Cult manual</title>'
            f'<meta name="robots" content="noindex">'
            f'<script>location.replace("{folder}"+location.search+"#{chapter}")</script>'
            f'<meta http-equiv="refresh" content="0;url={target}">'
            f'<a href="{target}">Open the manual</a></html>').encode()


def caddy_shortcuts(manifest):
    """Import inside the main site's Caddy block, outside the static Pages payload."""
    # Caddy 2.8 silently drops the newer prefixed-query placeholder.
    lines = ['# Generated module links. Import inside the main site block.',
             'map {query} {sc_module_qmark} {', '    ~.+ "?"', '    default ""', '}']
    for name, entry in sorted(manifest.items()):
        if 'redirect' in entry:
            folder, chapter = entry['redirect'].split('#')
            lines.append(f'redir /{name} "{PUBLIC_HOME.rstrip("/")}{folder}{{sc_module_qmark}}{{query}}#{chapter}" 302')
    return '\n'.join(lines) + '\n'


def inventory(site):
    table = {}
    seen = {}
    for name, path in sorted(files(site)):
        for part in path.relative_to(site).parents:
            if seen.setdefault(str(part).casefold(), str(part)) != str(part):
                sys.exit('Case collision: ' + name)
        if name.casefold() in table:
            sys.exit('Duplicate file: ' + name)
        redirect = None
        ext = path.suffix[1:]
        if ext in TOUR_TYPES and path.parent != site/'assets/3d':
            sys.exit('Unexpected payload: ' + name)
        n = path.stat().st_size
        if path.name == '.nojekyll':
            if n:
                sys.exit('Nonempty .nojekyll')
        elif name == 'CNAME':
            if path.read_text('ascii').strip() != CUSTOM_DOMAIN:
                sys.exit('Incorrect Pages custom domain')
        else:
            if ext == 'vcv':
                for module in read(path)['modules']:
                    if module['model'].startswith('AudioInterface') and any(
                            k in module.get('data', {}) for k in ('deviceName','deviceId','device')):
                        sys.exit('Device-specific patch: ' + name)
            if ext in ('vcv', 'vcvm') and not re.search(r'-[0-9a-f]{12,24}\.', name):
                sys.exit('Unregistered download: ' + name)
            if ext not in TYPES or not 0 < n < 100_000_000 or any(
                    part.startswith('.') for part in name.split('/')):
                sys.exit('Unexpected payload: ' + name)
            if ext == 'html' and n > 6_000_000:
                sys.exit('Unexpected HTML: ' + name)
            if ext == 'html' and path.name not in ('index.html','404.html'):
                if not re.fullmatch(r'(audio|video|link|patchport)/[a-z0-9-]+[.]html', name) or n > 1024:
                    sys.exit('Unexpected HTML: ' + name)
                data = path.read_bytes()
                match = re.search(rb'<a href="([^"]+)">', data)
                if not match or data != shortcut_html(match[1].decode()):
                    sys.exit('Invalid module shortcut: ' + name)
                redirect = match[1].decode()
                if not (site / redirect[1:].split('#')[0] / 'index.html').is_file():
                    sys.exit('Missing manual for ' + name)
            with path.open('rb') as f:
                if f.read(80).startswith(b'version https://git-lfs.github.com/spec/'):
                    sys.exit('LFS pointer: ' + name)
        entry = dict(bytes=n, sha256=digest(path))
        if redirect:
            entry['redirect'] = redirect
        table[name.casefold()] = (name, entry)
    result = dict(table.values())
    if sum(f['bytes'] for f in result.values()) >= 1_000_000_000:
        sys.exit('Site exceeds size budget')
    return result


def assemble(job, *, activate=True):
    site = job/'site'
    site.mkdir()
    mapping = routes(job)
    prefix = next(iter(mapping.values()))
    seen = set()
    for dest in mapping.values():
        sub = dest[len(prefix):]
        source = job/'src'/(sub or 'shared')/'_site'
        for name, path in files(source):
            rel = sub + name
            if rel.casefold() in seen or rel.casefold() == '404.html':
                sys.exit('Duplicate output: ' + rel)
            seen.add(rel.casefold())
            target = site/rel
            target.parent.mkdir(parents=True, exist_ok=True)
            if path.suffix == '.html':
                text = path.read_text('utf8')
                for url, local in mapping.items():
                    text = text.replace(url, local)
                text = text.replace(LEGACY_HOME, prefix).replace(PUBLIC_HOME, prefix)
                for attribute in ('rel="canonical" href', 'property="og:url" content', 'property="og:image" content'):
                    text = text.replace(attribute + '="' + prefix, attribute + '="' + PUBLIC_HOME)
                if rel == 'audio/index.html':
                    text = text.replace("'drift/'+location.hash", "'drift/'+location.search+location.hash")
                if rel == 'audio/plate/index.html':
                    text = text.replace('<meta http-equiv', """<script>location.replace('../'+location.search+'#plate')</script><meta http-equiv""")
                target.write_bytes(text.encode())
            else:
                shutil.copyfile(path, target)
    shortcuts = job/'src/shared/build/module-shortcuts.json'
    if shortcuts.is_file():
        for name, route in read(shortcuts).items():
            if not re.fullmatch(r'(audio|video|link|patchport)/[a-z0-9-]+[.]html', name) or name in seen:
                sys.exit('Invalid or occupied shortcut: ' + name)
            (site/name).write_bytes(shortcut_html('/' + route))
    (site/'404.html').write_text(f'<!doctype html><html lang="en"><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width, initial-scale=1">'
        '<title>Page not found · Signal Cult</title><h1>Page not found</h1>'
        f'<a href="{prefix}">Signal Cult manuals and downloads</a></html>', 'utf8')
    (site/'CNAME').write_text(CUSTOM_DOMAIN, encoding='ascii')
    for route in ['', 'audio', 'audio/plate', *MANUALS]:
        if not (site/route/'index.html').is_file():
            sys.exit('Missing index: ' + route)
    # List complete HTML documents only. Chapter fragments share their manual URL.
    urls = [PUBLIC_HOME + path.relative_to(site).as_posix().removesuffix("index.html")
            for path in sorted(site.rglob("index.html"))
            if path != site/"audio/plate/index.html" and path != site/"patchport/download/index.html"]
    (site/"sitemap.txt").write_bytes(("\n".join(urls) + "\n").encode())
    (site/"robots.txt").write_bytes(f"User-agent: *\nAllow: /\nSitemap: {PUBLIC_HOME}sitemap.txt\n".encode())
    manifest = inventory(site)
    save(job/'manifest.json', manifest)
    (job/'module-shortcuts.caddy').write_bytes(caddy_shortcuts(manifest).encode())
    if activate:
        (job/'current.tmp').write_text(job.name)
        (job/'current.tmp').replace(CURRENT)


def server(job, port):
    site = job/'site'
    mapping = routes(job)
    prefix = next(iter(mapping.values()))
    aliases = {urlsplit(k).path:v for k,v in mapping.items() if v != prefix}
    aliases[urlsplit(LEGACY_HOME).path] = prefix
    aliases["/signal-cult-vcv/"] = prefix
    manifest = read(job/'manifest.json')

    class Handler(SimpleHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        extensions_map = {'.'+k:v for k,v in TYPES.items()}

        def log_message(self, *args):
            pass

        def send_head(self):
            url = urlsplit(self.path)
            path = unquote(url.path)
            if any(c in path for c in '\\:\0') or '..' in path.split('/'):
                return self.send_error(400)
            for old, new in aliases.items():
                if path.startswith(old) or path == old[:-1]:
                    self.send_response(302)
                    self.send_header('Content-Length', '0')
                    self.send_header('Location', quote(new + path[len(old):]) +
                                     ('?' + url.query if url.query else ''))
                    self.end_headers()
                    return
            if path == '/' and prefix != '/':
                path = prefix[:-1]
            rel = path.removeprefix(prefix)
            redirect = manifest.get(rel, {}).get('redirect')
            if redirect:
                folder, chapter = redirect.split('#')
                query = '?' + url.query if url.query else ''
                self.send_response(302)
                self.send_header('Location', folder + query + '#' + chapter)
                self.send_header('Content-Length', '0')
                self.end_headers()
                return
            if path == prefix[:-1] or (path.startswith(prefix) and rel+'/index.html' in manifest):
                self.send_response(301)
                self.send_header('Content-Length', '0')
                self.send_header('Location', path+'/' + ('?' + url.query if url.query else ''))
                self.end_headers()
                return
            if path.endswith('/'):
                rel += 'index.html'
            if not path.startswith(prefix) or rel not in manifest:
                body = (site/'404.html').read_bytes()
                self.send_response(404)
                self.send_header('Content-Type', 'text/html; charset=utf-8')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                if self.command == 'GET':
                    self.wfile.write(body)
                return
            self.target = site/rel
            if not self.target.resolve().is_relative_to(site) or not self.target.is_file():
                return self.send_error(404)
            self.path = '/' + rel
            return super().send_head()

        def translate_path(self, path):
            return str(self.target)

    class LocalServer(ThreadingHTTPServer):
        request_queue_size = 128

        def handle_error(self, request, client_address):
            # Browsers cancel pending media requests on navigation.
            if not isinstance(sys.exc_info()[1], (BrokenPipeError, ConnectionResetError, ConnectionAbortedError)):
                super().handle_error(request, client_address)

    return LocalServer(('127.0.0.1', port), Handler)


@contextmanager
def serving(job):
    with server(job, 0) as http:
        thread = Thread(target=http.serve_forever, daemon=True)
        thread.start()
        try:
            yield 'http://127.0.0.1:' + str(http.server_port)
        finally:
            http.shutdown()
            thread.join()


def manual_tests(job, origin, full_offline=False):
    prefix = next(iter(routes(job).values()))
    base = origin + prefix
    src = job/'src'
    source_home = read(src/'shared/kit/docs/products.json')['homeUrl']
    log = job/'manuals.log'
    tasks = [('audio', 'audio/docs/check-site.cjs')]
    for route, offline in MANUALS.items():
        extra = ['--extra', 'docs/check-extra.cjs'] if '/' not in route else []
        if route == 'audio/score':
            extra = ['--extra', 'docs/score/check-extra.cjs']
        if route == 'patchport':
            extra.extend(['--min-img-height', '760'])
        for flag, target in [('--site', job/'site'/route), ('--offline', offline)]:
            full = ['--full'] if full_offline and flag == '--offline' else []
            tasks.append((route, 'shared/kit/docs/check_manual.cjs', flag, target, *extra, *full))

    # Each invocation uses a separate browser profile. Start the longest checks first.
    tasks.sort(key=lambda task: task[0] != 'video')
    lock = Lock()
    with log.open('w', encoding='utf8') as stream:
        def run(task):
            route, test, *args = task
            print('Checking', route, args[:1], flush=True)
            env = dict(os.environ, SC_PAGES_URL=base+route+'/', SC_PAGES_HOME=prefix,
                       SC_PAGES_SOURCE_HOME=source_home)
            with subprocess.Popen(['node', ROOT/test, *args], cwd=src/route.split('/')[0],
                                  env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  encoding='utf8', errors='replace') as proc:
                for line in proc.stdout:
                    with lock:
                        stream.write(line)
                        stream.flush()
                        print(line, end='', flush=True)
                if proc.wait():
                    sys.exit('Failed: ' + route + ' ' + str(args[:1]))

        with ThreadPoolExecutor(max_workers=int(os.getenv('SC_PAGES_JOBS', '4'))) as pool:
            list(pool.map(run, tasks))


def crawl(job, origin):
    config = job/'crawl.json'
    save(config, dict(routes=routes(job), publicHome=PUBLIC_HOME, legacyHome=LEGACY_HOME,
                      types=TYPES, manuals=list(MANUALS),
                      manifest=read(job/'manifest.json')))
    with (job/'crawl.log').open('w', encoding='utf8') as stream:
        subprocess.run(['node', ROOT/'tools/check_pages.cjs', origin, config],
                       stdout=stream, check=True)
    print((job/'crawl.log').read_text('utf8'))


def fingerprints(job):
    files_to_check = [job/'source.json', job/'manifest.json', job/'src/shared/kit/docs/products.json',
                      ROOT/'tools/pages.py', ROOT/'tools/check_pages.cjs', ROOT/'audio/docs/check-site.cjs',
                      *sorted((ROOT/'shared/kit/docs').glob('check*.cjs'))]
    for route, name in MANUALS.items():
        product = job/'src'/route.split('/')[0]
        files_to_check.append(product/name)
        if '/' not in route:
            files_to_check.append(product/'docs/check-extra.cjs')
    return {p.relative_to(ROOT).as_posix():digest(p) for p in files_to_check}


def verify(job):
    expected = read(job/'manifest.json')
    if inventory(job/'site') != expected:
        sys.exit('Stale or changed site. Rebuild before checking.')
    return expected


def report(job, before):
    manifest = verify(job)
    if fingerprints(job) != before:
        sys.exit('Inputs changed during tests')
    manual = (job/'manuals.log').read_text('utf8')
    crawl_log = (job/'crawl.log').read_text('utf8')
    expected = 2 * len(MANUALS)  # Desktop and mobile for each edition.
    required = ('PASS HTTP, MIME and SHA-256 for ', 'PASS static module pages, panels and canonical URLs without JavaScript: ',
                'PASS navigation, legacy URLs, mobile/desktop layout and 404 @390',
                'PASS navigation, legacy URLs, mobile/desktop layout and 404 @1440')
    if (manual.count('PASS SITE(') != expected or manual.count('PASS OFFLINE(') != expected
            or not all(crawl_log.count(label) == 1 for label in required)):
        sys.exit('Incomplete test results')
    sizes = {k:v['bytes'] for k,v in manifest.items()}
    summary = dict(read(job/'source.json'), files=len(sizes), bytes=sum(sizes.values()),
                   largest=sorted(sizes.items(), key=lambda pair:-pair[1])[:10],
                   sections={key:sum(n for name,n in sizes.items() if name.startswith(key+'/'))
                             for key in ('audio','video','link','patchport')})
    summary['sections']['landing'] = summary['bytes'] - sum(summary['sections'].values())
    save(job/'qa.json', dict(summary, passed=True, inputs=before, checks=(manual+crawl_log).splitlines()))
    print('QA passed:', job/'qa.json', summary['bytes'], 'bytes')


def check(job, *, full_offline=False):
    if read(job/'source.json')['mode'] != 'both':
        sys.exit('Use build without --web-only for the complete QA gate')
    save(job/'qa.json', dict(passed=False))
    verify(job)
    audio = job/'src/audio'
    for name, target in [('Drift.html', b'Score.html#score'), ('FilterRite.html', b'Score.html#score'),
                         ('Score.html', b'Drift.html#all'), ('Score.html', b'FilterRite.html#tour'),
                         ('Drift.html', b'FilterRite.html#tour'), ('FilterRite.html', b'Drift.html#all')]:
        if target not in (audio/name).read_bytes():
            sys.exit('Broken offline cross-link in ' + name)
    before = fingerprints(job)
    with serving(job) as origin:
        with ThreadPoolExecutor(max_workers=2) as pool:
            http = pool.submit(crawl, job, origin)
            manual_tests(job, origin, full_offline)
            http.result()
    report(job, before)


def changes(current, previous):
    known = {f['sha256'] for f in previous.values()}
    added = sorted(current.keys()-previous.keys())
    modified = sorted(k for k in current.keys() & previous.keys() if current[k] != previous[k])
    removed = sorted(previous.keys()-current.keys())
    new = {f['sha256']:f['bytes'] for f in current.values() if f['sha256'] not in known}
    return dict(added=added, modified=modified, removed=removed, uniqueNewBytes=sum(new.values()))


def simulate(job, baseline):
    import tarfile
    if not (job/'qa.json').is_file():
        sys.exit('Run check first')
    qa = read(job/'qa.json')
    if not qa.get('passed') or qa['inputs'] != fingerprints(job):
        sys.exit('Missing or outdated QA. Run check first.')
    manifest = verify(job)
    delta = changes(manifest, read(baseline) if baseline else {})
    # Build the complete Pages payload, then independently read every entry.
    with tempfile.TemporaryDirectory(dir=job) as tmp:
        tar = Path(tmp)/'site.tar'
        with tarfile.open(tar, 'w') as archive:
            for name in manifest:
                archive.add(job/'site'/name, arcname=name, recursive=False)
        with tarfile.open(tar) as archive:
            if archive.getnames() != list(manifest):
                sys.exit('Archive inventory mismatch')
            for entry in archive:
                if not entry.isfile() or hashlib.sha256(archive.extractfile(entry).read()).hexdigest() != manifest[entry.name]['sha256']:
                    sys.exit('Archive mismatch: '+entry.name)
        result = dict(dryRun=True, published=False, source=qa['source'], explicit=qa['explicit'],
                      files=len(manifest), bytes=qa['bytes'], tarBytes=tar.stat().st_size,
                      manifestSHA256=digest(job/'manifest.json'), baseline=str(baseline) if baseline else None,
                      **delta)
    save(job/'dry-run.json', result)
    print('Local simulation only:', job/'dry-run.json')
    print(len(manifest), 'files,', qa['bytes'], 'bytes,', delta['uniqueNewBytes'], 'unique new bytes')


def main():
    if os.getenv('GITHUB_ACTIONS'):
        sys.exit('Local workflow only')
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    build = commands.add_parser('build')
    build.add_argument('--ref', help='Full trusted commit SHA (default HEAD)')
    mode = build.add_mutually_exclusive_group()
    mode.add_argument('--web-only', dest='mode', action='store_const', const='web')
    mode.add_argument('--offline-only', dest='mode', action='store_const', const='offline')
    build.set_defaults(mode='both')
    commands.add_parser('preview').add_argument('--port', type=int, default=8765)
    commands.add_parser('check')
    publish = commands.add_parser('publish')
    publish.add_argument('--dry-run', action='store_true', required=True)
    publish.add_argument('--baseline', type=Path, help='Previous verified manifest.json')
    args = parser.parse_args()
    if args.command == 'build':
        job = generate(args.ref, args.mode)
        if args.mode != 'offline':
            assemble(job)
        print('Built', job)
        return
    if not CURRENT.exists():
        sys.exit('Run build first')
    job = OUT/CURRENT.read_text().strip()
    if job.resolve().parent != OUT:
        sys.exit('Invalid build path')
    if args.command == 'preview':
        with server(job, args.port) as http:
            print('http://127.0.0.1:'+str(http.server_port)+next(iter(routes(job).values())), flush=True)
            try:
                http.serve_forever()
            except KeyboardInterrupt:
                pass
    elif args.command == 'check':
        check(job)
    else:
        simulate(job, args.baseline)


if __name__ == '__main__':
    main()

