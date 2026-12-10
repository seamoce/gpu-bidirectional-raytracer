/* Tests for rt_geometry.h, rt_scattering.h, rt_camera.h, rt_film.h. */
#include "rt/rt_kernel.h"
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

/* -------------------------------------------------------------- geometry */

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

/* ------------------------------------------------------------ scattering */

TEST(reflect_mirrors_about_normal)
{
	RtVec3 in = rt_vec3_normalize(rt_vec3(1.f, -1.f, 0.f));
	RtVec3 out = rt_reflect(in, rt_vec3(0.f, 1.f, 0.f));
	EXPECT_VEC3_NEAR(rt_vec3_normalize(rt_vec3(1.f, 1.f, 0.f)), out, 1e-6);
}

TEST(dielectric_is_energy_conserving_on_average)
{
	/* P * (Re/P) + (1-P) * (Tr/(1-P)) = Re + Tr = 1 for every angle. */
	RtVec3 n = rt_vec3(0.f, 1.f, 0.f);
	for (int a = 0; a < 9; ++a)
	{
		float theta = (float)a / 9.f * 0.5f * RT_PI;
		RtVec3 in = rt_vec3(sinf(theta), -cosf(theta), 0.f);
		const int n_samples = 4000;
		double mean_weight = 0.0;
		for (int i = 0; i < n_samples; ++i)
		{
			float u = ((float)i + 0.5f) / n_samples;
			mean_weight += rt_sample_dielectric(in, n, n, u).weight / n_samples;
		}
		EXPECT_NEAR(1.0, mean_weight, 1e-3);
	}
}

TEST(dielectric_refracts_by_snells_law)
{
	RtVec3 n = rt_vec3(0.f, 1.f, 0.f);
	float theta_i = 0.5f;
	RtVec3 in = rt_vec3(sinf(theta_i), -cosf(theta_i), 0.f);
	RtDielectricSample s = rt_sample_dielectric(in, n, n, 0.999f); /* pick refraction */
	EXPECT_FALSE(s.is_reflection);
	EXPECT_NEAR(1.f, rt_vec3_length(s.direction), 1e-5);
	EXPECT_TRUE(s.direction.y < 0.f);
	float sin_t = s.direction.x;
	EXPECT_NEAR(RT_AIR_IOR * sinf(theta_i), RT_GLASS_IOR * sin_t, 1e-4);
}

TEST(dielectric_total_internal_reflection_from_inside)
{
	/* Leaving glass at 60 degrees (> critical angle 41.8) must reflect. */
	RtVec3 outward = rt_vec3(0.f, 1.f, 0.f);
	RtVec3 inward_facing = rt_vec3(0.f, -1.f, 0.f);
	float theta = RT_PI / 3.f;
	RtVec3 in = rt_vec3(sinf(theta), cosf(theta), 0.f);
	for (int i = 0; i < 10; ++i)
	{
		RtDielectricSample s = rt_sample_dielectric(in, outward, inward_facing, i / 10.f);
		EXPECT_TRUE(s.is_reflection);
		EXPECT_NEAR(1.f, s.weight, 0);
	}
}

TEST(scatter_dispatches_on_material)
{
	RtRng rng = rt_rng_create(0u, 0u, 0u);
	RtVec3 n = rt_vec3(0.f, 1.f, 0.f);
	RtVec3 in = rt_vec3_normalize(rt_vec3(1.f, -1.f, 0.f));
	RtSphere s = make_sphere(1.f, rt_vec3_zero(), rt_vec3_zero(), RT_MATERIAL_DIFFUSE);

	RtScatter d = rt_scatter(s, rt_vec3_zero(), n, n, in, &rng);
	EXPECT_FALSE(d.is_specular);
	EXPECT_TRUE(rt_vec3_dot(d.ray.direction, n) >= 0.f);
	EXPECT_VEC3_NEAR(s.color, d.weight, 0);

	s.material = RT_MATERIAL_SPECULAR;
	RtScatter m = rt_scatter(s, rt_vec3_zero(), n, n, in, &rng);
	EXPECT_TRUE(m.is_specular);
	EXPECT_VEC3_NEAR(rt_reflect(in, n), m.ray.direction, 1e-6);
}

/* ---------------------------------------------------------------- camera */

TEST(camera_frame_is_orthonormal)
{
	RtCamera cam = rt_camera_look_at(rt_vec3(1.f, 2.f, 3.f), rt_vec3(-4.f, 0.f, 7.f), 4.f / 3.f, 0.5f);
	EXPECT_NEAR(1.f, rt_vec3_length(cam.forward), 1e-5);
	EXPECT_NEAR(1.f, rt_vec3_length(cam.right), 1e-5);
	EXPECT_NEAR(1.f, rt_vec3_length(cam.up), 1e-5);
	EXPECT_NEAR(0.f, rt_vec3_dot(cam.forward, cam.right), 1e-5);
	EXPECT_NEAR(0.f, rt_vec3_dot(cam.forward, cam.up), 1e-5);
	EXPECT_NEAR(0.f, rt_vec3_dot(cam.right, cam.up), 1e-5);
	EXPECT_TRUE(cam.up.y > 0.f);
	EXPECT_NEAR(0.5f * 4.f / 3.f, cam.tan_half_fov_x, 1e-6);
}

