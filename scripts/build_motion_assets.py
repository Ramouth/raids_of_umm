#!/usr/bin/env python3
"""Extract standing unit references and convert 4x4 motion sheets into Godot .png + .tres resources."""

from __future__ import annotations

import argparse
import json
import math
import statistics
from collections import Counter, deque
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
BATTLE_DIR = ROOT / "godot" / "themes" / "battle"
MOTION_DIR = BATTLE_DIR / "motion"
TARGET_SIZE = 1254

# Mirror of godot/scripts/battle_art.gd sheets & regions for reference extraction.
SHEETS = {
    "clans": (
        [
            "horn_call", "levy_spearman",
            "desert_archer", "armoured_warrior", "rider_archer", "rider_knight",
            "shariw_scout", "scorpion_rider", "dune_stalker", "tomb_mummy",
        ],
        [
            [632, 310, 290, 311], [941, 311, 313, 310],
            [0, 621, 301, 317], [301, 621, 315, 317], [618, 621, 309, 317], [931, 621, 323, 317],
            [0, 941, 300, 313], [300, 941, 321, 313], [625, 941, 312, 313], [937, 941, 317, 313],
        ],
    ),
    "giants": (
        [
            "wind_djinn", "storm_caller", "pharaoh_lich", "symmachy_defender",
            "symmachy_booster", "hill_giant", "giant_slinger", "giant_mauler",
            "giant_guard", "frost_giant", "giantkin_keeper", "giantkin_breaker",
            "reed_poler", "reed_hunter", "reed_weaver", "reed_bow",
        ],
        [
            [0, 0, 314, 311], [314, 0, 313, 311], [627, 0, 313, 311], [940, 0, 314, 311],
            [0, 311, 314, 315], [314, 311, 313, 315], [627, 311, 313, 315], [940, 311, 314, 315],
            [0, 626, 314, 314], [314, 626, 313, 314], [627, 626, 313, 314], [940, 626, 314, 314],
            [0, 940, 314, 314], [314, 940, 313, 314], [627, 940, 313, 314], [940, 940, 314, 314],
        ],
    ),
    "brood": (
        [
            "reed_pilot", "reedfolk_pilot", "reedfolk_weaver", "vein_grub",
            "vein_spitter", "vein_feeder", "vein_caller", "vein_hunter",
            "below_hunter", "below_caller", "skeleton_warrior", "sand_scorpion",
            "ancient_guardian", "sand_wraith", "ancient_treant", "ushari",
        ],
        [
            [0, 0, 315, 312], [315, 0, 312, 312], [627, 0, 309, 312], [936, 0, 318, 312],
            [0, 313, 314, 295], [314, 313, 313, 300], [627, 313, 288, 300], [915, 313, 339, 300],
            [0, 614, 300, 297], [300, 614, 334, 297], [634, 614, 305, 297], [939, 614, 315, 297],
            [0, 911, 309, 343], [309, 911, 303, 343], [612, 911, 328, 343], [940, 911, 314, 343],
        ],
    ),
}

