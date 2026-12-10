#
# GPU Bidirectional Ray Tracer
#
#   make            build everything supported on this machine
#   make test       build and run the unit tests (no GPU needed)
#   make ref        CPU reference renderer  -> build/smallpt_ref
#   make metal      Metal renderer (macOS)  -> build/smallpt_metal
#   make cuda       legacy CUDA renderer    -> smallptCPU
#

UNAME_S := $(shell uname -s)
BUILD   := build

CC      ?= cc
CFLAGS  ?= -O2 -g
# Flags the build needs regardless of a user-supplied CFLAGS.
ALL_CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Wno-unknown-pragmas -Iinclude -Isrc $(CFLAGS)
LDLIBS  += -lm

# OpenMP is optional: the reference renderer is just slower without it.
ifeq ($(UNAME_S),Darwin)
  OPENMP_FLAGS ?=
else
  OPENMP_FLAGS ?= -fopenmp
endif

RT_HEADERS   := $(wildcard include/rt/*.h)
CORE_SOURCES := src/core/scene.c src/core/camera_rig.c src/core/image_io.c \
                src/core/render_config.c src/core/cli_options.c
CORE_HEADERS := $(wildcard src/core/*.h)
CPU_SOURCES  := src/cpu/cpu_renderer.c
TEST_SOURCES := $(wildcard tests/unit/*.c)

ifeq ($(UNAME_S),Darwin)
all: ref metal test
else
all: ref test
endif

.PHONY: all ref metal test check-cxx cuda smallptCPU clean cleanobj

# ---------------------------------------------------------------- reference
ref: $(BUILD)/smallpt_ref

$(BUILD)/smallpt_ref: src/apps/smallpt_ref.c $(CORE_SOURCES) $(CPU_SOURCES) $(RT_HEADERS) $(CORE_HEADERS) src/cpu/cpu_renderer.h
	@mkdir -p $(BUILD)
	$(CC) $(ALL_CFLAGS) $(OPENMP_FLAGS) -o $@ src/apps/smallpt_ref.c $(CORE_SOURCES) $(CPU_SOURCES) $(LDLIBS)

# ---------------------------------------------------------------- unit tests
test: $(BUILD)/unit_tests check-cxx
	./$(BUILD)/unit_tests

$(BUILD)/unit_tests: $(TEST_SOURCES) $(wildcard tests/unit/*.h) $(CORE_SOURCES) $(CPU_SOURCES) $(RT_HEADERS) $(CORE_HEADERS)
	@mkdir -p $(BUILD)
	$(CC) $(ALL_CFLAGS) $(OPENMP_FLAGS) -DTEST_ASSET_DIR='"assets/scenes"' -o $@ $(TEST_SOURCES) $(CORE_SOURCES) $(CPU_SOURCES) $(LDLIBS)

# The kernel headers must also be valid C++14, the language Metal shaders
# are based on. This catches C-only constructs without needing a Mac.
check-cxx: $(RT_HEADERS)
	@echo '#include "rt/rt_kernel.h"' | $(CXX) -x c++ -std=c++14 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -
	@echo "rt/*.h compile as C++14: ok"

# ---------------------------------------------------------------- Metal (macOS)
METAL_SOURCES := src/metal/main.m src/metal/metal_path_tracer.m src/metal/render_view.m \
                 src/metal/shader_library.m
METAL_FLAGS   := -fobjc-arc -fmodules -mmacosx-version-min=11.0
METAL_LIBS    := -framework Metal -framework MetalKit -framework Cocoa -framework QuartzCore

metal: $(BUILD)/smallpt_metal

$(BUILD)/smallpt_metal: $(METAL_SOURCES) $(wildcard src/metal/*.h) src/metal/shaders/path_tracer.metal $(CORE_SOURCES) $(RT_HEADERS) $(CORE_HEADERS)
	@mkdir -p $(BUILD)
	clang $(filter-out -std=c11,$(ALL_CFLAGS)) $(METAL_FLAGS) -DRT_SOURCE_ROOT='"$(CURDIR)"' -o $@ $(METAL_SOURCES) $(CORE_SOURCES) $(METAL_LIBS) $(LDLIBS)

# Optional offline shader validation (needs the full Xcode, not just the CLT).
metal-shaders: src/metal/shaders/path_tracer.metal $(RT_HEADERS)
	@mkdir -p $(BUILD)
	xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Werror -Iinclude -c $< -o $(BUILD)/path_tracer.air
	xcrun -sdk macosx metallib $(BUILD)/path_tracer.air -o $(BUILD)/path_tracer.metallib

# ---------------------------------------------------------------- legacy CUDA
NVCC       = nvcc
NVCCFLAGS  = -g -Iinclude
CUDA_LIBS  = -lm -lGLU -lGL -lglut -lGLEW -lcurand --ptxas-options=-v
CUDA_SOURCES = src/device.cu src/smallpt_cpu.c src/display_func.c src/MersenneTwister_kernel.cu

cuda: smallptCPU

smallptCPU: $(CUDA_SOURCES)
	$(NVCC) $(NVCCFLAGS) -DSMALLPT_CPU -o smallptCPU $(CUDA_SOURCES) $(CUDA_LIBS)

# ---------------------------------------------------------------- housekeeping
clean:
	rm -rf $(BUILD) smallptCPU smallptGPU image.ppm

cleanobj:
	rm -f core *.o a.out
