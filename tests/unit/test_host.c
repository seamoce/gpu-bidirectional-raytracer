/* Tests for the host-side modules in src/core and src/cpu. */
#include <dirent.h>
#include <stdlib.h>
#include <string.h>

#include "core/camera_rig.h"
#include "core/cli_options.h"
#include "core/image_io.h"
#include "core/scene.h"
#include "cpu/cpu_renderer.h"
#include "test_framework.h"

#ifndef TEST_ASSET_DIR
#define TEST_ASSET_DIR "assets/scenes"
#endif

/* ----------------------------------------------------------------- scene */

static const char valid_scene[] =
    "# comment\n"
    "camera 1 2 3  4 5 6\n"
    "\n"
    "size 2\n"
    "sphere 10  0 0 0   0 0 0   0.5 0.5 0.5  0\n"
    "sphere 2   1 2 3   4 4 4   0 0 0        3\r\n";

TEST(scene_parses_valid_text)
{
	Scene scene;
	char error[128] = "";
	EXPECT_EQ_INT(SCENE_OK, scene_parse(valid_scene, &scene, error, sizeof(error)));
	EXPECT_EQ_INT(2, scene.sphere_count);
	EXPECT_VEC3_NEAR(rt_vec3(1.f, 2.f, 3.f), scene.camera_origin, 0);
	EXPECT_VEC3_NEAR(rt_vec3(4.f, 5.f, 6.f), scene.camera_target, 0);
	EXPECT_NEAR(2.f, scene.spheres[1].radius, 0);
	EXPECT_VEC3_NEAR(rt_vec3_splat(4.f), scene.spheres[1].emission, 0);
	EXPECT_EQ_INT(RT_MATERIAL_LIGHT, scene.spheres[1].material);

	uint32_t emitters[4];
	EXPECT_EQ_INT(1, scene_collect_emitters(&scene, emitters, 4));
	EXPECT_EQ_INT(1, emitters[0]);
	scene_destroy(&scene);
	EXPECT_TRUE(scene.spheres == NULL);
}

static void expect_syntax_error(TestContext* ctx, const char* text, const char* expected_fragment)
{
	Scene scene;
	char error[256] = "";
	EXPECT_EQ_INT(SCENE_ERROR_SYNTAX, scene_parse(text, &scene, error, sizeof(error)));
	EXPECT_TRUE(scene.spheres == NULL);
	if (!strstr(error, expected_fragment))
	{
		fprintf(stderr, "    error was: %s\n", error);
		EXPECT_TRUE(strstr(error, expected_fragment) != NULL);
	}
}

TEST(scene_rejects_malformed_input)
{
	expect_syntax_error(ctx, "", "camera");
	expect_syntax_error(ctx, "camera 1 2 3\nsize 1\n", "camera");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 0\n", "size");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 2\nsphere 1 0 0 0 0 0 0 1 1 1 0\n", "ends after 1");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 1\nsphere 1 0 0 0 0 0 0 1 1 1 7\n", "sphere #0");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 1\nsphere -1 0 0 0 0 0 0 1 1 1 0\n", "sphere #0");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 1\nsphere 1 0 0 0 0 0 0 1 1 1 0 9\n", "sphere #0");
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 1\nsphere 1 0 0 0 0 0 0 1 1 1 0\nsphere 1 0 0 0 0 0 0 1 1 1 0\n", "more spheres");
}

TEST(scene_reports_missing_file)
{
	Scene scene;
	char error[256] = "";
	EXPECT_EQ_INT(SCENE_ERROR_IO, scene_load_file("does/not/exist.scn", &scene, error, sizeof(error)));
	EXPECT_TRUE(strstr(error, "exist.scn") != NULL);
}

