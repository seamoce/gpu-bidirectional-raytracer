/*
 * path_tracer.metal - Metal compute kernels.
 *
 * The kernels are deliberately thin: all rendering logic lives in the
 * portable headers under include/rt/, shared with the CPU reference renderer
 * and covered by the unit tests. Each kernel only maps a GPU thread to a
 * work item and reads/writes buffers.
 *
 * Buffer indices must match MetalPathTracer.m.
 */
#include <metal_stdlib>

#include "kernel/rt_kernel.h"

/* One thread per virtual point light. */
kernel void trace_light_paths(constant RtSphere* spheres [[buffer(0)]],
                              constant rt_uint* emitter_indices [[buffer(1)]],
                              constant RtRenderSettings& settings [[buffer(2)]],
                              device RtVirtualLight* virtual_lights [[buffer(3)]],
                              uint index [[thread_position_in_grid]])
{
	if (index >= settings.virtual_light_count)
		return;
	RtRenderSettings s = settings;
	RtRng rng = rt_light_path_rng(s, index);
	virtual_lights[index] = rt_trace_light_path(spheres, emitter_indices, s, index, &rng);
}

/* One thread per pixel: one new sample, accumulated and tone-mapped. */
kernel void trace_camera_paths(constant RtSphere* spheres [[buffer(0)]],
                               constant RtVirtualLight* virtual_lights [[buffer(1)]],
                               constant RtRenderSettings& settings [[buffer(2)]],
                               constant RtCamera& camera [[buffer(3)]],
                               device RtVec3* accumulation [[buffer(4)]],
                               device uint* pixels [[buffer(5)]],
                               uint2 gid [[thread_position_in_grid]])
{
	if (gid.x >= settings.width || gid.y >= settings.height)
		return;

	RtRenderSettings s = settings;
	uint index = gid.y * s.width + gid.x;
	RtRng rng = rt_pixel_rng(s, gid.x, gid.y);
	RtVec3 pixel_sample = rt_render_pixel_sample(spheres, virtual_lights, camera, s, gid.x, gid.y, &rng);

	RtVec3 sum = rt_film_accumulate(accumulation[index], pixel_sample, s.frame_index);
	accumulation[index] = sum;
	pixels[index] = rt_film_pack_bgra8(rt_film_average(sum, s.frame_index + 1u));
}
