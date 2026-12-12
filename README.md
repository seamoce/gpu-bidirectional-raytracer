# bdpt — GPU Bidirectional Ray Tracer

A bidirectional path tracer written in C with three interchangeable backends: **Metal** (macOS), **CUDA** (NVIDIA)
and a **CPU** reference renderer. All three run the same light transport code. With the same seed,
images should be close, but GPU and CPU floating-point results need not be identical.

[Build and run](#building) · [Explore scenes](#interactive-metal-viewer) · [Read the thesis](docs/thesis/thesis.pdf)

![Two renders: glass and chrome under cyan and magenta light on the left; a warm porcelain still life on the right](assets/images/readme-scene-showcase.webp)

*Left: [Neon Nocturne](docs/thesis/figures/renders/neon-nocturne.png). Right: [Porcelain Orbit](docs/thesis/figures/renders/porcelain-orbit.png). Both rendered with Metal at 1280 × 720 and 4,096 samples per pixel.*

> **The theory is documented.** This repository started as my 2013 master's thesis at the
> University of Naples "Federico II". The English edition --- translated, re-typeset in LaTeX,
> with every diagram redrawn in TikZ --- lives in [`docs/thesis/`](docs/thesis), and the built
> PDF is [`docs/thesis/thesis.pdf`](docs/thesis/thesis.pdf). Appendix A maps each algorithm in
> the text onto the file that implements it today.

## Features

- **Bidirectional path tracing**: light paths deposit virtual point lights; camera paths gather them together with direct light from the area lights
- **One integrator, three backends**: `src/kernel/` compiles unchanged as C, C++, Metal Shading Language and CUDA
- **Geometry**: spheres and finite quads; either can emit light
- **Materials**: diffuse, mirror, smooth glass (Fresnel), and rough metal (isotropic GGX)
- **Interactive Metal app** with an Explore mode, live render settings, a statistics HUD, and PNG export; all backends also render headlessly
- **Unit tested**: no GPU needed (`make test`)
- **Scene files**: `.scn` text format, 34 sample scenes

## Project Structure

```
src/
├── kernel/              shared rendering code: C99 / C++14 / Metal / CUDA (header-only)
│   ├── rt_platform.h      per-language qualifiers, math, types
│   ├── rt_vec3.h          vector math
│   ├── rt_rng.h           PCG random streams (per pixel / per frame)
│   ├── rt_geometry.h      ray intersection and surface sampling for spheres and quads
│   ├── rt_sampling.h      sphere / cosine-hemisphere sampling
│   ├── rt_scattering.h    material sampling and BSDF evaluation
│   ├── rt_camera.h        pinhole camera
│   ├── rt_film.h          accumulation, gamma, pixel packing
│   ├── rt_integrator.h    light pass + camera pass
│   └── rt_kernel.h        umbrella header
├── host/                backend-independent host code (C, no GPU or window code)
│   ├── scene.c            scene model
│   ├── scene_loader.c     .scn parser, built-in Cornell box
│   ├── camera_rig.c       camera movement
│   ├── translation_gizmo.c  projection, picking and axis-constrained dragging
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
    ├── macos/             -> build/BDPT.app (native viewer) and build/bdpt-metal (CLI)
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
make metal      # build/BDPT.app and build/bdpt-metal
open build/BDPT.app  # launch the viewer, or double-click it in Finder
make cuda       # build/bdpt-cuda      e.g. make cuda NVCC_ARCH=-arch=sm_86
make clean
```

## Usage

```bash
./build/bdpt-metal                                    # interactive window, built-in Cornell box
./build/bdpt-metal assets/scenes/cornell_glass.scn    # interactive window, scene file
./build/bdpt-metal --headless --width 512 --height 512 --spp 512 -o flat.ppm assets/scenes/cornell_quads.scn
./build/bdpt-cuda  --spp 512 -o out.ppm assets/scenes/caustic.scn
./build/bdpt-cpu   --spp 64  -o out.ppm assets/scenes/caustic.scn
```

All three accept `--width`, `--height`, `--spp`, `--seed`, `--vpls`, `--depth`, `--light-depth`, `--out`,
`--help`, and the original form `<width> <height> <scene>`. `BDPT.app` includes the shader source
and the example scenes. If running the standalone `bdpt-metal` binary, run it from the repository
root or set `RT_SOURCE_ROOT` so it can compile the shaders at start-up.

`--light-depth N` caps the number of surface hits on the **light** side, including glossy, mirror and glass hits.
The default (`1`) keeps the fast one-hit mode. Try `--light-depth 4` to let a light ray continue past
its first diffuse hit. `--vpls N` is the number of light paths per frame. Each path still takes one
virtual-light slot: it randomly keeps one diffuse hit and weights it so all its diffuse hits can
contribute on average. Increasing depth does not enlarge the VPL buffer.

Use a same-seed CPU image to check GPU agreement:
`python3 tests/tools/compare_images.py cpu.ppm gpu.ppm`.

### Interactive Metal Viewer

**File → Open Scene** opens the Scene Library, including **Aperture House**, **Flat Cornell**,
**Neon Nocturne**, and the landmark scenes below. Aperture House and the landmark scenes are framed for a 16:9 image. Choose **Browse Files…**
there (or directly under **File**) to load your own `.scn`. **File → Export PNG** saves the current render,
and **BDPT → About BDPT** links to the project repository. **Render** lets you pause, restart, and pick a light depth or image size. **Image Size** offers presets
or a custom width and height in pixels. Resizing the window only changes the preview; the finished PNG
always uses the chosen render dimensions. Changing the image size, light depth, or camera restarts
accumulation. **View → Show HUD** toggles the completed sample count, active render time, light depth,
and render size. **View → Show Controls HUD** toggles the separate on-screen guide; **Help → Mouse &
Keyboard Controls** lists all commands.

Use **Explore** in the toolbar or **⌘E** to stop path tracing and navigate with a fast, on-demand geometry
preview. It's separate from **Pause**, which freezes the finished samples on screen. The preview uses
approximate shading (no reflections, refractions, or global illumination) and isn't exported. Press **⌘E**
again to resume: if you moved the camera, edited the scene, or changed render settings, sampling starts from
zero at the new view; otherwise the previous samples are kept.

- **Click**: select the visible object. Its highlight and label appear in the viewer, not in the export.
- **Corner gizmo**: always shows the projected world axes. Click an object, then drag an **X/Y/Z
  handle** to move it along that axis. Selection Mode is not required. Axes pointed nearly into the
  view may be hidden, and the gizmo is never exported.
- **Tap Control or Tab**: toggle Selection Mode to drag objects directly in the image plane. In this
  mode, **W A S D / R F** move the selection along the world axes; **arrows** browse objects and **Esc**
  clears selection and exits. A piece of furniture built from quads is selectable one face at a time.
- **Drag the scene** (outside Selection Mode): look around from the current camera position
- **Right-drag or Shift-drag**: pan the camera in either mode
- **Scroll**: move forward or back
- **Arrow keys** (outside Selection Mode): rotate the camera
- **W / S, A / D** (outside Selection Mode): move forward / back, left / right
- **R / F** (outside Selection Mode): move up / down
- **PageUp / PageDown**: move the camera target up / down
- **Space**: restart accumulation
- **P**: quick-save the current image as PPM (`--out`, default `image.ppm`)
- **H**: show keyboard shortcuts, **I**: show camera position
- **⌘Q**: quit

### Scene File Format

Scene files (`.scn`) define the camera position and objects in the scene:

```
camera <orig_x> <orig_y> <orig_z> <target_x> <target_y> <target_z>
size <primitive_count>
sphere <radius> <center_xyz> <emit_rgb> <color_rgb> <material> [roughness]
quad   <corner_xyz> <edge_u_xyz> <edge_v_xyz> <emit_rgb> <color_rgb> <material> [roughness]
```

Each `xyz` or `rgb` is three space-separated numbers. `size` counts sphere and quad lines together.
A quad spans `corner` to `corner + edge_u + edge_v`, so the edges don't have to be perpendicular.
It can be hit from either side. Any primitive with non-zero emission is a light; an emissive quad
shines only on the side pointed to by `edge_u × edge_v`. As before, the indirect virtual-point-light
pass is approximate: it records only diffuse bounces and its launch power does not scale with emitter area.

**Material Types**:
- `0`: Diffuse
- `1`: Perfect mirror
- `2`: Smooth glass
- `3`: Legacy light tag (non-emissive objects with this tag behave like glass)
- `4`: Rough metal. Append a roughness in `(0, 1]`, e.g. `4 0.38`. `color_rgb` is the reflectance at
  normal incidence, each channel in `[0, 1]`. Lower roughness gives a tighter highlight (the lobe is
  clamped at `0.1` for stability). Use material type `1` for a perfect mirror. Only material `4`
  takes the extra roughness field.

Existing sphere scenes need no changes. Blank lines and lines starting with `#` are ignored.
The parser reports the line of the first error.

### Sample Scenes

The `assets/scenes/` directory contains various pre-configured scenes:
- `cornell.scn`: Classic Cornell box (sphere geometry)
- [`cornell_quads.scn`](assets/scenes/cornell_quads.scn): Flat Cornell box with a rectangular ceiling light, two blocks, a satin copper sphere, and glass
- [`aperture_house.scn`](assets/scenes/aperture_house.scn): Daylit reading room with an olive sofa, oak slats, furniture, and a brass lamp, modeled entirely with quads and spheres
- `cornell_mirror.scn`: Cornell box with mirror sphere
- `cornell_glass.scn`: Cornell box with glass sphere
- `caustic.scn`: Scene demonstrating caustic effects
- [`porcelain_orbit.scn`](assets/scenes/porcelain_orbit.scn): Warm studio still life in ivory, glass, and terracotta
- [`neon_nocturne.scn`](assets/scenes/neon_nocturne.scn): A dark sculptural arrangement under cyan and magenta light
- `simple.scn`: Simple test scene
- And many more...

Landmark scenes, homages to famous places and film images built only from quads and spheres
(render them at 16:9, for example `--width 1280 --height 720`):

![Six landmark scenes: the monolith, the Pantheon's oculus, a neon alley, the Louvre pyramid at dusk, Stonehenge at sunrise, and a white void with red and blue glass spheres](assets/images/readme-landmark-scenes.webp)

*CPU reference renders at 640x360, 128 to 1024 samples per pixel; left to right, top to bottom in the order listed.*

- [`monolith.scn`](assets/scenes/monolith.scn): A black 1:4:9 slab on a pale plain, backlit by a sun just clearing a planet, after *2001: A Space Odyssey*
- [`pantheon.scn`](assets/scenes/pantheon.scn): The coffered Roman rotunda, lit only by a disc of sunlight through the oculus. Nearly all of the room is bounce light, so it needs many samples
- [`neon_alley.scn`](assets/scenes/neon_alley.scn): A wet side street under neon blade signs, in the spirit of *Blade Runner*. Try `--light-depth 3`
- [`louvre_pyramid.scn`](assets/scenes/louvre_pyramid.scn): The Louvre pyramid at dusk, double-paned glass lit from inside, with the palace wings and reflecting pools
- [`stonehenge.scn`](assets/scenes/stonehenge.scn): Sarsen circle and trilithons, partly ruined, against a solstice sunrise
- [`matrix_construct.scn`](assets/scenes/matrix_construct.scn): A white loading-program void after *The Matrix*, with armchairs, a liquid-mirror sphere, and red and blue glass. Use `--light-depth 4` for the caustics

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

## Benchmarking light depth

```bash
make cpu
python3 -B tests/tools/benchmark_light_depth.py \
  --output-dir "$HOME/Documents/agents/bdpt/light-depth-benchmark"
```

This runs Cornell, a glass caustic, and a two-light scene at depths 1, 2, and 4, with targets of
0.25 and 0.75 seconds. It calibrates the samples per pixel for each scene and depth, reports actual
render-loop time, and flags runs outside ±15% of the target. It keeps both seeds' PPMs, a comparison
image for each scene, a CSV, and the run settings. Use `--renderer build/bdpt-metal` for Metal or
`--help` to choose other scenes, depths, sizes, or time targets. Use a fresh output directory for each run.

- **Noise RMSE** measures how much two independent seeds disagree at the same settings, in 8-bit
  channel levels (lower is better). It says nothing about whether the lighting is correct.
- **PSNR** measures how close each output is to a high-sample render at the deepest tested setting
  (higher is closer). It uses the displayed RGB values, not linear radiance. The comparison image
  shares the renderer's approximations, so this is not a test of physical accuracy.

Compare rows within a scene and time budget, then inspect the images or a crop of the floor, corners,
shadows, or caustic. A whole-image score can hide a small but important lighting difference.

The thesis also includes a **before/after Metal benchmark** at fixed samples per pixel. See
[Appendix A of the thesis](docs/thesis/thesis.pdf) for the `tests/tools/benchmark_revisions.py` command,
[the raw measurements](docs/thesis/benchmarks/metal-revisions.csv), and Chapter 6 for the full comparison.

![Cornell Box before and after the Metal light-pass update; the floor and back wall pick up more colour after the update](assets/images/readme-cornell-before-after.webp)

*Cornell Box, 512 samples per pixel on the same Apple M4. Left: before the light-pass update. Right: after, with more colour bleeding from the side walls.*

## Output

Headless output is binary PPM. The Metal viewer also exports PNG directly. To convert a PPM, use
`sips -s format png out.ppm --out out.png` (macOS) or `convert out.ppm out.png` (ImageMagick).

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
  types `PascalCase` (`RtPrimitive`, `CameraRig`); macros `UPPER_CASE` with a module prefix (`RT_MATERIAL_DIFFUSE`).
  Objective-C follows Cocoa conventions (`MetalPathTracer`, `-encodeFrameToCommandBuffer:`).
- **Kernel portability:** `src/kernel/` must stay in the common subset of C99, C++14, MSL and CUDA: no compound
  literals, designated initialisers, `double`, recursion, or pointers without `RT_CONSTANT_PTR` / `RT_THREAD_PTR`.
- **Errors:** library code returns a status and a message; only `src/apps/` prints and exits.
- **Comments:** explain the why and the math; no commented-out code.

## Known Issues

- The virtual-light term omits the 1/d² falloff (as in the original renderer, to avoid singularities).
  More samples reduce noise but do not remove this bias.
- `bdpt-cuda` is headless; there is no interactive CUDA window yet.
- The original CUDA/OpenGL renderer (`device.cu`, `smallpt_cpu.c`, `display_func.c`) was removed; it is in git
  history up to commit `c6bd8a9`.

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
