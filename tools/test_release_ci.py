"""Exercise capacity recovery and the sole cross-commit artifact exception."""
import unittest
from unittest.mock import patch, Mock

import ci_capacity as capacity
import release_ci as ci

OLD, HEAD = 'a'*40, 'b'*40


class CapacityTests(unittest.TestCase):
    def setUp(self):
        self.run = dict(id=9, head_sha=HEAD, head_branch='main', event='push',
                        head_repository=dict(full_name=ci.REPO), path='.github/workflows/plugin.yml',
                        run_attempt=1, status='completed', conclusion='failure')
        self.jobs = [dict(id=4, steps=[], runner_name='', conclusion='cancelled', run_attempt=1),
                     *[dict(conclusion='success') for _ in range(3)]]
        self.notes = [dict(message='The job was not acquired by Runner of type hosted even after multiple attempts')]
        self.api = Mock(return_value=self.notes)

    def test_only_confirmed_capacity(self):
        self.assertTrue(capacity.capacity_only(self.run, self.jobs, self.api))
        for change in (dict(steps=[dict(name='Build')]), dict(runner_name='busy'),
                       dict(run_attempt=2), dict(conclusion='timed_out')):
            jobs = [dict(self.jobs[0], **change), *self.jobs[1:]]
            self.assertFalse(capacity.capacity_only(self.run, jobs, self.api))
        self.assertFalse(capacity.capacity_only(self.run, self.jobs, Mock(return_value=[])))

    def test_no_retry_after_limit_or_cancellation(self):
        for change in (dict(run_attempt=4), dict(event='pull_request'), dict(head_branch='other'),
                       dict(head_repository=dict(full_name='someone/fork')), dict(conclusion='cancelled')):
            self.assertFalse(capacity.capacity_only(dict(self.run, **change), self.jobs, self.api))

    def test_only_failed_jobs_requested(self):
        api = Mock(side_effect=[self.run, dict(jobs=self.jobs), self.notes, dict(sha=HEAD), self.run, None])
        self.assertTrue(capacity.retry(9, 1, api))
        api.assert_called_with('actions/runs/9/rerun-failed-jobs', '--method', 'POST')

    def test_read_only_rehearsal_waits_for_server_retry_without_posting(self):
        run = dict(self.run, html_url='test')
        success = dict(run, conclusion='success', run_attempt=2)
        responses = [dict(workflow_runs=[run]), dict(jobs=self.jobs), self.notes,
                     dict(workflow_runs=[run]), dict(workflow_runs=[success])]
        with patch.object(ci, 'api', side_effect=responses), patch.object(ci, 'gh') as gh, \
                patch.object(capacity, 'retry') as retry, patch.object(ci.time, 'sleep'), \
                patch.object(ci.time, 'monotonic', side_effect=[0, 0, 0, 0, 125, 125, 140]):
            self.assertEqual(ci.wait_build('plugin.yml', HEAD, None, False), success)
            retry.assert_not_called()
            gh.assert_not_called()

    def test_stale_event_or_head(self):
        self.assertFalse(capacity.retry(9, 2, Mock(return_value=self.run)))
        api = Mock(side_effect=[self.run, dict(jobs=self.jobs), self.notes, dict(sha=OLD)])
        self.assertFalse(capacity.retry(9, 1, api))


class DesktopTests(unittest.TestCase):
    def setUp(self):
        self.run = dict(head_sha=OLD, path='.github/workflows/'+ci.DESKTOP,
                        head_repository=dict(full_name=ci.REPO))

    def test_identical_ancestor(self):
        with patch.object(ci, 'git', return_value=OLD), patch.object(ci, 'desktop_key', return_value='same'):
            self.assertEqual(ci.verify_source(ci.DESKTOP, self.run, HEAD), OLD)
            with self.assertRaises(ValueError):
                ci.verify_source('plugin.yml', dict(self.run, path='.github/workflows/plugin.yml'), HEAD)

    def test_reject_changed_or_unrelated_source(self):
        for history, keys in [(OLD, ['one', 'two']), (HEAD, ['one', 'one'])]:
            with patch.object(ci, 'git', return_value=history), patch.object(ci, 'desktop_key', side_effect=keys):
                with self.assertRaises(ValueError):
                    ci.verify_source(ci.DESKTOP, self.run, HEAD)

    def test_expired_or_missing_assets(self):
        expected = ci.WORKFLOWS[ci.DESKTOP]
        files = [dict(name=name, digest='sha256:'+'1'*64, expired=False) for name in expected]
        for bad in (files[:-1], files+files[:1], [dict(files[0], expired=True), *files[1:]],
                    [dict(files[0], digest=None), *files[1:]]):
            with patch.object(ci, 'api', return_value=dict(artifacts=bad)), self.assertRaises(ValueError):
                ci.selected_artifacts('run', expected)

    def test_use_history_without_dispatch(self):
        with patch.object(ci, 'api', return_value=dict(workflow_runs=[])), \
                patch.object(ci, 'previous_desktop', return_value=self.run), patch.object(ci, 'gh') as gh:
            self.assertEqual(ci.wait_build(ci.DESKTOP, HEAD, None, True), self.run)
            gh.assert_not_called()
