"""Collect verified Rack and Link builds. Run directly for CI without a release."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import time
import zipfile

import ci_capacity
from pages import ROOT, read
from release_assets import WORKFLOWS
from release_docs import hashes, require, write

REPO = 'rewired/signal-cult-rack'
URL = 'https://github.com/'+REPO
DESKTOP = 'link-internet.yml'
# Include packaging, tests, workspace overrides, native probes and submodule pins.
DESKTOP_INPUTS = (
    'link/internet', 'link/src', 'link/dep/link', 'LICENSE', '.gitmodules',
    'shared/kit/docs/tokens.css', 'shared/kit/assets/brand', '.github/workflows/'+DESKTOP,
    '.gitattributes', 'link/.gitattributes', 'shared/.gitattributes', 'shared/kit/.gitattributes',
    'shared/kit/docs/.gitattributes', 'shared/kit/assets/.gitattributes',
    *(prefix+name for prefix in ('', 'link/') for name in
      ('.cargo', 'Cargo.toml', 'Cargo.lock', 'rust-toolchain', 'rust-toolchain.toml')),
)


def command(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd).decode('utf8').strip()


def git(*args):
    return command('git', *args)


def gh(*args):
    return command('gh', *args)


def api(path):
    return json.loads(gh('api', f'repos/{REPO}/{path}'))


def desktop_key(sha):
    tree = git('ls-tree', '-z', sha, '--', *DESKTOP_INPUTS)
    require('\tlink/internet\0' in tree, 'Missing desktop sources')
    return hashlib.sha256(tree.encode()).hexdigest()


def verify_source(name, run, sha):
    source = run['head_sha']
    require(run['path'] == '.github/workflows/'+name and run['head_repository']['full_name'] == REPO,
            'Unexpected build origin')
    if source != sha:
        require(name == DESKTOP and source in git('rev-list', '--first-parent', sha).splitlines()
                and desktop_key(source) == desktop_key(sha), 'Different or unrelated build inputs')
    return source


def selected_artifacts(path, expected):
    available = api(path+'/artifacts?per_page=100')['artifacts']
    selected = [a for a in available if a['name'] in expected]
    require(len(selected) == 4 and {a['name'] for a in selected} == set(expected)
            and all((a.get('digest') or '').startswith('sha256:') and not a['expired'] for a in selected),
            'Missing or expired CI artifacts for '+path)
    return selected


def previous_desktop(sha):
    runs = api('actions/workflows/'+DESKTOP+'/runs?branch=main&status=success&per_page=30')
    for run in runs['workflow_runs']:
        if run['head_sha'] == sha:
            continue
        path = f"actions/runs/{run['id']}"
        try:
            source = verify_source(DESKTOP, run, sha)
            verify_run(run, source, api(path+'/jobs?per_page=100')['jobs'], WORKFLOWS[DESKTOP])
            selected_artifacts(path, WORKFLOWS[DESKTOP])
        except ValueError:
            continue
        print('Reusing verified Link desktop inputs from', source, run['html_url'], flush=True)
        return run
    return None


def download(artifact, root):
    name = artifact['name']
    checksum = artifact['digest']
    dest = root/name
    receipt = root/(name+'.json')
    if dest.exists() and receipt.exists():
        saved = read(receipt)
        if saved['digest'] == checksum and saved['files'] == hashes(dest):
            return
    require(not artifact['expired'], 'Expired CI artifact: '+name)
    blob = subprocess.check_output(['gh', 'api', f"repos/{REPO}/actions/artifacts/{artifact['id']}/zip"])
    require('sha256:'+hashlib.sha256(blob).hexdigest() == checksum, 'Artifact hash mismatch: '+name)
    with tempfile.TemporaryDirectory(dir=root) as tmp, zipfile.ZipFile(io.BytesIO(blob)) as archive:
        for member in archive.namelist():
            require('..' not in Path(member).parts and not Path(member).is_absolute()
                    and ':' not in member and '\\' not in member, member)
        archive.extractall(tmp)
        stage = Path(tmp)
        require(not archive.testzip() and any(stage.iterdir()), 'Damaged artifact '+name)
        if dest.exists():
            dest.rename(root/(name+'.stale-'+str(time.time_ns())))
        stage.rename(dest)
    write(receipt, dict(digest=checksum, files=hashes(dest)))


def verify_run(run, sha, jobs, targets):
    require(run['head_sha'] == sha and run['head_branch'] == 'main' and
            run['event'] in ('push', 'workflow_dispatch') and run['conclusion'] == 'success',
            'Unverified CI run '+str(run['id']))
    for arch in targets.values():
        hits = [j for j in jobs if j['name'] == arch or j['name'].endswith(', '+arch+')')]
        require(len(hits) == 1 and hits[0]['conclusion'] == 'success', 'Missing successful job for '+arch)


def wait_build(workflow, sha, root, dispatch):
    started = time.monotonic()
    sent = False
    waiting = {}
    requested = set()
    checked_history = False
    while time.monotonic()-started < 7200:
        runs = api(f'actions/workflows/{workflow}/runs?head_sha={sha}&branch=main')['workflow_runs']
        matches = [r for r in runs if r['event'] in ('push', 'workflow_dispatch') and r['head_sha'] == sha]
        if matches:
            current = matches[0]
            if current['status'] == 'completed':
                if current['conclusion'] != 'success':
                    # The workflow_run handler normally retries first. Allow for runner delays.
                    key = (current['id'], current['run_attempt'])
                    if key not in waiting:
                        jobs = api(f"actions/runs/{current['id']}/jobs?per_page=100")['jobs']
                        if ci_capacity.capacity_only(current, jobs, api):
                            waiting[key] = time.monotonic()
                            print('Waiting for automatic GitHub capacity retry', current['html_url'], flush=True)
                    if key in waiting:
                        age = time.monotonic()-waiting[key]
                        if dispatch and age >= 120 and key not in requested:
                            requested.add(key)
                            ci_capacity.retry(*key)
                        if age < 180:
                            time.sleep(15)
                            continue
                    raise RuntimeError(f"Check {current['html_url']} and rerun failed jobs before resume")
                return current
        elif workflow == DESKTOP and not checked_history:
            checked_history = True
            previous = previous_desktop(sha)
            if previous:
                return previous
            continue
        elif not dispatch:
            raise ValueError('No matching CI run for '+workflow)
        elif not sent and time.monotonic()-started > 15:
            require(api('commits/main')['sha'] == sha, 'main advanced before dispatch')
            gh('workflow', 'run', workflow, '--repo', REPO, '--ref', 'main')
            sent = True
        time.sleep(15)
    raise TimeoutError(workflow+' still pending. Use resume.')


def collect(sha, folder, dispatch=False):
    root = folder/'ci'
    root.mkdir(exist_ok=True, parents=True)

    def workflow(name):
        run = wait_build(name, sha, root, dispatch)
        path = f"actions/runs/{run['id']}"
        jobs = api(path+'/jobs?per_page=100')['jobs']
        expected = WORKFLOWS[name]
        source = verify_source(name, run, sha)
        verify_run(run, source, jobs, expected)
        selected = selected_artifacts(path, expected)
        with ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(lambda a: download(a, root), selected))
        evidence = dict(sha=source, target=sha, reused=source != sha, run=run['id'], url=run['html_url'],
                        start=run['created_at'], end=run['updated_at'],
                        artifacts={a['name']: a['digest'] for a in selected})
        if name == DESKTOP:
            evidence['inputs'] = desktop_key(sha)
        write(folder/(name+'.json'), evidence)
        print(name, evidence['url'], 'verified', flush=True)
        return evidence

    with ThreadPoolExecutor(max_workers=2) as pool:
        return dict(zip(WORKFLOWS, pool.map(workflow, WORKFLOWS)))


if __name__ == '__main__':
    sha = git('rev-parse', 'HEAD')
    require(git('branch', '--show-current') == 'main' and api('commits/main')['sha'] == sha,
            'Run from the pushed main commit')
    collect(sha, ROOT/'build/ci'/sha, dispatch=True)
