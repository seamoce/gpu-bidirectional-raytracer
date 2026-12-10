/* Unit tests for src/kernel/rt_sampling.h. */
#include "kernel/rt_rng.h"
#include "kernel/rt_sampling.h"

#include "test_framework.h"

TEST(uniform_sphere_samples_are_unit_and_centered)
{
	RtRng rng = rt_rng_create(5u, 0u, 0u);
	RtVec3 mean = rt_vec3_zero();
	const int n = 100000;
	for (int i = 0; i < n; ++i)
	{
		float u1 = rt_rng_next_float(&rng), u2 = rt_rng_next_float(&rng);
		RtVec3 p = rt_sample_uniform_sphere(u1, u2);
		EXPECT_NEAR(1.f, rt_vec3_length(p), 1e-4);
		mean = rt_vec3_add_scaled(mean, p, 1.f / n);
	}
	EXPECT_VEC3_NEAR(rt_vec3_zero(), mean, 0.01);
}

TEST(cosine_hemisphere_samples_follow_cosine_law)
{
	/* For a cosine-weighted lobe, E[cos theta] = 2/3. */
	RtVec3 normals[] = {rt_vec3(0.f, 1.f, 0.f), rt_vec3(1.f, 0.f, 0.f),
	                    rt_vec3_normalize(rt_vec3(-1.f, 2.f, -3.f))};
	for (int k = 0; k < 3; ++k)
	{
		RtRng rng = rt_rng_create((rt_uint)k, 0u, 0u);
		const int n = 100000;
		double mean_cos = 0.0;
		int below = 0;
		for (int i = 0; i < n; ++i)
		{
			float u1 = rt_rng_next_float(&rng), u2 = rt_rng_next_float(&rng);
			RtVec3 d = rt_sample_cosine_hemisphere(normals[k], u1, u2);
			float c = rt_vec3_dot(d, normals[k]);
			below += c < 0.f;
			mean_cos += c / n;
		}
		EXPECT_EQ_INT(0, below);
		EXPECT_NEAR(2.0 / 3.0, mean_cos, 0.005);
	}
}

const TestSuite rt_sampling_suite = TEST_SUITE("rt_sampling",
                                               TEST_CASE(uniform_sphere_samples_are_unit_and_centered),
                                               TEST_CASE(cosine_hemisphere_samples_follow_cosine_law));
