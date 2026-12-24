"""Retry only unassigned GitHub-hosted jobs on the current main commit."""
import json
import subprocess
import sys

REPO = 'rewired/signal-cult-rack'
PATHS = {'.github/workflows/plugin.yml', '.github/workflows/link-internet.yml'}
MAX_ATTEMPTS = 4


def request(path, *args):
    raw = subprocess.check_output(['gh', 'api', 'repos/'+REPO+'/'+path, *args])
    return json.loads(raw) if raw.strip() else None


def capacity_only(run, jobs, api=request):
    if (run['path'] not in PATHS or run['head_branch'] != 'main'
            or run['head_repository']['full_name'] != REPO
            or run['event'] not in ('push', 'workflow_dispatch')
            or run['status'] != 'completed' or run['conclusion'] != 'failure'
            or run['run_attempt'] >= MAX_ATTEMPTS or len(jobs) != 4):
        return False
    failed = [job for job in jobs if job['conclusion'] != 'success']
    for job in failed:
        if (job['conclusion'] not in ('cancelled', 'failure') or job.get('steps')
                or job.get('runner_name') or job['run_attempt'] != run['run_attempt']):
            return False
        notes = api(f"check-runs/{job['id']}/annotations")
        if not any('job was not acquired by runner of type hosted' in n['message'].lower()
                   for n in notes):
            return False
    return bool(failed)


def retry(run_id, attempt, api=request):
    path = f'actions/runs/{run_id}'
    run = api(path)
    if run['run_attempt'] != attempt or not capacity_only(run, api(path+'/jobs?per_page=100')['jobs'], api):
        return False
    if api('commits/main')['sha'] != run['head_sha']:
        return False
    latest = api(path)
    if latest['run_attempt'] != attempt or latest['status'] != 'completed':
        return False
    api(path+'/rerun-failed-jobs', '--method', 'POST')
    print('Requested a capacity retry for', run_id, 'attempt', attempt+1)
    return True


if __name__ == '__main__':
    retry(int(sys.argv[1]), int(sys.argv[2]))
