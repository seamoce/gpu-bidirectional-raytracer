#include "cpu_path_tracer.h"

#include <stdlib.h>
#include <string.h>

static size_t pixel_count(const CpuPathTracer* r)
{
	return (size_t)r->config.width * r->config.height;
}

static int refresh_emitters(CpuPathTracer* r)
{
	uint32_t count = scene_collect_emitters(r->scene, NULL, 0);
	uint32_t* indices = (uint32_t*)realloc(r->emitter_indices, sizeof(uint32_t) * (count ? count : 1));
	if (!indices)
		return -1;
	r->emitter_indices = indices;
	r->emitter_count = scene_collect_emitters(r->scene, indices, count);
	return 0;
}

int cpu_path_tracer_create(CpuPathTracer* r, const Scene* scene, const RenderConfig* config)
{
	memset(r, 0, sizeof(*r));
	r->scene = scene;
	r->config = *config;

	size_t pixels = pixel_count(r);
	size_t vpls = config->virtual_light_count ? config->virtual_light_count : 1;
	r->accumulation = (RtVec3*)calloc(pixels, sizeof(RtVec3));
	r->pixels = (uint32_t*)calloc(pixels, sizeof(uint32_t));
	r->virtual_lights = (RtVirtualLight*)calloc(vpls, sizeof(RtVirtualLight));

	if (!r->accumulation || !r->pixels || !r->virtual_lights || refresh_emitters(r) != 0)
	{
		cpu_path_tracer_destroy(r);
		return -1;
	}

	r->camera = rt_camera_look_at(scene->camera_origin, scene->camera_target,
	                              (float)config->width / (float)config->height,
	                              RT_DEFAULT_TAN_HALF_FOV_Y);
	return 0;
}

void cpu_path_tracer_destroy(CpuPathTracer* r)
{
	free(r->accumulation);
	free(r->pixels);
	free(r->virtual_lights);
	free(r->emitter_indices);
	memset(r, 0, sizeof(*r));
}

void cpu_path_tracer_set_camera(CpuPathTracer* r, RtCamera camera)
{
	r->camera = camera;
	r->frame_count = 0;
}

void cpu_path_tracer_reset(CpuPathTracer* r)
{
	refresh_emitters(r);
	r->frame_count = 0;
}

static void run_light_pass(CpuPathTracer* r, RtRenderSettings settings)
{
	const int count = (int)settings.virtual_light_count;
#pragma omp parallel for schedule(static)
	for (int i = 0; i < count; ++i)
	{
		RtRng rng = rt_light_path_rng(settings, (rt_uint)i);
		r->virtual_lights[i] = rt_trace_light_path(r->scene->primitives, r->emitter_indices,
		                                           settings, (rt_uint)i, &rng);
	}
}

static void run_camera_pass(CpuPathTracer* r, RtRenderSettings settings)
{
	const int height = (int)settings.height;
#pragma omp parallel for schedule(dynamic, 4)
	for (int y = 0; y < height; ++y)
	{
		for (rt_uint x = 0; x < settings.width; ++x)
		{
			size_t index = (size_t)y * settings.width + x;
			RtRng rng = rt_pixel_rng(settings, x, (rt_uint)y);
			RtVec3 sample = rt_render_pixel_sample(r->scene->primitives, r->virtual_lights,
			                                       r->camera, settings, x, (rt_uint)y, &rng);
			RtVec3 sum = rt_film_accumulate(r->accumulation[index], sample, settings.frame_index);
			r->accumulation[index] = sum;
			r->pixels[index] = rt_film_pack_bgra8(rt_film_average(sum, settings.frame_index + 1));
		}
	}
}

void cpu_path_tracer_render_frame(CpuPathTracer* r)
{
	RtRenderSettings settings = render_config_to_settings(&r->config, r->scene->primitive_count,
	                                                      r->emitter_count, r->frame_count);
	run_light_pass(r, settings);
	run_camera_pass(r, settings);
	++r->frame_count;
}

RtVec3 cpu_path_tracer_pixel_average(const CpuPathTracer* r, uint32_t x, uint32_t y)
{
	return rt_film_average(r->accumulation[(size_t)y * r->config.width + x], r->frame_count);
}
