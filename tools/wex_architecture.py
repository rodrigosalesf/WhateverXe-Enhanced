#!/usr://bin/env python3
"""Reusable, platform-neutral WEX architecture primitives.

These components model and plan work. They are not Metal implementations and
must not be described as native ICB, Binary Archive or kernel scheduler support.
"""

from __future__ import annotations

from collections import OrderedDict
from dataclasses import dataclass
from typing import Callable, Hashable, Iterable


@dataclass(frozen=True)
class Command:
    key: Hashable
    pipeline: Hashable
    resources: tuple[Hashable, ...] = ()
    instances: int = 1
    indexed: bool = False


class AdaptiveBackendSelector:
    DIRECT = "direct"
    INDIRECT = "indirect"
    GPU_GENERATED = "gpu_generated"
    INSTANCED = "instanced"

    def __init__(self, direct_small_threshold: int = 64, min_samples: int = 3):
        self.direct_small_threshold = direct_small_threshold
        self.min_samples = min_samples
        self.samples: dict[str, list[float]] = {}

    def record(self, backend: str, milliseconds: float) -> None:
        if milliseconds < 0:
            raise ValueError("measurement must be non-negative")
        self.samples.setdefault(backend, []).append(milliseconds)

    @staticmethod
    def _median(values: Iterable[float]) -> float:
        ordered = sorted(values)
        if not ordered:
            raise ValueError("no measurements")
        middle = len(ordered) // 2
        if len(ordered) % 2:
            return ordered[middle]
        return (ordered[middle - 1] + ordered[middle]) / 2

    def select(self, command_count: int, candidates: Iterable[str] = (DIRECT, INDIRECT)) -> str:
        candidates = tuple(candidates)
        if not candidates:
            raise ValueError("at least one backend is required")
        if command_count <= self.direct_small_threshold:
            return self.DIRECT if self.DIRECT in candidates else candidates[0]
        eligible = [
            backend for backend in candidates
            if len(self.samples.get(backend, [])) >= self.min_samples
        ]
        if not eligible:
            return candidates[0]
        return min(eligible, key=lambda backend: self._median(self.samples[backend]))


class ReusePool:
    def __init__(self, alignment: int = 256):
        if alignment <= 0 or alignment & (alignment - 1):
            raise ValueError("alignment must be a positive power of two")
        self.alignment = alignment
        self._free: dict[tuple[int, int], list[int]] = {}
        self._live: dict[int, tuple[int, int]] = {}
        self._next = 0

    def _bucket(self, size: int) -> tuple[int, int]:
        buckets = (256, 1024, 4096, 16384)
        for bucket in buckets:
            if size <= bucket:
                return bucket, bucket
        capacity = (size + self.alignment - 1) // self.alignment * self.alignment
        return capacity, capacity

    def acquire(self, size: int) -> int:
        if size <= 0:
            raise ValueError("size must be positive")
        bucket, capacity = self._bucket(size)
        available = self._free.get((bucket, capacity), [])
        if available:
            handle = available.pop()
        else:
            handle = self._next
            self._next += 1
        self._live[handle] = (bucket, size)
        return handle

    def retire(self, handle: int) -> None:
        if handle not in self._live:
            raise KeyError(handle)
        bucket, size = self._live.pop(handle)
        self._free.setdefault((bucket, bucket), []).append(handle)


class PipelineCache:
    def __init__(self, capacity: int = 256):
        if capacity <= 0:
            raise ValueError("capacity must be positive")
        self.capacity = capacity
        self._entries: OrderedDict[Hashable, object] = OrderedDict()

    @staticmethod
    def key(pipeline: Hashable, function_constants: tuple[tuple[Hashable, object], ...] = ()) -> tuple:
        normalized = tuple(sorted(function_constants, key=lambda item: repr(item[0])))
        return pipeline, normalized

    def get(self, key: Hashable) -> object | None:
        if key not in self._entries:
            return None
        value = self._entries.pop(key)
        self._entries[key] = value
        return value

    def put(self, key: Hashable, pipeline: object) -> None:
        self._entries[key] = pipeline
        self._entries.move_to_end(key)
        while len(self._entries) > self.capacity:
            self._entries.popitem(last=False)


class SynchronizationEngine:
    STAGES = ("compute", "render", "blit")

    def plan(self, stages: Iterable[str]) -> dict[str, str | None]:
        plan: dict[str, str | None] = {}
        previous = None
        for stage in stages:
            if stage not in self.STAGES:
                raise ValueError(f"unknown stage: {stage}")
            plan[stage] = previous
            previous = stage
        return plan


class GPUScheduler:
    def __init__(self, group_threshold: int = 2):
        self.group_threshold = group_threshold

    def schedule(self, commands: Iterable[Command]) -> list[list[Command]]:
        commands = list(commands)
        if not commands:
            return []
        compatible: dict[tuple[Hashable, tuple[Hashable, ...]], list[Command]] = {}
        for command in commands:
            compatible.setdefault((command.pipeline, command.resources), []).append(command)
        groups = list(compatible.values())
        if len(commands) < self.group_threshold:
            return [[command] for command in commands]
        return [group for group in groups if len(group) >= 1]
