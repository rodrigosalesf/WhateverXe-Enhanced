#!/usr/bin/env python3
"""Prove that CSB boundary checks reject state changes; never mutate the checkout."""
from pathlib import Path
import resource
import signal
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec

HEADER = "kern_tgl_csb.hpp"
FIXTURE = "tgl_csb_guard_fixture.cpp"
INIT = "\t\tif(state.error!=Error::NotInitialized)return false;\n"
FLUSH = "\tif(state.error!=Error::NotInitialized || !reset())return false;"
CHECK = "if (state.error != Error::None)"
RETURN = "\n\t\treturn state.error;"
MUTATIONS = (
    ("init-entry", "\t\tio.writeEntry(i, Sentinel);\n" + INIT,
     "\t\tio.writeEntry(i, Sentinel);\n"),
    ("init-flush", FLUSH, "\tif(!reset())return false;"),
    ("tail", "\tuint32_t tail = io.readTail();\n\t" + CHECK + RETURN,
     "\tuint32_t tail = io.readTail();"),
    ("initial-fence", "\tio.readFence();\n\t" + CHECK + RETURN + "\n\tuint32_t remaining",
     "\tio.readFence();\n\tuint32_t remaining"),
    ("sample", "\t\t" + CHECK + "\n\t\t\treturn state.error;\n\t\tif (sample.source",
     "\t\tif (sample.source"),
    ("admission", "callbackOutcome(state.error, admitted)",
     "callbackOutcome(Error::None, admitted)"),
    ("commit-fence", "\t\tif (sample.source == Source::MMIO) {\n\t\t\tio.readFence();\n\t\t\t"
     + CHECK + " return state.error;",
     "\t\tif (sample.source == Source::MMIO) {\n\t\t\tio.readFence();"),
    ("commit-read", "\t\t\tconst auto late = io.readEntry(next);\n\t\t\t" + CHECK + " return state.error;",
     "\t\t\tconst auto late = io.readEntry(next);"),
    ("poison", "\t\tio.writeEntry(next, Sentinel);\n\t\t" + CHECK + "\n\t\t\treturn state.error;",
     "\t\tio.writeEntry(next, Sentinel);"),
    ("consumer", "callbackOutcome(state.error, accepted)",
     "callbackOutcome(Error::None, accepted)"),
)


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    original = (ROOT / "WhateverXe" / HEADER).read_text()
    # Review markers do not participate in the semantic mutation anchors.
    original = original.replace(" //-V547", "").replace(" //-V560", "")
    compiler = checked_exec.find_compiler()
    with tempfile.TemporaryDirectory(prefix="wex-csb-guard-") as directory:
        path = Path(directory).resolve()
        for name in (FIXTURE, "test_check.hpp"):
            (path / name).write_bytes((ROOT / "tests" / name).read_bytes())
        for name, source in [("baseline", original), *[
                (label, mutate(original, old, new)) for label, old, new in MUTATIONS]]:
            (path / HEADER).write_text(source)
            executable = path / "guard-test"
            executable.unlink(missing_ok=True)
            checked_exec._run([compiler, "-std=c++17", "-O1", "-DNDEBUG",
                               str(path / FIXTURE), "-o", str(executable)],
                              timeout=30, capture_output=False, check=True)
            checked_exec._regular(executable, executable=True)
            result = checked_exec._run([str(executable)], timeout=10,
                                       capture_output=True, check=False)
            # The initial fence guard overlaps readSample's entry check
            # in this serialized model. Report equivalence explicitly;
            # do not count that variant as a killed mutant.
            if name in ("baseline", "initial-fence"):
                if result.returncode != 0:
                    raise RuntimeError(f"{name} failed: {result.stderr!r}")
                if name == "initial-fence":
                    print("EQUIVALENT in this fixture: initial-fence", flush=True)
                    continue
            elif result.returncode != -signal.SIGABRT or b"check failed:" not in result.stderr:
                raise RuntimeError(f"guard mutant {name} not rejected by fixture: {result.stderr!r}")
            print(f"PASS {name}", flush=True)


def mutate(source, old, new):
    if source.count(old) != 1:
        raise RuntimeError("guard mutation site changed; review the contract")
    return source.replace(old, new, 1)


if __name__ == "__main__":
    main()
