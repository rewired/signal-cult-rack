"""Read exact-commit build evidence. Only prepare/resume may dispatch missing CI."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import time
import zipfile

from pages import ROOT, read
from release_assets import WORKFLOWS
from release_docs import hashes, require, write

REPO = 'rewired/signal-cult-rack'
URL = 'https://github.com/'+REPO


def command(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd).decode('utf8').strip()


def git(*args):
    return command('git', *args)


def gh(*args):
    return command('gh', *args)


def api(path):
    return json.loads(gh('api', f'repos/{REPO}/{path}'))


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
    while time.monotonic()-started < 7200:
        runs = api(f'actions/workflows/{workflow}/runs?head_sha={sha}&branch=main')['workflow_runs']
        matches = [r for r in runs if r['event'] in ('push', 'workflow_dispatch') and r['head_sha'] == sha]
        if matches:
            current = matches[0]
            if current['status'] == 'completed':
                if current['conclusion'] != 'success':
                    raise RuntimeError(f"Check {current['html_url']} and rerun failed jobs before resume")
                return current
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
        verify_run(run, sha, jobs, expected)
        artifacts = api(path+'/artifacts?per_page=100')['artifacts']
        selected = [a for a in artifacts if a['name'] in expected]
        require(len(selected) == 4 and {a['name'] for a in selected} == set(expected), path)
        with ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(lambda a: download(a, root), selected))
        evidence = dict(sha=sha, run=run['id'], url=run['html_url'],
                        start=run['created_at'], end=run['updated_at'],
                        artifacts={a['name']: a['digest'] for a in selected})
        write(folder/(name+'.json'), evidence)
        print(name, evidence['url'], 'verified', flush=True)
        return evidence

    with ThreadPoolExecutor(max_workers=2) as pool:
        return dict(zip(WORKFLOWS, pool.map(workflow, WORKFLOWS)))