TEST(camera_handles_looking_straight_down)
{
	RtCamera cam = rt_camera_look_at(rt_vec3_zero(), rt_vec3(0.f, -1.f, 0.f), 1.f, 0.5f);
	EXPECT_NEAR(1.f, rt_vec3_length(cam.right), 1e-5);
	EXPECT_TRUE(RT_ISFINITE(cam.up.x) && RT_ISFINITE(cam.up.y) && RT_ISFINITE(cam.up.z));
}

TEST(camera_rays_map_film_corners)
{
	RtCamera cam = rt_camera_look_at(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f), 2.f, 0.5f);
	RtRay center = rt_camera_generate_ray(cam, 0.5f, 0.5f);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -1.f), center.direction, 1e-6);

	RtRay top_left = rt_camera_generate_ray(cam, 0.f, 0.f);
	EXPECT_TRUE(top_left.direction.x < 0.f);                               /* left  */
	EXPECT_TRUE(top_left.direction.y > 0.f);                               /* top: row 0 is the top row */
	EXPECT_NEAR(-1.f, top_left.direction.x / -top_left.direction.z, 1e-5); /* tan_x = 2 * 0.5 */
	EXPECT_NEAR(0.5f, top_left.direction.y / -top_left.direction.z, 1e-5);
}

/* ------------------------------------------------------------------ film */

TEST(film_encode_channel_applies_gamma_and_clamps)
{
	EXPECT_EQ_INT(0, rt_film_encode_channel(0.f));
	EXPECT_EQ_INT(0, rt_film_encode_channel(-3.f));
	EXPECT_EQ_INT(255, rt_film_encode_channel(1.f));
	EXPECT_EQ_INT(255, rt_film_encode_channel(42.f));
	EXPECT_EQ_INT(186, rt_film_encode_channel(0.5f)); /* 0.5^(1/2.2) * 255 */
}

TEST(film_pack_bgra8_byte_order)
{
	rt_uint packed = rt_film_pack_bgra8(rt_vec3(1.f, 0.f, 0.f));
	EXPECT_EQ_INT(0xFFFF0000u, packed); /* bytes in memory: B=0 G=0 R=255 A=255 */
	EXPECT_EQ_INT(0xFF0000FFu, rt_film_pack_bgra8(rt_vec3(0.f, 0.f, 1.f)));
}

TEST(film_accumulation_averages_and_rejects_nan)
{
	RtVec3 sum = rt_film_accumulate(rt_vec3_splat(123.f), rt_vec3_splat(1.f), 0u); /* restart */
	sum = rt_film_accumulate(sum, rt_vec3_splat(3.f), 1u);
	sum = rt_film_accumulate(sum, rt_vec3(NAN, INFINITY, 2.f), 2u);
	EXPECT_VEC3_NEAR(rt_vec3_splat(4.f / 3.f), rt_film_average(sum, 3u), 1e-6);
}

const TestSuite geometry_suite = TEST_SUITE("rt_geometry",
                                            TEST_CASE(sphere_intersect_hit_from_outside),
                                            TEST_CASE(sphere_intersect_miss_and_behind),
                                            TEST_CASE(sphere_intersect_from_inside_returns_far_side),
                                            TEST_CASE(sphere_intersect_ignores_hits_closer_than_epsilon),
                                            TEST_CASE(scene_intersect_returns_nearest_sphere),
                                            TEST_CASE(scene_occluded_respects_distance_and_emitters));

const TestSuite scattering_suite = TEST_SUITE("rt_scattering",
                                              TEST_CASE(reflect_mirrors_about_normal),
                                              TEST_CASE(dielectric_is_energy_conserving_on_average),
                                              TEST_CASE(dielectric_refracts_by_snells_law),
                                              TEST_CASE(dielectric_total_internal_reflection_from_inside),
                                              TEST_CASE(scatter_dispatches_on_material));

const TestSuite camera_suite = TEST_SUITE("rt_camera",
                                          TEST_CASE(camera_frame_is_orthonormal),
                                          TEST_CASE(camera_handles_looking_straight_down),
                                          TEST_CASE(camera_rays_map_film_corners));

const TestSuite film_suite = TEST_SUITE("rt_film",
                                        TEST_CASE(film_encode_channel_applies_gamma_and_clamps),
                                        TEST_CASE(film_pack_bgra8_byte_order),
                                        TEST_CASE(film_accumulation_averages_and_rejects_nan));
