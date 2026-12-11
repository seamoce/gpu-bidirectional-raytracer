# bdpt — GPU Bidirectional Ray Tracer

A bidirectional path tracer written in C with three interchangeable backends: **Metal** (macOS), **CUDA** (NVIDIA)
and a **CPU** reference renderer that runs anywhere. All three run the same light transport code, so they
produce the same image for the same seed.

![Sample Render](https://raw.githubusercontent.com/sim186/gpu_bidirectional_raytracer/master/assets/images/path.png)

> **The theory is documented.** This repository started as my 2013 master's thesis at the
> University of Naples "Federico II". The English edition --- translated, re-typeset in LaTeX,
> with every diagram redrawn in TikZ --- lives in [`docs/thesis/`](docs/thesis), and the built
> PDF is [`docs/thesis/thesis.pdf`](docs/thesis/thesis.pdf). Appendix A maps each algorithm in
> the text onto the file that implements it today.

## Features

- **Bidirectional path tracing**: light paths deposit virtual point lights; camera paths gather them together with direct light from the area lights
- **One integrator, three backends**: `src/kernel/` compiles unchanged as C, C++, Metal Shading Language and CUDA
- **Materials**: diffuse, mirror, glass (Fresnel), spherical area lights
- **Interactive Metal app** with camera and object controls, plus headless rendering on every backend
- **Unit tested**: 51 tests, no GPU needed (`make test`)
- **Scene files**: `.scn` text format, 24 sample scenes

## Project Structure

```
src/
├── kernel/              shared rendering code: C99 / C++14 / Metal / CUDA (header-only)
│   ├── rt_platform.h      per-language qualifiers, math, types
│   ├── rt_vec3.h          vector math
│   ├── rt_rng.h           PCG random streams (per pixel / per frame)
│   ├── rt_geometry.h      rays, spheres, intersection
│   ├── rt_sampling.h      sphere / cosine-hemisphere sampling
│   ├── rt_scattering.h    diffuse, mirror and glass materials
│   ├── rt_camera.h        pinhole camera
│   ├── rt_film.h          accumulation, gamma, pixel packing
│   ├── rt_integrator.h    light pass + camera pass
│   └── rt_kernel.h        umbrella header
├── host/                backend-independent host code (C, no GPU or window code)
│   ├── scene.c            scene model
│   ├── scene_loader.c     .scn parser, built-in Cornell box
│   ├── camera_rig.c       camera movement
│   ├── render_config.c    render parameters -> kernel constants
│   ├── cli_options.c      command line parsing
│   └── image_writer.c     PPM output
├── backends/            one directory per compute API, same shape in each
│   ├── cpu/               cpu_path_tracer.c (OpenMP)
│   ├── metal/             metal_path_tracer.m, shader_compiler.m, shaders/path_tracer.metal
│   └── cuda/              cuda_path_tracer.cu, path_tracer_kernels.cu
└── apps/                executables: argument handling, wiring, UI
    ├── common/            start-up and reporting shared by all apps
    ├── cli/               -> build/bdpt-cpu
    ├── macos/             -> build/bdpt-metal (window + headless)
    └── cuda/              -> build/bdpt-cuda  (headless)
tests/
├── unit/                test_<module>.c for every module, test_main.c runner
├── tools/               compare_images.py (GPU vs CPU reference)
└── run_tests.sh         repository sanity checks
assets/scenes/           .scn files
```

Dependencies point one way: `apps` → `backends` → `host` → `kernel`.

## Prerequisites

| Target | Needs |
|--------|-------|
| `bdpt-cpu`, tests | a C11 compiler (GCC or Clang); OpenMP optional |
| `bdpt-metal` | macOS 11+, Xcode Command Line Tools (`xcode-select --install`); full Xcode only for `make metal-shaders` |
| `bdpt-cuda` | CUDA Toolkit 11+ (`nvcc`) and an NVIDIA GPU (default target `sm_70`, override with `NVCC_ARCH`) |

## Building

```bash
make            # everything this machine supports (CPU + tests; Metal on macOS; CUDA if nvcc is found)
make test       # unit tests
make cpu        # build/bdpt-cpu
make metal      # build/bdpt-metal
make cuda       # build/bdpt-cuda      e.g. make cuda NVCC_ARCH=-arch=sm_86
make clean
```

## Usage

```bash
./build/bdpt-metal                                    # interactive window, built-in Cornell box
./build/bdpt-metal assets/scenes/cornell_glass.scn    # interactive window, scene file
./build/bdpt-metal --headless --spp 512 -o out.ppm assets/scenes/caustic.scn
./build/bdpt-cuda  --spp 512 -o out.ppm assets/scenes/caustic.scn
./build/bdpt-cpu   --spp 64  -o out.ppm assets/scenes/caustic.scn
```

All three accept `--width`, `--height`, `--spp`, `--seed`, `--vpls`, `--depth`, `--light-depth`, `--out`,
`--help`, and the original form `<width> <height> <scene>`. Run `bdpt-metal` from the repository root
(shaders are compiled from source at start-up) or set `RT_SOURCE_ROOT`.

With the same seed every backend traces the same random paths, so the CPU image is a reference for the
GPUs: `python3 tests/tools/compare_images.py cpu.ppm gpu.ppm`.

### Interactive Controls (Metal)

- **Arrow keys**: rotate the camera
- **W / S, A / D**: move forward / back, left / right
- **R / F**: move up / down
- **PageUp / PageDown**: move the camera target up / down
- **+ / -**: select next / previous sphere; **4 6 / 8 2 / 9 3** move it along x / z / y
- **Space**: restart accumulation
- **P**: save the current image (`--out`, default `image.ppm`)
- **H**: print help, **I**: print camera position
- **Esc**: quit

### Scene File Format

Scene files (`.scn`) define the camera position and objects in the scene:

```
camera <orig_x> <orig_y> <orig_z> <target_x> <target_y> <target_z>
size <num_spheres>
sphere <radius> <pos_x> <pos_y> <pos_z> <emit_r> <emit_g> <emit_b> <color_r> <color_g> <color_b> <material>
```

**Material Types**:
- `0`: Diffuse
- `1`: Specular (mirror)
- `2`: Refractive (glass)
- `3`: Light (rendered like glass; any sphere with non-zero emission is a light)

Blank lines and lines starting with `#` are ignored. The parser reports the line of the first error.

### Sample Scenes

The `assets/scenes/` directory contains various pre-configured scenes:
- `cornell.scn`: Classic Cornell box
- `cornell_mirror.scn`: Cornell box with mirror sphere
- `cornell_glass.scn`: Cornell box with glass sphere
- `caustic.scn`: Scene demonstrating caustic effects
- `simple.scn`: Simple test scene
- And many more...

## Testing

```bash
make test               # unit tests + C++14 compile check of src/kernel
./build/unit_tests rng  # only suites/tests whose name contains "rng"
./tests/run_tests.sh    # repository sanity checks
```

Every module has a `tests/unit/test_<module>.c`. The tests run the same kernel code the GPUs run: vector
math, RNG statistics, intersection edge cases, sampling distributions, Snell/Fresnel/total internal
reflection, energy conservation of glass, light sampling against an analytic irradiance, the scene parser
(every bundled scene plus malformed input), camera movement, CLI parsing, PPM output, and determinism and
convergence of the CPU renderer.

CI (`.github/workflows/ci.yml`): unit tests on Linux and macOS; Metal app build, offline shader compile and
a headless Metal render compared with the CPU reference on macOS; `nvcc` build in NVIDIA's CUDA container.

## Output

Images are binary PPM. Convert with `sips -s format png out.ppm --out out.png` (macOS) or
`convert out.ppm out.png` (ImageMagick).

## Contributing

1. Create a feature branch
2. Keep `make test` and `./tests/run_tests.sh` green; add tests for new behaviour
3. Format with `clang-format -i` (config in `.clang-format`)
4. Open a pull request

### Code Style Guidelines

- **Placement by purpose:** rendering math in `src/kernel/`; host logic without GPU or window code in
  `src/host/`; API-specific code in `src/backends/<api>/`; `main()` and UI in `src/apps/<app>/`.
- **File = module:** `scene_loader.c` exports `scene_loader_*` and is tested by `tests/unit/test_scene_loader.c`.
  Backends use the same names (`cpu_path_tracer`, `metal_path_tracer`, `cuda_path_tracer`).
- **Naming (C):** functions `module_verb_object` in `snake_case` (`scene_loader_load_file`, `camera_rig_yaw`);
  kernel functions use the `rt_` prefix, which also avoids clashes with Metal/CUDA built-ins (`dot`, `reflect`);
  types `PascalCase` (`RtSphere`, `CameraRig`); macros `UPPER_CASE` with a module prefix (`RT_MATERIAL_DIFFUSE`).
  Objective-C follows Cocoa conventions (`MetalPathTracer`, `-encodeFrameToCommandBuffer:`).
- **Kernel portability:** `src/kernel/` must stay in the common subset of C99, C++14, MSL and CUDA: no compound
  literals, designated initialisers, `double`, recursion, or pointers without `RT_CONSTANT_PTR` / `RT_THREAD_PTR`.
- **Errors:** library code returns a status and a message; only `src/apps/` prints and exits.
- **Comments:** explain the why and the math; no commented-out code.

## Known Issues

- The virtual-light term omits the 1/d² falloff (as in the original renderer, to avoid singularities), so it is a
  stylised, biased indirect-light estimate rather than a converging one.
- `bdpt-cuda` is headless; there is no interactive CUDA window yet.
- The original CUDA/OpenGL renderer (`device.cu`, `smallpt_cpu.c`, `display_func.c`) was removed; it is in git
  history up to commit `7e88317`.

## Troubleshooting

- **`error: shader sources not found`** (Metal): run from the repository root or set `RT_SOURCE_ROOT=/path/to/repo`.
- **`nvcc: command not found`**: install the CUDA Toolkit and add its `bin/` to `PATH`, or `make cuda NVCC=/path/to/nvcc`.
- **`no kernel image is available for execution on the device`** (CUDA): rebuild for your GPU, e.g. `make clean cuda NVCC_ARCH=-arch=sm_89`.

## License

This project is licensed under the terms specified in the `LICENSE` file.

## Acknowledgments

- Based on the smallpt path tracer concept
- Cornell Box scene from Cornell University Graphics Lab
- PCG hash: Jarzynski & Olano, "Hash Functions for GPU Rendering" (JCGT 2020)

## References

- [CUDA Programming Guide](https://docs.nvidia.com/cuda/cuda-c-programming-guide/)
- [Metal Shading Language Specification](https://developer.apple.com/metal/Metal-Shading-Language-Specification.pdf)
- [Path Tracing Algorithm](https://en.wikipedia.org/wiki/Path_tracing)
- [smallpt: Global Illumination in 99 lines of C++](http://www.kevinbeason.com/smallpt/)

## Contact

For questions or issues, please open an issue on GitHub.

---

**Note**: This is a research/educational project. Performance and features may vary based on hardware and configuration.
