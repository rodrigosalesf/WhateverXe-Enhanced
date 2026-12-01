#!/usr/bin/env python3
"""Test operation allowlists, build isolation and failure-before-execution."""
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
        with patch.object(x.subprocess, 'run') as run:
            for bad in ([], 'ioreg', ['/bin/sh', '-c', 'true'], ['/usr/bin/xcrun', 'clang'],
                        ['/usr/sbin/sysctl', '-w', 'kern.bootargs=x'],
                        ['/usr/bin/kmutil', 'load'], ['/usr/bin/sw_vers', '-foo'],
                        ['/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k', 'unknown']):
                with self.assertRaises(ValueError):
                    x.system(bad)
            run.assert_not_called()
            allowed = ['/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k', 'IODisplayEDID']
            x.system(allowed, 5)
            run.assert_called_once_with(allowed, capture_output=True, timeout=5, check=False, shell=False)

    def test_unsafe_directory_and_source(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(x.subprocess, 'run') as run:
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
        with tempfile.TemporaryDirectory() as directory, patch.object(x.subprocess, 'run') as run:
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

    def test_bad_timeout(self):
        with patch.object(x.subprocess, 'run') as run:
            for timeout in (0, 601, float('nan'), True):
                with self.assertRaises(ValueError):
                    x.system(['/usr/bin/kmutil', 'showloaded'], timeout)
            run.assert_not_called()


if __name__ == '__main__':
    unittest.main()
