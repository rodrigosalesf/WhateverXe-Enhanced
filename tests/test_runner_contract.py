#!/usr/bin/env python3
"""Check omissions, failure stages and output isolation in the real runner."""
import argparse
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import test as runner


class RunnerContract(unittest.TestCase):
    def args(self):
        return argparse.Namespace(donor=None,accelerator=None,ioaccel=None,kernels={},host=[],hde_source=None,ccs_records=None,outer_source=None,linux_tables=None,pcode_donor=None)

    def test_every_registered_script_exists_and_names_are_unique(self):
        jobs = runner.make_jobs(self.args(),ROOT,Path('unused'))
        self.assertEqual(len(jobs),len({j.name for j in jobs}))
        for job in jobs:
            for stage,command in job.steps:
                if stage == 'script':
                    self.assertTrue(Path(command[1]).is_file(),job.name)
        # Every Python test has an explicit execution mode. These modules
        # are shared source/ABI helpers exercised by registered callers.
        scripts = {Path(c[1]).name for j in jobs for stage,c in j.steps if stage == 'script'}
        helpers = {'production_source.py','pmap_kernel_contract.py','compat_test_support.py','native_macho.py','tgl_recovery_adapter.py'}
        self.assertEqual({p.name for p in (ROOT/'tests').glob('*.py')},scripts|helpers)
        gate = next(j for j in jobs if j.name == 'pvs_gate_test')
        self.assertEqual(gate.kind, 'cpu')
        self.assertEqual(gate.requires, ())
        self.assertEqual(gate.steps, [('script', [sys.executable, str(ROOT/'tests/pvs_gate_test.py')])])
        native = next(j for j in jobs if j.name == 'tgl_gt2_urb_native')
        self.assertEqual(runner.missing_inputs(native,self.args()),['accelerator'])
        self.assertEqual(next(j for j in jobs if j.name == 'xelp_forcewake_irq').kind,'source-lint')
        self.assertEqual(next(j for j in jobs if j.name == 'host_power_native').requires,('host','hde_source'))
        # These used to overwrite each other's log and dict entry. Inventory
        # must retain the core state-machine test as well as the adapter test.
        for name in ['tgl_start_order','xelp_forcewake_irq']:
            self.assertIn(name,{j.name for j in jobs})
            self.assertIn(name+'_cpp',{j.name for j in jobs})
        cpp = [j for j in jobs if j.steps[0][0] == 'compile']
        # Selected targeted units also run with assertions disabled. Verify the
        # complete baseline inventory and the exact additional jobs separately.
        normal = [j for j in cpp if '-DNDEBUG' not in j.steps[0][1]]
        release = [j for j in cpp if '-DNDEBUG' in j.steps[0][1]]
        expected_sources = {str(p) for p in (ROOT/'tests').glob('*.cpp')
                            if not p.stem.endswith('_fixture')}
        self.assertEqual(len(normal), len(expected_sources))
        self.assertEqual({j.steps[0][1][-3] for j in normal}, expected_sources)
        variants = {'tgl_csb', 'tgl_host_map_overlap', 'xelp_queue_memory', 'xelp_queue_trace', 'xelp_video_irq_host', 'e6_display_quality', 'xelp_flight_recorder'}
        self.assertEqual(len(release), len(variants))
        for job in release:
            source = Path(job.steps[0][1][-3])
            self.assertIn(source.stem, variants)
            base = next(j for j in normal if j.steps[0][1][-3] == str(source))
            self.assertEqual(job.name, base.name + '_ndebug')
            self.assertIn('-fsanitize=address,undefined', job.steps[0][1])
            self.assertEqual(job.steps[0][1][-1], job.steps[1][1][0])
            self.assertNotEqual(job.steps[0][1][-1], base.steps[0][1][-1])

    def test_macos_host_requirements_are_explicit(self):
        from unittest.mock import patch
        jobs = {j.name: j for j in runner.make_jobs(self.args(), ROOT, Path('unused'))}
        self.assertEqual({n for n,j in jobs.items() if 'macos' in j.requires},
                         set('tgl_ccs bigsur_pmap monterey_pmap ventura_pmap sonoma_pmap sequoia_pmap tahoe_pmap sonoma_iosurface tahoe_iosurface tgl_boot_depth dsi_boot_adapter'.split()))
        with patch.object(runner.sys, 'platform', 'linux'):
            self.assertEqual(runner.missing_inputs(jobs['tgl_ccs'], self.args()), ['macos'])
            self.assertEqual(runner.missing_inputs(jobs['tgl_csb'], self.args()), [])
        with patch.object(runner.sys, 'platform', 'darwin'):
            self.assertEqual(runner.missing_inputs(jobs['tgl_ccs'], self.args()), [])

    def test_missing_required_replay_is_failure_not_success(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            output = Path(tmp)/'run'
            rc = runner.main(['--only','tgl_gt2_urb_native','--require','tgl_gt2_urb_native','--output',str(output)])
            report = json.loads((output/'results.json').read_text())
            self.assertEqual(rc,1)
            self.assertEqual(report['jobs']['tgl_gt2_urb_native']['status'],'skipped')
            self.assertEqual(report['summary']['passed'],0)
            self.assertFalse(report['summary']['fully_executed'])

    def test_optional_replay_is_visible_even_without_inputs(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            output = Path(tmp)/'run'
            self.assertEqual(runner.main(['--only','host_power_native','--output',str(output)]),0)
            report = json.loads((output/'results.json').read_text())
            self.assertEqual(report['summary']['skipped']['host_power_native'],['host','hde_source'])
            self.assertFalse(report['summary']['fully_executed'])

    def fixture(self, root, name, source):
        directory = root/'tests'
        directory.mkdir(exist_ok=True)
        path = directory/name
        path.write_text(source)
        return path

    def compile_job(self, root, output, name, source):
        exe = str(output/name/'test')
        return runner.Job(name, 'cpu', [
            ('compile', ['clang++', *runner.COMPILE_FLAGS, *runner.SANITIZER_FLAGS,
                         '-I'+str(root/'WhateverXe'), str(source), '-o', exe]),
            ('execute', [exe])])

    def test_failed_compile_never_runs_stale_executable(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'invalid.cpp', 'not valid C++')
            job = self.compile_job(root, root, 'broken', source)
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['failed_stage'], 'compile')
            self.assertNotEqual(result['stages'][0]['returncode'], 0)
            self.assertEqual(len(result['stages']), 1)
            self.assertFalse((root/'broken/test').exists())

    def test_stage_timeout_kills_descendants_and_stops_execution(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            sentinel = root/'unexpected'
            child_marker = root/'descendant-survived'
            source = self.fixture(root, 'timeout.py',
                'import os,time\nfrom pathlib import Path\n'
                'if os.fork() == 0:\n'
                '    time.sleep(2)\n'
                f'    Path({str(child_marker)!r}).touch()\n'
                '    os._exit(0)\n'
                'print("child started", flush=True)\ntime.sleep(10)\n')
            later = self.fixture(root, 'later.py',
                f'from pathlib import Path\nPath({str(sentinel)!r}).touch()\n')
            job = runner.Job('timeout', 'cpu', [
                ('script', [sys.executable, str(source)]),
                ('script', [sys.executable, str(later)])])
            with patch.object(runner, 'ROOT', root), patch.object(runner, 'STAGE_TIMEOUT_SECONDS', 1):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['status'], 'failed')
            self.assertEqual(result['failed_stage'], 'script')
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 124}])
            self.assertFalse(sentinel.exists())
            log = (root/'timeout/test.log').read_text()
            self.assertIn('child started', log)
            self.assertIn('stage timed out', log)
            time.sleep(2)
            self.assertFalse(child_marker.exists())

    def test_execution_failure_is_distinguished(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'failure.cpp', 'int main() { return 9; }')
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(self.compile_job(root, root, 'bad-run', source), root)
            self.assertEqual(result['failed_stage'], 'execute')
            self.assertEqual(result['stages'][-1]['returncode'], 9)

    def test_unqualified_commands_are_rejected_before_launch(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(runner.checked_exec, '_run') as launch:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'valid.py', 'raise SystemExit(0)')
            cases = [
                ('script', ['/bin/sh', str(source)]),
                ('script', [sys.executable, '-c', 'pass']),
                ('script', [sys.executable, str(source), '--unexpected']),
                ('script', [sys.executable, str(source), str(root/'unauthorized-input')]),
                ('script', [sys.executable, str(root/'outside.py')]),
                ('execute', [str(root/'bad-4/test')]),
                ('compile', ['clang++', '-o', str(root/'unqualified')]),
            ]
            with patch.object(runner, 'ROOT', root):
                for index, step in enumerate(cases):
                    _, result = runner.run_job(runner.Job(f'bad-{index}', 'cpu', [step]), root)
                    self.assertEqual(result['status'], 'failed')
                    self.assertEqual(result['stages'][0]['returncode'], 125)
            launch.assert_not_called()

    def test_explicit_input_is_admitted(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'valid.py', 'import sys\nfrom pathlib import Path\nraise SystemExit(Path(sys.argv[1]).read_text() != "approved")\n')
            data = root/'input'
            data.write_text('approved')
            job = runner.Job('allowed', 'cpu', [('script', [sys.executable, str(source), str(data)])])
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(job, root, frozenset({str(data)}))
            self.assertEqual(result['status'], 'passed')

    def test_failed_parent_cleans_descendants_with_closed_pipes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            marker = root/'descendant-survived'
            source = self.fixture(root, 'failed.py',
                'import os,time\nfrom pathlib import Path\n'
                'if os.fork() == 0:\n'
                '    os.close(1)\n    os.close(2)\n'
                '    time.sleep(2)\n'
                f'    Path({str(marker)!r}).touch()\n'
                '    os._exit(0)\n'
                'raise SystemExit(9)\n')
            job = runner.Job('failed', 'cpu', [('script', [sys.executable, str(source)])])
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 9}])
            time.sleep(2.5)
            self.assertFalse(marker.exists())

    def test_existing_output_is_not_overwritten(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp);marker = output/'results.json';marker.write_text('previous run')
            with self.assertRaises(FileExistsError), contextlib.redirect_stdout(io.StringIO()):
                runner.main(['--only','host_power_native','--output',str(output)])
            self.assertEqual(marker.read_text(),'previous run')

    def test_list_does_not_create_output(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()) as stdout:
            output = Path(tmp)/'absent'
            self.assertEqual(runner.main(['--list','--output',str(output)]),0)
            self.assertFalse(output.exists())
            jobs = json.loads(stdout.getvalue())['jobs']
            self.assertIn('tgl_gt2_urb_native',{j['name'] for j in jobs})


if __name__ == '__main__':
    unittest.main()
