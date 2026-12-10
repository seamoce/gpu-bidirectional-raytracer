/* Unit tests for src/backends/cpu/cpu_path_tracer.c. */
#include <string.h>
#include "backends/cpu/cpu_path_tracer.h"
#include "host/scene_loader.h"

#include "test_framework.h"

static RenderConfig small_config(uint32_t seed)
{
	RenderConfig c = render_config_default();
	c.width = 32;
	c.height = 24;
	c.seed = seed;
	c.virtual_light_count = 256;
	return c;
}

static double render_difference(const Scene* scene, uint32_t spp)
{
	RenderConfig ca = small_config(1), cb = small_config(2);
	CpuPathTracer a, b;
	cpu_path_tracer_create(&a, scene, &ca);
	cpu_path_tracer_create(&b, scene, &cb);
	for (uint32_t i = 0; i < spp; ++i)
	{
		cpu_path_tracer_render_frame(&a);
		cpu_path_tracer_render_frame(&b);
	}
	double mse = 0.0;
	for (uint32_t y = 0; y < ca.height; ++y)
		for (uint32_t x = 0; x < ca.width; ++x)
		{
			RtVec3 d = rt_vec3_sub(cpu_path_tracer_pixel_average(&a, x, y), cpu_path_tracer_pixel_average(&b, x, y));
			mse += rt_vec3_dot(d, d);
		}
	cpu_path_tracer_destroy(&a);
	cpu_path_tracer_destroy(&b);
	return mse / (ca.width * ca.height);
}

TEST(cpu_path_tracer_is_deterministic_for_a_seed)
{
	Scene scene;
	scene_loader_cornell_box(&scene);
	RenderConfig config = small_config(5);
	CpuPathTracer a, b;
	EXPECT_EQ_INT(0, cpu_path_tracer_create(&a, &scene, &config));
	EXPECT_EQ_INT(0, cpu_path_tracer_create(&b, &scene, &config));
	for (int i = 0; i < 2; ++i)
	{
		cpu_path_tracer_render_frame(&a);
		cpu_path_tracer_render_frame(&b);
	}
	EXPECT_TRUE(memcmp(a.pixels, b.pixels, sizeof(uint32_t) * config.width * config.height) == 0);
	cpu_path_tracer_destroy(&a);
	cpu_path_tracer_destroy(&b);
	scene_destroy(&scene);
}

TEST(cpu_path_tracer_produces_finite_plausible_image)
{
	Scene scene;
	scene_loader_cornell_box(&scene);
	RenderConfig config = small_config(1);
	CpuPathTracer r;
	cpu_path_tracer_create(&r, &scene, &config);
	for (int i = 0; i < 8; ++i)
		cpu_path_tracer_render_frame(&r);

	double mean = 0.0;
	int non_finite = 0;
	for (uint32_t y = 0; y < config.height; ++y)
		for (uint32_t x = 0; x < config.width; ++x)
		{
			RtVec3 c = cpu_path_tracer_pixel_average(&r, x, y);
			non_finite += !(RT_ISFINITE(c.x) && RT_ISFINITE(c.y) && RT_ISFINITE(c.z));
			mean += (c.x + c.y + c.z) / 3.0 / (config.width * config.height);
		}
	EXPECT_EQ_INT(0, non_finite);
	EXPECT_TRUE(mean > 0.2 && mean < 2.0);

	/* Left wall is red, right wall is blue. */
	RtVec3 left = cpu_path_tracer_pixel_average(&r, 1, config.height / 2);
	RtVec3 right = cpu_path_tracer_pixel_average(&r, config.width - 2, config.height / 2);
	EXPECT_TRUE(left.x > left.z);
	EXPECT_TRUE(right.z > right.x);

	cpu_path_tracer_set_camera(&r, r.camera);
	EXPECT_EQ_INT(0, r.frame_count);
	cpu_path_tracer_destroy(&r);
	scene_destroy(&scene);
}

TEST(cpu_path_tracer_converges_with_more_samples)
{
	/* Two independent renders get closer as samples are added (Monte Carlo error ~ 1/spp). */
	Scene scene;
	scene_loader_cornell_box(&scene);
	double few = render_difference(&scene, 2);
	double many = render_difference(&scene, 32);
	EXPECT_TRUE(many < few / 4.0);
	scene_destroy(&scene);
}

const TestSuite cpu_path_tracer_suite = TEST_SUITE("cpu_path_tracer",
                                                   TEST_CASE(cpu_path_tracer_is_deterministic_for_a_seed),
                                                   TEST_CASE(cpu_path_tracer_produces_finite_plausible_image),
                                                   TEST_CASE(cpu_path_tracer_converges_with_more_samples));
