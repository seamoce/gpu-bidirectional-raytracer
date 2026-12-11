/* Unit tests for src/kernel/rt_geometry.h. */
#include "kernel/rt_geometry.h"

#include "test_framework.h"

static RtPrimitive make_sphere(float radius, RtVec3 position)
{
	RtPrimitive s = {0};
	s.shape = RT_SHAPE_SPHERE;
	s.radius = radius;
	s.position = position;
	return s;
}

static RtPrimitive skew_quad(void)
{
	RtPrimitive q = {0};
	q.shape = RT_SHAPE_QUAD;
	q.position = rt_vec3(-1.f, -1.f, -4.f);
	q.edge_u = rt_vec3(2.f, 0.f, 0.f);
	q.edge_v = rt_vec3(1.f, 2.f, 0.f);
	return q;
}

static RtRay along_z_at(float x, float y)
{
	return rt_ray(rt_vec3(x, y, 0.f), rt_vec3(0.f, 0.f, -1.f));
}

TEST(sphere_intersect_hit_from_outside)
{
	RtPrimitive s = make_sphere(1.f, rt_vec3(0.f, 0.f, -5.f));
	EXPECT_NEAR(4.f, rt_primitive_intersect(&s, along_z_at(0.f, 0.f)), 1e-5);
}

TEST(sphere_intersect_miss_and_behind)
{
	RtPrimitive s = make_sphere(1.f, rt_vec3(0.f, 0.f, -5.f));
	EXPECT_NEAR(0.f, rt_primitive_intersect(&s, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 1.f, 0.f))), 0);
	EXPECT_NEAR(0.f, rt_primitive_intersect(&s, rt_ray(rt_vec3_zero(), rt_vec3(0.f, 0.f, 1.f))), 0);
}

TEST(sphere_intersect_from_inside_returns_far_side)
{
	RtPrimitive s = make_sphere(2.f, rt_vec3_zero());
	EXPECT_NEAR(2.f, rt_primitive_intersect(&s, rt_ray(rt_vec3_zero(), rt_vec3(1.f, 0.f, 0.f))), 1e-5);
}

TEST(sphere_intersect_ignores_hits_closer_than_epsilon)
{
	/* A ray leaving the surface must not re-hit its own sphere, even when
	 * float error puts its origin slightly inside. */
	RtPrimitive s = make_sphere(1.f, rt_vec3_zero());
	EXPECT_NEAR(0.f, rt_primitive_intersect(&s, rt_ray(rt_vec3(0.999f, 0.f, 0.f), rt_vec3(1.f, 0.f, 0.f))), 0);
	/* Refracted ray entering from just outside: skip the near root, return the far side. */
	EXPECT_NEAR(2.001f, rt_primitive_intersect(&s, rt_ray(rt_vec3(1.001f, 0.f, 0.f), rt_vec3(-1.f, 0.f, 0.f))), 1e-4);
}

TEST(quad_intersects_only_within_its_edges)
{
	RtPrimitive q = skew_quad();
	EXPECT_NEAR(4.f, rt_primitive_intersect(&q, along_z_at(0.5f, 0.f)), 1e-6);
	EXPECT_NEAR(4.f, rt_primitive_intersect(&q, along_z_at(2.f, 1.f)), 1e-6); /* corner */
	/* Inside the bounding box but outside the skewed edges. */
	EXPECT_NEAR(0.f, rt_primitive_intersect(&q, along_z_at(-0.9f, 0.9f)), 0);
	EXPECT_NEAR(0.f, rt_primitive_intersect(&q, along_z_at(1.9f, -0.9f)), 0);
	EXPECT_NEAR(0.f, rt_primitive_intersect(&q, rt_ray(rt_vec3_zero(), rt_vec3(1.f, 0.f, 0.f))), 0);
	EXPECT_NEAR(0.f, rt_primitive_intersect(&q, rt_ray(rt_vec3(0.5f, 0.f, -3.999f), rt_vec3(0.f, 0.f, -1.f))), 0);
}

TEST(scene_intersect_returns_nearest_primitive_and_geometric_normal)
{
	RtPrimitive primitives[] = {make_sphere(1.f, rt_vec3(0.f, 0.f, -10.f)), skew_quad()};
	RtRay front = along_z_at(0.f, 0.f);
	RtHit hit = rt_scene_intersect(primitives, 2u, front);
	EXPECT_TRUE(hit.found);
	EXPECT_EQ_INT(1, hit.primitive_index);
	EXPECT_NEAR(4.f, hit.distance, 1e-5);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 1.f), hit.normal, 1e-6);

	RtRay back = rt_ray(rt_vec3(0.f, 0.f, -5.f), rt_vec3(0.f, 0.f, 1.f));
	hit = rt_scene_intersect(primitives, 2u, back);
	EXPECT_TRUE(hit.found);
	EXPECT_EQ_INT(1, hit.primitive_index);
	EXPECT_NEAR(1.f, hit.distance, 1e-6);
	RtSurface surface = rt_surface_at(back, hit);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 1.f), surface.normal, 1e-6);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -1.f), surface.oriented_normal, 1e-6);

	primitives[0].position.z = -3.f;
	hit = rt_scene_intersect(primitives, 2u, front);
	EXPECT_TRUE(hit.found);
	EXPECT_EQ_INT(0, hit.primitive_index);
	EXPECT_NEAR(2.f, hit.distance, 1e-5);
	EXPECT_FALSE(rt_scene_intersect(primitives, 2u, along_z_at(3.f, 0.f)).found);
}

TEST(surface_sampling_reports_shape_area_and_normal)
{
	RtPrimitive q = skew_quad();
	RtSurfaceSample sample = rt_sample_surface(q, 0.75f, 0.25f);
	EXPECT_VEC3_NEAR(rt_vec3(0.75f, -0.5f, -4.f), sample.point, 1e-6);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 1.f), sample.normal, 1e-6);
	EXPECT_NEAR(0.25f, sample.pdf_area, 1e-6);

	RtPrimitive s = make_sphere(2.f, rt_vec3(0.f, 0.f, -5.f));
	sample = rt_sample_surface(s, 0.f, 0.f);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -3.f), sample.point, 1e-6);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 1.f), sample.normal, 1e-6);
	EXPECT_NEAR(1.f / (16.f * RT_PI), sample.pdf_area, 1e-6);
}

TEST(scene_occluded_respects_distance_and_emitters)
{
	RtPrimitive q = skew_quad();
	q.material.emission = rt_vec3_splat(1.f);
	RtRay r = along_z_at(0.5f, 0.f);
	EXPECT_TRUE(rt_scene_occluded(&q, 1u, r, 10.f, false));
	EXPECT_FALSE(rt_scene_occluded(&q, 1u, r, 4.f, false));
	EXPECT_FALSE(rt_scene_occluded(&q, 1u, r, 10.f, true));
}

const TestSuite rt_geometry_suite = TEST_SUITE("rt_geometry",
                                               TEST_CASE(sphere_intersect_hit_from_outside),
                                               TEST_CASE(sphere_intersect_miss_and_behind),
                                               TEST_CASE(sphere_intersect_from_inside_returns_far_side),
                                               TEST_CASE(sphere_intersect_ignores_hits_closer_than_epsilon),
                                               TEST_CASE(quad_intersects_only_within_its_edges),
                                               TEST_CASE(scene_intersect_returns_nearest_primitive_and_geometric_normal),
                                               TEST_CASE(surface_sampling_reports_shape_area_and_normal),
                                               TEST_CASE(scene_occluded_respects_distance_and_emitters));
