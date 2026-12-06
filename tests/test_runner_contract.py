#!/usr/bin/env python3
"""Check omissions, failure stages and output isolation in the real runner."""
import argparse
import contextlib
import fcntl
import io
import json
import os
from pathlib import Path
import signal
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import test as runner


class RunnerContract(unittest.TestCase):
    @staticmethod
    def args():
        return argparse.Namespace(donor=None,accelerator=None,ioaccel=None,kernels={},host=[],hde_source=None,ccs_records=None,outer_source=None,linux_tables=None,pcode_donor=None)

    def test_every_registered_script_exists_and_names_are_unique(self):
        jobs = runner.make_jobs(self.args(), ROOT, Path('unused'))
        self.assertEqual(len(jobs), len({j.name for j in jobs}))
        scripts = set()
        for job in jobs:
            for stage, command in job.steps:
                if stage == 'script':
                    path = Path(command[1])
                    self.assertTrue(path.is_file(), job.name)
                    scripts.add(path.name)
        # Shared source/ABI helpers are exercised by registered callers.
        helpers = {'production_source.py', 'pmap_kernel_contract.py', 'compat_test_support.py',
                   'native_macho.py', 'tgl_recovery_adapter.py', 'native_image_input_checks.py'}
        self.assertEqual({p.name for p in (ROOT/'tests').glob('*.py')}, scripts | helpers)

    def test_registered_gate_and_replay_contracts(self):
        jobs = runner.make_jobs(self.args(), ROOT, Path('unused'))
        by_name = {job.name: job for job in jobs}
        self.assertEqual(len(by_name), len(jobs))
        for name in ('pvs_gate_test', 'tgl_gt2_urb_native', 'xelp_forcewake_irq', 'host_power_native'):
            self.assertIn(name, by_name)
        gate = by_name['pvs_gate_test']
        self.assertEqual(gate.kind, 'cpu')
        self.assertEqual(gate.requires, ())
        self.assertEqual(gate.steps, [('script', [sys.executable, str(ROOT/'tests/pvs_gate_test.py')])])
        self.assertEqual(runner.missing_inputs(by_name['tgl_gt2_urb_native'], self.args()), ['accelerator'])
        self.assertEqual(by_name['xelp_forcewake_irq'].kind, 'source-lint')
        self.assertEqual(by_name['host_power_native'].requires, ('host', 'hde_source'))

    def test_cpp_and_python_jobs_keep_distinct_names(self):
        names = {j.name for j in runner.make_jobs(self.args(), ROOT, Path('unused'))}
        # These used to overwrite each other's log and dict entry.
        for name in ('tgl_start_order', 'xelp_forcewake_irq'):
            self.assertIn(name, names)
            self.assertIn(name+'_cpp', names)

    def cpp_inventory(self):
        jobs = runner.make_jobs(self.args(), ROOT, Path('unused'))
        normal, release = [], []
        for job in jobs:
            if job.steps[0][0] == 'compile':
                group = release if '-DNDEBUG' in job.steps[0][1] else normal
                group.append(job)
        return normal, release

    def test_all_cpp_sources_are_registered(self):
        normal, _ = self.cpp_inventory()
        expected_sources = {str(p) for p in (ROOT/'tests').glob('*.cpp')
                            if not p.stem.endswith('_fixture')}
        self.assertEqual(len(normal), len(expected_sources))
        self.assertEqual({j.steps[0][1][-3] for j in normal}, expected_sources)

    def test_ndebug_variants_keep_sanitizers_and_distinct_outputs(self):
        normal, release = self.cpp_inventory()
        by_source = {j.steps[0][1][-3]: j for j in normal}
        self.assertEqual(len(by_source), len(normal))
        variants = {'tgl_csb', 'tgl_host_map_overlap', 'xelp_queue_memory', 'xelp_queue_trace',
                    'xelp_video_irq_host', 'e6_display_quality', 'xelp_flight_recorder'}
        self.assertEqual(len(release), len(variants))
        self.assertEqual({Path(j.steps[0][1][-3]).stem for j in release}, variants)
        for job in release:
            source = job.steps[0][1][-3]
            self.assertIn(source, by_source)
            base = by_source[source]
            self.assertEqual(job.name, base.name + '_ndebug')
            self.assertIn('-fsanitize=address,undefined', job.steps[0][1])
            self.assertEqual(job.steps[0][1][-1], job.steps[1][1][0])
            self.assertNotEqual(job.steps[0][1][-1], base.steps[0][1][-1])

    def test_macos_host_requirements_are_explicit(self):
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

    def test_required_selection_is_union_with_only_patterns(self):
        with contextlib.redirect_stdout(io.StringIO()) as stdout:
            self.assertEqual(runner.main(['--list', '--only', 'tgl_csb', '--require', 'host_power_native']), 0)
        jobs = json.loads(stdout.getvalue())['jobs']
        self.assertEqual({j['name'] for j in jobs if j['selected']}, {'tgl_csb', 'host_power_native'})
        self.assertEqual({j['name'] for j in jobs if j['required']}, {'host_power_native'})

    def test_unmatched_pattern_rejected_before_output_creation(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stderr(io.StringIO()):
            output = Path(tmp)/'absent'
            with self.assertRaises(SystemExit) as error:
                runner.main(['--require', 'no-such-job', '--output', str(output)])
            self.assertEqual(error.exception.code, 2)
            self.assertFalse(output.exists())

    def test_qualified_stage_rejects_unknown_stage(self):
        with patch.object(runner.checked_exec, '_run') as launch:
            with self.assertRaises(ValueError):
                runner.checked_exec.run_qualified_test_stage([sys.executable], stage='unknown',
                    timeout=5, log=None)
            launch.assert_not_called()

    def test_optional_replay_is_visible_even_without_inputs(self):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            output = Path(tmp)/'run'
            self.assertEqual(runner.main(['--only','host_power_native','--output',str(output)]),0)
            report = json.loads((output/'results.json').read_text())
            self.assertEqual(report['summary']['skipped']['host_power_native'],['host','hde_source'])
            self.assertFalse(report['summary']['fully_executed'])

    @staticmethod
    def fixture(root, name, source):
        directory = root/'tests'
        directory.mkdir(exist_ok=True)
        path = directory/name
        path.write_text(source)
        return path

    @staticmethod
    def compile_job(root, output, name, source):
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

    def descendant_fixture(self, root, *, timeout_parent):
        """The child holds an OS lock for its entire lifetime, not a timer marker."""
        witness = root/'descendant.lock'
        witness.touch()
        ready = root/'descendant.ready'
        stop = root/'descendant.stop'
        source = self.fixture(root, 'descendant.py',
            'import fcntl,os,time\nfrom pathlib import Path\n'
            'reader,writer=os.pipe()\n'
            'if os.fork() == 0:\n'
            '    os.close(reader)\n'
            f'    with open({str(witness)!r}, "r+") as lock:\n'
            '        fcntl.flock(lock,fcntl.LOCK_EX)\n'
            f'        Path({str(ready)!r}).write_text(str(os.getpid()))\n'
            '        os.write(writer,b"1")\n'
            '        os.close(writer)\n'
            '        os.close(1)\n        os.close(2)\n'
            '        deadline=time.monotonic()+20\n'
            f'        while not Path({str(stop)!r}).exists() and time.monotonic()<deadline:\n'
            '            time.sleep(0.05)\n'
            '        os._exit(0)\n'
            'os.close(writer)\n'
            'if os.read(reader,1)!=b"1": raise SystemExit(8)\n'
            'os.close(reader)\n'
            'print("child started", flush=True)\n'
            + (f'while not Path({str(stop)!r}).exists(): time.sleep(0.05)\n'
               if timeout_parent else 'raise SystemExit(9)\n'))
        return source, witness, ready, stop

    @contextlib.contextmanager
    def descendant_case(self, *, timeout_parent):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source, witness, ready, stop = self.descendant_fixture(
                root, timeout_parent=timeout_parent)
            try:
                yield root, source, witness, ready
            finally:
                stop.touch()
                self.assertTrue(self.descendant_exited(witness), 'fixture cleanup failed')

    def two_stage_job(self, root, name, source):
        sentinel = root/'unexpected'
        later = self.fixture(root, 'later.py',
            f'from pathlib import Path\nPath({str(sentinel)!r}).touch()\n')
        return runner.Job(name, 'cpu', [
            ('script', [sys.executable, str(source)]),
            ('script', [sys.executable, str(later)])]), sentinel

    @staticmethod
    def descendant_exited(witness, timeout=2):
        # In this fixture only child exit releases the lock. Zombies have
        # already closed their descriptors; stopped processes have not.
        deadline = time.monotonic() + timeout
        with witness.open('r+') as lock:
            while True:
                try:
                    fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError:
                    if time.monotonic() >= deadline:
                        return False
                    time.sleep(0.02)
                else:
                    return True

    def test_stage_timeout_kills_descendants_and_stops_execution(self):
        with self.descendant_case(timeout_parent=True) as (root, source, witness, ready):
            job, sentinel = self.two_stage_job(root, 'timeout', source)
            with patch.object(runner, 'ROOT', root), patch.object(runner, 'STAGE_TIMEOUT_SECONDS', 3):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['status'], 'failed')
            self.assertEqual(result['failed_stage'], 'script')
            log = (root/'timeout/test.log').read_text()
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 124}], log)
            self.assertFalse(sentinel.exists())
            self.assertTrue(ready.is_file(), 'descendant never acquired its lock')
            self.assertIn('child started', log)
            self.assertIn('stage timed out', log)
            self.assertTrue(self.descendant_exited(witness), 'descendant still owns its lock')


    def test_nested_launch_cancelled_on_stage_timeout(self):
        with self.descendant_case(timeout_parent=True) as (root, child, witness, ready):
            source = self.fixture(root, 'nested.py',
                'import sys\n'
                f'sys.path.insert(0,{str(ROOT/"tools")!r})\n'
                'import checked_exec\n'
                f'checked_exec._run([sys.executable,{str(child)!r}],'
                'timeout=20,capture_output=True,check=True)\n')
            job = runner.Job('nested', 'cpu', [('script', [sys.executable, str(source)])])
            with patch.object(runner, 'ROOT', root), patch.object(runner, 'STAGE_TIMEOUT_SECONDS', 3):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 124}],
                             (root/'nested/test.log').read_text())
            self.assertTrue(ready.is_file(), 'nested process never acquired its lock')
            self.assertTrue(self.descendant_exited(witness), 'nested process survived stage timeout')


    def test_cancelled_stage_stops_subsequent_execution(self):
        with self.descendant_case(timeout_parent=True) as (root, source, witness, ready):
            job, sentinel = self.two_stage_job(root, 'cancelled', source)
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(job, root,
                    cancel=lambda: signal.SIGTERM if ready.is_file() else 0)
            self.assertEqual(result['status'], 'failed')
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 143}],
                             (root/'cancelled/test.log').read_text())
            self.assertFalse(sentinel.exists())
            self.assertTrue(ready.is_file())
            self.assertTrue(self.descendant_exited(witness))


    def test_public_executable_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            executable = Path(tmp)/'test'
            executable.touch(mode=0o700)
            self.assertEqual(runner.checked_exec.validate_executable(executable), executable)
            executable.chmod(0o600)
            with self.assertRaises(ValueError):
                runner.checked_exec.validate_executable(executable)
            executable.chmod(0o722)
            with self.assertRaises(ValueError):
                runner.checked_exec.validate_executable(executable)
            executable.chmod(0o700)
            alias = executable.with_name('alias')
            alias.symlink_to(executable)
            with self.assertRaises(ValueError):
                runner.checked_exec.validate_executable(alias)
            alias.unlink()
            os.link(executable, alias)
            with self.assertRaises(ValueError):
                runner.checked_exec.validate_executable(executable)

    def test_optional_replay_arguments_preserve_order(self):
        args = self.args()
        args.accelerator = Path('/approved/accelerator')
        args.donor = Path('/approved/donor')
        args.linux_tables = Path('/approved/linux')
        args.kernels = {'Tahoe': Path('/approved/kernel')}
        args.hde_source = Path('/approved/hde')
        args.host = [Path('/approved/host-a'), Path('/approved/host-b')]
        jobs = {j.name: j for j in runner.make_jobs(args, ROOT, Path('unused'))}
        expected = {
            'tgl_dkl_signal_native': [str(args.donor), '--linux-tables', str(args.linux_tables)],
            'xelp_forcewake_irq_native': ['--donor', str(args.accelerator)],
            'tahoe_pmap_native': ['--kernel', str(args.kernels['Tahoe']), '--hde-source', str(args.hde_source)],
            'host_power_native': ['--hde-source', str(args.hde_source),
                                  '--host', str(args.host[0]), '--host', str(args.host[1])],
        }
        for name, arguments in expected.items():
            self.assertEqual(jobs[name].steps[0][1][2:], arguments, name)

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
        with self.descendant_case(timeout_parent=False) as (root, source, witness, ready):
            job = runner.Job('failed', 'cpu', [('script', [sys.executable, str(source)])])
            with patch.object(runner, 'ROOT', root):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 9}])
            self.assertTrue(ready.is_file(), 'descendant never acquired its lock')
            self.assertTrue(self.descendant_exited(witness), 'descendant still owns its lock')


    def test_liveness_witness_detects_surviving_descendant(self):
        # Negative control: disable only the cleanup in this isolated job.
        # The child is alive with closed output pipes; its lock must prove it.
        with self.descendant_case(timeout_parent=False) as (root, source, witness, ready):
            job = runner.Job('surviving', 'cpu', [('script', [sys.executable, str(source)])])
            with patch.object(runner, 'ROOT', root), patch.object(
                    runner.checked_exec, '_terminate_group'):
                _, result = runner.run_job(job, root)
            self.assertEqual(result['stages'], [{'stage': 'script', 'returncode': 9}])
            self.assertTrue(ready.is_file(), 'descendant never acquired its lock')
            self.assertFalse(self.descendant_exited(witness, timeout=0.1))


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
