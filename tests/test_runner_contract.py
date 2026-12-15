#!/usr/bin/env python3
"""Check omissions, failure stages and output isolation in the real runner."""
import argparse
import contextlib
import fcntl
import io
import json
from pathlib import Path
import signal
import shutil
import subprocess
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
        return argparse.Namespace(donor=None,accelerator=None,h264_va=None,ioaccel=None,kernels={},host=[],hde_source=None,ccs_records=None,outer_source=None,linux_tables=None,pcode_donor=None,thread_sanitizer=False,wex_release=None)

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
    def test_registered_boundary_jobs(self):
        jobs = {j.name: j for j in runner.make_jobs(self.args(), ROOT, Path('unused'))}
        expected_names = {
            'pvs_gate_test', 'tgl_gt2_urb_native', 'xelp_forcewake_irq', 'host_power_native',
            'tgl_start_order', 'tgl_start_order_cpp', 'xelp_forcewake_irq_cpp',
        }
        self.assertLessEqual(expected_names, jobs.keys())
        gate = jobs['pvs_gate_test']
        self.assertEqual(gate.kind, 'cpu')
        self.assertEqual(gate.requires, ())
        self.assertEqual(gate.steps, [('script', [sys.executable, str(ROOT/'tests/pvs_gate_test.py')])])
        native = jobs['tgl_gt2_urb_native']
        self.assertEqual(runner.missing_inputs(native,self.args()),['accelerator'])
        self.assertEqual(jobs['xelp_forcewake_irq'].kind,'source-lint')
        self.assertEqual(jobs['host_power_native'].requires,('host','hde_source'))


    def test_scanout_tsan_registration_and_exact_arguments(self):
        args = self.args()
        jobs = {job.name: job for job in runner.make_jobs(args, ROOT, Path('unused'))}
        mode = 'display13_surface_owner_tsan'
        job = jobs[mode]
        command = [sys.executable, str(ROOT/'tests/display13_surface_owner.py'),
                   '--compiler', 'g++', '--sanitizer', 'thread']
        self.assertEqual(job.kind, 'cpu')
        self.assertEqual(job.requires, ('linux', 'thread_sanitizer'))
        self.assertEqual(job.steps, [('script', command)])
        # The default ASan/UBSan mode remains separate and needs no opt-in.
        self.assertEqual(jobs['display13_surface_owner'].requires, ())
        self.assertEqual(jobs['display13_surface_owner'].steps,
                         [('script', command[:2])])
        with patch.object(runner.sys, 'platform', 'linux'):
            self.assertEqual(runner.missing_inputs(job, args), ['thread_sanitizer'])
            args.thread_sanitizer = True
            self.assertEqual(runner.missing_inputs(job, args), [])
        with patch.object(runner.sys, 'platform', 'darwin'):
            self.assertEqual(runner.missing_inputs(job, args), ['linux'])
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)/mode
            self.assertEqual(runner._stage_argv('script', command, directory, False, ()), command)
            normal = Path(tmp)/'display13_surface_owner'
            self.assertEqual(runner._stage_argv('script', command[:2], normal, False, ()), command[:2])
            invalid = [
                (command[:2], directory),
                (command[:3]+['clang++']+command[4:], directory),
                (command[:-1]+['address,undefined'], directory),
                (command+['--unexpected'], directory),
                ([sys.executable, str(ROOT/'tests/test_runner_contract.py'), *command[2:]], directory),
                (command, normal),
            ]
            for altered, target in invalid:
                with self.subTest(command=altered, directory=target), self.assertRaises(ValueError):
                    runner._stage_argv('script', altered, target, False, tuple(altered[2:]))
        workflow = (ROOT/'.github/workflows/engineering-quality.yml').read_text()
        self.assertIn('--only '+mode+' --require '+mode+' --thread-sanitizer', workflow)

    def test_scanout_tsan_missing_opt_in_or_platform_is_not_passed(self):
        mode = 'display13_surface_owner_tsan'
        cases = [
            ('linux', False, False, ['thread_sanitizer'], 0),
            ('linux', False, True, ['thread_sanitizer'], 1),
            ('darwin', True, True, ['linux'], 1),
        ]
        for system, opt_in, required, missing, expected_rc in cases:
            with (
                self.subTest(system=system, opt_in=opt_in, required=required),
                tempfile.TemporaryDirectory() as tmp,
                contextlib.redirect_stdout(io.StringIO()),
            ):
                output = Path(tmp)/'run'
                command = ['--only', mode, '--output', str(output)]
                if required:
                    command += ['--require', mode]
                if opt_in:
                    command += ['--thread-sanitizer']
                with patch.object(runner.sys, 'platform', system), patch.object(runner.checked_exec, '_run') as launch:
                    rc = runner.main(command)
                launch.assert_not_called()
                report = json.loads((output/'results.json').read_text())
                self.assertEqual(rc, expected_rc)
                self.assertEqual(report['jobs'][mode]['status'], 'skipped')
                self.assertEqual(report['jobs'][mode]['missing'], missing)
                self.assertEqual(report['summary']['required_skips'], [mode] if required else [])
                self.assertEqual(report['summary']['passed'], 0)
                self.assertEqual(report['summary']['failed'], [])
                self.assertFalse(report['summary']['fully_executed'])

    def test_cpp_baseline_and_release_variants(self):
        # These used to overwrite each other's log and dict entry. Inventory
        # must retain the core state-machine test as well as the adapter test.
        jobs = runner.make_jobs(self.args(), ROOT, Path('unused'))
        cpp = [j for j in jobs if j.steps[0][0] == 'compile']
        # Selected targeted units also run with assertions disabled. Verify the
        # complete baseline inventory and the exact additional jobs separately.
        normal = [j for j in cpp if '-DNDEBUG' not in j.steps[0][1]]
        release = [j for j in cpp if '-DNDEBUG' in j.steps[0][1]]
        expected_sources = {str(p) for p in (ROOT/'tests').glob('*.cpp')
                            if not p.stem.endswith('_fixture')}
        self.assertEqual(len(normal), len(expected_sources))
        normal_by_source = {j.steps[0][1][-3]: j for j in normal}
        self.assertEqual(normal_by_source.keys(), expected_sources)
        variants = {
            'tgl_csb', 'tgl_host_map_overlap', 'xelp_queue_memory', 'xelp_queue_trace',
            'xelp_video_irq_host', 'e6_display_quality', 'xelp_flight_recorder',
            'display13_fb_surface', 'display13_power_efficiency', 'display13_dbuf_efficiency',
            'display13_panel_paths', 'display13_panel_transaction',
        }
        self.assertEqual(len(release), len(variants))
        for job in release:
            source = Path(job.steps[0][1][-3])
            self.assertIn(source.stem, variants)
            base = normal_by_source[str(source)]
            self.assertEqual(job.name, base.name + '_ndebug')
            self.assertIn('-fsanitize=address,undefined', job.steps[0][1])
            self.assertEqual(job.steps[0][1][-1], job.steps[1][1][0])
            self.assertNotEqual(job.steps[0][1][-1], base.steps[0][1][-1])

    def test_macos_host_requirements_are_explicit(self):
        jobs = {j.name: j for j in runner.make_jobs(self.args(), ROOT, Path('unused'))}
        self.assertEqual({n for n,j in jobs.items() if 'macos' in j.requires},
                         set('tgl_ccs bigsur_pmap monterey_pmap ventura_pmap sonoma_pmap sequoia_pmap tahoe_pmap sonoma_iosurface tahoe_iosurface tgl_boot_depth dsi_boot_adapter tgl_heap_depth_native tgl_blit_copy_native tgl_push_wait_native tgl_vdenc tgl_vdenc_native tgl_edp_training_rate_native tgl_combo_aux_firmware_native dp_channel_equalization_native display13_tc_preparation_native display13_scanout_native'.split()))
        with patch.object(runner.sys, 'platform', 'linux'):
            self.assertEqual(runner.missing_inputs(jobs['tgl_ccs'], self.args()), ['macos'])
            self.assertEqual(runner.missing_inputs(jobs['tgl_csb'], self.args()), [])
        with patch.object(runner.sys, 'platform', 'darwin'):
            self.assertEqual(runner.missing_inputs(jobs['tgl_ccs'], self.args()), [])

    def test_heap_replay_requires_x86_64_python_process(self):
        args = self.args()
        args.accelerator = Path('donor')
        jobs = {j.name: j for j in runner.make_jobs(args, ROOT, Path('unused'))}
        heap = jobs['tgl_heap_depth_native']
        self.assertEqual(heap.requires, ('accelerator','macos','x86_64_process'))
        for system, machine, expected in [('darwin','arm64',['x86_64_process']),
                                           ('darwin','x86_64',[]),
                                           ('linux','x86_64',['macos'])]:
            with patch.object(runner.sys, 'platform', system), patch.object(runner.platform, 'machine', return_value=machine):
                self.assertEqual(runner.missing_inputs(heap,args), expected)
        self.assertNotIn('x86_64_process', jobs['tgl_blit_copy_native'].requires)
        self.assertNotIn('x86_64_process', jobs['tgl_push_wait_native'].requires)

    def test_display_replays_require_macos_intel_and_their_original_inputs(self):
        modes = {
            'tgl_edp_training_rate_native': ('donor',),
            'tgl_combo_aux_firmware_native': ('donor', 'wex_release'),
            'dp_channel_equalization_native': ('donor', 'wex_release'),
            'display13_tc_preparation_native': ('donor',),
            'display13_scanout_native': ('donor', 'accelerator', 'wex_release'),
        }
        platforms = [
            ('darwin', 'x86_64', []),
            ('darwin', 'arm64', ['x86_64_process']),
            ('linux', 'x86_64', ['macos']),
            ('linux', 'arm64', ['macos', 'x86_64_process']),
        ]
        for name, inputs in modes.items():
            for supplied in (False, True):
                args = self.args()
                if supplied:
                    for key in inputs:
                        setattr(args, key, Path(key))
                jobs = {job.name: job for job in runner.make_jobs(args, ROOT, Path('unused'))}
                self.assertEqual(jobs[name].requires, (*inputs, 'macos', 'x86_64_process'))
                for system, machine, host_missing in platforms:
                    with (
                        self.subTest(mode=name, system=system, machine=machine, supplied=supplied),
                        patch.object(runner.sys, 'platform', system),
                        patch.object(runner.platform, 'machine', return_value=machine),
                    ):
                        self.assertEqual(
                            runner.missing_inputs(jobs[name], args),
                            ([] if supplied else list(inputs)) + host_missing,
                        )
        # Adding native prerequisites must not change the separate host fixture.
        self.assertEqual(jobs['display13_tc_preparation'].requires, ())

    def test_display_replay_omissions_never_launch_and_required_modes_fail(self):
        modes = {
            'tgl_edp_training_rate_native': ('donor',),
            'tgl_combo_aux_firmware_native': ('donor', 'wex_release'),
            'dp_channel_equalization_native': ('donor', 'wex_release'),
            'display13_tc_preparation_native': ('donor',),
            'display13_scanout_native': ('donor', 'accelerator', 'wex_release'),
        }
        platforms = [
            ('linux', 'x86_64', True, ['macos']),
            ('darwin', 'arm64', True, ['x86_64_process']),
            ('darwin', 'x86_64', False, None),
        ]
        for name, inputs in modes.items():
            for system, machine, supplied, host_missing in platforms:
                for required in (False, True):
                    with (
                        self.subTest(mode=name, system=system, machine=machine, required=required),
                        tempfile.TemporaryDirectory() as tmp,
                        contextlib.redirect_stdout(io.StringIO()),
                    ):
                        output = Path(tmp) / 'run'
                        command = ['--only', name, '--output', str(output)]
                        if required:
                            command += ['--require', name]
                        if supplied:
                            for key in inputs:
                                path = Path(tmp) / key
                                path.touch()
                                command += ['--' + key.replace('_', '-'), str(path)]
                        with (
                            patch.object(runner.sys, 'platform', system),
                            patch.object(runner.platform, 'machine', return_value=machine),
                            patch.object(runner.checked_exec, '_run') as launch,
                        ):
                            rc = runner.main(command)
                        launch.assert_not_called()
                        report = json.loads((output / 'results.json').read_text())
                        self.assertEqual(rc, int(required))
                        self.assertEqual(report['jobs'][name]['status'], 'skipped')
                        self.assertEqual(report['jobs'][name]['missing'], host_missing or list(inputs))
                        self.assertEqual(report['summary']['required_skips'], [name] if required else [])
                        self.assertEqual(report['summary']['passed'], 0)
                        self.assertFalse(report['summary']['fully_executed'])

    def test_vdenc_requires_macos_intel_and_native_donor(self):
        args = self.args()
        jobs = {job.name: job for job in runner.make_jobs(args, ROOT, Path('unused'))}
        modes = [
            ('tgl_vdenc', ('macos', 'x86_64_process'), []),
            ('tgl_vdenc_native', ('accelerator', 'macos', 'x86_64_process'), ['accelerator']),
        ]
        platforms = [
            ('darwin', 'x86_64', []),
            ('darwin', 'arm64', ['x86_64_process']),
            ('linux', 'x86_64', ['macos']),
            ('linux', 'arm64', ['macos', 'x86_64_process']),
        ]
        for name, requirements, donor_missing in modes:
            self.assertEqual(jobs[name].requires, requirements)
            for system, machine, host_missing in platforms:
                for donor in (None, Path('accelerator')):
                    args.accelerator = donor
                    with (self.subTest(mode=name, system=system, machine=machine, donor=donor),
                          patch.object(runner.sys, 'platform', system),
                          patch.object(runner.platform, 'machine', return_value=machine)):
                        expected = ([] if donor else donor_missing) + host_missing
                        self.assertEqual(runner.missing_inputs(jobs[name], args), expected)

    def test_required_vdenc_without_prerequisites_never_launches_or_passes(self):
        cases = [
            ('tgl_vdenc', 'linux', 'x86_64', True, ['macos']),
            ('tgl_vdenc', 'darwin', 'arm64', True, ['x86_64_process']),
            ('tgl_vdenc_native', 'linux', 'x86_64', True, ['macos']),
            ('tgl_vdenc_native', 'darwin', 'arm64', True, ['x86_64_process']),
            ('tgl_vdenc_native', 'darwin', 'x86_64', False, ['accelerator']),
        ]
        for name, system, machine, has_donor, missing in cases:
            with (self.subTest(mode=name, system=system, machine=machine, donor=has_donor),
                  tempfile.TemporaryDirectory() as tmp,
                  contextlib.redirect_stdout(io.StringIO())):
                output = Path(tmp)/'run'
                command = ['--only', name, '--require', name, '--output', str(output)]
                if has_donor:
                    donor = Path(tmp)/'donor'
                    donor.touch()
                    command += ['--accelerator', str(donor)]
                with (patch.object(runner.sys, 'platform', system),
                      patch.object(runner.platform, 'machine', return_value=machine),
                      patch.object(runner.checked_exec, '_run') as launch):
                    rc = runner.main(command)
                launch.assert_not_called()
                report = json.loads((output/'results.json').read_text())
                self.assertEqual(rc, 1)
                self.assertEqual(report['jobs'][name]['status'], 'skipped')
                self.assertEqual(report['jobs'][name]['missing'], missing)
                self.assertEqual(report['summary']['required_skips'], [name])
                self.assertEqual(report['summary']['passed'], 0)
                self.assertEqual(report['summary']['failed'], [])
                self.assertFalse(report['summary']['fully_executed'])

    def test_h264_replay_requires_both_donors_and_intel_execution(self):
        args = self.args()
        jobs = {job.name: job for job in runner.make_jobs(args, ROOT, Path('unused'))}
        pitch = jobs['tgl_h264_surface_pitch']
        self.assertEqual(pitch.requires, ('accelerator', 'h264_va', 'x86_64_process'))
        with patch.object(runner.platform, 'machine', return_value='arm64'):
            self.assertEqual(runner.missing_inputs(pitch, args), list(pitch.requires))
        args.accelerator = Path('accelerator')
        args.h264_va = Path('va')
        with patch.object(runner.platform, 'machine', return_value='x86_64'):
            self.assertEqual(runner.missing_inputs(pitch, args), [])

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

    def test_arm_accelerator_audits_run_with_native_execution_omitted(self):
        for name in ('tgl_blit_copy_native', 'tgl_push_wait_native'):
            with self.subTest(job=name), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                donor = root/'donor'
                donor.touch()
                output = root/'run'
                with (patch.object(runner.sys, 'platform', 'darwin'),
                      patch.object(runner.platform, 'machine', return_value='arm64'),
                      patch.object(runner.checked_exec, '_run') as launch,
                      contextlib.redirect_stdout(io.StringIO())):
                    launch.return_value.returncode = 0
                    rc = runner.main([
                        '--only', name, '--require', name, '--accelerator', str(donor),
                        '--output', str(output),
                    ])
                launch.assert_called_once()
                data = json.loads((output/'results.json').read_text())
                self.assertEqual(rc, 1)
                self.assertEqual(data['summary']['required_skips'], [name])
                self.assertEqual(data['jobs'][name]['status'], 'skipped')
                self.assertEqual(data['jobs'][name]['missing'], ['x86_64_process'])
                self.assertEqual(data['jobs'][name]['stages'], [{'stage': 'script', 'returncode': 0}])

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

    def test_production_observation_cannot_admit_an_unqualified_script(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(runner.checked_exec, '_run') as launch:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'valid.py', 'raise SystemExit(0)')
            (root/'tools').mkdir()
            (root/'tools/production_selection.py').write_text('raise SystemExit(0)')
            unit = root/'production.cpp'
            unit.write_text('int value() { return 1; }\n')
            production = (unit, unit, ['value'])
            bad = [
                ['/bin/sh', str(source)],
                [sys.executable, '-c', 'pass'],
                [sys.executable, str(source), '--unexpected'],
                [sys.executable, str(root/'outside.py')],
            ]
            with patch.object(runner, 'ROOT', root):
                for index, command in enumerate(bad):
                    job = runner.Job(f'observe-bad-{index}', 'cpu', [('script', command)])
                    _, result = runner.run_job(job, root, production=production)
                    self.assertEqual(result['status'], 'failed')
                    self.assertEqual(result['stages'][0]['returncode'], 125)
            launch.assert_not_called()

    def test_failed_production_evidence_cannot_be_reported_as_passed(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = self.fixture(root, 'valid.py', 'raise SystemExit(0)')
            (root/'tools').mkdir()
            unit = root/'production.cpp'
            unit.write_text('int value() { return 1; }\n')
            production = (unit, unit, ['value'])
            for status in ('different', 'insufficient'):
                # A faulty observer returning success must not hide failed evidence.
                helper = root/'tools/production_selection.py'
                helper.write_text('from pathlib import Path\nimport json, sys\n'
                    f'Path(sys.argv[2],"production-selection.json").write_text(json.dumps({{"status":{status!r}}}))\n')
                job = runner.Job('observe-'+status, 'cpu', [('script', [sys.executable, str(source)])])
                with patch.object(runner, 'ROOT', root):
                    _, result = runner.run_job(job, root, production=production)
                self.assertEqual(result['status'], 'failed')
                self.assertEqual(result['production_selection']['status'], status)
                self.assertNotEqual(result['stages'][0]['returncode'], 0)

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


    @unittest.skipUnless(sys.platform == 'darwin' and shutil.which('xcrun'), 'requires Apple Clang')
    def test_production_comparison_observes_the_compiled_input(self):
        if subprocess.run(['xcrun', '--find', 'clang++'], capture_output=True).returncode:
            self.skipTest('Apple Clang toolchain unavailable')
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp).resolve()
            checkout = directory/'checkout'
            for subdirectory in ('tools', 'tests', 'WhateverXe', 'AppleIntelTGLCompat'):
                (checkout/subdirectory).mkdir(parents=True, exist_ok=True)
            for name in ('production_selection.py', 'build.py', 'check_boot_stack.py', 'check_compat_version.py'):
                shutil.copyfile(ROOT/'tools'/name, checkout/'tools'/name)
            unit = checkout/'AppleIntelTGLCompat/AppleIntelTGLCompat.cpp'
            unit.write_text('int production_input;\n')
            headers = directory/'test-headers'
            headers.mkdir()
            (headers/'wex_production_selection_probe.hpp').write_text('#define TEST_ROUTE 29\n')
            source = directory/'control.cpp'
            source.write_text('''
#if __has_include(<wex_production_selection_probe.hpp>)
#include <wex_production_selection_probe.hpp>
#endif
namespace Probe {
int entry() {
#ifdef DISABLE_ROUTE
    return 0;
#elif defined(TEST_ROUTE)
    return TEST_ROUTE;
#else
    return 17;
#endif
}
int consumer() { return entry(); }
}
''')
            fixture = directory/'fixture.cpp'
            fixture.write_text('int main() { return 0; }\n')
            wrong_source = directory/'unobserved.cpp'
            wrong_source.write_text(source.read_text())
            for name, selected_source, flags, environment, expected in [
                ('match', source, [], '', 'matched'),
                ('difference', source, ['-DDISABLE_ROUTE'], '', 'different'),
                ('inherited-cpath', source, [], f'os.environ["CPATH"] = {str(headers)!r}', 'different'),
                ('explicit-cpath', source, [], f'env = dict(os.environ, CPATH={str(headers)!r})', 'different'),
                ('insufficient', wrong_source, [], '', 'insufficient'),
            ]:
                with self.subTest(name=name):
                    command = ['xcrun', 'clang++', *flags, source.name, fixture.name, '-o', name+'-exe']
                    script = checkout/'tests'/(name+'.py')
                    script.write_text(f'import os\nimport subprocess\nenv = None\n{environment}\n'
                                      f'os.chdir({str(directory.parent)!r})\n'
                                      f'subprocess.run({command!r}, cwd={directory.name!r}, env=env, check=True)\n')
                    job = runner.Job(name, 'cpu', [('script', [sys.executable, str(script)])])
                    production = (unit, selected_source.resolve(), ['Probe::entry', 'Probe::consumer'])
                    with patch.object(runner, 'ROOT', checkout):
                        _, result = runner.run_job(job, directory, production=production)
                    report = result['production_selection']
                    self.assertEqual(report['status'], expected)
                    self.assertEqual(result['status'], 'passed' if expected == 'matched' else 'failed')
                    if expected == 'insufficient':
                        evidence = directory/name/'production-selection.json'
                        self.assertTrue(evidence.is_file())
                        self.assertEqual(json.loads(evidence.read_text()), report)
                        self.assertEqual(report['source'], str(selected_source.resolve()))
                        self.assertEqual(report['comparisons'], [])
                        self.assertEqual(
                            report['detail'],
                            f'No observed Clang object compilation of {selected_source.resolve()}')
                    if expected == 'different':
                        self.assertFalse((directory/(name+'-exe')).exists())
                        self.assertEqual(report['comparisons'][0]['functions'],
                                         {'Probe::entry': 'different', 'Probe::consumer': 'matched'})
                    if environment:
                        log = (directory/name/'test.log').read_text()
                        self.assertRegex(log, r'(?m)^-\s+return 17;$')
                        self.assertRegex(log, r'(?m)^\+\s+return 29;$')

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
