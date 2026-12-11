/* Unit tests for src/kernel/rt_scattering.h. */
#include "kernel/rt_scattering.h"

#include "test_framework.h"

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
	RtMaterial material = {rt_vec3_zero(), rt_vec3_splat(0.5f), RT_MATERIAL_DIFFUSE, 0.f};
	RtSurface surface = {rt_vec3_zero(), n, n, rt_vec3_dot(n, in)};

	RtScatter d = rt_scatter(material, surface, in, &rng);
	EXPECT_FALSE(d.is_specular);
	EXPECT_TRUE(rt_vec3_dot(d.ray.direction, n) >= 0.f);
	EXPECT_VEC3_NEAR(material.color, d.weight, 0);

	material.kind = RT_MATERIAL_SPECULAR;
	RtScatter m = rt_scatter(material, surface, in, &rng);
	EXPECT_TRUE(m.is_specular);
	EXPECT_VEC3_NEAR(rt_reflect(in, n), m.ray.direction, 1e-6);
}

TEST(rough_metal_is_reciprocal_and_roughness_broadens_the_lobe)
{
	RtMaterial metal = {rt_vec3_zero(), rt_vec3(0.9f, 0.6f, 0.3f), RT_MATERIAL_ROUGH_METAL, 0.5f};
	RtVec3 normal = rt_vec3(0.f, 1.f, 0.f);
	RtVec3 light = rt_vec3_normalize(rt_vec3(0.9f, 1.f, 0.f));
	RtVec3 reversed = rt_connection_response(metal, normal, light, normal);
	EXPECT_VEC3_NEAR(reversed, rt_connection_response(metal, normal, normal, light), 1e-5);
	EXPECT_TRUE(rt_vec3_is_zero(rt_connection_response(metal, normal, normal, rt_vec3_negate(light))));

	float narrow_center = rt_connection_response(metal, normal, normal, normal).x;
	float narrow_edge = reversed.x;
	metal.roughness = 0.9f;
	float broad_center = rt_connection_response(metal, normal, normal, normal).x;
	float broad_edge = rt_connection_response(metal, normal, normal, light).x;
	EXPECT_TRUE(narrow_center > broad_center);
	EXPECT_TRUE(broad_edge / broad_center > narrow_edge / narrow_center);
}

TEST(rough_metal_samples_match_evaluated_energy)
{
	/* Compare two independent estimates of integral f(v,l) * cos(l) dl:
	 * GGX scattering weights and direct evaluation with cosine sampling. */
	RtMaterial metal = {rt_vec3_zero(), rt_vec3_splat(0.9f), RT_MATERIAL_ROUGH_METAL, 0.6f};
	RtVec3 normal = rt_vec3(0.f, 1.f, 0.f);
	RtVec3 view = rt_vec3_normalize(rt_vec3(1.f, 0.4f, 0.f));
	RtSurface surface = {rt_vec3_zero(), normal, normal, -view.y};
	RtRng rng = rt_rng_create(2, 0, 0), cosine_rng = rt_rng_create(3, 0, 0);
	const int count = 32000;
	double sampled = 0.0, evaluated = 0.0;
	int rejected = 0;
	for (int i = 0; i < count; ++i)
	{
		RtScatter bounce = rt_scatter(metal, surface, rt_vec3_negate(view), &rng);
		EXPECT_FALSE(bounce.is_specular);
		if (bounce.weight.x == 0.f)
			++rejected;
		else
			EXPECT_TRUE(rt_vec3_dot(normal, bounce.ray.direction) > 0.f);
		sampled += bounce.weight.x;
		float u = rt_rng_next_float(&cosine_rng);
		float v = rt_rng_next_float(&cosine_rng);
		RtVec3 out = rt_sample_cosine_hemisphere(normal, u, v);
		evaluated += rt_connection_response(metal, normal, view, out).x;
	}
	EXPECT_TRUE(rejected > 0 && rejected < count);
	EXPECT_TRUE(sampled / count > 0.0 && sampled / count <= 1.0);
	EXPECT_NEAR(evaluated / count, sampled / count, 0.02);
}

const TestSuite rt_scattering_suite = TEST_SUITE("rt_scattering",
                                                 TEST_CASE(reflect_mirrors_about_normal),
                                                 TEST_CASE(dielectric_is_energy_conserving_on_average),
                                                 TEST_CASE(dielectric_refracts_by_snells_law),
                                                 TEST_CASE(dielectric_total_internal_reflection_from_inside),
                                                 TEST_CASE(scatter_dispatches_on_material),
                                                 TEST_CASE(rough_metal_is_reciprocal_and_roughness_broadens_the_lobe),
                                                 TEST_CASE(rough_metal_samples_match_evaluated_energy));
