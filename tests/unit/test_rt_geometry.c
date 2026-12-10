/* Unit tests for src/kernel/rt_geometry.h. */
#include "kernel/rt_geometry.h"

#include "test_framework.h"

static RtSphere make_sphere(float radius, RtVec3 position, RtVec3 emission, rt_uint material)
{
	RtSphere s;
	s.radius = radius;
	s.position = position;
	s.emission = emission;
	s.color = rt_vec3_splat(0.5f);
	s.material = material;
	return s;
}

TEST(sphere_intersect_hit_from_outside)
{
	RtSphere s = make_sphere(1.f, rt_vec3(0.f, 0.f, -5.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE);
	RtRay r = rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f));
	EXPECT_NEAR(4.f, rt_sphere_intersect(s, r), 1e-5);
}

TEST(sphere_intersect_miss_and_behind)
{
	RtSphere s = make_sphere(1.f, rt_vec3(0.f, 0.f, -5.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE);
	EXPECT_NEAR(0.f, rt_sphere_intersect(s, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 1.f, 0.f))), 0);
	EXPECT_NEAR(0.f, rt_sphere_intersect(s, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, 1.f))), 0);
}

TEST(sphere_intersect_from_inside_returns_far_side)
{
	RtSphere s = make_sphere(2.f, rt_vec3_zero(), rt_vec3_zero(), RT_MATERIAL_DIFFUSE);
	EXPECT_NEAR(2.f, rt_sphere_intersect(s, rt_ray(rt_vec3_zero(), rt_vec3(1.f, 0.f, 0.f))), 1e-5);
}

TEST(sphere_intersect_ignores_hits_closer_than_epsilon)
{
	/* A ray leaving the surface must not re-hit its own sphere, even when
	 * float error puts its origin slightly inside. */
	RtSphere s = make_sphere(1.f, rt_vec3_zero(), rt_vec3_zero(), RT_MATERIAL_DIFFUSE);
	EXPECT_NEAR(0.f, rt_sphere_intersect(s, rt_ray(rt_vec3(0.999f, 0.f, 0.f), rt_vec3(1.f, 0.f, 0.f))), 0);
	/* Refracted ray entering from just outside: skip the near root, return the far side. */
	EXPECT_NEAR(2.001f, rt_sphere_intersect(s, rt_ray(rt_vec3(1.001f, 0.f, 0.f), rt_vec3(-1.f, 0.f, 0.f))), 1e-4);
}

TEST(scene_intersect_returns_nearest_sphere)
{
	RtSphere spheres[] = {
	    make_sphere(1.f, rt_vec3(0.f, 0.f, -10.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	    make_sphere(1.f, rt_vec3(0.f, 0.f, -4.f), rt_vec3_zero(), RT_MATERIAL_DIFFUSE),
	};
	RtHit hit = rt_scene_intersect(spheres, 2u, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f)));
	EXPECT_TRUE(hit.found);
	EXPECT_EQ_INT(1, hit.sphere_index);
	EXPECT_NEAR(3.f, hit.distance, 1e-5);

	hit = rt_scene_intersect(spheres, 2u, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, 1.f)));
	EXPECT_FALSE(hit.found);
}

TEST(scene_occluded_respects_distance_and_emitters)
{
	RtSphere spheres[] = {
	    make_sphere(1.f, rt_vec3(0.f, 0.f, -5.f), rt_vec3_splat(1.f), RT_MATERIAL_DIFFUSE),
	};
	RtRay r = rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f));
	EXPECT_TRUE(rt_scene_occluded(spheres, 1u, r, 10.f, false));
	EXPECT_FALSE(rt_scene_occluded(spheres, 1u, r, 3.f, false));
	EXPECT_FALSE(rt_scene_occluded(spheres, 1u, r, 10.f, true));
}

const TestSuite rt_geometry_suite = TEST_SUITE("rt_geometry",
                                               TEST_CASE(sphere_intersect_hit_from_outside),
                                               TEST_CASE(sphere_intersect_miss_and_behind),
                                               TEST_CASE(sphere_intersect_from_inside_returns_far_side),
                                               TEST_CASE(sphere_intersect_ignores_hits_closer_than_epsilon),
                                               TEST_CASE(scene_intersect_returns_nearest_sphere),
                                               TEST_CASE(scene_occluded_respects_distance_and_emitters));
