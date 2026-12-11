/*
 * render_config.h - backend-independent render parameters and their
 * translation into the per-frame constants the kernels consume.
 */
#ifndef HOST_RENDER_CONFIG_H
#define HOST_RENDER_CONFIG_H

#include <stdint.h>

#include "kernel/rt_integrator.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RenderConfig
{
	uint32_t width;
	uint32_t height;
	uint32_t seed;
	uint32_t virtual_light_count;
	uint32_t max_camera_depth;
	uint32_t max_light_depth;
} RenderConfig;

RenderConfig render_config_default(void);

RtRenderSettings render_config_to_settings(const RenderConfig* config, uint32_t primitive_count,
                                           uint32_t emitter_count, uint32_t frame_index);

#ifdef __cplusplus
}
#endif

#endif /* HOST_RENDER_CONFIG_H */
