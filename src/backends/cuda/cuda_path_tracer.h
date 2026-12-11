/*
 * cuda_path_tracer.h - the CUDA rendering backend, behind a C interface.
 *
 * Mirrors MetalPathTracer: owns device buffers and encodes one progressive
 * sample per pixel per frame. No windowing or file I/O.
 * Functions returning int give 0 on success and -1 on error, with a message
 * in `error` (if given).
 */
#ifndef BACKENDS_CUDA_PATH_TRACER_H
#define BACKENDS_CUDA_PATH_TRACER_H

#include <stddef.h>
#include <stdint.h>

#include "host/render_config.h"
#include "host/scene.h"
#include "kernel/rt_camera.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CudaPathTracer CudaPathTracer;

/* Uses the current CUDA device. Returns NULL on error. */
CudaPathTracer* cuda_path_tracer_create(const RenderConfig* config, char* error, size_t error_size);
void cuda_path_tracer_destroy(CudaPathTracer* tracer);

/* Name of the GPU in use, e.g. for logging. */
const char* cuda_path_tracer_device_name(const CudaPathTracer* tracer);

/* Copies the primitives to the GPU and restarts accumulation. Call again after editing the scene. */
int cuda_path_tracer_upload_scene(CudaPathTracer* tracer, const Scene* scene, char* error, size_t error_size);

/* Changes the view and restarts accumulation. */
void cuda_path_tracer_set_camera(CudaPathTracer* tracer, RtCamera camera);

void cuda_path_tracer_reset(CudaPathTracer* tracer);

/* Queues the light pass and camera pass for one more sample per pixel (asynchronous). */
int cuda_path_tracer_render_frame(CudaPathTracer* tracer, char* error, size_t error_size);

/* Waits for queued frames and copies width*height BGRA8 pixels (top row first) to `pixels`. */
int cuda_path_tracer_read_pixels(CudaPathTracer* tracer, uint32_t* pixels, char* error, size_t error_size);

uint32_t cuda_path_tracer_frame_count(const CudaPathTracer* tracer);

#ifdef __cplusplus
}
#endif

#endif /* BACKENDS_CUDA_PATH_TRACER_H */
