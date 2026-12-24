"""Local Signal Cult release driver. Rehearsals can only read remote state."""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import time
from urllib.parse import unquote

import pages
import release_assets as assets
import release_ci as ci
import release_delivery as delivery
import release_docs as docs
from pages import ROOT, digest, read
from release_docs import hashes, require, run, write

BASE = ROOT/'build/releases'


def check_version(version):
    require(re.fullmatch(r'2\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)', version), 'Use a version like 2.2.1')
    return tuple(map(int, version.split('.')))


def verify_source(sha, version):
    require(re.fullmatch('[a-f0-9]{40}', sha), 'Invalid source SHA')
    manifest = json.loads(ci.git('show', sha+':plugin.json'))
    require(manifest['version'] == version and manifest['slug'] == 'SignalCult', 'Source version mismatch')
    require(ci.api('commits/'+sha)['sha'] == sha, 'Missing GitHub source')
    link = ci.git('rev-parse', sha+':link/dep/link')
    asio = ci.git('-C', 'link/dep/link', 'rev-parse', link+':modules/asio-standalone')
    for repo, pin in [('Ableton/link', link), ('chriskohlhoff/asio', asio)]:
        require(ci.gh('api', f'repos/{repo}/git/commits/{pin}', '--jq', '.sha') == pin, 'Missing '+repo)
    return dict(link=link, asio=asio)


def assemble(folder, state, *, dispatch):
    sha, version = state['sha'], state['version']
    timings = state.setdefault('timings', {})

    def collect():
        start = time.monotonic()
        evidence = ci.collect(sha, folder, dispatch)
        timings['ci_collect'] = round(time.monotonic()-start, 2)
        return evidence

    start = time.monotonic()
    with ThreadPoolExecutor(max_workers=2) as pool:
        builds = pool.submit(collect)
        job = docs.build(sha, folder)
        evidence = builds.result()
    timings['parallel'] = round(time.monotonic()-start, 2)
    start = time.monotonic()
    run(job/'src', '-c', 'from tools.local_manuals import check_panel_titles as check\n'
                         'check("audio")\ncheck("video")')
    files = assets.assemble(job, folder, version)
    assets.checksums(folder/'assets')
    body = delivery.notes(job/'src', version)
    (folder/'notes.md').write_text(body, encoding='utf8')
    require(read(job/'source.json')['source'] == sha, 'Wrong export')
    info = read(folder/'docs.json')
    state.update(files=files, notes=digest(folder/'notes.md'), ci=evidence,
                 qa=info['checked'], job=job.name, build_seconds=info['build_seconds'],
                 check_seconds=info['check_seconds'])
    timings['package'] = round(time.monotonic()-start, 2)
    return job


def candidate(sha, version, rehearsal=False, reference=None):
    start = time.monotonic()
    folder = BASE/('rehearsal' if rehearsal else 'candidate')/sha
    folder.mkdir(parents=True, exist_ok=True)
    state = dict(sha=sha, version=version, mode=folder.parent.name)
    if not rehearsal:
        write(BASE/'current.json', state)
    state['pins'] = verify_source(sha, version)
    job = assemble(folder, state, dispatch=not rehearsal)
    files = state['files']
    delivery.site_tree(job, folder)
    if rehearsal:
        published = delivery.release_info(version)
        require(ci.api('commits/v'+version)['sha'] == sha and not published['draft'], 'Unknown release')
        if not reference:
            reference = folder/'reference'
            reference.mkdir(exist_ok=True)
            for name, checksum in delivery.remote_hashes(published).items():
                require(name in files, 'Unexpected reference file '+name)
                if not (reference/name).is_file() or digest(reference/name) != checksum:
                    ci.gh('release', 'download', 'v'+version, '-R', ci.REPO, '--pattern', name,
                          '-D', str(reference), '--clobber')
        state['comparison'] = assets.compare(reference, folder/'assets', delivery.remote_hashes(published))
        print(json.dumps(state['comparison'], indent=2))
    state['elapsed_seconds'] = round(time.monotonic()-start, 2)
    write(folder/'result.json', state)
    print(state['mode'], version, sha, state['elapsed_seconds'], 'seconds', folder)