TEST(all_bundled_scenes_load)
{
	DIR* dir = opendir(TEST_ASSET_DIR);
	EXPECT_TRUE(dir != NULL);
	if (!dir)
		return;
	int loaded = 0;
	struct dirent* entry;
	while ((entry = readdir(dir)) != NULL)
	{
		size_t len = strlen(entry->d_name);
		if (len < 4 || strcmp(entry->d_name + len - 4, ".scn") != 0)
			continue;
		char path[512], error[256] = "";
		snprintf(path, sizeof(path), "%s/%s", TEST_ASSET_DIR, entry->d_name);
		Scene scene;
		SceneStatus status = scene_load_file(path, &scene, error, sizeof(error));
		if (status != SCENE_OK)
			fprintf(stderr, "    %s: %s\n", path, error);
		EXPECT_EQ_INT(SCENE_OK, status);
		EXPECT_TRUE(scene_collect_emitters(&scene, NULL, 0) > 0);
		scene_destroy(&scene);
		++loaded;
	}
	closedir(dir);
	EXPECT_TRUE(loaded >= 20);
}

TEST(builtin_cornell_box_has_one_light)
{
	Scene scene;
	EXPECT_EQ_INT(SCENE_OK, scene_create_cornell_box(&scene));
	EXPECT_EQ_INT(9, scene.sphere_count);
	EXPECT_EQ_INT(1, scene_collect_emitters(&scene, NULL, 0));
	scene_destroy(&scene);
}

/* ------------------------------------------------------------ camera rig */

static float distance_between(RtVec3 a, RtVec3 b)
{
	return rt_vec3_length(rt_vec3_sub(a, b));
}

TEST(camera_rig_translations_keep_view_direction)
{
	CameraRig rig = {rt_vec3(0.f, 0.f, 0.f), rt_vec3(0.f, 0.f, -10.f)};
	camera_rig_move_forward(&rig, 5.f);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -5.f), rig.origin, 1e-5);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -15.f), rig.target, 1e-5);
	camera_rig_move_right(&rig, 2.f);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 0.f, -5.f), rig.origin, 1e-5);
	camera_rig_move_up(&rig, 3.f);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 3.f, -15.f), rig.target, 1e-5);
}

TEST(camera_rig_yaw_rotates_about_vertical_axis)
{
	/* Regression: the old SpecialFunc reused the already-rotated component, shrinking the view vector. */
	CameraRig rig = {rt_vec3(1.f, 2.f, 3.f), rt_vec3(1.f, 5.f, -7.f)}; /* looking slightly up */
	float length = distance_between(rig.origin, rig.target);
	for (int i = 0; i < 45; ++i)
		camera_rig_yaw(&rig, RT_PI / 90.f); /* 45 * 2 deg = 90 deg */
	EXPECT_NEAR(length, distance_between(rig.origin, rig.target), 1e-3);
	EXPECT_NEAR(5.f, rig.target.y, 1e-3);
	EXPECT_VEC3_NEAR(rt_vec3(-9.f, 5.f, 3.f), rig.target, 1e-3);
}

TEST(camera_rig_pitch_preserves_distance_and_stops_before_vertical)
{
	CameraRig rig = {rt_vec3_zero(), rt_vec3(0.f, 0.f, -10.f)};
	camera_rig_pitch(&rig, 0.3f);
	EXPECT_NEAR(10.f, distance_between(rig.origin, rig.target), 1e-4);
	EXPECT_NEAR(10.f * sinf(0.3f), rig.target.y, 1e-3);
	for (int i = 0; i < 100; ++i)
		camera_rig_pitch(&rig, 0.1f);
	RtCamera cam = camera_rig_to_camera(&rig, 4, 3);
	EXPECT_TRUE(cam.forward.y < 0.9999f);
	EXPECT_TRUE(RT_ISFINITE(cam.right.x));
}

/* ---------------------------------------------------------------- cli */

