/* Unit tests for src/host/scene.c. */
#include <stdlib.h>

#include "host/scene.h"

#include "test_framework.h"

static RtPrimitive sphere_with_emission(float e)
{
	RtPrimitive s = {0};
	s.radius = 1.f;
	s.material.emission = rt_vec3_splat(e);
	return s;
}

TEST(scene_collect_emitters_counts_beyond_capacity)
{
	RtPrimitive spheres[] = {sphere_with_emission(0.f), sphere_with_emission(1.f), sphere_with_emission(0.f),
	                      sphere_with_emission(2.f), sphere_with_emission(3.f)};
	Scene scene = {spheres, 5, {0.f, 0.f, 0.f}, {0.f, 0.f, -1.f}};

	EXPECT_EQ_INT(3, scene_collect_emitters(&scene, NULL, 0));

	uint32_t indices[2] = {99, 99};
	EXPECT_EQ_INT(3, scene_collect_emitters(&scene, indices, 2)); /* total, even if truncated */
	EXPECT_EQ_INT(1, indices[0]);
	EXPECT_EQ_INT(3, indices[1]);
}

TEST(scene_destroy_releases_and_clears)
{
	Scene scene = {(RtPrimitive*)calloc(2, sizeof(RtPrimitive)), 2, {1.f, 2.f, 3.f}, {0.f, 0.f, 0.f}};
	scene_destroy(&scene);
	EXPECT_TRUE(scene.primitives == NULL);
	EXPECT_EQ_INT(0, scene.primitive_count);
	scene_destroy(&scene); /* idempotent */
	scene_destroy(NULL);
}

const TestSuite scene_suite = TEST_SUITE("scene",
                                         TEST_CASE(scene_collect_emitters_counts_beyond_capacity),
                                         TEST_CASE(scene_destroy_releases_and_clears));