def ready(version):
    sha = read(BASE/'current.json')['sha']
    folder = BASE/'candidate'/sha
    state = read(folder/'result.json')
    require(state['version'] == version and state['sha'] == sha and state['mode'] == 'candidate',
            'Run prepare first. A rehearsal cannot be published.')
    return verify_bundle(folder, state)


def verify_bundle(folder, state):
    sha, version = state['sha'], state['version']
    job = pages.OUT/state['job']
    require(read(folder/'docs.json')['driver'] == docs.driver_key(), 'Release tooling changed. Run resume.')
    require(read(job/'source.json')['source'] == sha and digest(job/'qa.json') == state['qa'],
            'Wrong or outdated site checks')
    require(hashes(folder/'assets') == state['files'] and digest(folder/'notes.md') == state['notes'],
            'Downloads or notes changed. Run resume.')
    require(verify_source(sha, version) == state['pins'], 'Dependency mismatch')
    require(state['ci'].keys() == assets.WORKFLOWS.keys(), 'Missing workflow')
    for name, item in state['ci'].items():
        path = 'actions/runs/'+str(item['run'])
        build = ci.api(path)
        source = ci.verify_source(name, build, sha)
        require(item['sha'] == source and item['target'] == sha and
                (name != ci.DESKTOP or item['inputs'] == ci.desktop_key(sha)), 'Build evidence changed')
        ci.verify_run(build, source, ci.api(path+'/jobs?per_page=100')['jobs'], assets.WORKFLOWS[name])
        available = ci.selected_artifacts(path, assets.WORKFLOWS[name])
        require(item['artifacts'] == {a['name']: a['digest'] for a in available}, 'CI artifacts changed')
    require(pages.fingerprints(job) == read(job/'qa.json')['inputs'], 'QA inputs changed')
    pages.verify(job)
    return sha, folder, job, state


