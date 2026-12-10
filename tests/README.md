# Tests

## Unit tests

```bash
make test                 # build and run everything
./build/unit_tests rng    # only tests/suites whose name contains "rng"
```

`tests/unit/` uses a tiny header-only harness (`test_framework.h`, no dependencies):

```c
TEST(sphere_intersect_hit_from_outside)
{
	EXPECT_NEAR(4.f, rt_sphere_intersect(s, r), 1e-5);
}
const TestSuite geometry_suite = TEST_SUITE("rt_geometry", TEST_CASE(sphere_intersect_hit_from_outside));
```

New suites are registered in `test_main.c`.

| File | Covers |
|------|--------|
| `test_math.c` | `rt_vec3`, `rt_rng` (range, moments, determinism), `rt_sampling` (distributions) |
| `test_geometry.c` | intersection edge cases, reflection, Snell, Fresnel energy conservation, total internal reflection, camera, film |
| `test_integrator.c` | virtual light generation, light sampling vs. analytic irradiance, occlusion, camera paths |
| `test_host.c` | scene parser (all bundled scenes + malformed input), camera rig, CLI, PPM writer, CPU renderer determinism and convergence |

The tests run the very code the Metal kernels run (`include/rt/`), so they need no GPU.
`make test` also compiles those headers as C++14, the language MSL is based on.

## Other checks

- `./tests/run_tests.sh` - repository sanity checks (files, header guards, scene format, Makefile targets).
- `tests/compare_images.py ref.ppm gpu.ppm [threshold]` - mean per-channel difference between two PPMs;
  CI uses it to compare the Metal output with the CPU reference at the same seed.
