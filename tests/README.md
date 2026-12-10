# Tests

## Unit tests

```bash
make test                 # build and run everything
./build/unit_tests rng    # only suites/tests whose name contains "rng"
```

One test file per module, named after it: `src/host/scene_loader.c` → `tests/unit/test_scene_loader.c`,
`src/kernel/rt_rng.h` → `tests/unit/test_rt_rng.c`. `run_tests.sh` fails if a module has no test file.

The harness is header-only (`test_framework.h`, no dependencies):

```c
TEST(sphere_intersect_hit_from_outside)
{
	EXPECT_NEAR(4.f, rt_sphere_intersect(s, r), 1e-5);
}

const TestSuite rt_geometry_suite = TEST_SUITE("rt_geometry",
    TEST_CASE(sphere_intersect_hit_from_outside));
```

Register new suites in `test_main.c`.

The tests run the very code the GPU kernels run (`src/kernel/`), so they need no GPU. `make test` also
compiles those headers as C++14, the language Metal and CUDA build on.

## Other checks

- `./tests/run_tests.sh` - layout, test-file-per-module, header guards, scene files, Makefile targets.
- `tests/tools/compare_images.py ref.ppm gpu.ppm [threshold]` - mean per-channel difference between two
  PPM images; CI uses it to compare the Metal output with the CPU reference at the same seed.
