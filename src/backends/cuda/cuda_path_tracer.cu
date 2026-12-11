#include "cuda_path_tracer.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "path_tracer_kernels.cuh"

struct CudaPathTracer
{
	RenderConfig config;
	RtCamera camera;
	cudaStream_t stream;
	char device_name[256];

	uint32_t primitive_count;
	uint32_t emitter_count;
	uint32_t frame_count;

	RtPrimitive* primitives;        /* device */
	rt_uint* emitter_indices;       /* device, at least 1 element */
	RtVirtualLight* virtual_lights; /* device, at least 1 element */
	RtVec3* accumulation;           /* device */
	rt_uint* pixels;                /* device */
};

namespace
{

void set_error(char* error, size_t error_size, const char* format, ...)
{
	if (!error || error_size == 0)
		return;
	va_list args;
	va_start(args, format);
	vsnprintf(error, error_size, format, args);
	va_end(args);
}

bool check(cudaError_t status, const char* what, char* error, size_t error_size)
{
	if (status == cudaSuccess)
		return true;
	set_error(error, error_size, "%s: %s", what, cudaGetErrorString(status));
	return false;
}

size_t pixel_count(const CudaPathTracer* t)
{
	return (size_t)t->config.width * t->config.height;
}

} // namespace

extern "C" CudaPathTracer* cuda_path_tracer_create(const RenderConfig* config, char* error, size_t error_size)
{
	CudaPathTracer* t = (CudaPathTracer*)calloc(1, sizeof(CudaPathTracer));
	if (!t)
	{
		set_error(error, error_size, "out of memory");
		return NULL;
	}
	t->config = *config;

	int device = 0;
	cudaDeviceProp properties;
	size_t pixels = pixel_count(t);
	size_t vpls = config->virtual_light_count ? config->virtual_light_count : 1;

	bool ok = check(cudaGetDevice(&device), "cudaGetDevice", error, error_size) &&
	          check(cudaGetDeviceProperties(&properties, device), "cudaGetDeviceProperties", error, error_size) &&
	          check(cudaStreamCreate(&t->stream), "cudaStreamCreate", error, error_size) &&
	          check(cudaMalloc(&t->virtual_lights, vpls * sizeof(RtVirtualLight)), "allocating virtual lights", error, error_size) &&
	          check(cudaMalloc(&t->accumulation, pixels * sizeof(RtVec3)), "allocating accumulation buffer", error, error_size) &&
	          check(cudaMalloc(&t->pixels, pixels * sizeof(rt_uint)), "allocating pixel buffer", error, error_size);
	if (!ok)
	{
		cuda_path_tracer_destroy(t);
		return NULL;
	}
	snprintf(t->device_name, sizeof(t->device_name), "%s", properties.name);
	t->camera = rt_camera_look_at(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f),
	                              (float)config->width / (float)config->height, RT_DEFAULT_TAN_HALF_FOV_Y);
	return t;
}

extern "C" void cuda_path_tracer_destroy(CudaPathTracer* t)
{
	if (!t)
		return;
	cudaFree(t->primitives);
	cudaFree(t->emitter_indices);
	cudaFree(t->virtual_lights);
	cudaFree(t->accumulation);
	cudaFree(t->pixels);
	if (t->stream)
		cudaStreamDestroy(t->stream);
	free(t);
}

extern "C" const char* cuda_path_tracer_device_name(const CudaPathTracer* t)
{
	return t->device_name;
}

extern "C" int cuda_path_tracer_upload_scene(CudaPathTracer* t, const Scene* scene, char* error, size_t error_size)
{
	uint32_t emitter_count = scene_collect_emitters(scene, NULL, 0);
	size_t emitter_slots = emitter_count ? emitter_count : 1;
	uint32_t* emitters = (uint32_t*)calloc(emitter_slots, sizeof(uint32_t));
	if (!emitters)
	{
		set_error(error, error_size, "out of memory");
		return -1;
	}
	scene_collect_emitters(scene, emitters, emitter_count);

	/* Frames still queued may read the old buffers: wait before replacing them. */
	bool ok = check(cudaStreamSynchronize(t->stream), "waiting for queued frames", error, error_size);
	if (ok)
	{
		cudaFree(t->primitives);
		cudaFree(t->emitter_indices);
		t->primitives = NULL;
		t->emitter_indices = NULL;
		size_t primitive_bytes = scene->primitive_count * sizeof(RtPrimitive);
		ok = check(cudaMalloc(&t->primitives, primitive_bytes), "allocating primitives", error, error_size) &&
		     check(cudaMalloc(&t->emitter_indices, emitter_slots * sizeof(rt_uint)), "allocating emitter list", error, error_size) &&
		     check(cudaMemcpy(t->primitives, scene->primitives, primitive_bytes, cudaMemcpyHostToDevice),
		           "uploading primitives", error, error_size) &&
		     check(cudaMemcpy(t->emitter_indices, emitters, emitter_slots * sizeof(rt_uint), cudaMemcpyHostToDevice),
		           "uploading emitter list", error, error_size);
	}
	free(emitters);
	if (!ok)
		return -1;

	t->primitive_count = scene->primitive_count;
	t->emitter_count = emitter_count;
	cuda_path_tracer_reset(t);
	return 0;
}

extern "C" void cuda_path_tracer_set_camera(CudaPathTracer* t, RtCamera camera)
{
	t->camera = camera;
	cuda_path_tracer_reset(t);
}

extern "C" void cuda_path_tracer_reset(CudaPathTracer* t)
{
	t->frame_count = 0;
}

extern "C" int cuda_path_tracer_render_frame(CudaPathTracer* t, char* error, size_t error_size)
{
	if (!t->primitives)
	{
		set_error(error, error_size, "cuda_path_tracer_upload_scene() must be called before rendering");
		return -1;
	}
	RtRenderSettings settings = render_config_to_settings(&t->config, t->primitive_count, t->emitter_count, t->frame_count);

	/* Both launches go to the same stream, so the camera pass sees the light pass's output. */
	if (!check(launch_light_pass(t->primitives, t->emitter_indices, settings, t->virtual_lights, t->stream),
	           "light pass", error, error_size) ||
	    !check(launch_camera_pass(t->primitives, t->virtual_lights, settings, t->camera, t->accumulation,
	                              t->pixels, t->stream),
	           "camera pass", error, error_size))
		return -1;

	++t->frame_count;
	return 0;
}

extern "C" int cuda_path_tracer_read_pixels(CudaPathTracer* t, uint32_t* pixels, char* error, size_t error_size)
{
	bool ok = check(cudaMemcpyAsync(pixels, t->pixels, pixel_count(t) * sizeof(rt_uint), cudaMemcpyDeviceToHost, t->stream),
	                "downloading pixels", error, error_size) &&
	          check(cudaStreamSynchronize(t->stream), "rendering", error, error_size);
	return ok ? 0 : -1;
}

extern "C" uint32_t cuda_path_tracer_frame_count(const CudaPathTracer* t)
{
	return t->frame_count;
}
