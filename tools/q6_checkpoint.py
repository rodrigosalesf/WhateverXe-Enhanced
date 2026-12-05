#!/usr/bin/env python3
"""Persist Q6 workload progress locally. Process completion is not a hardware PASS."""
import argparse
import datetime
import errno
import json
import os
from pathlib import Path
import platform
import signal
import subprocess
import sys
import tempfile
import threading
import time
from unittest import TestCase
from unittest.mock import patch

import checked_exec


def utc_now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def boot_identity():
    if sys.platform == "darwin":
        command = ["/usr/sbin/sysctl", "-n", "kern.bootsessionuuid"]
        result = checked_exec.system(command)
        return result.stdout.decode("ascii").strip() or None if result.returncode == 0 else None
    return None


def checkpoint(path, data):
    """Same-directory replacement; sync file and directory before returning."""
    fd, name = tempfile.mkstemp(prefix=".checkpoint-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(data, stream, indent=2, sort_keys=True)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(name, path)
        directory = os.open(path.parent, os.O_RDONLY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def observe_exit(process):
    """Observe exit while the unreaped leader still owns its group identity."""
    status = os.waitid(os.P_PID, process.pid, os.WEXITED | os.WNOHANG | os.WNOWAIT)
    if status is None or status.si_pid != process.pid:
        return None
    return status.si_status if status.si_code == os.CLD_EXITED else -status.si_status


def sync_log(log, record):
    try:
        os.fsync(log.fileno())
    except OSError as error:
        record.setdefault("log_sync_error", f"errno {error.errno}")
        return False
    return True


def finish_worker(process, record, *, ownership_lost=False):
    """Terminate owned live work, reap with a deadline, and record uncertainty."""
    if process.returncode is not None:
        return
    if ownership_lost:
        record["cleanup_error"] = "worker ownership lost; group not signaled"
        return
    try:
        leader_done = observe_exit(process) is not None
    except ChildProcessError:
        record["cleanup_error"] = "worker ownership lost; group not signaled"
        return
    except (OSError, RuntimeError) as error:
        record["cleanup_error"] = f"exit observation failed: {type(error).__name__}"
        return
    try:
        if not leader_done or not checked_exec._darwin_group_exited(process.pid):
            record["group_cleanup_required"] = True
            checked_exec._terminate_group(process, graceful=True, leader_exited=leader_done)
            # Keep the leader unreaped until all members are confirmed stopped.
            # SIGKILL alone is not evidence of exit (e.g. uninterruptible sleep).
            deadline = time.monotonic() + 5
            while not checked_exec._darwin_group_exited(process.pid):
                if time.monotonic() >= deadline:
                    record["cleanup_error"] = "group exit not confirmed"
                    break
                time.sleep(0.05)
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        record["cleanup_error"] = f"group cleanup failed: {type(error).__name__}"
    try:
        process.wait(timeout=5)
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        record["cleanup_error"] = f"worker reap failed: {type(error).__name__}"


def execute(output, label, metadata, command, interval):
    if not isinstance(metadata, dict):
        raise ValueError("metadata must be a JSON object")
    if not command or not 0.1 <= interval <= 10:
        raise ValueError("command required; interval must be 0.1 to 10 seconds")
    if not all(hasattr(os, name) for name in
               ("waitid", "P_PID", "WEXITED", "WNOHANG", "WNOWAIT", "CLD_EXITED")):
        raise RuntimeError("Q6 requires POSIX waitid/WNOWAIT (Python 3.13+ on macOS)")
    output.mkdir(mode=0o700, parents=True, exist_ok=False)
    path = output / "checkpoint.json"
    start = time.monotonic()
    record = {
        "schema": 1, "label": label, "metadata_user_supplied": metadata,
        "boot_session": boot_identity(), "os": platform.platform(),
        "started_utc": utc_now(), "state": "running", "returncode": None,
        "hardware_verdict": "UNASSESSED", "command": command,
    }

    def persist():
        record["updated_utc"] = utc_now()
        record["elapsed_seconds"] = round(time.monotonic() - start, 3)
        checkpoint(path, record)

    exit_code = 1
    process = None
    ownership_lost = False
    # A second SIGINT/SIGTERM records cancellation without interrupting
    # group termination, reaping or the terminal checkpoint.
    with checked_exec.cancellation_scope() as cancelled:
        persist()
        try:
            with (output / "workload.log").open("wb", buffering=0) as log:
                try:
                    if not cancelled():
                        process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                                                   start_new_session=True)
                        next_sync = time.monotonic() + interval
                        while not cancelled() and observe_exit(process) is None:
                            time.sleep(min(0.1, max(0, next_sync - time.monotonic())))
                            if time.monotonic() >= next_sync:
                                if not sync_log(log, record):
                                    record["state"] = "wrapper_error"
                                    break
                                persist()
                                next_sync = time.monotonic() + interval
                except ChildProcessError:
                    ownership_lost = True
                    record["state"] = "wrapper_error"
                    record["error"] = "worker ownership lost"
                except (OSError, RuntimeError, subprocess.SubprocessError) as error:
                    record["state"] = "wrapper_error"
                    record["error"] = str(error)
                finally:
                    try:
                        if process is not None:
                            finish_worker(process, record, ownership_lost=ownership_lost)
                            if not ownership_lost:
                                record["returncode"] = process.returncode
                    finally:
                        sync_log(log, record)
        except (OSError, RuntimeError, subprocess.SubprocessError) as error:
            record["state"] = "wrapper_error"
            record["error"] = str(error)
        finally:
            if cancelled():
                record["state"] = "interrupted"
                exit_code = 128 + cancelled()
            elif (record["state"] == "wrapper_error" or "log_sync_error" in record or
                  "cleanup_error" in record or record.get("group_cleanup_required") or
                  record["returncode"] is None):
                record["state"] = "wrapper_error"
            else:
                record["state"] = "completed" if record["returncode"] == 0 else "workload_failed"
                exit_code = 0 if record["returncode"] == 0 else 1
            persist()
    return exit_code


def inspect(path):
    record = json.loads(path.read_text(encoding="utf-8"))
    old = record.get("boot_session")
    current = boot_identity()
    record["boot_changed"] = (old != current) if old and current else None
    if record.get("state") == "running":
        record["interpretation"] = "INCONCLUSIVE: unfinished checkpoint; correlate with panic evidence"
    else:
        record["interpretation"] = "Process outcome only; inspect physical evidence separately"
    return record


def assert_descendant_stopped(pid):
    for _ in range(200):
        state = checked_exec._process_state_for_test(pid)
        if state is None or state.startswith(b'Z'):
            return
        time.sleep(0.01)
    raise AssertionError("descendant survived group cleanup")


def check_group_ownership(root, check):
    spawn = ("import subprocess,sys,time,os\n"
             "c=subprocess.Popen([sys.executable,'-c','import time;time.sleep(60)'])\n"
             "tmp=sys.argv[1]+'.tmp'\n"
             "with open(tmp,'w') as marker: marker.write(str(c.pid))\n"
             "os.replace(tmp,sys.argv[1])\n")
    output, marker = root / "interrupt", root / "interrupt.pid"
    # Wait for the real descendant before requesting cancellation. Both
    # signals must be handled without aborting cleanup.
    finished = threading.Event()

    def interrupt():
        deadline = time.monotonic() + 10
        while not marker.exists() and time.monotonic() < deadline:
            if finished.wait(0.02):
                return
        if not finished.is_set():
            os.kill(os.getpid(), signal.SIGTERM)
            if not finished.wait(0.2):
                os.kill(os.getpid(), signal.SIGINT)

    sender = threading.Thread(target=interrupt)
    sender.start()
    try:
        code = execute(output, "interrupt", {}, [sys.executable, "-c",
                       spawn + "time.sleep(60)\n", str(marker)], 0.1)
    finally:
        finished.set()
        sender.join()
    record = json.loads((output / "checkpoint.json").read_text())
    check.assertTrue(code == 128 + signal.SIGTERM and record["state"] == "interrupted")
    check.assertNotIn("cleanup_error", record)
    assert_descendant_stopped(int(marker.read_text()))

    output, marker = root / "orphan", root / "orphan.pid"
    code = execute(output, "orphan", {}, [sys.executable, "-c", spawn, str(marker)], 0.1)
    record = json.loads((output / "checkpoint.json").read_text())
    check.assertTrue(code == 1 and record["state"] == "wrapper_error")
    check.assertTrue(record.get("group_cleanup_required") and "cleanup_error" not in record)
    assert_descendant_stopped(int(marker.read_text()))

    # A single earlier fsync failure cannot be erased by a successful
    # final sync; also exercise persistent failures.
    for persistent in (False, True):
        output = root / f"logsync-{persistent}"
        log = output / "workload.log"
        real = os.fsync
        failures = 0
        successes = 0

        def failing(fd):
            nonlocal failures, successes
            if log.exists() and os.fstat(fd).st_ino == log.stat().st_ino:
                if persistent or failures == 0:
                    failures += 1
                    raise OSError(errno.EIO, "injected")
                result = real(fd)
                successes += 1
                return result
            return real(fd)

        with patch.object(os, "fsync", side_effect=failing):
            code = execute(output, "logsync", {}, [sys.executable, "-c",
                           "import time; time.sleep(5)"], 0.1)
        record = json.loads((output / "checkpoint.json").read_text())
        check.assertTrue(failures and code == 1 and record["state"] == "wrapper_error")
        check.assertEqual(record["log_sync_error"], f"errno {errno.EIO}")
        check.assertTrue(record["returncode"] is not None and record["returncode"] < 0)
        check.assertTrue(record.get("group_cleanup_required") and "cleanup_error" not in record)
        if persistent:
            check.assertTrue(failures >= 2 and successes == 0)
        else:
            check.assertTrue(failures == 1 and successes >= 1)

    # Simulate a group that remains live after signals. A clean checkpoint
    # is not allowed, and the PID remains reserved until inspection finishes.
    worker = subprocess.Popen([sys.executable, "-c", "pass"], start_new_session=True)
    with patch.object(sys.modules[__name__], "observe_exit", return_value=0), \
            patch.object(checked_exec, "_terminate_group") as terminate, \
            patch.object(checked_exec, "_darwin_group_exited", return_value=False), \
            patch.object(time, "monotonic", side_effect=[0, 6]):
        record = {}
        finish_worker(worker, record)
        terminate.assert_called_once()
        check.assertEqual(record["cleanup_error"], "group exit not confirmed")
    check.assertEqual(worker.returncode, 0)

    # A reaped or externally lost leader must never be used to signal a
    # numeric group that might already have been reassigned.
    with patch.object(sys.modules[__name__], "observe_exit", side_effect=ChildProcessError), \
            patch.object(checked_exec, "_terminate_group") as terminate:
        record = {}
        worker = subprocess.CompletedProcess([], 0)
        worker.returncode = None
        finish_worker(worker, record)
        check.assertIn("cleanup_error", record)
        terminate.assert_not_called()


def self_test():
    check = TestCase()
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for rc in (0, 7):
            output = root / str(rc)
            expected = 0 if rc == 0 else 1
            check.assertEqual(execute(output, "host-test", {}, [
                sys.executable, "-c", f"print('marker'); raise SystemExit({rc})"
            ], 0.1), expected)
            record = inspect(output / "checkpoint.json")
            check.assertEqual(record["returncode"], rc)
            check.assertEqual(record["state"], "completed" if rc == 0 else "workload_failed")
            check.assertEqual(record["hardware_verdict"], "UNASSESSED")
            check.assertIn(b"marker", (output / "workload.log").read_bytes())
        check_group_ownership(root, check)
        path = root / "interrupted.json"
        checkpoint(path, {"state": "running", "boot_session": None})
        check.assertTrue(inspect(path)["interpretation"].startswith("INCONCLUSIVE"))
        check.assertFalse(list(root.glob(".checkpoint-*")))
    print("Q6 checkpoint host self-test passed (no GPU execution)")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    run = sub.add_parser("run")
    run.add_argument("--out", type=Path, required=True)
    run.add_argument("--label", required=True)
    run.add_argument("--metadata", type=Path, required=True)
    run.add_argument("--interval", type=float, default=2)
    run.add_argument("command", nargs=argparse.REMAINDER)
    status = sub.add_parser("status")
    status.add_argument("checkpoint", type=Path)
    sub.add_parser("self-test")
    args = parser.parse_args()
    if args.action == "self-test":
        return self_test()
    if args.action == "status":
        print(json.dumps(inspect(args.checkpoint), indent=2))
        return 0
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    metadata = json.loads(args.metadata.read_text(encoding="utf-8"))
    return execute(args.out, args.label, metadata, command, args.interval)


if __name__ == "__main__":
    sys.exit(main())
