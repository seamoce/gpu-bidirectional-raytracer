/* Unit tests for src/host/scene_loader.c. */
#include <dirent.h>
#include <string.h>
#include "host/scene_loader.h"

#include "test_framework.h"

#ifndef TEST_ASSET_DIR
#define TEST_ASSET_DIR "assets/scenes"
#endif

static const char valid_scene[] =
    "# comment\n"
    "camera 1 2 3  4 5 6\n"
    "\n"
    "size 2\n"
    "sphere 10  0 0 0   0 0 0   0.5 0.5 0.5  0\n"
    "sphere 2   1 2 3   4 4 4   0 0 0        3\r\n";

static void expect_syntax_error(TestContext* ctx, const char* text, const char* expected_fragment)
{
	Scene scene;
	char error[256] = "";
	EXPECT_EQ_INT(SCENE_ERROR_SYNTAX, scene_loader_parse(text, &scene, error, sizeof(error)));
	EXPECT_TRUE(scene.primitives == NULL);
	if (!strstr(error, expected_fragment))
	{
		fprintf(stderr, "    error was: %s\n", error);
		EXPECT_TRUE(strstr(error, expected_fragment) != NULL);
	}
}

TEST(scene_parses_valid_text)
{
	Scene scene;
	char error[128] = "";
	EXPECT_EQ_INT(SCENE_OK, scene_loader_parse(valid_scene, &scene, error, sizeof(error)));
	EXPECT_EQ_INT(2, scene.primitive_count);
	EXPECT_VEC3_NEAR(rt_vec3(1.f, 2.f, 3.f), scene.camera_origin, 0);
	EXPECT_VEC3_NEAR(rt_vec3(4.f, 5.f, 6.f), scene.camera_target, 0);
	EXPECT_EQ_INT(RT_SHAPE_SPHERE, scene.primitives[1].shape);
	EXPECT_NEAR(2.f, scene.primitives[1].radius, 0);
	EXPECT_VEC3_NEAR(rt_vec3_splat(4.f), scene.primitives[1].material.emission, 0);
	EXPECT_EQ_INT(RT_MATERIAL_LIGHT, scene.primitives[1].material.kind);

	uint32_t emitters[4];
	EXPECT_EQ_INT(1, scene_collect_emitters(&scene, emitters, 4));
	EXPECT_EQ_INT(1, emitters[0]);
	scene_destroy(&scene);
	EXPECT_TRUE(scene.primitives == NULL);
}

TEST(scene_parses_quads_and_rough_metal_alongside_legacy_records)
{
	const char text[] = "camera 0 0 5 0 0 0\nsize 3\n"
	                    "sphere 2 0 0 0  0 0 0  0.9 0.6 0.4  4 0.45\n"
	                    "quad -1 4 -1  2 0 0  0 0 2  4 4 4  0 0 0  0\n"
	                    "sphere 1 4 0 0  0 0 0  1 1 1  2\n";
	Scene scene;
	EXPECT_EQ_INT(SCENE_OK, scene_loader_parse(text, &scene, NULL, 0));
	if (!scene.primitives)
		return;
	EXPECT_EQ_INT(3, scene.primitive_count);
	EXPECT_EQ_INT(RT_SHAPE_SPHERE, scene.primitives[0].shape);
	EXPECT_EQ_INT(RT_MATERIAL_ROUGH_METAL, scene.primitives[0].material.kind);
	EXPECT_NEAR(0.45f, scene.primitives[0].material.roughness, 0);
	EXPECT_EQ_INT(RT_SHAPE_QUAD, scene.primitives[1].shape);
	EXPECT_VEC3_NEAR(rt_vec3(-1.f, 4.f, -1.f), scene.primitives[1].position, 0);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 0.f, 0.f), scene.primitives[1].edge_u, 0);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 2.f), scene.primitives[1].edge_v, 0);
	uint32_t emitter = 0;
	EXPECT_EQ_INT(1, scene_collect_emitters(&scene, &emitter, 1));
	EXPECT_EQ_INT(1, emitter);
	scene_destroy(&scene);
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
	expect_syntax_error(ctx, "camera 0 0 0 0 0 1\nsize 1\nsphere 1 0 0 0 0 0 0 1 1 1 0\nsphere 1 0 0 0 0 0 0 1 1 1 0\n", "more primitives");
}

TEST(scene_rejects_invalid_quads_and_rough_metal)
{
	const char* bad_records[] = {
	    "quad 0 0 0  1 0 0  2 0 0  0 0 0  1 1 1  0", /* parallel edges */
	    "quad 0 0 0  nan 0 0  0 0 2  0 0 0  1 1 1  0",
	    "sphere 2 0 0 0  0 0 0  1 1 1  4",           /* missing roughness */
	    "sphere 2 0 0 0  0 0 0  1 1 1  4\n0.5",      /* not a single record */
	    "sphere 2 0 0 0  0 0 0  1 1 1  4 0",
	    "sphere 2 0 0 0  0 0 0  1 1 1  4 1.1",
	    "sphere 2 0 0 0  0 0 0  1 1 1  4 nan",
	    "sphere 2 0 0 0  0 0 0  1.2 1 1  4 0.4",     /* invalid reflectance */
	    "sphere 2 0 0 0  0 0 0  1 1 1  4 0.4 extra",
	};
	for (size_t i = 0; i < sizeof(bad_records) / sizeof(*bad_records); ++i)
	{
		char text[256];
		snprintf(text, sizeof(text), "camera 0 0 5 0 0 0\nsize 1\n%s\n", bad_records[i]);
		expect_syntax_error(ctx, text, "line 3: malformed");
	}
}

TEST(scene_reports_missing_file)
{
	Scene scene;
	char error[256] = "";
	EXPECT_EQ_INT(SCENE_ERROR_IO, scene_loader_load_file("does/not/exist.scn", &scene, error, sizeof(error)));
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
		SceneStatus status = scene_loader_load_file(path, &scene, error, sizeof(error));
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
	EXPECT_EQ_INT(SCENE_OK, scene_loader_cornell_box(&scene));
	EXPECT_EQ_INT(9, scene.primitive_count);
	EXPECT_EQ_INT(1, scene_collect_emitters(&scene, NULL, 0));
	scene_destroy(&scene);
}

const TestSuite scene_loader_suite = TEST_SUITE("scene_loader",
                                                TEST_CASE(scene_parses_valid_text),
                                                TEST_CASE(scene_parses_quads_and_rough_metal_alongside_legacy_records),
                                                TEST_CASE(scene_rejects_malformed_input),
                                                TEST_CASE(scene_rejects_invalid_quads_and_rough_metal),
                                                TEST_CASE(scene_reports_missing_file),
                                                TEST_CASE(all_bundled_scenes_load),
                                                TEST_CASE(builtin_cornell_box_has_one_light));
