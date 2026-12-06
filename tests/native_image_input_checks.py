"""Check rejection before native donor code can execute."""
import subprocess


def check_rejected_inputs(exe, directory):
    missing = directory / 'missing-image'
    short = directory / 'short-image'
    oversized = directory / 'oversized-image'
    short.write_bytes(b'\0')
    with oversized.open('wb') as stream:
        stream.truncate(0x400001)
    for args in ([], [str(missing)], [str(short)], [str(oversized)]):
        result = subprocess.run([str(exe), *args], capture_output=True, check=False)
        if result.returncode != 2 or b'invalid donor input' not in result.stderr:
            raise RuntimeError(f'Invalid donor input was not rejected: {args}, {result.returncode}')