def rehearse_head():
    start = time.monotonic()
    require(os.name == 'nt', 'HEAD rehearsal includes the Windows installer')
    sha = ci.git('rev-parse', 'HEAD')
    version = read(ROOT/'plugin.json')['version']
    parent = BASE/'rehearsal-head'
    parent.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix=sha[:8]+'-', dir=parent))
    print('Local rehearsal', folder, flush=True)
    state = dict(sha=sha, version=version, mode='rehearsal-head', timings={},
                 started=datetime.now(timezone.utc).isoformat(), passed=False)
    timings = state['timings']

    def mark(name, since):
        now = time.monotonic()
        timings[name] = round(now-since, 2)
        state['elapsed_seconds'] = round(now-start, 2)
        write(folder/'timing.json', state)
        print(name, timings[name], 'seconds, elapsed', state['elapsed_seconds'], flush=True)
        return now

    require(preflight(version, head_only=True) == (sha, version), 'Source changed during preflight')
    state['pins'] = verify_source(sha, version)
    t = mark('preflight', start)
    job = assemble(folder, state, dispatch=False)
    timings.update(render=state['build_seconds'], qa=state['check_seconds'])
    t = mark('build_and_package', t)
    site_parent = delivery.site_tree(job, folder, push=False)
    state['site'] = read(folder/'site-plan.json')
    t = mark('site_stage', t)
    verify_bundle(folder, state)
    t = mark('recheck', t)
    delivery.simulate_upload(folder, state)
    state['simulated_upload'] = True
    t = mark('local_draft', t)
    delivery.install(folder, version, state['files'], rehearsal=True)
    state['test_install'] = read(folder/'test-install.json')
    t = mark('sandbox_install', t)
    # A future version's download links cannot exist on the public site yet.
    state['public_site_checked'] = ci.api('releases/latest')['tag_name'] == 'v'+version
    if state['public_site_checked']:
        subprocess.run(['node', ROOT/'tools/release_live.cjs', job], check=True)
        t = mark('public_browser_check', t)
    require(ci.api('commits/published-site')['sha'] == site_parent, 'Published site changed during rehearsal')
    require(ci.api('commits/main')['sha'] == ci.git('rev-parse', 'HEAD') == sha, 'Source advanced')
    state['passed'] = True
    mark('final_checks', t)
    write(folder/'result.json', state)
    print('Stage durations in seconds', json.dumps(timings, indent=2))
    print('HEAD rehearsal passed', sha, state['elapsed_seconds'], 'seconds', folder)
    return folder


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['rehearse', 'prepare', 'status', 'resume', 'publish', 'install', 'library'])
    parser.add_argument('version', nargs='?')
    parser.add_argument('--head', action='store_true', help='Rehearse the pushed main commit in a fresh test profile')
    parser.add_argument('--reference', type=Path, help='Directory of downloaded public assets for rehearsal')
    args = parser.parse_args()
    require(not os.environ.get('GITHUB_ACTIONS'), 'Manuals and delivery are local only')
    version = args.version
    if args.head:
        if args.action != 'rehearse' or version or args.reference:
            parser.error('Use rehearse --head alone, without VERSION or --reference')
        return rehearse_head()
    if args.action in ('status', 'resume'):
        if args.action == 'status' and not (BASE/'current.json').exists():
            print('No active release candidate.')
            for path in (BASE/'rehearsal').glob('*/result.json'):
                result = read(path)
                print('Rehearsal', result['version'], result['sha'], result['elapsed_seconds'], 'seconds')
            return
        state = read(BASE/'current.json')
        require(not version or version == state['version'], 'Different active candidate')
        if args.action == 'status':
            folder = BASE/'candidate'/state['sha']
            print(state)
            for record in ('plugin.yml', 'link-internet.yml', 'docs', 'site-plan', 'result'):
                path = folder/(record+'.json')
                done = path.exists() and (record != 'docs' or read(path).get('checked'))
                print(record, 'verified' if done else 'pending')
            return
        require(ci.api('commits/main')['sha'] == state['sha'], 'main changed. Prepare the new source.')
        return candidate(state['sha'], state['version'])
    if not version:
        parser.error('Supply a release version')
    check_version(version)
    if args.action == 'rehearse':
        return candidate(ci.git('rev-parse', 'refs/tags/v'+version+'^{commit}'), version, True, args.reference)
    if args.action == 'prepare':
        return candidate(prepare(version), version)
    if args.action == 'library':
        return library(version)
    sha, folder, job, state = ready(version)
    if args.action == 'publish':
        require(ci.api('commits/main')['sha'] == sha and ci.gh('api','user','--jq','.login') == 'rewired',
                'Check GitHub head and account')
        info = delivery.upload(folder, sha, version, state['files'])
        commit = delivery.site_tree(job, folder, push=True)
        delivery.live(job, commit, info)
        print('Published and verified', commit)
    else:
        delivery.check_published(sha, version, state['files'])
    delivery.install(folder, version, state['files'])


