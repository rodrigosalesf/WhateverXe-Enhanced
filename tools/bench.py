#!/usr/bin/env python3
"""Build the CodSpeed CPU benchmarks in benches/ (Google Benchmark, CMake).

The benchmarks exercise the same self-contained headers as the CPU tests.
Run the built executable under the CodSpeed CLI to measure it:
    codspeed run -m simulation -- build/bench/wex_bench
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mode', default='simulation', choices=['simulation', 'walltime', 'memory', 'off'],
                        help='CodSpeed measurement mode compiled into the executable')
    parser.add_argument('--output', type=Path, default=ROOT/'build/bench')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 1)
    args = parser.parse_args(argv)
    subprocess.run(['cmake', '-S', str(ROOT/'benches'), '-B', str(args.output),
                    '-DCODSPEED_MODE='+args.mode], check=True)
    subprocess.run(['cmake', '--build', str(args.output), '--target', 'wex_bench',
                    '-j', str(args.jobs)], check=True)
    print(args.output/'wex_bench')
    return 0


if __name__ == '__main__':
    sys.exit(main())
