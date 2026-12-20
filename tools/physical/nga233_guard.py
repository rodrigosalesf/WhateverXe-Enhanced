#!/usr/bin/env python3
"""Run one small Intel compiler campaign at a time and retain checkpoints."""
import argparse
from contextlib import contextmanager
import datetime
import fcntl
import json
import os
import signal
import subprocess
import tempfile
from pathlib import Path


@contextmanager
def device_lock(registry, directory):
    lock = directory / f"wex-intel-{os.getuid()}-{registry:x}.lock"
    fd = os.open(lock, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
    try:
        status = os.fstat(fd)
        if status.st_uid != os.getuid() or status.st_mode & 0o077:
            raise RuntimeError("GPU lock is not private to the current user")
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise RuntimeError("another campaign already owns this GPU") from exc
        yield
    finally:
        os.close(fd)


def record(journal, event, **fields):
    row = {"event": event, "time": datetime.datetime.now(datetime.timezone.utc).isoformat(), **fields}
    journal.write(json.dumps(row) + "\n")
    journal.flush()
    os.fsync(journal.fileno())


def execute(journal, path, command, limit):
    with path.open("xb") as log:
        with subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, start_new_session=True) as proc:
            record(journal, "started", log=path.name, pid=proc.pid)
            try:
                result = proc.wait(timeout=limit)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                proc.wait()
                os.fsync(log.fileno())
                record(journal, "timed-out", log=path.name)
                raise RuntimeError(f"{path.name} timed out; the campaign stopped")
            os.fsync(log.fileno())
            record(journal, "exited", log=path.name, status=result)
            return result


def run_campaign(journal, directory, probe, registry, limit):
    archive = directory / "compute.wexcl"
    for mode, marker in (("write", "compiler-source"), ("read", "executable-binary")):
        log = directory / f"adapter-{mode}.txt"
        result = execute(journal, log, [str(probe), registry, mode, str(archive)], limit)
        if result != 0 or f"PASS {marker} verified_words=768" not in log.read_text().splitlines():
            raise RuntimeError(f"{log.name} did not verify GPU output; the campaign stopped")
    blob = archive.read_bytes()
    cases = {"incompatible": (8, "incompatible source, options or device"),
             "corrupt": (len(blob) - 1, "archive payload checksum mismatch")}
    for name, (offset, expected) in cases.items():
        mutated = directory / f"{name}.wexcl"
        fd = os.open(mutated, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "wb") as stream:
            stream.write(blob[:offset] + bytes((blob[offset] ^ 1,)) + blob[offset + 1:])
        log = directory / f"adapter-{name}.txt"
        result = execute(journal, log, [str(probe), registry, "read", str(mutated)], limit)
        report = log.read_text()
        if result != 3 or expected not in report or "phase=submit-executable-to-driver" in report:
            raise RuntimeError(f"{log.name} did not reject before driver submission; the campaign stopped")
    record(journal, "qualified", verified_words_per_process=768, negative_cases=list(cases))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("journal", type=Path)
    parser.add_argument("directory", type=Path)
    parser.add_argument("probe", type=Path)
    parser.add_argument("registry")
    parser.add_argument("--timeout", type=int, default=30)
    args = parser.parse_args()
    if not 1 <= args.timeout <= 120:
        parser.error("--timeout must be between 1 and 120 seconds")
    try:
        registry_id = int(args.registry, 16)
    except ValueError:
        parser.error("registry ID must be hexadecimal")
    if not 0 < registry_id < 2**64:
        parser.error("registry ID is outside uint64 range")
    with args.journal.open("x") as journal:
        record(journal, "campaign", registry=args.registry, timeout=args.timeout)
        try:
            with device_lock(registry_id, Path(tempfile.gettempdir())):
                run_campaign(journal, args.directory.resolve(), args.probe.resolve(), hex(registry_id), args.timeout)
        except (OSError, RuntimeError) as exc:
            record(journal, "stopped", reason=str(exc))
            parser.exit(1, f"{exc}\n")


if __name__ == "__main__":
    main()
