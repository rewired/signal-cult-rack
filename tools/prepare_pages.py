"""Rehearse delivery in an isolated local Git repository with no remote."""
import argparse
import hashlib
import os
import sys
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import zipfile

import pages

HOST = 'signal-cult-vcv'
BRANCH = 'refs/heads/published-site'


def restore(directory, dest):
    archive = directory/'github-pages.zip'
    manifest = pages.read(directory/'manifest.json')
    if pages.digest(archive) != (directory/'archive.sha256').read_text().split()[0]:
        sys.exit('Backup checksum mismatch')
    dest.mkdir()
    with zipfile.ZipFile(archive) as z, z.open('artifact.tar') as f, tarfile.open(fileobj=f, mode='r|*') as tar:
        for member in tar:
            if member.isdir():
                continue
            name = member.name.removeprefix('./')
            if (not member.isfile() or name not in manifest or ':' in name or '\\' in name
                    or any(p in ('', '.', '..', '.git') for p in name.lower().split('/'))):
                sys.exit('Unsafe archive entry: ' + name)
            path = dest/name
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('xb') as out:
                out.write(tar.extractfile(member).read())
    if pages.inventory(dest) != manifest:
        sys.exit('Incomplete restore: ' + str(directory))
    return manifest


def forward(site, target, originals, plate=False):
    for index in site.rglob('index.html'):
        archived = originals/index.relative_to(site)
        archived.parent.mkdir(parents=True, exist_ok=True)
        archived.write_bytes(index.read_bytes())
        folder = index.parent.relative_to(site).as_posix()
        url = target if folder == '.' else target + folder + '/'
        fragment = 'location.hash'
        if plate and folder == 'plate':
            url = target
            fragment = "'#plate'"
        if not re.fullmatch(r'https://rewired\.github\.io/[a-z0-9/-]+/', url):
            sys.exit('Invalid forwarding target')
        fallback = url + ('#plate' if fragment != 'location.hash' else '')
        index.write_text(f"""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Signal Cult manual</title>
<p><a id="manual" href="{fallback}">Open the Signal Cult manual</a></p>
<p><a href="https://rewired.github.io/signal-cult-vcv/">Signal Cult for VCV Rack</a></p>
<script>
const link = document.getElementById('manual')
link.href = '{url}' + location.search + {fragment}
location.replace(link.href)
</script></html>
""", encoding='utf8')


def snapshot(repo, site, expected, message, parent=None):
    def git(*args):
        return subprocess.check_output(['git', '--git-dir='+str(repo), '--work-tree='+str(site),
                                        '-c', 'core.autocrlf=false', *args], cwd=site, text=True).strip()
    git('read-tree', '--empty')
    git('add', '--force', '--all', '--', '.')
    tree = git('write-tree')
    commit = git('commit-tree', tree, *(['-p', parent] if parent else []), '-m', message)
    with subprocess.Popen(['git', '--git-dir='+str(repo), 'archive', commit], stdout=subprocess.PIPE) as proc:
        actual = {}
        with tarfile.open(fileobj=proc.stdout, mode='r|*') as tar:
            for item in tar:
                if item.isdir():
                    continue
                if not item.isfile():
                    sys.exit('Non-file in Git snapshot')
                actual[item.name] = dict(bytes=item.size, sha256=hashlib.sha256(tar.extractfile(item).read()).hexdigest())
        proc.stdout.read()
        if proc.wait() or actual != expected:
            sys.exit('Git archive differs from manifest')
    git('update-ref', BRANCH, commit, parent or '0'*40)
    return commit


def prepare(job, backup):
    qa = pages.read(job/'qa.json')
    dry = pages.read(job/'dry-run.json')
    if (not qa.get('passed') or not qa['explicit'] or qa['mode'] != 'both'
            or qa['inputs'] != pages.fingerprints(job) or not dry['dryRun']
            or dry['source'] != qa['source'] or dry['manifestSHA256'] != pages.digest(job/'manifest.json')):
        sys.exit('An explicit source SHA, current full QA and dry run are required')
    expected = pages.verify(job)
    out = Path(tempfile.mkdtemp(prefix='delivery-', dir=pages.OUT))
    print(out, flush=True)
    repo = out/'host.git'
    subprocess.run(['git', 'init', '--bare', '--initial-branch=published-site', repo], check=True)
    home = backup/HOST
    old = restore(home, out/'landing')
    previous = snapshot(repo, out/'landing', old, 'Restore deployed landing site ' +
                        pages.read(home/'deployments.json')[0]['sha'])
    commit = snapshot(repo, job/'site', expected, 'Stage static site from ' + qa['source'] +
                      '\n\nManifest-SHA256: ' + dry['manifestSHA256'], previous)
    routes = pages.routes(job)
    base = next(iter(routes))
    for url, prefix in routes.items():
        if url == base:
            continue
        name = pages.urlsplit(url).path.strip('/')
        if not re.fullmatch('signal-cult-[a-z0-9-]+', name):
            sys.exit('Unexpected historical host')
        site = out/name
        original = restore(backup/name, site)
        forward(site, base + prefix.removeprefix(routes[base]), out/'originals'/name, name == 'signal-cult-audio-vcv')
        after = pages.inventory(site)
        if set(after) != set(original) or any(after[k] != v for k,v in original.items() if not k.endswith('index.html')):
            sys.exit('Historical asset mismatch')
        pages.save(out/(name+'.json'), after)

    def inventory_hash(revision):
        listing = subprocess.check_output(['git', '--git-dir='+str(repo), 'ls-tree', '-rz', revision])
        return hashlib.sha256(listing).hexdigest()

    pages.save(out/'delivery.json', dict(localOnly=True, source=qa['source'], manifest=dry['manifestSHA256'],
                                         rollback=previous, rollbackInventory=inventory_hash(previous),
                                         publishedSite=commit, inventory=inventory_hash(commit)))
    print('Local rehearsal only', commit)


if __name__ == '__main__':
    if os.getenv('GITHUB_ACTIONS'):
        sys.exit('Local workflow only')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('job', type=Path)
    parser.add_argument('backup', type=Path)
    args = parser.parse_args()
    prepare(args.job.resolve(), args.backup.resolve())
