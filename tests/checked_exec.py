#!/usr/bin/env python3
"""Test operation allowlists, build isolation and failure-before-execution."""
import contextlib
import io
import errno
import hashlib
import os
import signal
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import checked_exec as x


class CheckedExec(unittest.TestCase):
    def test_preview_and_fixture_case_allowlists(self):
        sha = 'a' * 40
        with patch.object(x, '_run') as run:
            for operation, revs in (('shell', (sha,)), ('merge', (sha,)),
                                    ('merge', (sha, '--help')), ('commit', ('HEAD',))):
                with self.assertRaises(ValueError):
                    x.git_preview(operation, *revs)
            for bad in (-1, 9, True, '--help'):
                with self.assertRaises(ValueError):
                    x.run_host_fixture(Path('/unused'), case=bad)
            run.assert_not_called()
            x.git_preview('merge', sha, 'b'*40)
            args = run.call_args.args[0]
            self.assertEqual(args[0], '/usr/bin/git')
            self.assertEqual(args[-4:], ['merge-tree', '--write-tree', sha, 'b'*40])
            self.assertFalse(run.call_args.kwargs['check'])
            run.reset_mock()
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory).resolve()
                binary = path/'test'
                binary.write_text('fixture')
                binary.chmod(0o700)
                x.run_host_fixture(path, case=8)
                run.assert_called_once_with([str(binary),'8'], timeout=15,
                                            capture_output=False, check=True)

    def test_offline_probe_rejects_unapproved_operations_and_paths(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(x, '_run') as run:
            root = Path(directory).resolve()
            fixture = root / 'snapshot.json'
            fixture.write_text('{}')
            link = root / 'link.json'
            link.symlink_to(fixture)
            for name, path, reference in (
                    ('../other', fixture, None),
                    ('gpu_rc6_probe', fixture, fixture),
                    ('gpu_rc6_probe', link, None),
                    ('frame_pacing_probe', fixture, link)):
                with self.subTest(name=name, path=path, reference=reference):
                    with self.assertRaises(ValueError):
                        x.offline_probe(name, path, reference=reference)
            run.assert_not_called()
            x.offline_probe('frame_pacing_probe', fixture, reference=fixture)
            run.assert_called_once_with(
                [sys.executable, str(x.ROOT / 'tools' / 'frame_pacing_probe.py'),
                 str(fixture), '--reference', str(fixture)],
                timeout=30, capture_output=True, check=False)

    def test_offline_audio_memory_and_preflight_operations(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(x, '_run') as run:
            root = Path(directory).resolve()
            a, b = root / 'a.bin', root / 'b.bin'
            a.write_bytes(b'fixture')
            b.write_bytes(b'fixture')
            link = root / 'link.bin'
            link.symlink_to(a)
            for action in (
                    lambda: x.offline_probe('gpu_rc6_probe', a, registry_text=True),
                    lambda: x.offline_probe('gpu_memory_probe', a, registry_text='yes'),
                    lambda: x.offline_install_preflight(a, darwin='--help'),
                    lambda: x.offline_install_preflight(a, darwin='24.6.0', backup=link),
                    lambda: x.offline_hdmi_audio(a, link)):
                with self.assertRaises(ValueError):
                    action()
            run.assert_not_called()
            x.offline_probe('gpu_memory_probe', a, registry_text=True)
            self.assertEqual(run.call_args.args[0][-2:], ['--registry-text', str(a)])
            x.offline_install_preflight(a, darwin='24.6.0', backup=b)
            self.assertEqual(run.call_args.args[0][-5:],
                             [str(a), '--darwin', '24.6.0', '--backup-config', str(b)])
            x.offline_hdmi_audio(a, b)
            self.assertEqual(run.call_args.args[0][-4:],
                             ['--eld-file', str(a), '--edid-file', str(b)])

    def test_fixed_operations(self):
        with patch.object(x, '_run') as run:
            for bad in ([], 'ioreg', ['/bin/sh', '-c', 'true'], ['/usr/bin/xcrun', 'clang'],
                        ['/usr/sbin/sysctl', '-w', 'kern.bootargs=x'],
                        ['/usr/bin/kmutil', 'load'], ['/usr/bin/sw_vers', '-foo'],
                        ['/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k', 'unknown']):
                with self.assertRaises(ValueError):
                    x.system(bad)
            run.assert_not_called()
            allowed = ['/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k', 'IODisplayEDID']
            x.system(allowed, 5)
            run.assert_called_once_with(allowed, capture_output=True, timeout=5, check=False)

    def test_unsafe_directory_and_source(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(x, '_run') as run:
            path = Path(directory).resolve()
            path.chmod(0o777)
            try:
                with self.assertRaises(ValueError):
                    x.swift_probe('e6_color_profile', path)
            finally:
                path.chmod(0o700)
            (path/'test.cpp').symlink_to('/dev/null')
            with self.assertRaises(ValueError):
                x.urb_replay(path)
            with self.assertRaises(ValueError):
                x.swift_probe('../other', path)
            run.assert_not_called()

    def test_no_stale_or_partial_output(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(x, '_run') as run:
            path = Path(directory).resolve()
            output = path/'e6_color_profile'
            output.write_bytes(b'stale')
            with self.assertRaises(ValueError):
                x.swift_probe(output.name, path)
            run.assert_not_called()
            output.unlink()

            def failure(*_args, **_kwargs):
                output.write_bytes(b'partial')
                raise subprocess.CalledProcessError(1, 'mock compile')

            run.side_effect = failure
            with self.assertRaises(subprocess.CalledProcessError):
                x.swift_probe(output.name, path)
            self.assertEqual(run.call_count, 1)
            self.assertFalse(output.exists())

    def test_compiler_lookup_excludes_arbitrary_path(self):
        with tempfile.TemporaryDirectory() as directory:
            fake = Path(directory)/'clang++'
            fake.write_text('not a compiler')
            fake.chmod(0o700)
            with patch.object(x.shutil, 'which', return_value=str(fake)):
                with self.assertRaises(ValueError):
                    x.find_compiler()

    def test_actual_urb_build(self):
        try:
            x.find_compiler()
        except RuntimeError:
            self.skipTest('qualified compiler unavailable')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            (path/'test.cpp').write_text('#include <iostream>\nint main(){std::cout << "PASS\\n";}\n')
            self.assertEqual(x.urb_replay(path).returncode, 0)

    def test_accelerator_snapshot_uses_fixed_argv_and_bounded_streams(self):
        with patch.object(x, '_run') as run:
            for xml, args, limit in (
                    (True, ['/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-c', 'IOAccelerator'], 16*1024*1024),
                    (False, ['/usr/sbin/ioreg', '-r', '-c', 'IOAccelerator', '-d', '1', '-l', '-w0'], 4*1024*1024)):
                x.accelerator_snapshot(xml=xml, timeout=3)
                run.assert_called_with(args, timeout=3, capture_output=True, check=True, limit=limit)
            run.reset_mock()
            with self.assertRaises(ValueError):
                x.accelerator_snapshot(xml='-w')
            run.assert_not_called()
            run.side_effect = x.OutputLimitError('stream budget')
            with self.assertRaises(x.OutputLimitError):
                x.accelerator_snapshot(xml=True)

    def test_capture_limit(self):
        command = [sys.executable, '-c', 'import os; os.write(1, b"x" * 8192)']
        with self.assertRaises(x.OutputLimitError):
            x._run(command, timeout=5, capture_output=True, check=True, limit=4096)

    def test_capture_both_streams(self):
        command = [sys.executable, '-c',
                   'import os; os.write(1, b"a" * 131072); os.write(2, b"b" * 131072)']
        result = x._run(command, timeout=5, capture_output=True, check=True, limit=262144)
        self.assertEqual(result.stdout, b'a' * 131072)
        self.assertEqual(result.stderr, b'b' * 131072)

    def test_combined_stream_limit(self):
        command = [sys.executable, '-c',
                   'import os; os.write(1, b"a" * 2048); os.write(2, b"b" * 2049)']
        with self.assertRaises(x.OutputLimitError):
            x._run(command, timeout=5, capture_output=True, check=True, limit=4096)

    def test_stream_log_preserves_binary_output(self):
        command = [sys.executable, '-c',
                   'import os; os.write(1, b"a\\xff"); os.write(2, b"b\\xfe")']
        with tempfile.TemporaryFile(mode='w+') as log:
            result = x._run(command, timeout=5, capture_output=True, check=True, log=log)
            log.flush()
            log.buffer.seek(0)
            self.assertIn(log.buffer.read(), (b'a\xffb\xfe', b'b\xfea\xff'))
        self.assertEqual(result.stdout, b'a\xff')
        self.assertEqual(result.stderr, b'b\xfe')

    def test_cancellation_scope_restores_signal_handlers(self):
        previous = {sig: signal.getsignal(sig) for sig in (signal.SIGINT, signal.SIGTERM)}
        with self.assertRaisesRegex(RuntimeError, 'scope failure'):
            with x.cancellation_scope() as cancelled:
                self.assertEqual(cancelled(), 0)
                handler = signal.getsignal(signal.SIGTERM)
                handler(signal.SIGTERM, None)
                signal.getsignal(signal.SIGINT)(signal.SIGINT, None)
                self.assertEqual(cancelled(), signal.SIGTERM)
                raise RuntimeError('scope failure')
        self.assertEqual({sig: signal.getsignal(sig) for sig in previous}, previous)

    def test_cancel_before_launch(self):
        with patch.object(x.subprocess, 'Popen') as launch:
            with self.assertRaises(x.Cancelled) as caught:
                x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=True,
                       check=True, cancel=lambda: signal.SIGTERM)
            self.assertEqual(caught.exception.signum, signal.SIGTERM)
            launch.assert_not_called()

    def check_exit_observation(self, command, expected):
        # Exercise the real child through the qualified launch lifecycle.
        # Observe the exit twice without reaping, then check the final status.
        original = x._wait_for_exit
        receipts = []

        def observe(proc, remaining):
            code = original(proc, remaining)
            if tuple(proc.args) == tuple(command):
                self.assertEqual(code, expected)
                self.assertIsNone(proc.returncode)
                again = os.waitid(os.P_PID, proc.pid, os.WEXITED | os.WNOWAIT)
                self.assertEqual(again.si_pid, proc.pid)
                self.assertEqual(again.si_status, abs(expected))
                receipts.append(code)
            return code

        with patch.object(x, '_wait_for_exit', side_effect=observe):
            result = x._run(command, timeout=5, capture_output=True, check=False)
        self.assertEqual(receipts, [expected])
        self.assertEqual(result.returncode, expected)

    def test_failed_exit_observed_without_reaping(self):
        self.check_exit_observation([sys.executable, '-c', 'raise SystemExit(7)'], 7)

    def test_signaled_exit_observed_without_reaping(self):
        self.check_exit_observation([sys.executable, '-c',
            'import os, signal; os.kill(os.getpid(), signal.SIGTERM)'], -signal.SIGTERM)

    def test_forward_to_redirected_text_streams(self):
        with contextlib.redirect_stdout(io.StringIO()) as out, contextlib.redirect_stderr(io.StringIO()) as err:
            x._run([sys.executable, '-c', 'import sys; print("out"); print("err", file=sys.stderr)'],
                   timeout=5, capture_output=False, check=True)
            x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=False, check=True)
        self.assertEqual(out.getvalue(), 'out\n')
        self.assertEqual(err.getvalue(), 'err\n')

    def test_cancel_at_exit_observation(self):
        requested = 0
        wait = x._wait_for_exit

        def observe(proc, remaining):
            nonlocal requested
            code = wait(proc, remaining)
            requested = signal.SIGINT
            return code

        with patch.object(x, '_wait_for_exit', side_effect=observe), \
                patch.object(x, '_terminate_group', wraps=x._terminate_group) as cleanup:
            with self.assertRaises(x.Cancelled) as caught:
                x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=True,
                       check=True, cancel=lambda: requested)
            self.assertTrue(cleanup.call_args.kwargs['leader_exited'])
        self.assertEqual(caught.exception.signum, signal.SIGINT)

    def test_cancel_during_reap_never_signals_reaped_group(self):
        requested = 0
        wait = subprocess.Popen.wait

        def reap(proc, *args, **kwargs):
            nonlocal requested
            code = wait(proc, *args, **kwargs)
            requested = signal.SIGTERM
            return code

        with patch.object(subprocess.Popen, 'wait', reap), patch.object(x, '_terminate_group') as cleanup:
            with self.assertRaises(x.Cancelled) as caught:
                x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=True,
                       check=True, cancel=lambda: requested)
            cleanup.assert_not_called()
        self.assertEqual(caught.exception.signum, signal.SIGTERM)

    def check_cleanup_failure_preserves(self, primary):
        proc = SimpleNamespace(wait=lambda **kwargs: 0)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        with patch.object(x, '_terminate_group', side_effect=denied):
            with self.assertRaises(type(primary)) as caught:
                x._cleanup_failed_launch(proc, False, primary)
        self.assertIs(caught.exception, primary)
        self.assertIs(caught.exception.__cause__, denied)

    def test_cleanup_failure_preserves_cancellation(self):
        self.check_cleanup_failure_preserves(x.Cancelled(signal.SIGTERM))

    def test_cleanup_failure_preserves_timeout(self):
        self.check_cleanup_failure_preserves(subprocess.TimeoutExpired(['/usr/bin/true'], 1))

    def test_external_reap_does_not_signal_group(self):
        proc = SimpleNamespace(wait=lambda **kwargs: 0)
        primary = ChildProcessError('already reaped')
        with patch.object(x, '_terminate_group') as cleanup:
            with self.assertRaises(ChildProcessError) as caught:
                x._cleanup_failed_launch(proc, False, primary)
            cleanup.assert_not_called()
        self.assertIn('ownership lost', str(caught.exception.__cause__))

    def test_timeout_when_descendant_holds_pipe(self):
        command = [sys.executable, '-c',
                   'import os,time; pid=os.fork(); time.sleep(30) if pid==0 else None']
        with self.assertRaises(subprocess.TimeoutExpired):
            x._run(command, timeout=0.25, capture_output=True, check=True)

    def test_successful_leader_with_live_descendant_fails(self):
        script = ('import os,sys,time\n'
                  'if os.fork()==0:\n'
                  '    with open(sys.argv[1],"w") as marker: marker.write(str(os.getpid()))\n'
                  '    os.closerange(0,3)\n'
                  '    time.sleep(30)\n')
        with tempfile.TemporaryDirectory() as directory:
            marker = Path(directory)/'descendant.pid'
            with self.assertRaises(x.SurvivingProcessError):
                x._run([sys.executable, '-c', script, str(marker)], timeout=10,
                       capture_output=True, check=True)
            pid = int(marker.read_text())
            for _ in range(200):
                state = x._process_state_for_test(pid)
                if state is None or state.startswith(b'Z'):
                    break
                x.time.sleep(0.01)
            else:
                self.fail('descendant survived group cleanup')

    def test_successful_empty_group_is_accepted(self):
        result = x._run([sys.executable, '-c', 'print("ok")'], timeout=5,
                        capture_output=True, check=True)
        self.assertEqual(result.stdout, b'ok\n')

    def test_group_inspection_failure_after_success_fails_closed(self):
        # Isolate the failure decision from Darwin's zombie-only signal
        # behavior, which has independent permission-denial regression tests.
        with patch.object(x, '_darwin_group_exited', return_value=False) as inspection, \
                patch.object(x, '_terminate_group') as cleanup:
            with self.assertRaises(x.SurvivingProcessError):
                x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=True, check=True)
            inspection.assert_called_once()
            cleanup.assert_called_once()
            self.assertTrue(cleanup.call_args.kwargs['leader_exited'])
            self.assertEqual(cleanup.call_args.args[0].pid, inspection.call_args.args[0])

    def test_inspection_launch_does_not_inspect_itself(self):
        with patch.object(x, '_darwin_group_exited') as inspect:
            x._run([sys.executable, '-c', 'pass'], timeout=5, capture_output=True,
                   check=True, cancel=lambda: 0, inspect_darwin=False)
            inspect.assert_not_called()

    def test_darwin_graceful_cleanup_accepts_zombie_only_group(self):
        proc = SimpleNamespace(pid=42123, returncode=None)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        snapshot = SimpleNamespace(stdout=b'42123 Z\n42124 S\n')
        with patch.object(x.sys, 'platform', 'darwin'), patch.object(
                x.os, 'killpg', side_effect=[None, denied]) as kill, patch.object(
                x.time, 'sleep'), patch.object(x, '_run', return_value=snapshot):
            x._terminate_group(proc, graceful=True)
        self.assertEqual([call.args for call in kill.call_args_list],
                         [(proc.pid, signal.SIGTERM), (proc.pid, signal.SIGKILL)])

    def test_darwin_graceful_cleanup_rejects_live_group(self):
        proc = SimpleNamespace(pid=42123, returncode=None)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        snapshot = SimpleNamespace(stdout=b'42123 Z\n42123 T\n')
        with patch.object(x.sys, 'platform', 'darwin'), patch.object(
                x.os, 'killpg', side_effect=[None, denied]), patch.object(
                x.time, 'sleep'), patch.object(x, '_run', return_value=snapshot):
            with self.assertRaises(PermissionError):
                x._terminate_group(proc, graceful=True)

    def test_darwin_inspection_uses_fixed_bounded_operation(self):
        with patch.object(x, '_run', return_value=SimpleNamespace(stdout=b'42123 Z\n')) as run:
            self.assertTrue(x._darwin_group_exited(42123))
        args, kwargs = run.call_args
        self.assertEqual(args, (['/bin/ps', '-ax', '-o', 'pgid=', '-o', 'stat='],))
        self.assertEqual(kwargs['timeout'], 3)
        self.assertTrue(kwargs['capture_output'])
        self.assertTrue(kwargs['check'])
        self.assertFalse(kwargs['inspect_darwin'])
        self.assertEqual(kwargs['cancel'](), 0)

    def test_darwin_inspection_fails_closed_on_empty_or_malformed_output(self):
        for raw in (b'', b'broken\n', b'not-a-pgid S\n', b'42123\n'):
            with self.subTest(raw=raw), patch.object(
                    x, '_run', return_value=SimpleNamespace(stdout=raw)):
                self.assertFalse(x._darwin_group_exited(42123))

    def test_darwin_inspection_fails_closed_on_launch_error(self):
        for error in (OSError('inspection failed'), RuntimeError('waitid unavailable'),
                      x.OutputLimitError('inspection output exceeds budget'),
                      subprocess.TimeoutExpired('/bin/ps', 3)):
            with self.subTest(error=error), patch.object(x, '_run', side_effect=error):
                self.assertFalse(x._darwin_group_exited(42123))

    def test_inspection_cleanup_cannot_recurse(self):
        proc = SimpleNamespace(pid=42123, returncode=None)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        with patch.object(x.sys, 'platform', 'darwin'), patch.object(
                x.os, 'killpg', side_effect=denied), patch.object(
                x, '_darwin_group_exited') as inspect:
            with self.assertRaises(PermissionError):
                x._terminate_group(proc, leader_exited=True, inspect_darwin=False)
            inspect.assert_not_called()

    def test_cleanup_does_not_ignore_initial_permission_denial(self):
        proc = SimpleNamespace(pid=42123, returncode=None)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        with patch.object(x.sys, 'platform', 'darwin'), patch.object(
                x.os, 'killpg', side_effect=denied), patch.object(x, '_run') as inspect:
            with self.assertRaises(PermissionError):
                x._terminate_group(proc, graceful=True)
            inspect.assert_not_called()

    def test_cleanup_does_not_ignore_linux_permission_denial(self):
        proc = SimpleNamespace(pid=42123, returncode=None)
        denied = PermissionError(errno.EPERM, 'Operation not permitted')
        with patch.object(x.sys, 'platform', 'linux'), patch.object(
                x.os, 'killpg', side_effect=[None, denied]), patch.object(
                x.time, 'sleep'), patch.object(x, '_run') as inspect:
            with self.assertRaises(PermissionError):
                x._terminate_group(proc, graceful=True)
            inspect.assert_not_called()

    def test_exit_status_preserved(self):
        command = [sys.executable, '-c', 'import sys; print("error",file=sys.stderr);sys.exit(7)']
        result = x._run(command, timeout=5, capture_output=True, check=False)
        self.assertEqual(result.returncode, 7)
        self.assertEqual(result.stderr, b'error\n')
        with self.assertRaises(subprocess.CalledProcessError) as caught:
            x._run(command, timeout=5, capture_output=True, check=True)
        self.assertEqual(caught.exception.returncode, 7)
        self.assertEqual(caught.exception.stderr, b'error\n')

    def test_replay_rejects_untrusted_donor_before_compiling(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            (path/'fixture.cpp').write_text('int main(){}')
            donor = path/'bad-donor'
            donor.write_bytes(b'bad')
            with patch.object(x, 'find_compiler') as compiler:
                with self.assertRaises(ValueError):
                    x.boot_depth_replay(path, donor)
                compiler.assert_not_called()

    def test_replay_stages_authenticated_snapshot(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            donor = path/'original'
            payload = b'z' * x.DONOR_MINIMUM
            donor.write_bytes(payload)
            with patch.object(x, 'DONOR_HASHES', {hashlib.sha256(payload).hexdigest()}):
                verified = x._stage_donor(path, donor)
            donor.write_bytes(b'replaced')
            self.assertEqual(verified.read_bytes(), payload)
            self.assertEqual(verified.stat().st_mode & 0o777, 0o400)

    def test_replay_rejects_fifo_and_symlink(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            fifo = path/'fifo'
            os.mkfifo(fifo)
            with self.assertRaises(ValueError):
                x._stage_donor(path, fifo)
            link = path/'link'
            link.symlink_to(fifo)
            with self.assertRaises(OSError):
                x._stage_donor(path, link)

    def test_video_irq_replay_authenticates_staged_bytes_and_fixed_mode(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            original = path/'accelerator'
            payload = b'z' * x.VIDEO_IRQ_DONOR_MINIMUM
            original.write_bytes(payload)
            binary = path/'test'
            binary.write_bytes(b'fixture')
            binary.chmod(0o700)
            with patch.object(x, 'VIDEO_IRQ_DONOR_HASHES', {hashlib.sha256(payload).hexdigest()}), \
                    patch.object(x, '_run') as run:
                staged = x.stage_video_irq_donor(path, original)
                original.write_bytes(b'replaced')
                self.assertEqual(staged.read_bytes(), payload)
                self.assertEqual(staged.stat().st_mode & 0o777, 0o400)
                for invalid in ('fail-attachment', 1, None):
                    with self.assertRaises(ValueError):
                        x.run_video_irq_fixture(path, fail_attachment=invalid)
                run.assert_not_called()
                x.run_video_irq_fixture(path)
                run.assert_called_with([str(binary), str(staged)], timeout=30,
                                       capture_output=False, check=True)
                x.run_video_irq_fixture(path, fail_attachment=True, capture=True)
                run.assert_called_with([str(binary), str(staged), 'fail-attachment'], timeout=30,
                                       capture_output=True, check=False)
                run.reset_mock()
                staged.chmod(0o600)
                staged.write_bytes(b'invalid')
                staged.chmod(0o400)
                with self.assertRaises(ValueError):
                    x.run_video_irq_fixture(path)
                run.assert_not_called()

    def test_video_irq_rejects_untrusted_input_before_publication(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            donor = path/'invalid'
            donor.write_bytes(b'z' * x.VIDEO_IRQ_DONOR_MINIMUM)
            with self.assertRaises(ValueError):
                x.stage_video_irq_donor(path, donor)
            self.assertFalse((path/'verified-video-irq-donor').exists())

    def test_synthetic_replay_build(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory).resolve()
            (path/'fixture.cpp').write_text('int main(int argc,char**){return argc!=1;}')
            self.assertEqual(x.boot_depth_replay(path).returncode, 0)

    def test_launch_requires_absolute_literal_argv(self):
        with patch.object(x.subprocess, 'Popen', side_effect=AssertionError('unexpected launch')):
            for command in ([], 'clang++', ['clang++'], ['/usr/bin/clang++', '\x00'],
                            ['/usr/bin/clang++', Path('source.cpp')]):
                with self.assertRaises(ValueError):
                    x._run(command, timeout=5, capture_output=True, check=True)

    def test_launch_uses_clean_environment(self):
        with tempfile.TemporaryDirectory() as directory:
            # Use a private fixture directory, never a shared predictable path.
            path = Path(directory).resolve()
            sdk = path/"untrusted-sdk"
            sdk.mkdir()
            fake = path/"untrusted.dylib"
            fake.write_bytes(b"not a loadable library")
            with patch.dict(os.environ, {"WEX_UNTRUSTED_ENV": "marker", "PATH": str(path),
                                         "DYLD_INSERT_LIBRARIES": str(fake), "SDKROOT": str(sdk)}):
                result = x._run([sys.executable, '-c',
                                 'import os; print(os.environ.get("WEX_UNTRUSTED_ENV")); '
                                 'print(os.environ.get("PATH")); print(os.environ.get("SDKROOT"))'],
                                timeout=5, capture_output=True, check=True)
        self.assertEqual(result.stdout.splitlines(), [b'None', b'/usr/bin:/bin:/usr/sbin:/sbin', b'None'])

    def test_bad_timeout(self):
        with patch.object(x, '_run') as run:
            for timeout in (0, 601, float('nan'), True):
                with self.assertRaises(ValueError):
                    x.system(['/usr/bin/kmutil', 'showloaded'], timeout)
            run.assert_not_called()


if __name__ == '__main__':
    unittest.main()
