/*
 * cpu_path_tracer.h - reference backend: runs the shared kernels in plain C
 * loops (OpenMP-parallel when available). Used for unit tests, for golden
 * images, and on machines without a supported GPU.
 */
#ifndef BACKENDS_CPU_PATH_TRACER_H
#define BACKENDS_CPU_PATH_TRACER_H

#include <stdint.h>

#include "host/render_config.h"
#include "host/scene.h"
#include "kernel/rt_kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CpuPathTracer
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
} CpuPathTracer;

/* Returns 0 on success, -1 when out of memory. */
int cpu_path_tracer_create(CpuPathTracer* renderer, const Scene* scene, const RenderConfig* config);
void cpu_path_tracer_destroy(CpuPathTracer* renderer);

/* Sets the view and restarts accumulation. */
void cpu_path_tracer_set_camera(CpuPathTracer* renderer, RtCamera camera);

/* Restarts accumulation and re-reads the scene's light list (after scene edits). */
void cpu_path_tracer_reset(CpuPathTracer* renderer);

/* Adds one sample per pixel: light pass, then camera pass. */
void cpu_path_tracer_render_frame(CpuPathTracer* renderer);

/* Mean linear radiance of a pixel over all frames so far. */
RtVec3 cpu_path_tracer_pixel_average(const CpuPathTracer* renderer, uint32_t x, uint32_t y);

#ifdef __cplusplus
}
#endif

#endif /* BACKENDS_CPU_PATH_TRACER_H */