TEST(cli_defaults_and_flags)
{
	CliOptions o;
	char error[128] = "";
	cli_options_set_defaults(&o);
	char* argv[] = {"prog", "--width", "320", "--height", "200", "--spp", "8", "--seed", "7",
	                "--out", "x.ppm", "--headless", "scene.scn"};
	EXPECT_EQ_INT(0, cli_options_parse(13, argv, &o, error, sizeof(error)));
	EXPECT_EQ_INT(320, o.render.width);
	EXPECT_EQ_INT(200, o.render.height);
	EXPECT_EQ_INT(8, o.samples);
	EXPECT_EQ_INT(7, o.render.seed);
	EXPECT_TRUE(o.headless);
	EXPECT_TRUE(strcmp(o.output_path, "x.ppm") == 0);
	EXPECT_TRUE(strcmp(o.scene_path, "scene.scn") == 0);
}

TEST(cli_accepts_legacy_positional_form)
{
	CliOptions o;
	char error[128] = "";
	cli_options_set_defaults(&o);
	char* argv[] = {"prog", "800", "600", "cornell.scn"};
	EXPECT_EQ_INT(0, cli_options_parse(4, argv, &o, error, sizeof(error)));
	EXPECT_EQ_INT(800, o.render.width);
	EXPECT_EQ_INT(600, o.render.height);
	EXPECT_TRUE(strcmp(o.scene_path, "cornell.scn") == 0);
}

TEST(cli_rejects_bad_input)
{
	char error[128];
	char* bad_number[] = {"prog", "--width", "-5"};
	char* missing_value[] = {"prog", "--spp"};
	char* unknown[] = {"prog", "--fast"};
	char* two_positional[] = {"prog", "a", "b"};
	char** cases[] = {bad_number, missing_value, unknown, two_positional};
	int counts[] = {3, 2, 2, 3};
	for (int i = 0; i < 4; ++i)
	{
		CliOptions o;
		cli_options_set_defaults(&o);
		error[0] = '\0';
		EXPECT_EQ_INT(-1, cli_options_parse(counts[i], cases[i], &o, error, sizeof(error)));
		EXPECT_TRUE(error[0] != '\0');
	}
}

/* ------------------------------------------------------------- image io */

TEST(ppm_writer_emits_header_and_rgb)
{
	const char* path = "build/test_image.ppm";
	uint32_t pixels[2] = {rt_film_pack_bgra8(rt_vec3(1.f, 0.f, 0.f)), rt_film_pack_bgra8(rt_vec3(0.f, 0.f, 1.f))};
	EXPECT_EQ_INT(0, image_write_ppm(path, 2, 1, pixels));

	unsigned char buffer[64];
	FILE* f = fopen(path, "rb");
	EXPECT_TRUE(f != NULL);
	if (!f)
		return;
	size_t n = fread(buffer, 1, sizeof(buffer), f);
	fclose(f);
	remove(path);

	const char header[] = "P6\n2 1\n255\n";
	EXPECT_EQ_INT(sizeof(header) - 1 + 6, n);
	EXPECT_TRUE(memcmp(buffer, header, sizeof(header) - 1) == 0);
	const unsigned char rgb[6] = {255, 0, 0, 0, 0, 255};
	EXPECT_TRUE(memcmp(buffer + sizeof(header) - 1, rgb, 6) == 0);
}

/* ---------------------------------------------------------- cpu renderer */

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
	CpuRenderer a, b;
	cpu_renderer_create(&a, scene, &ca);
	cpu_renderer_create(&b, scene, &cb);
	for (uint32_t i = 0; i < spp; ++i)
	{
		cpu_renderer_render_frame(&a);
		cpu_renderer_render_frame(&b);
	}
	double mse = 0.0;
	for (uint32_t y = 0; y < ca.height; ++y)
		for (uint32_t x = 0; x < ca.width; ++x)
		{
			RtVec3 d = rt_vec3_sub(cpu_renderer_pixel_average(&a, x, y), cpu_renderer_pixel_average(&b, x, y));
			mse += rt_vec3_dot(d, d);
		}
	cpu_renderer_destroy(&a);
	cpu_renderer_destroy(&b);
	return mse / (ca.width * ca.height);
}

