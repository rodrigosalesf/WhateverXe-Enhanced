#!/usr/bin/env python3
"""Persist Q6 workload progress locally. Process completion is not a hardware PASS."""
import argparse
import datetime
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
import time


def utc_now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def boot_identity():
    if sys.platform == "darwin":
        command = ["/usr/sbin/sysctl", "-n", "kern.bootsessionuuid"]
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        return result.stdout.strip() or None if result.returncode == 0 else None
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


def execute(output, label, metadata, command, interval):
    if not isinstance(metadata, dict):
        raise ValueError("metadata must be a JSON object")
    if not command or not 0.1 <= interval <= 10:
        raise ValueError("command required; interval must be 0.1 to 10 seconds")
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

    persist()
    with (output / "workload.log").open("wb", buffering=0) as log:
        process = None
        try:
            process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT)
            while process.poll() is None:
                time.sleep(interval)
                os.fsync(log.fileno())
                persist()
            record["returncode"] = process.returncode
            record["state"] = "completed" if process.returncode == 0 else "workload_failed"
        except KeyboardInterrupt:
            record["state"] = "interrupted"
            return 130
        except OSError as error:
            record["state"] = "wrapper_error"
            record["error"] = str(error)
            return 1
        finally:
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
            os.fsync(log.fileno())
            persist()
    return 0 if record["returncode"] == 0 else 1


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


def self_test():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for rc in (0, 7):
            output = root / str(rc)
            expected = 0 if rc == 0 else 1
            assert execute(output, "host-test", {}, [
                sys.executable, "-c", f"print('marker'); raise SystemExit({rc})"
            ], 0.1) == expected
            record = inspect(output / "checkpoint.json")
            assert record["returncode"] == rc
            assert record["state"] == ("completed" if rc == 0 else "workload_failed")
            assert record["hardware_verdict"] == "UNASSESSED"
            assert b"marker" in (output / "workload.log").read_bytes()
        path = root / "interrupted.json"
        checkpoint(path, {"state": "running", "boot_session": None})
        assert inspect(path)["interpretation"].startswith("INCONCLUSIVE")
        assert not list(root.glob(".checkpoint-*"))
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