# Per-unit motion specification (faction, base travel/foot timings, attack/hit config).
UNIT_SPECS = {
    # Giantkin (7)
    "hill_giant":       {"faction": "giantkin", "sec": 0.27, "cyc": 0.72, "windup": 0.26, "recovery": 0.22, "hit": 0.36, "slash": False},
    "giant_slinger":    {"faction": "giantkin", "sec": 0.28, "cyc": 0.74, "windup": 0.28, "recovery": 0.22, "hit": 0.34, "slash": False, "projectile": "stone", "release": (26, -34)},
    "giant_mauler":     {"faction": "giantkin", "sec": 0.28, "cyc": 0.74, "windup": 0.29, "recovery": 0.23, "hit": 0.36, "slash": False},
    "giant_guard":      {"faction": "giantkin", "sec": 0.29, "cyc": 0.76, "windup": 0.24, "recovery": 0.21, "hit": 0.35, "slash": True},
    "frost_giant":      {"faction": "giantkin", "sec": 0.28, "cyc": 0.74, "windup": 0.27, "recovery": 0.22, "hit": 0.36, "slash": True},
    "giantkin_keeper":  {"faction": "giantkin", "sec": 0.28, "cyc": 0.74, "windup": 0.25, "recovery": 0.21, "hit": 0.34, "slash": False},
    "giantkin_breaker": {"faction": "giantkin", "sec": 0.26, "cyc": 0.70, "windup": 0.24, "recovery": 0.20, "hit": 0.34, "slash": False},
    # Reedfolk (7)
    "reed_poler":       {"faction": "reedfolk", "sec": 0.22, "cyc": 0.54, "windup": 0.21, "recovery": 0.17, "hit": 0.30, "slash": False},
    "reed_hunter":      {"faction": "reedfolk", "sec": 0.21, "cyc": 0.52, "windup": 0.23, "recovery": 0.18, "hit": 0.29, "slash": False, "projectile": "arrow", "release": (28, -32)},
    "reed_weaver":      {"faction": "reedfolk", "sec": 0.23, "cyc": 0.58, "windup": 0.23, "recovery": 0.19, "hit": 0.31, "slash": False, "projectile": "orb", "release": (26, -30)},
    "reed_bow":         {"faction": "reedfolk", "sec": 0.22, "cyc": 0.54, "windup": 0.25, "recovery": 0.18, "hit": 0.29, "slash": False, "projectile": "arrow", "release": (30, -32)},
    "reed_pilot":       {"faction": "reedfolk", "sec": 0.21, "cyc": 0.52, "windup": 0.21, "recovery": 0.18, "hit": 0.30, "slash": False},
    "reedfolk_pilot":   {"faction": "reedfolk", "sec": 0.22, "cyc": 0.56, "windup": 0.21, "recovery": 0.18, "hit": 0.30, "slash": True},
    "reedfolk_weaver":  {"faction": "reedfolk", "sec": 0.24, "cyc": 0.60, "windup": 0.24, "recovery": 0.19, "hit": 0.31, "slash": False, "projectile": "orb", "release": (26, -34)},
    # The Veined / Below (7)
    "vein_grub":        {"faction": "below", "sec": 0.24, "cyc": 0.58, "windup": 0.20, "recovery": 0.18, "hit": 0.28, "slash": False},
    "vein_spitter":     {"faction": "below", "sec": 0.23, "cyc": 0.56, "windup": 0.24, "recovery": 0.19, "hit": 0.30, "slash": False, "projectile": "orb", "release": (28, -22)},
    "vein_feeder":      {"faction": "below", "sec": 0.21, "cyc": 0.52, "windup": 0.19, "recovery": 0.17, "hit": 0.29, "slash": True},
    "vein_caller":      {"faction": "below", "sec": 0.25, "cyc": 0.64, "windup": 0.24, "recovery": 0.20, "hit": 0.32, "slash": False, "projectile": "orb", "release": (26, -34)},
    "vein_hunter":      {"faction": "below", "sec": 0.20, "cyc": 0.50, "windup": 0.20, "recovery": 0.18, "hit": 0.31, "slash": False},
    "below_hunter":     {"faction": "below", "sec": 0.21, "cyc": 0.52, "windup": 0.20, "recovery": 0.17, "hit": 0.29, "slash": True},
    "below_caller":     {"faction": "below", "sec": 0.24, "cyc": 0.62, "windup": 0.24, "recovery": 0.19, "hit": 0.31, "slash": False, "projectile": "orb", "release": (26, -34)},
    # Tomb Courts / Symmachy (7 full-crew + 7 extended)
    "levy_spearman":     {"faction": "symmachy", "sec": 0.23, "cyc": 0.58, "windup": 0.20, "recovery": 0.17, "hit": 0.30, "slash": True},
    "desert_archer":     {"faction": "symmachy", "sec": 0.23, "cyc": 0.58, "windup": 0.25, "recovery": 0.19, "hit": 0.30, "slash": False, "projectile": "arrow", "release": (30, -32)},
    "tomb_mummy":        {"faction": "symmachy", "sec": 0.27, "cyc": 0.70, "windup": 0.24, "recovery": 0.20, "hit": 0.34, "slash": False},
    "scorpion_rider":    {"faction": "symmachy", "sec": 0.21, "cyc": 0.50, "windup": 0.21, "recovery": 0.18, "hit": 0.33, "slash": True},
    "wind_djinn":        {"faction": "symmachy", "sec": 0.20, "cyc": 0.54, "windup": 0.21, "recovery": 0.18, "hit": 0.30, "slash": False, "projectile": "orb", "release": (28, -28)},
    "symmachy_defender": {"faction": "symmachy", "sec": 0.25, "cyc": 0.64, "windup": 0.22, "recovery": 0.19, "hit": 0.32, "slash": True},
    "symmachy_booster":  {"faction": "symmachy", "sec": 0.24, "cyc": 0.62, "windup": 0.23, "recovery": 0.19, "hit": 0.31, "slash": False},
    # Extended Tomb Courts / Symmachy roster
    "dune_stalker":      {"faction": "symmachy", "sec": 0.20, "cyc": 0.50, "windup": 0.19, "recovery": 0.16, "hit": 0.28, "slash": True, "projectile": "arrow", "release": (26, -28)},
    "storm_caller":      {"faction": "symmachy", "sec": 0.24, "cyc": 0.62, "windup": 0.24, "recovery": 0.20, "hit": 0.32, "slash": False, "projectile": "orb", "release": (26, -34)},
    "pharaoh_lich":      {"faction": "symmachy", "sec": 0.24, "cyc": 0.64, "windup": 0.25, "recovery": 0.20, "hit": 0.32, "slash": False, "projectile": "orb", "release": (26, -36)},
    "armoured_warrior":  {"faction": "symmachy", "sec": 0.26, "cyc": 0.66, "windup": 0.22, "recovery": 0.18, "hit": 0.32, "slash": True},
    "rider_archer":      {"faction": "symmachy", "sec": 0.20, "cyc": 0.48, "windup": 0.23, "recovery": 0.18, "hit": 0.34, "slash": False, "projectile": "arrow", "release": (28, -36)},
    "rider_knight":      {"faction": "symmachy", "sec": 0.19, "cyc": 0.48, "windup": 0.21, "recovery": 0.19, "hit": 0.36, "slash": True},
    "shariw_scout":      {"faction": "symmachy", "sec": 0.21, "cyc": 0.52, "windup": 0.22, "recovery": 0.17, "hit": 0.29, "slash": False, "projectile": "arrow", "release": (28, -32)},
}