def preflight(version, *, head_only=False):
    check_version(version)
    require(ci.git('branch', '--show-current') == 'main', 'Prepare from main')
    require(not ci.git('status', '--porcelain', '--untracked-files=no'), 'Commit tracked edits first')
    require(re.fullmatch(r'(https://github.com/|git@github.com:)rewired/signal-cult-rack(\.git)?',
                         ci.git('remote', 'get-url', '--push', 'origin')), 'Wrong origin')
    require(ci.gh('api', 'user', '--jq', '.login') == 'rewired', 'Check the active gh account')
    head = ci.git('rev-parse', 'HEAD')
    if head_only:
        require(ci.api('commits/main')['sha'] == head, 'Rehearse the pushed main commit')
    else:
        require(not ci.git('ls-remote', 'origin', 'refs/tags/v'+version), 'Version is already tagged')
    require(ci.git('rev-list', '--count', 'HEAD..origin/main') == '0', 'Local main is behind')
    require(not any(line.startswith(('-', '+', 'U')) for line in
                    subprocess.check_output(['git', 'submodule', 'status', '--recursive'], cwd=ROOT,
                                            text=True).splitlines()), 'Initialize pinned submodules recursively')
    ci.git('lfs', 'fsck')
    manifest = read(ROOT/'plugin.json')
    old = manifest['version']
    require(check_version(version) >= check_version(old), 'Refusing a version downgrade')
    require(manifest['author'] == 'Signal Cult' and manifest['slug'] == 'SignalCult', 'Unexpected manifest')
    delivery.notes(ROOT, version)
    readme = (ROOT/'README.md').read_text('utf8')
    require(f"What's new in {version}" in readme, 'Review README for '+version)
    for path in ('README.md', 'link/README.md', 'link/internet/README.md'):
        text = (ROOT/path).read_text('utf8')
        require('https://docs.signal-cult.works/' in text, 'Missing home link: '+path)
        for link in re.findall(r'\]\(([^)]+)\)', text):
            if '://' not in link and not link.startswith('#'):
                target = (ROOT/path).parent.joinpath(unquote(link.split('#')[0])).resolve()
                require(target.exists(), 'Broken link: '+link)
                ci.git('ls-files', '--error-unmatch', '--', str(target.relative_to(ROOT)))
    run(ROOT, 'assemble.py', 'check')
    run(ROOT, 'verify.py')
    return head, old


def prepare(version):
    head, old = preflight(version)
    paths = ['plugin.json', 'link/README.md', 'link/internet/README.md', 'shared/index.html',
             'CHANGELOG.md', 'audio/CHANGELOG.md', 'video/CHANGELOG.md', 'link/RELEASE.md']
    original = {name: (ROOT/name).read_bytes() for name in paths}
    generated = {}
    try:
        for name, data in original.items():
            if name == 'plugin.json':
                data = data.replace(f'"version": "{old}"'.encode(), f'"version": "{version}"'.encode(), 1)
            elif name == 'link/internet/README.md':
                # Migrate the packaged README once. Future Rack bumps need no desktop rebuild.
                data = data.replace(f'SignalCultLink-{old}-Desktop'.encode(), b'SignalCultLink-<version>-Desktop')
                data = data.replace(f'[combined {old} release]({ci.URL}/releases/tag/v{old})'.encode(),
                                    f'[latest combined release]({ci.URL}/releases/latest)'.encode())
            elif name == 'link/README.md':
                data = b''.join(line.replace(old.encode(), version.encode())
                                if line.startswith(b'[LAN16 test patches for Signal Cult ') else line
                                for line in data.splitlines(keepends=True))
            else:
                data = data.replace(f'## {version} (unreleased)'.encode(), f'## {version}'.encode())
            if data != original[name]:
                (ROOT/name).write_bytes(data)
                generated[name] = data
        run(ROOT, 'assemble.py', 'manifest')
        generated['plugin.json'] = (ROOT/'plugin.json').read_bytes()
        require(read(ROOT/'plugin.json')['version'] == version, 'Version update failed')
        run(ROOT, 'shared/build_site.py', '--combined', '--sync-root')
        generated['shared/index.html'] = (ROOT/'shared/index.html').read_bytes()
        run(ROOT, 'assemble.py', 'check')
        run(ROOT, 'verify.py')
        require(ci.git('rev-parse', 'HEAD') == head, 'Source changed during preparation')
        ci.git('diff', '--check')
        changed = ci.git('diff', '--name-only').splitlines()
        require(all(name in generated and (ROOT/name).read_bytes() == generated[name] for name in changed),
                'Review additional changes: '+str(changed))
        if changed:
            ci.git('commit', '-m', 'Prepare Signal Cult '+version, '--', *changed)
    except Exception:
        if ci.git('rev-parse', 'HEAD') == head:
            for name, data in generated.items():
                if (ROOT/name).read_bytes() == data:
                    (ROOT/name).write_bytes(original[name])
        raise
    sha = ci.git('rev-parse', 'HEAD')
    ci.git('push', '--no-follow-tags', 'origin', sha+':refs/heads/main')
    require(ci.api('commits/main')['sha'] == sha, 'Remote head changed')
    return sha


