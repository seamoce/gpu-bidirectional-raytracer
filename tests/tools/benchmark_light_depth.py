#!/usr/bin/env python3
"""Compare light-path depths at matched render-time targets, without dependencies."""

import argparse
import csv
import json
import math
import platform
import re
import subprocess
from pathlib import Path

from compare_images import read_ppm


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SCENES = ("cornell", "caustic", "cornell_2luci")
SEEDS = (1729, 7919)
REFERENCE_SEED = 65537
MAX_SPP = 1_000_000  # renderer CLI limit
RENDER_TIME = re.compile(r"rendered \d+x\d+ @ \d+ spp in (\d+(?:\.\d+)?)s")


def mse(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) / len(a)


def psnr(error):
    return 10 * math.log10(255**2 / error) if error > 0 else math.inf


def render(args, scene, depth, spp, seed, output):
    cmd = [str(args.renderer), "--headless", "--width", str(args.width),
           "--height", str(args.height), "--vpls", str(args.vpls),
           "--light-depth", str(depth), "--spp", str(spp), "--seed", str(seed),
           "--out", str(output), str(scene)]
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    match = RENDER_TIME.search(result.stderr)
    if result.returncode or not match:
        raise RuntimeError(f"Render failed or did not report time: {cmd}\n{result.stderr[-2000:]}")
    return float(match[1])


def load_pixels(args, path):
    width, height, pixels = read_ppm(path)
    if (width, height) != (args.width, args.height):
        raise ValueError(f"{path}: expected {args.width}x{args.height}, got {width}x{height}")
    return pixels


def calibrate(args, scene, depth, directory):
    # Measure long enough to make timing noise small, but not a full benchmark run.
    spp = 16
    pilot = directory / "pilot.ppm"
    while True:
        elapsed = render(args, scene, depth, spp, SEEDS[0], pilot)
        if elapsed >= 0.1 or spp >= 4096:
            break
        spp *= 2
    pilot.unlink()
    if elapsed <= 0:
        raise ValueError("Pilot render time was zero; increase the image size")
    return spp / elapsed


def run_scene(args, scene, directory):
    directory.mkdir()
    depths = sorted(set(args.depths))
    budgets = sorted(set(args.seconds))
    rates = {depth: calibrate(args, scene, depth, directory) for depth in depths}
    grid = [(depth, seconds, max(1, round(min(MAX_SPP, seconds * rates[depth]))))
            for depth in depths for seconds in budgets]
    reference_depth = depths[-1]
    reference_spp = min(MAX_SPP, max(args.reference_spp, 4 * max(spp for _, _, spp in grid)))
    reference_path = directory / "reference.ppm"
    print(f"\n{scene.name} (comparison image: depth {reference_depth}, {reference_spp} spp)", flush=True)
    render(args, scene, reference_depth, reference_spp, REFERENCE_SEED, reference_path)
    reference = load_pixels(args, reference_path)

    for depth, target, spp in grid:
        images, times = [], []
        for seed in SEEDS:
            path = directory / f"depth{depth}-target{target}s-seed{seed}.ppm"
            times.append(render(args, scene, depth, spp, seed, path))
            images.append(load_pixels(args, path))
        elapsed = sum(times) / len(times)
        # For two independent, equally sampled estimates, their difference has
        # twice the noise variance of either estimate (in the displayed pixels).
        noise = math.sqrt(mse(*images) / 2)
        score = psnr(sum(mse(image, reference) for image in images) / len(images))
        matched = all(abs(t / target - 1) <= 0.15 for t in times)
        note = "" if matched else " (outside target ±15%)"
        print(f"  depth {depth:2d}  {target:5.2f}s target  {elapsed:6.3f}s actual"
              f"  {spp:5d} spp  noise {noise:5.2f}/255  PSNR {score:5.2f} dB{note}", flush=True)
        yield dict(scene=str(scene), depth=depth, target_seconds=target,
                   seconds_seed_1=times[0], seconds_seed_2=times[1], mean_seconds=elapsed,
                   matched_budget=matched, spp=spp, noise_rmse=noise, reference_psnr_db=score,
                   reference_depth=reference_depth, reference_spp=reference_spp)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--renderer", type=Path, default=ROOT / "build/bdpt-cpu")
    parser.add_argument("--output-dir", type=Path, required=True, help="new or empty directory for images and CSV")
    parser.add_argument("--scene", type=Path, action="append", help="repeat to select scenes instead of the defaults")
    parser.add_argument("--depths", nargs="+", type=int, default=[1, 2, 4])
    parser.add_argument("--seconds", nargs="+", type=float, default=[0.25, 0.75], help="render-time targets in seconds")
    parser.add_argument("--width", type=int, default=96)
    parser.add_argument("--height", type=int, default=72)
    parser.add_argument("--vpls", type=int, default=4096)
    parser.add_argument("--reference-spp", type=int, default=1024, help="minimum samples for the comparison image")
    args = parser.parse_args()
    if any(not 1 <= d <= 64 for d in args.depths):
        parser.error("--depths must be between 1 and 64")
    if any(not math.isfinite(s) or s <= 0 for s in args.seconds):
        parser.error("--seconds must be finite and positive")
    if min(args.width, args.height, args.vpls, args.reference_spp) <= 0 or args.reference_spp > MAX_SPP:
        parser.error("dimensions, VPL count and reference SPP must be positive; reference SPP ≤ 1000000")
    args.renderer = args.renderer.resolve()
    if not args.renderer.is_file():
        parser.error(f"renderer not found: {args.renderer}")
    scenes = args.scene or [ROOT / f"assets/scenes/{name}.scn" for name in DEFAULT_SCENES]
    scenes = [p.resolve() for p in scenes]
    if any(not p.is_file() for p in scenes):
        parser.error("every --scene must name an existing file")
    if len({p.stem for p in scenes}) != len(scenes):
        parser.error("scene filenames must have distinct stems")
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("--output-dir must be empty")
    settings = {key: value for key, value in vars(args).items() if key != "scene"}
    settings.update(scenes=scenes, render_seeds=SEEDS, reference_seed=REFERENCE_SEED, platform=platform.platform())
    (output / "run.json").write_text(json.dumps(settings, indent=2, default=str) + "\n")

    rows = [row for scene in scenes for row in run_scene(args, scene, output / scene.stem)]
    with (output / "results.csv").open("w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    print(f"\nSaved images and results to {output}")


if __name__ == "__main__":
    main()