TEST(cpu_renderer_is_deterministic_for_a_seed)
{
	Scene scene;
	scene_create_cornell_box(&scene);
	RenderConfig config = small_config(5);
	CpuRenderer a, b;
	EXPECT_EQ_INT(0, cpu_renderer_create(&a, &scene, &config));
	EXPECT_EQ_INT(0, cpu_renderer_create(&b, &scene, &config));
	for (int i = 0; i < 2; ++i)
	{
		cpu_renderer_render_frame(&a);
		cpu_renderer_render_frame(&b);
	}
	EXPECT_TRUE(memcmp(a.pixels, b.pixels, sizeof(uint32_t) * config.width * config.height) == 0);
	cpu_renderer_destroy(&a);
	cpu_renderer_destroy(&b);
	scene_destroy(&scene);
}

TEST(cpu_renderer_produces_finite_plausible_image)
{
	Scene scene;
	scene_create_cornell_box(&scene);
	RenderConfig config = small_config(1);
	CpuRenderer r;
	cpu_renderer_create(&r, &scene, &config);
	for (int i = 0; i < 8; ++i)
		cpu_renderer_render_frame(&r);

	double mean = 0.0;
	int non_finite = 0;
	for (uint32_t y = 0; y < config.height; ++y)
		for (uint32_t x = 0; x < config.width; ++x)
		{
			RtVec3 c = cpu_renderer_pixel_average(&r, x, y);
			non_finite += !(RT_ISFINITE(c.x) && RT_ISFINITE(c.y) && RT_ISFINITE(c.z));
			mean += (c.x + c.y + c.z) / 3.0 / (config.width * config.height);
		}
	EXPECT_EQ_INT(0, non_finite);
	EXPECT_TRUE(mean > 0.2 && mean < 2.0);

	/* Left wall is red, right wall is blue. */
	RtVec3 left = cpu_renderer_pixel_average(&r, 1, config.height / 2);
	RtVec3 right = cpu_renderer_pixel_average(&r, config.width - 2, config.height / 2);
	EXPECT_TRUE(left.x > left.z);
	EXPECT_TRUE(right.z > right.x);

	cpu_renderer_set_camera(&r, r.camera);
	EXPECT_EQ_INT(0, r.frame_count);
	cpu_renderer_destroy(&r);
	scene_destroy(&scene);
}

TEST(cpu_renderer_converges_with_more_samples)
{
	/* Two independent renders get closer as samples are added (Monte Carlo error ~ 1/spp). */
	Scene scene;
	scene_create_cornell_box(&scene);
	double few = render_difference(&scene, 2);
	double many = render_difference(&scene, 32);
	EXPECT_TRUE(many < few / 4.0);
	scene_destroy(&scene);
}

const TestSuite scene_suite = TEST_SUITE("core/scene",
                                         TEST_CASE(scene_parses_valid_text),
                                         TEST_CASE(scene_rejects_malformed_input),
                                         TEST_CASE(scene_reports_missing_file),
                                         TEST_CASE(all_bundled_scenes_load),
                                         TEST_CASE(builtin_cornell_box_has_one_light));

const TestSuite camera_rig_suite = TEST_SUITE("core/camera_rig",
                                              TEST_CASE(camera_rig_translations_keep_view_direction),
                                              TEST_CASE(camera_rig_yaw_rotates_about_vertical_axis),
                                              TEST_CASE(camera_rig_pitch_preserves_distance_and_stops_before_vertical));

const TestSuite cli_options_suite = TEST_SUITE("core/cli_options",
                                               TEST_CASE(cli_defaults_and_flags),
                                               TEST_CASE(cli_accepts_legacy_positional_form),
                                               TEST_CASE(cli_rejects_bad_input));

const TestSuite image_io_suite = TEST_SUITE("core/image_io",
                                            TEST_CASE(ppm_writer_emits_header_and_rgb));

const TestSuite cpu_renderer_suite = TEST_SUITE("cpu/cpu_renderer",
                                                TEST_CASE(cpu_renderer_is_deterministic_for_a_seed),
                                                TEST_CASE(cpu_renderer_produces_finite_plausible_image),
                                                TEST_CASE(cpu_renderer_converges_with_more_samples));
