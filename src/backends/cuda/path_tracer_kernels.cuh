/*
 * path_tracer_kernels.cuh - launch wrappers for the CUDA kernels.
 * Internal to the CUDA backend; buffers are device pointers.
 */
#ifndef BACKENDS_CUDA_PATH_TRACER_KERNELS_CUH
#define BACKENDS_CUDA_PATH_TRACER_KERNELS_CUH

#include <cuda_runtime.h>

#include "kernel/rt_kernel.h"

/* One thread per virtual point light. */
cudaError_t launch_light_pass(const RtPrimitive* primitives, const rt_uint* emitter_indices,
                              RtRenderSettings settings, RtVirtualLight* virtual_lights,
                              cudaStream_t stream);

/* One thread per pixel: one new sample, accumulated and tone-mapped. */
cudaError_t launch_camera_pass(const RtPrimitive* primitives, const RtVirtualLight* virtual_lights,
                               RtRenderSettings settings, RtCamera camera,
                               RtVec3* accumulation, rt_uint* pixels, cudaStream_t stream);

#endif /* BACKENDS_CUDA_PATH_TRACER_KERNELS_CUH */
