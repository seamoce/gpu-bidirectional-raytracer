/*
 * cpu_renderer.h - reference backend: runs the shared kernels in plain C
 * loops (OpenMP-parallel when available). Used for unit tests, for golden
 * images, and on machines without a supported GPU.
 */
#ifndef CPU_RENDERER_H
#define CPU_RENDERER_H

#include <stdint.h>

#include "core/render_config.h"
#include "core/scene.h"
#include "rt/rt_kernel.h"

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct CpuRenderer
	{
		const Scene* scene; /* borrowed; may be edited between frames */
		RenderConfig config;
		RtCamera camera;
		uint32_t* emitter_indices;
		uint32_t emitter_count;
		RtVirtualLight* virtual_lights;
		RtVec3* accumulation; /* per-pixel sum of samples */
		uint32_t* pixels;     /* per-pixel BGRA8, top row first */
		uint32_t frame_count;
	} CpuRenderer;

	/* Returns 0 on success, -1 when out of memory. */
	int cpu_renderer_create(CpuRenderer* renderer, const Scene* scene, const RenderConfig* config);
	void cpu_renderer_destroy(CpuRenderer* renderer);

	/* Sets the view and restarts accumulation. */
	void cpu_renderer_set_camera(CpuRenderer* renderer, RtCamera camera);

	/* Restarts accumulation and re-reads the scene's light list (after scene edits). */
	void cpu_renderer_reset(CpuRenderer* renderer);

	/* Adds one sample per pixel: light pass, then camera pass. */
	void cpu_renderer_render_frame(CpuRenderer* renderer);

	/* Mean linear radiance of a pixel over all frames so far. */
	RtVec3 cpu_renderer_pixel_average(const CpuRenderer* renderer, uint32_t x, uint32_t y);

#ifdef __cplusplus
}
#endif

#endif /* CPU_RENDERER_H */