def extract_refs(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    count = 0
    for sheet_name, (ids, regions) in SHEETS.items():
        img = Image.open(BATTLE_DIR / f"{sheet_name}.png").convert("RGBA")
        for uid, (x, y, w, h) in zip(ids, regions):
            if uid not in UNIT_SPECS:
                continue
            crop = img.crop((x, y, x + w, y + h))
            # Composite over clean white for reference clarity
            bg = Image.new("RGBA", crop.size, (255, 255, 255, 255))
            bg.alpha_composite(crop)
            bg.convert("RGB").save(out_dir / f"{uid}.png")
            count += 1
    print(f"Extracted {count} standing reference portraits to {out_dir}")


def remove_white_bg_cell(cell: Image.Image, tolerance: int = 34, interior_tol: int = 16) -> Image.Image:
    """Cleanly remove solid light background from a single pose cell without eating interior highlights."""
    im = cell.convert("RGBA")
    w, h = im.size
    px = im.load()

    # Sample border pixels to find exact background tone.
    border_samples = []
    for x in range(w):
        border_samples.append(px[x, 0][:3])
        border_samples.append(px[x, h - 1][:3])
    for y in range(h):
        border_samples.append(px[0, y][:3])
        border_samples.append(px[w - 1, y][:3])
    # Quantize slightly to find dominant light background.
    buckets = Counter((r // 4 * 4, g // 4 * 4, b // 4 * 4) for r, g, b in border_samples if r > 200 and g > 200 and b > 200)
    bg = buckets.most_common(1)[0][0] if buckets else (255, 255, 255)

    def dist(rgb: tuple[int, int, int]) -> float:
        return max(abs(rgb[0] - bg[0]), abs(rgb[1] - bg[1]), abs(rgb[2] - bg[2]))

    # 1. Flood-fill from all 4 cell borders.
    visited = bytearray(w * h)
    q: deque[tuple[int, int]] = deque()
    for x in range(w):
        for y in (0, h - 1):
            if dist(px[x, y][:3]) <= tolerance:
                visited[y * w + x] = 1
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not visited[y * w + x] and dist(px[x, y][:3]) <= tolerance:
                visited[y * w + x] = 1
                q.append((x, y))

    while q:
        x, y = q.popleft()
        px[x, y] = (0, 0, 0, 0)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < w and 0 <= ny < h:
                idx = ny * w + nx
                if not visited[idx] and dist(px[nx, ny][:3]) <= tolerance:
                    visited[idx] = 1
                    q.append((nx, ny))

    # 2. Knock out trapped near-pure-white holes (e.g. between legs/arms) with strict tolerance.
    seen_hole = bytearray(w * h)
    for y in range(1, h - 1):
        for x in range(1, w - 1):
            idx = y * w + x
            if visited[idx] or seen_hole[idx]:
                continue
            r, g, b, a = px[x, y]
            if a > 0 and dist((r, g, b)) <= interior_tol and min(r, g, b) >= 238:
                comp = []
                hq = deque([(x, y)])
                seen_hole[idx] = 1
                while hq:
                    cx, cy = hq.popleft()
                    comp.append((cx, cy))
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < w and 0 <= ny < h:
                            nidx = ny * w + nx
                            if not visited[nidx] and not seen_hole[nidx]:
                                nr, ng, nb, na = px[nx, ny]
                                if na > 0 and dist((nr, ng, nb)) <= interior_tol and min(nr, ng, nb) >= 235:
                                    seen_hole[nidx] = 1
                                    hq.append((nx, ny))
                # Only clear substantial pure-white pockets (>= 35 px) so specular highlights stay intact.
                if len(comp) >= 35:
                    for cx, cy in comp:
                        px[cx, cy] = (0, 0, 0, 0)
                        visited[cy * w + cx] = 1

    # 3. Soft fringe pass on 1-px border adjacent to transparency: feather light halo pixels.
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            near_clear = False
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and px[nx, ny][3] == 0:
                    near_clear = True
                    break
            if near_clear:
                d = dist((r, g, b))
                if d < 58 and min(r, g, b) > 190:
                    new_a = int(a * max(0.0, min(1.0, (d - 16.0) / 42.0)))
                    if new_a < 24:
                        px[x, y] = (0, 0, 0, 0)
                    else:
                        # Un-premultiply against white background to remove light fringe.
                        fa = new_a / 255.0
                        ur = max(0, min(255, int((r - bg[0] * (1.0 - fa)) / fa)))
                        ug = max(0, min(255, int((g - bg[1] * (1.0 - fa)) / fa)))
                        ub = max(0, min(255, int((b - bg[2] * (1.0 - fa)) / fa)))
                        px[x, y] = (ur, ug, ub, new_a)

    return im


def clean_components(im: Image.Image) -> Image.Image:
    """Discard faint alpha noise and isolated flecks before measuring a pose."""
    im.putalpha(im.getchannel("A").point(lambda a: a if a >= 24 else 0))
    w, h = im.size
    px = im.load()
    # 4. Drop isolated tiny noise specks (< 25 opaque pixels) so bounding boxes stay tight.
    comp_seen = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            idx = y * w + x
            if comp_seen[idx] or px[x, y][3] == 0:
                continue
            comp = []
            cq = deque([(x, y)])
            comp_seen[idx] = 1
            while cq:
                cx, cy = cq.popleft()
                comp.append((cx, cy))
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = cx + dx, cy + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        nidx = ny * w + nx
                        if not comp_seen[nidx] and px[nx, ny][3] > 0:
                            comp_seen[nidx] = 1
                            cq.append((nx, ny))
            if len(comp) < 25:
                for cx, cy in comp:
                    px[cx, cy] = (0, 0, 0, 0)

    return im


def gutters(alpha: Image.Image) -> list[int]:
    """Find horizontal separators near quarter marks, allowing uneven row spacing."""
    w, h = alpha.size
    projection = alpha.resize((1, h), Image.Resampling.BOX)
    cuts = [0]
    for quarter in (1, 2, 3):
        centre = round(h * quarter / 4)
        radius = h // 22
        def score(y: int) -> tuple[int, int]:
            return (sum(projection.getpixel((0, y + dy)) for dy in range(-2, 3)), abs(y - centre))
        cuts.append(min(range(centre - radius, centre + radius), key=score))
    return cuts + [h]


def process_sheet(unit_id: str, raw_path: Path) -> None:
    if unit_id not in UNIT_SPECS:
        raise ValueError(f"Unknown unit_id: {unit_id}")
    spec = UNIT_SPECS[unit_id]
    raw = Image.open(raw_path).convert("RGBA")
    if raw.size != (TARGET_SIZE, TARGET_SIZE):
        raw = raw.resize((TARGET_SIZE, TARGET_SIZE), Image.Resampling.LANCZOS)

    out = Image.new("RGBA", (TARGET_SIZE, TARGET_SIZE), (0, 0, 0, 0))
    regions: list[tuple[int, int, int, int]] = []
    # Some RGBA exports still have a light matte. Key it once across the
    # whole atlas before locating gutters so an off-centre pose stays intact.
    border = raw.getchannel("A").crop((0, 0, TARGET_SIZE, 4))
    if sum(border.histogram()[32:]) > border.width * border.height // 2:
        raw = remove_white_bg_cell(raw)
    elif sum(raw.getchannel("A").histogram()[32:180]) > TARGET_SIZE ** 2 * 0.1:
        # A partially erased light backdrop can leave a broad translucent halo.
        # Flatten that matte before keying so invisible RGB cannot block the fill.
        matte = Image.new("RGBA", raw.size, "white")
        matte.alpha_composite(raw)
        raw = remove_white_bg_cell(matte, tolerance=42, interior_tol=32)
    alpha = raw.getchannel("A")
    rows = gutters(alpha)
    for row, (y0, y1) in enumerate(zip(rows, rows[1:])):
        band = alpha.crop((0, y0, TARGET_SIZE, y1))
        cols = gutters(band.transpose(Image.Transpose.TRANSPOSE))
        for col, (x0, x1) in enumerate(zip(cols, cols[1:])):
            cleaned = clean_components(raw.crop((x0, y0, x1, y1)))
            out.paste(cleaned, (x0, y0))
            bbox = cleaned.getbbox()
            if bbox is None:
                raise RuntimeError(f"{unit_id} cell ({row},{col}) is empty after background removal!")
            bx0, by0, bx1, by1 = bbox
            regions.append((x0 + bx0, y0 + by0, bx1 - bx0, by1 - by0))

    MOTION_DIR.mkdir(parents=True, exist_ok=True)
    png_out = MOTION_DIR / f"{unit_id}.png"
    out.save(png_out)

    walk_heights = [regions[i][3] for i in range(8)]
    walk_widths = [regions[i][2] for i in range(8)]
    ref_h = float(round(statistics.median(walk_heights)))
    med_w = statistics.median(walk_widths)
    # Low crawling bodies and mounts must fit the same hex as their portraits.
    ref_h = max(ref_h, round(med_w))

    # Auto-align wide forward-extended attack poses (frame 10, 11) so feet/torso stay planted.
    offsets: dict[int, tuple[int, int]] = {}
    if unit_id in ("rider_knight", "rider_archer"):
        offsets.update({2: (0, -20), 6: (0, -20)})
    if unit_id == "wind_djinn":
        offsets.update({i: (0, y) for i, y in enumerate([-3, -9, -15, -9] * 2)})
    for idx in (10, 11):
        extra = int(round((regions[idx][2] - med_w) * 0.42))
        if extra >= 8:
            offsets[idx] = (extra, 0)

    regions_str = ", ".join(f"Rect2i({x}, {y}, {w}, {h})" for x, y, w, h in regions)
    lines = [
        '[gd_resource type="Resource" load_steps=3 format=3]',
        "",
        '[ext_resource type="Script" path="res://scripts/battle_motion.gd" id="1"]',
        f'[ext_resource type="Texture2D" path="res://themes/battle/motion/{unit_id}.png" id="2"]',
        "",
        "[resource]",
        'script = ExtResource("1")',
        f'faction = "{spec["faction"]}"',
        'sheet = ExtResource("2")',
        f"regions = Array[Rect2i]([{regions_str}])",
    ]
    if offsets:
        off_str = ", ".join(f"{k}: Vector2({vx}, {vy})" for k, (vx, vy) in sorted(offsets.items()))
        lines.append(f"pose_offsets = {{{off_str}}}")
    lines.extend([
        f"reference_height = {ref_h:.1f}",
        f'seconds_per_hex = {spec["sec"]:.3f}',
        f'walk_cycle_seconds = {spec["cyc"]:.3f}',
        f'windup = {spec["windup"]:.2f}',
        f'recovery = {spec["recovery"]:.2f}',
        f'hit_seconds = {spec["hit"]:.2f}',
    ])
    if not spec.get("slash", True):
        lines.append("slash = false")
    if "projectile" in spec:
        lines.append(f'projectile = "{spec["projectile"]}"')
    if "release" in spec:
        rx, ry = spec["release"]
        lines.append(f"release = Vector2({rx}, {ry})")

    tres_out = MOTION_DIR / f"{unit_id}.tres"
    tres_out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Built {unit_id}: ref_h={ref_h:.0f}, offsets={offsets}, regions=16 -> {tres_out.relative_to(ROOT)}")


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)
    p_ext = sub.add_parser("extract-refs")
    p_ext.add_argument("out_dir", type=Path)
    p_proc = sub.add_parser("process")
    p_proc.add_argument("unit_id")
    p_proc.add_argument("raw_png", type=Path)
    p_batch = sub.add_parser("process-dir")
    p_batch.add_argument("raw_dir", type=Path)
    args = parser.parse_args()

    if args.cmd == "extract-refs":
        extract_refs(args.out_dir)
    elif args.cmd == "process":
        process_sheet(args.unit_id, args.raw_png)
    elif args.cmd == "process-dir":
        for p in sorted(args.raw_dir.glob("*.png")):
            uid = p.stem
            if uid in UNIT_SPECS:
                process_sheet(uid, p)


if __name__ == "__main__":
    main()
