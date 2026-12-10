# GPU Bidirectional Ray Tracer

A bidirectional path tracing renderer written in C, with GPU backends for **Metal** (macOS, Apple silicon and Intel Macs) and **CUDA** (NVIDIA, legacy), plus a CPU reference renderer that runs anywhere. This project implements advanced rendering techniques including global illumination, caustics, and various material types (diffuse, specular, refractive).

![Sample Render](https://raw.githubusercontent.com/sim186/gpu_bidirectional_raytracer/master/assets/images/path.png)

## Features

- **GPU Accelerated**: Metal compute kernels on macOS; the original CUDA kernels for NVIDIA GPUs
- **One integrator, many backends**: the light transport code lives in portable headers (`include/rt/`) compiled unchanged as C, C++ and Metal Shading Language
- **Unit tested**: 47 tests covering the math, sampling, materials, integrator, scene parser and renderer (`make test`, no GPU needed)
- **Bidirectional Path Tracing**: Implements light path tracing from both camera and light sources
- **Multiple Material Types**: 
  - Diffuse surfaces
  - Specular reflections (mirrors)
  - Refractive materials (glass, water)
  - Emissive light sources
- **Real-time Visualization**: Uses OpenGL/GLUT for interactive rendering
- **Scene File Support**: Load custom scenes from `.scn` files
- **Cornell Box Scenes**: Includes multiple pre-configured test scenes

## Project Structure

```
gpu-bidirectional-raytracer/
├── include/rt/                 # Portable rendering core: C99 / C++14 / MSL
│   ├── rt_platform.h           #   address spaces, math, types per language
│   ├── rt_vec3.h               #   vector math
│   ├── rt_rng.h                #   PCG random numbers (per pixel / per frame)
│   ├── rt_geometry.h           #   rays, spheres, intersection
│   ├── rt_sampling.h           #   sphere / cosine-hemisphere sampling
│   ├── rt_scattering.h         #   diffuse, mirror and glass materials
│   ├── rt_camera.h             #   pinhole camera
│   ├── rt_film.h               #   accumulation, gamma, pixel packing
│   ├── rt_integrator.h         #   light pass (virtual lights) + camera pass
│   └── rt_kernel.h             #   umbrella header
├── src/
│   ├── core/                   # Host-side, backend independent (C)
│   │   ├── scene.c             #   .scn parser, built-in Cornell box
│   │   ├── camera_rig.c        #   keyboard camera movement
│   │   ├── cli_options.c       #   command line parsing
│   │   ├── render_config.c     #   render parameters -> kernel constants
│   │   └── image_io.c          #   PPM output
│   ├── cpu/cpu_renderer.c      # CPU backend (OpenMP), reference images
│   ├── apps/smallpt_ref.c      # headless CPU renderer executable
│   ├── metal/                  # Metal backend + macOS app (Objective-C)
│   │   ├── shaders/path_tracer.metal
│   │   ├── metal_path_tracer.m #   GPU buffers, pipelines, frame encoding
│   │   ├── render_view.m       #   MTKView: display + keyboard input
│   │   ├── shader_library.m    #   runtime shader compilation
│   │   └── main.m
│   └── *.cu, smallpt_cpu.c, display_func.c   # legacy CUDA + OpenGL renderer
├── include/*.h                 # legacy CUDA headers
├── tests/
│   ├── unit/                   # unit tests (make test)
│   ├── run_tests.sh            # repository sanity checks
│   └── compare_images.py       # GPU vs CPU reference image comparison
├── assets/                     # scenes (.scn), images, RNG data
└── Makefile
```

## Prerequisites

To build and run this project, you need:

### macOS (Metal)
- macOS 11 or later, any Mac with Metal support
- Xcode Command Line Tools (`xcode-select --install`); the full Xcode is only needed for `make metal-shaders`

### Linux / any OS (CPU reference renderer and tests)
- A C11 compiler (GCC or Clang); OpenMP is used when available

### Legacy CUDA renderer
- **NVIDIA GPU**: CUDA-capable GPU (compute capability 2.0 or higher recommended)
- **CUDA Toolkit**: Version 7.0 or later ([Download](https://developer.nvidia.com/cuda-downloads))
- **GCC/G++**: Compatible with your CUDA version
- **OpenGL Development Libraries**:
  - `libGL`, `libGLU`
  - `libglut` (FreeGLUT)
  - `libGLEW`
- **cuRAND**: CUDA Random Number Generation library (included with CUDA Toolkit)

### Ubuntu/Debian Installation
```bash
sudo apt-get update
sudo apt-get install build-essential freeglut3-dev libglew-dev
```

### Fedora/RHEL Installation
```bash
sudo dnf install gcc-c++ freeglut-devel glew-devel
```

## Building

```bash
git clone https://github.com/sim186/gpu-bidirectional-raytracer.git
cd gpu-bidirectional-raytracer

make            # macOS: Metal app + CPU renderer + tests; elsewhere: CPU renderer + tests
make test       # unit tests only
make metal      # build/smallpt_metal (macOS)
make ref        # build/smallpt_ref   (CPU reference renderer)
make cuda       # ./smallptCPU        (legacy CUDA; needs the deprecated cutil SDK headers)
make clean
```

## Usage

### Metal (macOS)

```bash
./build/smallpt_metal                                   # interactive, built-in Cornell box
./build/smallpt_metal assets/scenes/cornell_glass.scn   # interactive, scene file
./build/smallpt_metal --headless --spp 512 -o out.ppm assets/scenes/caustic.scn
```

Run from the repository root (shaders are compiled from source at startup), or set `RT_SOURCE_ROOT`.

### CPU reference renderer

```bash
./build/smallpt_ref --width 640 --height 480 --spp 256 -o out.ppm assets/scenes/cornell.scn
```

Both accept `--width`, `--height`, `--spp`, `--seed`, `--vpls`, `--depth`, `--light-depth`, `--out`
and the legacy form `<width> <height> <scene>`. With the same seed, the Metal and CPU renderers trace
the same random paths, so the CPU output is a reference image for the GPU (`tests/compare_images.py`).

### Legacy CUDA renderer

```bash
./smallptCPU <width> <height> <scene_file>
```

### Interactive Controls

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
make test               # unit tests + C++14 compile check of the kernel headers
./tests/run_tests.sh    # repository sanity checks
```

The unit tests exercise the same kernel code the GPU runs: vector math, RNG statistics, sphere
intersection edge cases, sampling distributions, Fresnel/Snell/total internal reflection, energy
conservation of glass, an analytic irradiance check of light sampling, the scene parser (every bundled
scene plus malformed input), camera movement, CLI parsing, PPM output, and determinism and convergence
of the CPU renderer. CI (`.github/workflows/ci.yml`) also builds the Metal app on macOS and compiles the
shaders with Apple's offline compiler.

## Output

Images are written as binary PPM. To convert: `sips -s format png out.ppm --out out.png` (macOS) or
`convert out.ppm out.png` (ImageMagick).

## Contributing

Contributions are welcome! Here's how you can help:

1. **Fork the repository**
2. **Create a feature branch**: `git checkout -b feature/your-feature-name`
3. **Make your changes**: Follow the existing code style
4. **Test your changes**: Ensure the project builds and runs
5. **Commit your changes**: `git commit -am 'Add some feature'`
6. **Push to the branch**: `git push origin feature/your-feature-name`
7. **Submit a pull request**

### Code Style Guidelines

- **Formatting:** `.clang-format` (tabs, Allman braces).
- **Naming (C core and host code):**
  - functions: `module_verb_object` in `snake_case`, prefixed by their module (`rt_scene_intersect`, `scene_load_file`, `camera_rig_yaw`). The `rt_` prefix also keeps the shared kernel code clear of Metal's built-ins (`dot`, `reflect`, `clamp`, ...).
  - types: `PascalCase` (`RtSphere`, `CameraRig`); constants and macros: `UPPER_CASE` with a module prefix (`RT_MATERIAL_DIFFUSE`).
  - Objective-C: Cocoa conventions (`MetalPathTracer`, `-encodeFrameToCommandBuffer:`).
- **Kernel headers (`include/rt/`)** must stay in the common subset of C99, C++14 and MSL: no compound literals, designated initialisers, `double`, recursion or pointers without `RT_CONSTANT_PTR` / `RT_THREAD_PTR`. `make check-cxx` checks the C++ part.
- **Responsibilities:** rendering math in `include/rt/`, host logic without GPU/window code in `src/core/`, one backend per directory. Every new function in `include/rt/` or `src/core/` gets a unit test.
- **Errors:** library code returns status codes with a message; only executables print and exit.
- **Comments:** explain the *why* and the math; no commented-out code (git keeps history).

## Known Issues

- The legacy CUDA build needs the `cutil` helper headers, removed from the CUDA SDK since CUDA 5; it does not build with a current toolkit. The CUDA kernels do not yet use the shared `include/rt/` core.
- The virtual-light term omits the 1/d² falloff (like the original, to avoid singularities), so it is a biased, stylised indirect-light estimate rather than a converging one.

## Troubleshooting

### Build Errors

**Problem**: `error: shader sources not found` (Metal)
- **Solution**: Run from the repository root or set `RT_SOURCE_ROOT=/path/to/repo`

**Problem**: `nvcc: command not found`
- **Solution**: Ensure CUDA is installed and `nvcc` is in your PATH

**Problem**: OpenGL headers not found
- **Solution**: Install OpenGL development libraries (see Prerequisites)

### Runtime Errors

**Problem**: CUDA out of memory
- **Solution**: Reduce `RAYNTHREAD` and `RAYNGRID` values, or use a smaller resolution

**Problem**: Blank screen or no rendering
- **Solution**: Check GPU compatibility, update NVIDIA drivers, verify scene file format

## License

This project is licensed under the terms specified in the `LICENSE` file.

## Acknowledgments

- Based on the smallpt path tracer concept
- Cornell Box scene from Cornell University Graphics Lab
- Mersenne Twister random number generator implementation

## References

- [CUDA Programming Guide](https://docs.nvidia.com/cuda/cuda-c-programming-guide/)
- [Path Tracing Algorithm](https://en.wikipedia.org/wiki/Path_tracing)
- [smallpt: Global Illumination in 99 lines of C++](http://www.kevinbeason.com/smallpt/)

## Contact

For questions or issues, please open an issue on GitHub.

---

**Note**: This is a research/educational project. Performance and features may vary based on hardware and configuration.
