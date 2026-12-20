"""Deterministic CPU reference for small, opaque 8-bit luma fixtures."""

from dataclasses import dataclass
import math


@dataclass(frozen=True)
class Plane:
    width: int
    height: int
    pixels: bytes

    def __post_init__(self):
        if min(self.width, self.height) < 1 or len(self.pixels) != self.width * self.height:
            raise ValueError("invalid luma plane dimensions")

    def at(self, x, y):
        x = min(self.width - 1, max(0, x))
        y = min(self.height - 1, max(0, y))
        return self.pixels[y * self.width + x]

    def half(self):
        width, height = (self.width + 1) // 2, (self.height + 1) // 2
        return Plane(width, height, bytes(
            (sum(self.at(2 * x + dx, 2 * y + dy) for dx, dy in
                 ((0, 0), (1, 0), (0, 1), (1, 1))) + 2) // 4
            for y in range(height) for x in range(width)
        ))

    def sample(self, x, y):
        ix, iy = math.floor(x), math.floor(y)
        fx, fy = x - ix, y - iy
        a = (1 - fx) * self.at(ix, iy) + fx * self.at(ix + 1, iy)
        b = (1 - fx) * self.at(ix, iy + 1) + fx * self.at(ix + 1, iy + 1)
        return (1 - fy) * a + fy * b


@dataclass(frozen=True)
class Vector:
    dx: float
    dy: float
    residual: float
    confidence: float


@dataclass(frozen=True)
class Field:
    columns: int
    rows: int
    block: int
    vectors: tuple

    def at(self, x, y):
        bx = min(self.columns - 1, max(0, math.floor(x / self.block)))
        by = min(self.rows - 1, max(0, math.floor(y / self.block)))
        return self.vectors[by * self.columns + bx]


def _refinement(left, middle, right):
    curvature = left + right - 2 * middle
    return max(-0.5, min(0.5, 0.5 * (left - right) / curvature)) if curvature > 0 else 0.0


def estimate(source, target, *, block=8, levels=3, radius=2):
    """Return displacement from source to target, in full-resolution pixels."""
    if (source.width, source.height) != (target.width, target.height):
        raise ValueError("flow inputs must have equal dimensions")
    if not (4 <= block <= 32 and 1 <= levels <= 5 and 1 <= radius <= 8):
        raise ValueError("unsupported block size, pyramid depth or search radius")

    pyramid = [(source, target)]
    while len(pyramid) < levels and min(pyramid[-1][0].width, pyramid[-1][0].height) >= 2 * block:
        a, b = pyramid[-1]
        pyramid.append((a.half(), b.half()))

    parent = None
    for level in reversed(range(len(pyramid))):
        a, b = pyramid[level]
        columns = (a.width + block - 1) // block
        rows = (a.height + block - 1) // block
        vectors = []
        for by in range(rows):
            for bx in range(columns):
                x, y = bx * block, by * block
                prior = parent.at((x + block / 2) / 2, (y + block / 2) / 2) if parent else None
                px, py = (round(2 * prior.dx), round(2 * prior.dy)) if prior else (0, 0)
                samples = [(i, j, a.at(i, j))
                           for j in range(y, min(y + block, a.height))
                           for i in range(x, min(x + block, a.width))]

                def cost(dx, dy):
                    return sum(abs(value - b.at(i + dx, j + dy))
                               for i, j, value in samples) / len(samples)

                candidates = [
                    (cost(dx, dy), abs(dx - px) + abs(dy - py), abs(dx) + abs(dy), dx, dy)
                    for dy in range(py - radius, py + radius + 1)
                    for dx in range(px - radius, px + radius + 1)
                ]
                candidates.sort()
                best, _, _, dx, dy = candidates[0]
                alternative = candidates[1][0]
                confidence = (alternative - best) / max(1.0, alternative)
                sub_x = sub_y = 0.0
                if level == 0 and best > 0 and confidence > 0:
                    sub_x = _refinement(cost(dx - 1, dy), best, cost(dx + 1, dy))
                    sub_y = _refinement(cost(dx, dy - 1), best, cost(dx, dy + 1))
                vectors.append(Vector(dx + sub_x, dy + sub_y, best, confidence))
        parent = Field(columns, rows, block, tuple(vectors))
    return parent


def scene_cut(forward, reverse, *, residual=42.0):
    """Fallback signal for strong cuts on 8-bit luma. Threshold is uncalibrated."""
    return all(sum(v.residual > residual for v in field.vectors) > 0.8 * len(field.vectors)
               for field in (forward, reverse))


def interpolate(first, second, forward, reverse, time):
    """Inverse warp with forward/backward checks and a nearer-frame fallback."""
    if not 0 <= time <= 1 or (first.width, first.height) != (second.width, second.height):
        raise ValueError("invalid interpolation time or dimensions")
    for field in (forward, reverse):
        if (field.columns != (first.width + field.block - 1) // field.block
                or field.rows != (first.height + field.block - 1) // field.block
                or len(field.vectors) != field.columns * field.rows):
            raise ValueError("invalid flow field dimensions")
    if time == 0 or time == 1 or scene_cut(forward, reverse):
        return first if time < 0.5 else second

    def warp(image, outbound, inbound, x, y, fraction):
        vx, vy = x, y
        for _ in range(2):
            vector = outbound.at(vx, vy)
            vx, vy = x - fraction * vector.dx, y - fraction * vector.dy
        vector = outbound.at(vx, vy)
        tx, ty = vx + vector.dx, vy + vector.dy
        if not (0 <= vx <= image.width - 1 and 0 <= vy <= image.height - 1
                and 0 <= tx <= image.width - 1 and 0 <= ty <= image.height - 1):
            return None
        back = inbound.at(tx, ty)
        mismatch = math.hypot(vector.dx + back.dx, vector.dy + back.dy)
        if mismatch > 1.5 or vector.residual > 32:
            return None
        return image.sample(vx, vy)

    result = bytearray()
    for y in range(first.height):
        for x in range(first.width):
            a = warp(first, forward, reverse, x, y, time)
            b = warp(second, reverse, forward, x, y, 1 - time)
            if a is None and b is None:
                sample = first.at(x, y) if time < 0.5 else second.at(x, y)
            elif a is None:
                sample = b
            elif b is None:
                sample = a
            else:
                sample = (1 - time) * a + time * b
            result.append(round(sample))
    return Plane(first.width, first.height, bytes(result))