def check_library_packages(info, sha, manifest):
    published = delivery.remote_hashes(info)
    for arch in assets.TARGETS:
        name = f"SignalCult-{manifest['version']}-{arch}.vcvplugin"
        package = BASE/'candidate'/sha/'assets'/name
        if not package.is_file():
            package = BASE/'library'/sha/name
            package.parent.mkdir(parents=True, exist_ok=True)
            if not package.exists():
                ci.gh('release', 'download', 'v'+manifest['version'], '-R', ci.REPO,
                      '--pattern', name, '-D', str(package.parent))
        require(package.is_file() and digest(package) == published[name],
                'Missing verified candidate package: '+name)
        data = subprocess.check_output(['zstd', '-dc', package])
        with tarfile.open(fileobj=io.BytesIO(data)) as archive:
            require(json.load(archive.extractfile('SignalCult/plugin.json')) == manifest,
                    'Library manifest mismatch: '+name)


def library(version):
    info = delivery.release_info(version)
    sha = ci.api('commits/v'+version)['sha']
    require(not info['draft'] and not info['prerelease'], 'Use a published combined release')
    verify_source(sha, version)
    manifest = json.loads(ci.git('show', sha+':plugin.json'))
    build = ci.wait_build('plugin.yml', sha, None, False)
    ci.verify_run(build, sha, ci.api(f"actions/runs/{build['id']}/jobs?per_page=100")['jobs'],
                  assets.WORKFLOWS['plugin.yml'])
    issue = ['1083', '-R', 'VCVRack/library']
    tree = json.loads(ci.gh('api', 'repos/VCVRack/library/git/trees/v2?recursive=1'))
    require(not tree['truncated'], 'Incomplete Library listing')
    published = next((e for e in tree['tree'] if e['path'] == 'manifests/SignalCult.json'), None)
    if published:
        blob = json.loads(ci.gh('api', 'repos/VCVRack/library/git/blobs/'+published['sha']))
        current = json.loads(base64.b64decode(blob['content']))['version']
        if check_version(current) >= check_version(version):
            print('Already in the Library', current)
            return
    require(ci.gh('api', 'user', '--jq', '.login') == 'rewired', 'Wrong account')
    require(ci.gh('issue', 'view', *issue, '--json', 'title', '--jq', '.title') == manifest['slug'] == 'SignalCult',
            'Wrong issue or plugin')
    comments = json.loads(ci.gh('api', '--paginate', '--slurp', 'repos/VCVRack/library/issues/1083/comments'))
    for page in comments:
        for item in page:
            if re.search(r'(?<![\d.])'+re.escape(version)+r'(?![\d.])', item['body']) or sha in item['body']:
                print('Already mentioned, review', item['html_url'])
                return
    check_library_packages(info, sha, manifest)
    body = (f"Hi Andrew,\n\nPlease update Signal Cult (SignalCult) to {version} for Audio, Video and Link. "
            f"License {manifest['license']}.\n\n[Source]({ci.URL}) · Commit {sha} · "
            f"[All four builds passed]({build['html_url']}). Please initialize submodules recursively.\n\nThanks!")
    require(ci.gh('api', 'user', '--jq', '.login') == 'rewired', 'Wrong account')
    url = ci.gh('issue', 'comment', *issue, '--body', body)
    saved = json.loads(ci.gh('api', 'repos/VCVRack/library/issues/comments/'+url.split('-')[-1]))
    require(saved['html_url'] == url and saved['user']['login'] == 'rewired'
            and saved['body'].replace('\r\n','\n').strip() == body, 'Verify posted comment')
    print('Awaiting VCV review', url)


if __name__ == '__main__':
    main()
