/* Unit tests for src/host/render_config.c. */
#include "host/render_config.h"

#include "test_framework.h"

TEST(render_config_defaults_match_kernel_defaults)
{
	RenderConfig c = render_config_default();
	EXPECT_EQ_INT(640, c.width);
	EXPECT_EQ_INT(480, c.height);
	EXPECT_EQ_INT(RT_DEFAULT_VIRTUAL_LIGHT_COUNT, c.virtual_light_count);
	EXPECT_EQ_INT(RT_DEFAULT_MAX_CAMERA_DEPTH, c.max_camera_depth);
	EXPECT_EQ_INT(RT_DEFAULT_MAX_LIGHT_DEPTH, c.max_light_depth);
}

TEST(render_config_to_settings_copies_every_field)
{
	RenderConfig c = {320, 200, 7, 128, 5, 2};
	RtRenderSettings s = render_config_to_settings(&c, 11, 3, 42);
	EXPECT_EQ_INT(320, s.width);
	EXPECT_EQ_INT(200, s.height);
	EXPECT_EQ_INT(7, s.seed);
	EXPECT_EQ_INT(128, s.virtual_light_count);
	EXPECT_EQ_INT(5, s.max_camera_depth);
	EXPECT_EQ_INT(2, s.max_light_depth);
	EXPECT_EQ_INT(11, s.primitive_count);
	EXPECT_EQ_INT(3, s.emitter_count);
	EXPECT_EQ_INT(42, s.frame_index);
}

const TestSuite render_config_suite = TEST_SUITE("render_config",
                                                 TEST_CASE(render_config_defaults_match_kernel_defaults),
                                                 TEST_CASE(render_config_to_settings_copies_every_field));
