#!/usr/bin/env python3
"""Compare two Metal builds at equal samples per pixel on the same scenes."""

import argparse
import csv
import json
import os
import platform
import re
import statistics
import subprocess
from pathlib import Path

from benchmark_light_depth import mse, psnr
from compare_images import read_ppm


ROOT = Path(__file__).resolve().parents[2]
SEEDS = (1729, 7919, 104729)
REFERENCE_SEED = 65537


def render(args, root, renderer, scene, spp, seed, output):
    # Metal compiles from source at startup. Always pin the matching source tree.
    command = [str(renderer), "--headless", "--width", str(args.width),
               "--height", str(args.height), "--depth", str(args.depth),
               "--light-depth", str(args.light_depth), "--vpls", str(args.vpls),
               "--spp", str(spp), "--seed", str(seed), "--out", str(output), str(scene)]
    result = subprocess.run(command, cwd=root, env={**os.environ, "RT_SOURCE_ROOT": str(root)},
                            capture_output=True, text=True, check=True)
    match = re.search(rf"rendered {args.width}x{args.height} @ {spp} spp in (\d+(?:\.\d+)?)s",
                      result.stderr)
    if not match:
        raise RuntimeError(f"Missing render-loop timing: {result.stderr}")
    width, height, pixels = read_ppm(output)
    if (width, height) != (args.width, args.height):
        raise ValueError(f"Unexpected image size in {output}: {width}x{height}")
    return float(match[1]), pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before-root", required=True, type=Path)
    parser.add_argument("--after-root", default=ROOT, type=Path)
    parser.add_argument("--before-renderer", type=Path, help="defaults to build/bdpt-metal under --before-root")
    parser.add_argument("--after-renderer", type=Path, help="defaults to build/bdpt-metal under --after-root")
    parser.add_argument("--output-dir", required=True, type=Path, help="new or empty directory for renders and CSV")
    parser.add_argument("--scene", required=True, action="append", type=Path, help="repeat for each scene")
    parser.add_argument("--width", type=int, default=640)
    parser.add_argument("--height", type=int, default=360)
    parser.add_argument("--depth", type=int, default=8)
    parser.add_argument("--light-depth", type=int, default=4)
    parser.add_argument("--vpls", type=int, default=4096)
    parser.add_argument("--spp", type=int, default=512)
    parser.add_argument("--reference-spp", type=int, default=8192)
    args = parser.parse_args()
    if min(args.width, args.height, args.depth, args.light_depth, args.vpls, args.spp) <= 0:
        parser.error("render settings must be positive")
    if not args.spp < args.reference_spp <= 1_000_000:
        parser.error("reference SPP must exceed --spp and be at most 1000000")
    if any(not p.is_file() for p in args.scene) or len({p.stem for p in args.scene}) != len(args.scene):
        parser.error("every --scene must name an existing file with a distinct stem")
    builds = {}
    for variant in ("before", "after"):
        root = getattr(args, f"{variant}_root").resolve()
        renderer = (getattr(args, f"{variant}_renderer") or root / "build/bdpt-metal").resolve()
        if not (root / "src/backends/metal/shaders/path_tracer.metal").is_file() or not renderer.is_file():
            parser.error(f"missing shader sources or renderer for {variant}: {root}, {renderer}")
        builds[variant] = root, renderer
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("--output-dir must be empty")
    settings = {**vars(args), "builds": builds, "seeds": SEEDS, "reference_seed": REFERENCE_SEED,
                "platform": platform.platform()}
    (output / "run.json").write_text(json.dumps(settings, indent=2, default=str) + "\n")

    rows = []
    for path in args.scene:
        scene = path.resolve()
        directory = output / scene.stem
        directory.mkdir()
        # Exercise both pipelines first, and alternate the order of the measured runs.
        for variant, build in builds.items():
            pilot = directory / f"warmup-{variant}.ppm"
            render(args, *build, scene, 32, SEEDS[0], pilot)
            pilot.unlink()
        samples = []
        for i, seed in enumerate(SEEDS):
            for variant in ("before", "after") if i % 2 == 0 else ("after", "before"):
                image = directory / f"{variant}-{seed}.ppm"
                elapsed, pixels = render(args, *builds[variant], scene, args.spp, seed, image)
                samples.append((variant, seed, elapsed, pixels))
        _, reference = render(args, *builds["after"], scene, args.reference_spp, REFERENCE_SEED,
                              directory / "reference.ppm")
        for variant in builds:
            runs = []
            for version, seed, elapsed, pixels in samples:
                if version == variant:
                    row = dict(scene=scene.stem, variant=variant, seed=seed, seconds=elapsed,
                               psnr_db=psnr(mse(pixels, reference)))
                    runs.append(row)
                    rows.append(row)
            seconds = statistics.median(r["seconds"] for r in runs)
            score = statistics.median(r["psnr_db"] for r in runs)
            print(f"{scene.stem:20} {variant:6}  {seconds:.3f}s  {score:.2f} dB (medians)", flush=True)

    with (output / "results.csv").open("w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=rows[0].keys(), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


if __name__ == "__main__":
    main()
