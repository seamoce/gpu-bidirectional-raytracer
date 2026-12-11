#
# bdpt - bidirectional path tracer
#
#   make            build everything supported on this machine
#   make test       unit tests (no GPU needed)
#   make cpu        build/bdpt-cpu     CPU reference renderer (any OS)
#   make metal      build/BDPT.app and build/bdpt-metal (macOS)
#   make cuda       build/bdpt-cuda    CUDA renderer (needs nvcc)
#
# Layout: src/kernel   shared rendering code (C99 / C++ / MSL / CUDA)
#         src/host     backend-independent host code
#         src/backends one directory per compute API
#         src/apps     executables
#

UNAME_S := $(shell uname -s)
BUILD   := build
OBJ     := $(BUILD)/obj

CC      ?= cc
CXX     ?= c++
CFLAGS  ?= -O2 -g
# Flags the build needs regardless of a user-supplied CFLAGS.
ALL_CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Wno-unknown-pragmas -Isrc -MMD -MP $(CFLAGS)
LDLIBS  := -lm

# OpenMP is optional: the CPU backend is just slower without it.
ifeq ($(UNAME_S),Darwin)
  OPENMP_FLAGS ?=
else
  OPENMP_FLAGS ?= -fopenmp
endif

NVCC       ?= nvcc
NVCC_ARCH  ?= -arch=sm_70
NVCCFLAGS  ?= -O2 -g
HAVE_NVCC  := $(shell command -v $(NVCC) 2>/dev/null)

obj = $(patsubst %,$(OBJ)/%.o,$(basename $(1)))

KERNEL_HEADERS := $(wildcard src/kernel/*.h)
METAL_SHADER   := src/backends/metal/shaders/path_tracer.metal
MAC_CONTENTS   := $(BUILD)/BDPT.app/Contents
MAC_RESOURCES  := $(MAC_CONTENTS)/Resources
MAC_APP_DATA   := $(addprefix $(MAC_RESOURCES)/,$(KERNEL_HEADERS) $(METAL_SHADER) $(wildcard assets/scenes/*.scn))
HOST_OBJS  := $(call obj,$(wildcard src/host/*.c))
APP_OBJS   := $(call obj,$(wildcard src/apps/common/*.c))
CPU_OBJS   := $(call obj,$(wildcard src/backends/cpu/*.c))
TEST_OBJS  := $(call obj,$(wildcard tests/unit/*.c))
METAL_OBJS := $(call obj,$(wildcard src/backends/metal/*.m) $(wildcard src/apps/macos/*.m))
CUDA_OBJS  := $(call obj,$(wildcard src/backends/cuda/*.cu))

ALL_TARGETS := cpu test
ifeq ($(UNAME_S),Darwin)
  ALL_TARGETS += metal
endif
ifneq ($(HAVE_NVCC),)
  ALL_TARGETS += cuda
endif

.PHONY: all cpu metal macos-app cuda test check-cxx metal-shaders clean
all: $(ALL_TARGETS)

# ------------------------------------------------------------------ compile rules
$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(ALL_CFLAGS) $(OPENMP_FLAGS) $(EXTRA_CFLAGS) -c $< -o $@

$(OBJ)/%.o: %.m
	@mkdir -p $(dir $@)
	clang $(filter-out -std=c11 -Wpedantic,$(ALL_CFLAGS)) -fobjc-arc -fmodules -mmacosx-version-min=11.0 \
	    -DRT_SOURCE_ROOT='"$(CURDIR)"' -c $< -o $@

$(OBJ)/%.o: %.cu
	@mkdir -p $(dir $@)
	$(NVCC) $(NVCCFLAGS) $(NVCC_ARCH) -std=c++14 -Isrc -c $< -o $@

# nvcc dependency-file flags vary by version: list header dependencies explicitly.
$(CUDA_OBJS): $(KERNEL_HEADERS) $(wildcard src/backends/cuda/*.cuh src/backends/cuda/*.h src/host/*.h)

$(TEST_OBJS): EXTRA_CFLAGS := -DTEST_ASSET_DIR='"assets/scenes"'

# ------------------------------------------------------------------ executables
cpu: $(BUILD)/bdpt-cpu
$(BUILD)/bdpt-cpu: $(call obj,src/apps/cli/main.c) $(APP_OBJS) $(HOST_OBJS) $(CPU_OBJS)
	$(CC) $(OPENMP_FLAGS) -o $@ $^ $(LDLIBS)

metal: $(BUILD)/bdpt-metal macos-app
$(BUILD)/bdpt-metal: $(METAL_OBJS) $(APP_OBJS) $(HOST_OBJS)
	clang -o $@ $^ -framework Metal -framework MetalKit -framework Cocoa -framework QuartzCore -framework UniformTypeIdentifiers $(LDLIBS)

macos-app: $(MAC_CONTENTS)/MacOS/bdpt-metal $(MAC_CONTENTS)/Info.plist $(MAC_RESOURCES)/BDPT.icns $(MAC_APP_DATA)

$(MAC_CONTENTS)/MacOS/bdpt-metal: $(BUILD)/bdpt-metal
	@mkdir -p $(dir $@)
	cp $< $@

$(MAC_CONTENTS)/Info.plist: src/apps/macos/Info.plist
	@mkdir -p $(dir $@)
	cp $< $@

$(MAC_RESOURCES)/BDPT.icns: assets/macos/BDPT.icns
	@mkdir -p $(dir $@)
	cp $< $@

$(MAC_RESOURCES)/%: %
	@mkdir -p $(dir $@)
	cp $< $@

cuda: $(BUILD)/bdpt-cuda
$(BUILD)/bdpt-cuda: $(call obj,src/apps/cuda/main.c) $(CUDA_OBJS) $(APP_OBJS) $(HOST_OBJS)
	$(NVCC) $(NVCC_ARCH) -o $@ $^ $(LDLIBS)

# ------------------------------------------------------------------ checks
test: $(BUILD)/unit_tests check-cxx
	./$(BUILD)/unit_tests

$(BUILD)/unit_tests: $(TEST_OBJS) $(HOST_OBJS) $(CPU_OBJS)
	$(CC) $(OPENMP_FLAGS) -o $@ $^ $(LDLIBS)

# The kernel headers must also be valid C++14, the language Metal and CUDA
# build on. This catches C-only constructs without a Mac or an NVIDIA GPU.
check-cxx: $(KERNEL_HEADERS)
	@echo '#include "kernel/rt_kernel.h"' | $(CXX) -x c++ -std=c++14 -Wall -Wextra -Wpedantic -Werror -Isrc -fsyntax-only -
	@echo "src/kernel compiles as C++14: ok"

# Offline shader validation (needs the full Xcode, not just the Command Line Tools).
metal-shaders: $(METAL_SHADER) $(KERNEL_HEADERS)
	@mkdir -p $(BUILD)
	xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Werror -Isrc -c $< -o $(BUILD)/path_tracer.air
	xcrun -sdk macosx metallib $(BUILD)/path_tracer.air -o $(BUILD)/path_tracer.metallib

clean:
	rm -rf $(BUILD) image.ppm

-include $(shell find $(OBJ) -name '*.d' 2>/dev/null)
