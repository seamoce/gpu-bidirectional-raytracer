#include "render_config.h"

RenderConfig render_config_default(void)
{
	RenderConfig config;
	config.width = 640;
	config.height = 480;
	config.seed = 1u;
	config.virtual_light_count = RT_DEFAULT_VIRTUAL_LIGHT_COUNT;
	config.max_camera_depth = RT_DEFAULT_MAX_CAMERA_DEPTH;
	config.max_light_depth = RT_DEFAULT_MAX_LIGHT_DEPTH;
	return config;
}

RtRenderSettings render_config_to_settings(const RenderConfig* config, uint32_t primitive_count,
                                           uint32_t emitter_count, uint32_t frame_index)
{
	RtRenderSettings s;
	s.width = config->width;
	s.height = config->height;
	s.frame_index = frame_index;
	s.seed = config->seed;
	s.primitive_count = primitive_count;
	s.emitter_count = emitter_count;
	s.virtual_light_count = config->virtual_light_count;
	s.max_camera_depth = config->max_camera_depth;
	s.max_light_depth = config->max_light_depth;
	return s;
}
