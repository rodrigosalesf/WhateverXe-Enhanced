#!/usr/bin/env python3
"""Test operation allowlists, build isolation and failure-before-execution."""
import errno
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import checked_exec as x


class CheckedExec(unittest.TestCase):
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

    def test_capture_limit(self):
        command = [sys.executable, '-c', 'import os; os.write(1, b"x" * 8192)']
        with self.assertRaises(x.OutputLimitError):
            x._run(command, timeout=5, capture_output=True, check=True, limit=4096)

    def test_group_signal_denied_preserves_output_limit(self):
        command = [sys.executable, '-c',
                   'import os,time; os.write(1, b"x" * 8192); time.sleep(2)']
        children = []
        popen = subprocess.Popen

        def record(*args, **kwargs):
            child = popen(*args, **kwargs)
            children.append(child)
            return child

        with patch.object(x.subprocess, 'Popen', side_effect=record), patch.object(
                x.os, 'killpg', side_effect=PermissionError(errno.EPERM, 'group signal denied')):
            with self.assertRaises(x.OutputLimitError) as caught:
                x._run(command, timeout=5, capture_output=True, check=True, limit=4096)
        self.assertIsInstance(caught.exception.__cause__, PermissionError)
        self.assertEqual(len(children), 1)
        self.assertEqual(children[0].returncode, -x.signal.SIGKILL)
        self.assertTrue(children[0].stdout.closed)
        self.assertTrue(children[0].stderr.closed)

    def test_group_signal_denied_preserves_timeout(self):
        command = [sys.executable, '-c', 'import time; time.sleep(2)']
        with patch.object(x.os, 'killpg', side_effect=PermissionError(errno.EPERM, 'group signal denied')):
            with self.assertRaises(subprocess.TimeoutExpired) as caught:
                x._run(command, timeout=0.1, capture_output=True, check=True)
        self.assertIsInstance(caught.exception.__cause__, PermissionError)

    def test_capture_both_streams(self):
        command = [sys.executable, '-c',
                   'import os; os.write(1, b"a" * 131072); os.write(2, b"b" * 131072)']
        result = x._run(command, timeout=5, capture_output=True, check=True, limit=262144)
        self.assertEqual(result.stdout, b'a' * 131072)
        self.assertEqual(result.stderr, b'b' * 131072)

    def test_timeout_when_descendant_holds_pipe(self):
        command = [sys.executable, '-c',
                   'import os,time; pid=os.fork(); time.sleep(30) if pid==0 else None']
        with self.assertRaises(subprocess.TimeoutExpired):
            x._run(command, timeout=0.25, capture_output=True, check=True)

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
