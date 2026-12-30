"""One issue per state (.github/scripts/standing-issue.js): opened once, kept current, closed when all is well."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / '.github/scripts/standing-issue.js'
# GitHub's client as far as the script uses it; every change is written down.
FAKE = '''
const s = require(process.argv[1]); const given = JSON.parse(process.argv[2]); const done = [];
const note = (what) => async (call) => { done.push([what, call]); };
const github = {
  paginate: async (list) => list(),
  rest: {
    issues: { listForRepo: async () => given.issues || [], create: note('create'), update: note('update'), createComment: note('comment') },
    actions: { listJobsForWorkflowRun: async () => given.jobs || [],
               listWorkflowRuns: async () => ({ data: { workflow_runs: [{ run_number: given.newest || 7 }] } }) },
  },
};
const repo = { owner: 'o', repo: 'r' };
const work = given.run ? s.mainBranch({ github, context: { repo, payload: { workflow_run: given.run } } })
  : s.report({ github, repo, name: 'n', title: 't', problem: given.problem, well: 'well' });
work.then((result) => console.log(JSON.stringify({ result, done })));
'''


def call(**given):
    out = subprocess.run(['node', '-e', FAKE, str(SCRIPT), json.dumps(given)], check=True, capture_output=True, text=True)
    answer = json.loads(out.stdout)
    return answer['result'], answer['done']


def run(conclusion, **more):
    return {'conclusion': conclusion, 'name': 'CI', 'id': 1, 'run_number': 7, 'workflow_id': 2, 'head_branch': 'main',
            'head_sha': 'a' * 40, 'html_url': 'https://x/run', **more}


OPEN = {'number': 5, 'body': '<!-- standing-issue: n -->\nold'}


@unittest.skipUnless(shutil.which('node'), 'node is not installed')
class StandingIssue(unittest.TestCase):
    def test_one_issue_from_the_first_problem_to_the_end(self):
        result, done = call(problem='bad')
        self.assertEqual((result, [what for what, _ in done]), ('opened', ['create']))
        result, done = call(problem='bad', issues=[OPEN])
        self.assertEqual((result, [what for what, _ in done]), ('updated', ['update']))
        self.assertEqual(call(problem='old', issues=[OPEN]), ('updated', []))
        result, done = call(problem=None, issues=[OPEN])
        self.assertEqual((result, [what for what, _ in done]), ('closed', ['comment', 'update']))
        self.assertEqual(done[1][1]['state'], 'closed')
        self.assertEqual(call(problem=None), ('well', []))

    def test_someone_elses_issue_is_left_alone(self):
        self.assertEqual(call(problem=None, issues=[{'number': 6, 'body': 'about <!-- standing-issue: n -->'}]), ('well', []))

    def test_a_red_main_names_the_failed_step(self):
        jobs = [{'name': 'gate', 'conclusion': 'failure', 'html_url': 'https://x/job',
                 'steps': [{'name': 'Packages', 'conclusion': 'success'}, {'name': 'Clippy', 'conclusion': 'failure'}]},
                {'name': 'fine', 'conclusion': 'success', 'html_url': 'https://x/2'}]
        result, done = call(run=run('failure'), jobs=jobs)
        self.assertEqual(result, 'opened')
        self.assertIn('- [gate](https://x/job): Clippy', done[0][1]['body'])
        self.assertNotIn('fine', done[0][1]['body'])
        self.assertIn('before a job started', call(run=run('startup_failure'))[1][0][1]['body'])

    def test_a_cancelled_or_overtaken_run_says_nothing(self):
        self.assertEqual(call(run=run('cancelled')), (None, []))
        self.assertEqual(call(run=run('failure'), newest=8), (None, []))


if __name__ == '__main__':
    unittest.main()
