"""Verify published downloads and an append-only Pages tree. Writes require explicit commands."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import time
from urllib.parse import quote
from urllib.request import Request, urlopen

from pages import ROOT, PUBLIC_HOME, digest, read, verify, fingerprints
from release_ci import REPO, URL, api, command, git, gh
from release_docs import require, write


def release_info(version):
    return api('releases/tags/v'+version)


def remote_hashes(release):
    files = {a['name']: a['digest'].removeprefix('sha256:') for a in release['assets']
             if a['state'] == 'uploaded' and a.get('digest')}
    require(len(files) == len(release['assets']), 'Missing GitHub asset digest')
    return files


def notes(src, version):
    log = (src/'CHANGELOG.md').read_text('utf8')
    match = re.search(r'^## '+re.escape(version)+r'(?: \(unreleased\))?\s*$', log, re.M)
    require(match, 'Missing changelog entry for '+version)
    section = re.split(r'^## ', log[match.end():], maxsplit=1, flags=re.M)[0].strip()
    require(section, 'Empty changelog entry')
    section = re.sub(r'\]\((?!https?://|#)([^)]+)\)', rf']({URL}/blob/v{version}/\1)', section)
    base = f'{URL}/releases/download/v{version}'
    rows = []
    for label, platform in [('Windows x64', 'win-x64'), ('macOS Apple Silicon', 'mac-arm64'),
                            ('macOS Intel', 'mac-x64'), ('Linux x64', 'lin-x64')]:
        ext = 'zip' if platform == 'win-x64' else 'tar.gz'
        rows.append(f'| {label} | [Rack plugin]({base}/SignalCult-{version}-{platform}.vcvplugin) '
                    f'| [Link Desktop]({base}/SignalCultLink-{version}-Desktop-{platform}.{ext}) |')
    table = '\n'.join(rows)
    return f"""Signal Cult {version} includes Audio, Video and Link for VCV Rack 2. Install one .vcvplugin for your platform.

**Before updating, back up your patches and presets and check the release notes below for breaking changes.**

## Downloads

| Platform | VCV Rack 2 | Optional companion |
| --- | --- | --- |
{table}

**Patches and offline manuals** · [Audio ZIP]({base}/SignalCultAudio-{version}-Patches.zip) · [Video ZIP]({base}/SignalCultVideo-{version}-Patches.zip) · [Link LAN16 ZIP]({base}/SignalCultLink-{version}-LAN16.zip)

[Online manuals]({PUBLIC_HOME}) · [SHA256 checksums]({base}/SHA256SUMS.txt)

{section}

## Installation and offline manuals

Close Rack before installation. The optional Link desktop companion runs separately. The macOS companion is ad hoc signed and has no Apple notarization.

**Extract each patches ZIP before opening the manuals.** Every example ZIP includes the nine-color Inklen Cable Colour Key preset `signal cult.vcvm` at its root.

- Audio Patches includes Drift.html, Score.html, FilterRite.html, Overchoir.html, AmpCone.html, Strange Pact.html, Tape.html, Tension.html, Revenant.html, Cold Cathode.html, Hot Cathode.html, rotor.html, Analog Suite.html, Drums.html and Particles.html. FilterCult.html is a second copy of FilterRite.html. Keep all fifteen manuals in the same folder.
- Video Patches includes Signal Cult - Visual Manual.html.
- Link LAN16 includes Signal Cult Link.html.

