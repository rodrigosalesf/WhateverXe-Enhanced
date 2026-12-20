"""Qualify one native Metal archive lifecycle using separately launched processes."""

import argparse
import hashlib
import json
import subprocess
from pathlib import Path


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def launch(out, registry, mode):
    with (out / f"{mode}-stderr.txt").open("x", encoding="utf-8") as errors:
        result = subprocess.run(
            [str(out / "wex_archive_qualify"), mode, registry, str(out / "Archive.metallib"),
             str(out / "cache.metalar")],
            stdout=subprocess.PIPE, stderr=errors, check=False, timeout=60,
        )
    with (out / f"{mode}.jsonl").open("xb") as log:
        log.write(result.stdout)
    events = [json.loads(line) for line in result.stdout.splitlines()]
    require(bool(events), f"{mode} emitted no evidence")
    require(len({item["pid"] for item in events}) == 1, f"{mode} emitted mixed PIDs")
    require(events[0]["event"] == "device", f"{mode} did not select a Metal device")
    require(int(events[0]["registryID"], 16) == int(registry, 16), f"{mode} selected another device")
    return result.returncode, events


def sha256(path):
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(block)
    return sha.hexdigest()


def run(out, registry, expectation):
    status, written = launch(out, registry, "write")
    archive = out / "cache.metalar"
    events = [item["event"] for item in written]
    if expectation == "blocked-create":
        require(status == 1 and events == ["device", "create", "error"],
                "expected the archive creation gate")
        require((written[-1]["domain"], written[-1]["code"]) == ("MTLBinaryArchiveDomain", 4),
                "unexpected archive creation error")
        require(not archive.exists(), "blocked creation produced an archive file")
        print("PASS expected native archive creation gate (MTLBinaryArchiveDomain 4)")
        return

    require(status == 0 and events == ["device", "create", "add", "serialize", "serialized",
                                      "strict-positive", "readback", "pass"], "writer did not complete")
    require((written[-2]["checkedWords"], written[-2]["seed"]) == (128, 19), "writer readback evidence differs")
    require(archive.is_file() and archive.stat().st_size > 0, "archive was not serialized")
    before = sha256(archive)
    pids = {written[0]["pid"]}
    for mode, phases, seeds in [
        ("read", ["device", "reopen", "strict-positive", "readback", "pass"], [19]),
        ("miss", ["device", "reopen", "strict-positive", "readback", "strict-negative",
                  "strict-negative-rejected", "readback", "pass"], [19, 91]),
    ]:
        status, rows = launch(out, registry, mode)
        require(status == 0 and [item["event"] for item in rows] == phases,
                f"{mode} did not complete")
        observed = [(item["checkedWords"], item["seed"]) for item in rows if item["event"] == "readback"]
        require(observed == [(128, seed) for seed in seeds], f"{mode} readback evidence differs")
        require(sha256(archive) == before, f"{mode} modified the serialized archive")
        pids.add(rows[0]["pid"])
    require(len(pids) == 3, "archive evidence lacked independent process IDs")
    print("PASS serialized native archive, strict reopen/readback, paired miss control and immutable archive")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("registry")
    parser.add_argument("expectation", choices=("positive", "blocked-create"))
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    try:
        run(args.out.resolve(), args.registry, args.expectation)
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"FAIL {error}\n")


if __name__ == "__main__":
    main()
