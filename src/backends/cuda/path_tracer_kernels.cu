/*
 * path_tracer_kernels.cu - CUDA kernels.
 *
 * Like the Metal kernels, these only map a thread to a work item; all the
 * rendering logic is the shared, unit-tested code in src/kernel/.
 */
#include "path_tracer_kernels.cuh"

namespace
{

const unsigned int kLightPassBlockSize = 128;
const dim3 kCameraPassBlockSize(16, 8);

__global__ void trace_light_paths(const RtPrimitive* __restrict__ primitives,
                                  const rt_uint* __restrict__ emitter_indices,
                                  RtRenderSettings settings,
                                  RtVirtualLight* __restrict__ virtual_lights)
{
	rt_uint index = blockIdx.x * blockDim.x + threadIdx.x;
	if (index >= settings.virtual_light_count)
		return;
	RtRng rng = rt_light_path_rng(settings, index);
	virtual_lights[index] = rt_trace_light_path(primitives, emitter_indices, settings, index, &rng);
}

__global__ void trace_camera_paths(const RtPrimitive* __restrict__ primitives,
                                   const RtVirtualLight* __restrict__ virtual_lights,
                                   RtRenderSettings settings, RtCamera camera,
                                   RtVec3* __restrict__ accumulation, rt_uint* __restrict__ pixels)
{
	rt_uint x = blockIdx.x * blockDim.x + threadIdx.x;
	rt_uint y = blockIdx.y * blockDim.y + threadIdx.y;
	if (x >= settings.width || y >= settings.height)
		return;

	rt_uint index = y * settings.width + x;
	RtRng rng = rt_pixel_rng(settings, x, y);
	RtVec3 pixel_sample = rt_render_pixel_sample(primitives, virtual_lights, camera, settings, x, y, &rng);

	RtVec3 sum = rt_film_accumulate(accumulation[index], pixel_sample, settings.frame_index);
	accumulation[index] = sum;
	pixels[index] = rt_film_pack_bgra8(rt_film_average(sum, settings.frame_index + 1u));
}

unsigned int blocks_for(unsigned int items, unsigned int block_size)
{
	return (items + block_size - 1) / block_size;
}

} // namespace

cudaError_t launch_light_pass(const RtPrimitive* primitives, const rt_uint* emitter_indices,
                              RtRenderSettings settings, RtVirtualLight* virtual_lights,
                              cudaStream_t stream)
{
	if (settings.virtual_light_count == 0)
		return cudaSuccess;
	unsigned int blocks = blocks_for(settings.virtual_light_count, kLightPassBlockSize);
	trace_light_paths<<<blocks, kLightPassBlockSize, 0, stream>>>(primitives, emitter_indices, settings,
	                                                              virtual_lights);
	return cudaGetLastError();
}

cudaError_t launch_camera_pass(const RtPrimitive* primitives, const RtVirtualLight* virtual_lights,
                               RtRenderSettings settings, RtCamera camera,
                               RtVec3* accumulation, rt_uint* pixels, cudaStream_t stream)
{
	dim3 grid(blocks_for(settings.width, kCameraPassBlockSize.x),
	          blocks_for(settings.height, kCameraPassBlockSize.y));
	trace_camera_paths<<<grid, kCameraPassBlockSize, 0, stream>>>(primitives, virtual_lights, settings,
	                                                              camera, accumulation, pixels);
	return cudaGetLastError();
}
