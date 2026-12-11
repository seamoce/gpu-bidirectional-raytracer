#!/usr/bin/env python3
"""Compare two binary PPM (P6) images: mean absolute difference per channel.

Used to check the Metal output against the CPU reference renderer, which runs
the same integrator with the same random streams. Exit code 1 if the mean
difference exceeds the threshold (in 0-255 units).
"""
import sys


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    tokens, pos = [], 0
    while len(tokens) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos)
            continue
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos])
    if tokens[0] != b"P6" or tokens[3] != b"255":
        raise ValueError(f"{path}: not an 8-bit binary PPM")
    width, height = int(tokens[1]), int(tokens[2])
    pixels = data[pos + 1:pos + 1 + width * height * 3]
    if width <= 0 or height <= 0 or len(pixels) != width * height * 3:
        raise ValueError(f"{path}: invalid dimensions or truncated pixel data")
    return width, height, pixels


def main():
    if len(sys.argv) not in (3, 4):
        print(f"usage: {sys.argv[0]} a.ppm b.ppm [max_mean_difference]", file=sys.stderr)
        return 2
    threshold = float(sys.argv[3]) if len(sys.argv) == 4 else 2.0
    wa, ha, a = read_ppm(sys.argv[1])
    wb, hb, b = read_ppm(sys.argv[2])
    if (wa, ha) != (wb, hb):
        print(f"size mismatch: {wa}x{ha} vs {wb}x{hb}")
        return 1
    mean = sum(abs(x - y) for x, y in zip(a, b)) / len(a)
    print(f"mean absolute difference: {mean:.3f} / 255 (threshold {threshold})")
    return 0 if mean <= threshold else 1


if __name__ == "__main__":
    sys.exit(main())