[Patchport]({PUBLIC_HOME}patchport/download/) is independent."""


def verify_delivery(info, tag_sha, sha, version, files, body):
    require(not info['draft'] and not info['prerelease'] and tag_sha == sha and info['tag_name'] == 'v'+version,
            'Tag or release mismatch')
    require(remote_hashes(info) == files, 'Published assets differ')
    if body is not None:
        require(info['body'].replace('\r\n', '\n').strip() == body.strip(), 'Release notes differ')


def check_published(sha, version, files, body=None):
    info = release_info(version)
    verify_delivery(info, api('commits/v'+version)['sha'], sha, version, files, body)
    if body is not None:
        require(api('releases/latest')['id'] == info['id'], 'Release is not latest')
    return info


def simulate_upload(folder, state):
    """Local draft, asset transfer and readback. No GitHub client or Git commands."""
    from release_assets import checksums
    require(state['mode'] == 'rehearsal-head', 'Expected a HEAD rehearsal')
    receipt = folder/'simulated-release.json'
    body = (folder/'notes.md').read_text('utf8')
    require(digest(folder/'notes.md') == state['notes'], 'Changed release notes')
    draft = dict(simulated=True, draft=True, prerelease=False, body=body, assets=[],
                 target_commitish=state['sha'], tag_name='v'+state['version'])
    write(receipt, draft)
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        target = Path(temp)
        for src in sorted((folder/'assets').iterdir()):
            dest = target/src.name
            shutil.copyfile(src, dest)
            draft['assets'].append(dict(name=src.name, state='uploaded', digest='sha256:'+digest(dest)))
        checksums(target)
        require(remote_hashes(draft) == state['files'], 'Simulated upload differs')
        draft['draft'] = False
        write(receipt, draft)
        result = read(receipt)
        verify_delivery(result, result['target_commitish'], state['sha'], state['version'], state['files'], body)


def upload(folder, sha, version, files):
    tag = 'v'+version
    body = (folder/'notes.md').read_text('utf8')
    def lookup():
        return next((r for r in api('releases?per_page=100') if r['tag_name'] == tag), None)

    existing = lookup()
    if not existing:
        require(not git('ls-remote', URL+'.git', 'refs/tags/'+tag), 'Tag already exists')
        gh('release', 'create', tag, '-R', REPO, '--draft', '--target', sha, '--title',
           'Signal Cult '+version, '--notes-file', str(folder/'notes.md'))
        existing = lookup()
        require(existing, 'Draft not visible yet. Retry publish.')
    path = 'releases/'+str(existing['id'])
    draft = api(path)
    if draft['draft']:
        require(draft['target_commitish'] == sha and draft['tag_name'] == tag and not draft['prerelease']
                and draft['body'].replace('\r\n', '\n').strip() == body.strip(), 'Different draft. Review it first.')
        remote = remote_hashes(draft)
        require(remote.items() <= files.items(), 'Conflicting draft assets')
        missing = [str(folder/'assets'/n) for n in files if n not in remote]
        if missing:
            gh('release', 'upload', tag, '-R', REPO, *missing)
        draft = api(path)
        require(remote_hashes(draft) == files and draft['target_commitish'] == sha and draft['draft']
                and draft['body'].replace('\r\n', '\n').strip() == body.strip(), 'Draft changed during upload')
        require(api('commits/main')['sha'] == sha and draft['tag_name'] == tag and not draft['prerelease'],
                'Head or draft changed before publication')
        gh('release', 'edit', tag, '-R', REPO, '--draft=false', '--latest')
    info = check_published(sha, version, files, body)
    print(info['html_url'], flush=True)
    return info


def site_tree(job, folder, push=False):
    """Use a separate index and verify every staged blob, retaining all legacy files."""
    qa = read(job/'qa.json')
    require(qa['passed'] and qa['inputs'] == fingerprints(job), 'Stale site QA')
    manifest = verify(job)
    require({'CNAME', '.nojekyll'} <= manifest.keys(), 'Missing custom domain or Pages marker')
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        repo = Path(temp)/'web'
        command('git', 'clone', '--quiet', '--single-branch', '--depth', '1', '--branch', 'published-site',
                '--no-checkout', URL+'.git', str(repo))

        def local(*args):
            return command('git', '-c', 'core.autocrlf=false', *args, cwd=repo)

        def tree(ref):
            records = local('ls-tree', '-rlz', ref).split('\0')
            return {name: (meta.split()[2], int(meta.split()[3]))
                    for line in records if line for meta, name in [line.split('\t', 1)]}

        old = tree('HEAD')
        require({'CNAME', '.nojekyll'} <= old.keys(), 'Unexpected published-site parent')
        expected = dict(old)
        local('read-tree', 'HEAD')
        changes = []
        for name, meta in manifest.items():
            data = (job/'site'/name).read_bytes()
            require(hashlib.sha256(data).hexdigest() == meta['sha256'], name)
            blob = hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
            expected[name] = (blob, len(data))
            if old.get(name) != expected[name]:
                p = repo/name
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(data)
                changes.append(name)
        require(len(set(n.casefold() for n in expected)) == len(expected), 'Pages path collision')
        require(sum(size for _, size in expected.values()) < 1_000_000_000, 'Site exceeds size limit')
        if changes:
            paths = Path(temp)/'paths'
            paths.write_bytes(b'\0'.join(n.encode() for n in changes)+b'\0')
            local('--literal-pathspecs', 'add', '-f', '--pathspec-from-file='+str(paths), '--pathspec-file-nul')
        tree_id = local('write-tree')
        require(tree(tree_id) == expected, 'Staged tree mismatch')
        parent = local('rev-parse', 'HEAD')
        result = dict(parent=parent, tree=tree_id, files=len(manifest), changed=changes,
                      retained=len(old.keys()-manifest.keys()))
        write(folder/'site-plan.json', result)
        if push and changes:
            commit = local('commit-tree', tree_id, '-p', parent, '-m', 'Publish Signal Cult '+qa['rack']+' from '+qa['source'])
            local('push', '--no-follow-tags', 'origin', commit+':refs/heads/published-site')
            return commit
        return parent


def live(job, commit, release):
    for _ in range(90):
        deployed = api('pages/builds/latest')
        if deployed['commit'] == commit and deployed['status'] == 'built':
            break
        require(deployed['commit'] != commit or deployed['status'] != 'errored', 'Pages deployment failed')
        time.sleep(5)
    else:
        raise TimeoutError('Pages deployment pending')

    def check(item):
        url, expected = item
        for attempt in range(4):
            try:
                with urlopen(Request(url, method='GET' if expected else 'HEAD'), timeout=60) as response:
                    if response.status == 200 and (not expected or hashlib.sha256(response.read()).hexdigest() == expected):
                        return
            except OSError:
                if attempt == 3:
                    raise
            time.sleep(2**attempt)
        raise ValueError(url)

    files = [(PUBLIC_HOME+quote(name)+'?release='+commit[:10], meta['sha256'])
             for name, meta in verify(job).items() if Path(name).name not in ('CNAME', '.nojekyll')]
    patch = read(job/'src/shared/kit/docs/products.json')['products']['patchport']['releasesUrl'].split('/')[-1]
    files += [(a['browser_download_url'], None) for r in (release, api('releases/tags/'+patch)) for a in r['assets']]
    with ThreadPoolExecutor(max_workers=6) as pool:
        list(pool.map(check, files))
    subprocess.run(['node', ROOT/'tools/release_live.cjs', job], check=True)


def install(folder, version, files, *, rehearsal=False):
    require(os.name == 'nt', 'Local installation requires Windows')
    package = folder/'assets'/f'SignalCult-{version}-win-x64.vcvplugin'
    require(digest(package) == files[package.name], 'Invalid Windows package')
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        root = Path(temp)
        table = {}
        data = subprocess.check_output(['zstd', '-dc', package])
        with tarfile.open(fileobj=io.BytesIO(data)) as archive:
            for item in archive:
                if item.isdir():
                    continue
                require(item.isfile() and item.name.startswith('SignalCult/') and '..' not in Path(item.name).parts
                        and ':' not in item.name and '\\' not in item.name, 'Unsafe package')
                out = root/item.name
                out.parent.mkdir(parents=True, exist_ok=True)
                content = archive.extractfile(item).read()
                out.write_bytes(content)
                table[item.name.split('/',1)[1]] = hashlib.sha256(content).hexdigest()
        write(root/'windows.json', table)
        cmd = ['pwsh', '-NoProfile', '-File', ROOT/'tools/release_install.ps1', version]
        if not rehearsal:
            subprocess.run(cmd, cwd=root, check=True)
            return
        profile = root/'profile'
        rack = profile/'Rack2'
        dest = rack/'plugins-win-x64/SignalCult'
        dest.mkdir(parents=True)
        fixture = dict(slug='SignalCult', version='2.0.0-test')
        write(dest/'plugin.json', fixture)
        sentinel = rack/'settings.json'
        write(sentinel, {'preserve': True})
        # Scope the alternate profile to this child, even if the user's Rack is open.
        subprocess.run([*cmd, '-Rehearsal'], cwd=root, check=True, env=dict(os.environ, LOCALAPPDATA=str(profile)))
        backups = list((rack/'Backups').glob('*/SignalCult/plugin.json'))
        require(len(backups) == 1 and read(backups[0]) == fixture, 'Test backup missing or incorrect')
        require(read(sentinel) == {'preserve': True}, 'Test settings changed')
        require(read(dest/'plugin.json')['version'] == version, 'Test installation failed')
        write(folder/'test-install.json', dict(simulated_profile=True, version=version, files=len(table),
                                               backup_verified=True, settings_preserved=True))
