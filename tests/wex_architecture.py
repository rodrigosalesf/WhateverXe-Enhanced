#!/usr/bin/env python3
"""CPU contracts for platform-neutral WEX architecture primitives."""

import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from wex_architecture import (  # noqa: E402
    AdaptiveBackendSelector,
    Command,
    GPUScheduler,
    PipelineCache,
    ReusePool,
    SynchronizationEngine,
)


def test_backend_selection():
    selector = AdaptiveBackendSelector(direct_small_threshold=64)
    assert selector.select(32) == AdaptiveBackendSelector.DIRECT
    for milliseconds in (2.0, 2.1, 1.9):
        selector.record(AdaptiveBackendSelector.DIRECT, milliseconds)
    for milliseconds in (1.0, 1.1, 0.9):
        selector.record(AdaptiveBackendSelector.INDIRECT, milliseconds)
    assert selector.select(
        65,
        (AdaptiveBackendSelector.DIRECT, AdaptiveBackendSelector.INDIRECT),
    ) == AdaptiveBackendSelector.INDIRECT


def test_reuse_pool():
    pool = ReusePool()
    first = pool.acquire(700)
    pool.retire(first)
    assert pool.acquire(700) == first
    try:
        pool.acquire(0)
        raise AssertionError("zero-sized allocation accepted")
    except ValueError:
        pass


def test_pipeline_cache():
    cache = PipelineCache(capacity=2)
    key_a = cache.key("a", (("mode", 1),))
    key_b = cache.key("b")
    key_c = cache.key("c")
    cache.put(key_a, "pso-a")
    cache.put(key_b, "pso-b")
    assert cache.get(key_a) == "pso-a"
    cache.put(key_c, "pso-c")
    assert cache.get(key_b) is None


def test_synchronization_plan():
    plan = SynchronizationEngine().plan(("compute", "render", "blit"))
    assert plan == {"compute": None, "render": "compute", "blit": "render"}


def test_scheduler():
    commands = [
        Command("a", "p0", ("texture",)),
        Command("b", "p0", ("texture",)),
        Command("c", "p1", ("texture",)),
    ]
    groups = GPUScheduler(group_threshold=2).schedule(commands)
    assert sorted(map(len, groups)) == [1, 2]


def main() -> int:
    test_backend_selection()
    test_reuse_pool()
    test_pipeline_cache()
    test_synchronization_plan()
    test_scheduler()
    print("wex_architecture: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
