"""What a scan saw (F21): its readings, the nearest thing, and a map in text.

Angles are degrees from where the robot faced at the start, positive to the
left. Distances are from the ultrasonic sensor, which is at the robot's front,
so a thing is that much further from the robot's middle.
"""

from __future__ import annotations

import math
import statistics
from collections.abc import Sequence
from dataclasses import dataclass

from .protocol import MODE_SCAN, SCAN_RANGE_MM, ModeSample

WIDTH = 61  # characters; a line is about as high as two characters are wide
HEIGHT = 31


@dataclass
class Reading:
    angle_deg: int
    distance_mm: int | None  # None: no echo. SCAN_RANGE_MM: nothing in range


def readings(samples: Sequence[ModeSample]) -> list[Reading]:
    """The readings of one scan, without the second it stands still first."""
    return [Reading(s.angle_deg, s.distance_mm or None) for s in samples
            if s.mode == MODE_SCAN and s.phase > 1 and s.angle_deg is not None]


def nearest(found: Sequence[Reading]) -> Reading | None:
    """The nearest thing. A single false reading doesn't count: each distance is
    the median of three neighbours, and anything real fills several."""
    heard = [(r.angle_deg, r.distance_mm) for r in found if r.distance_mm is not None]
    smooth = [Reading(heard[i][0], round(statistics.median(d for _, d in heard[i - 1:i + 2])))
              for i in range(1, len(heard) - 1)]
    seen = [r for r in smooth if r.distance_mm is not None and r.distance_mm < SCAN_RANGE_MM]
    if not seen:
        return None
    least = min(r.distance_mm or 0 for r in seen)
    # A flat face reads about the same across the beam, so take the middle of it.
    same = [r for r in seen if (r.distance_mm or 0) <= least + 10]
    return same[len(same) // 2]


def direction(angle_deg: int) -> str:
    angle = (angle_deg + 180) % 360 - 180
    if abs(angle) <= 5:
        return "straight ahead"
    if abs(angle) >= 175:
        return "straight behind"
    return f"{abs(angle)} deg to the {'left' if angle > 0 else 'right'}"


def draw(found: Sequence[Reading]) -> str:
    """A map seen from above: ^ is the robot, facing up, and # what it heard."""
    points = [(r.angle_deg, r.distance_mm) for r in found
              if r.distance_mm is not None and r.distance_mm < SCAN_RANGE_MM]
    if not points:
        return ""
    middle_x, middle_y = WIDTH // 2, HEIGHT // 2
    mm_per_line = max(distance for _, distance in points) / middle_y
    grid = [[" "] * WIDTH for _ in range(HEIGHT)]
    for angle, distance in points:
        x = middle_x - round(2 * distance * math.sin(math.radians(angle)) / mm_per_line)
        y = middle_y - round(distance * math.cos(math.radians(angle)) / mm_per_line)
        grid[y][x] = "#"
    grid[middle_y][middle_x] = "^"
    return "\n".join(["".join(row).rstrip() for row in grid]
                     + [f"^ is the robot, facing up as it started. One line is {mm_per_line / 10:.0f} cm."])
