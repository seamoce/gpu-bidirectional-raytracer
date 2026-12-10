/* Tests for rt_vec3.h, rt_rng.h, rt_sampling.h. */
#include "rt/rt_kernel.h"
#include "test_framework.h"

/* ------------------------------------------------------------------ vec3 */

TEST(vec3_arithmetic)
{
	RtVec3 a = rt_vec3(1.f, 2.f, 3.f);
	RtVec3 b = rt_vec3(4.f, -5.f, 6.f);
	EXPECT_VEC3_NEAR(rt_vec3(5.f, -3.f, 9.f), rt_vec3_add(a, b), 0);
	EXPECT_VEC3_NEAR(rt_vec3(-3.f, 7.f, -3.f), rt_vec3_sub(a, b), 0);
	EXPECT_VEC3_NEAR(rt_vec3(4.f, -10.f, 18.f), rt_vec3_mul(a, b), 0);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 4.f, 6.f), rt_vec3_scale(a, 2.f), 0);
	EXPECT_VEC3_NEAR(rt_vec3(9.f, -8.f, 15.f), rt_vec3_add_scaled(a, b, 2.f), 0);
	EXPECT_NEAR(12.f, rt_vec3_dot(a, b), 0);
}

TEST(vec3_cross_is_right_handed_and_orthogonal)
{
	RtVec3 x = rt_vec3(1.f, 0.f, 0.f), y = rt_vec3(0.f, 1.f, 0.f);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, 1.f), rt_vec3_cross(x, y), 0);

	RtVec3 a = rt_vec3(1.f, 2.f, 3.f), b = rt_vec3(-2.f, 0.5f, 4.f);
	RtVec3 c = rt_vec3_cross(a, b);
	EXPECT_NEAR(0.f, rt_vec3_dot(c, a), 1e-5);
	EXPECT_NEAR(0.f, rt_vec3_dot(c, b), 1e-5);
}

TEST(vec3_normalize_and_predicates)
{
	RtVec3 n = rt_vec3_normalize(rt_vec3(3.f, 0.f, 4.f));
	EXPECT_NEAR(1.f, rt_vec3_length(n), 1e-6);
	EXPECT_VEC3_NEAR(rt_vec3(0.6f, 0.f, 0.8f), n, 1e-6);
	EXPECT_TRUE(rt_vec3_is_zero(rt_vec3_zero()));
	EXPECT_FALSE(rt_vec3_is_zero(rt_vec3(0.f, 1e-30f, 0.f)));
	EXPECT_NEAR(7.f, rt_vec3_max_component(rt_vec3(-1.f, 7.f, 2.f)), 0);
}

/* ------------------------------------------------------------------- rng */

TEST(rng_floats_are_in_unit_interval_with_correct_moments)
{
	RtRng rng = rt_rng_create(42u, 0u, 1u);
	const int n = 200000;
	double sum = 0.0, sum_sq = 0.0;
	float lo = 1.f, hi = 0.f;
	for (int i = 0; i < n; ++i)
	{
		float u = rt_rng_next_float(&rng);
		lo = fminf(lo, u);
		hi = fmaxf(hi, u);
		sum += u;
		sum_sq += (double)u * u;
	}
	EXPECT_TRUE(lo >= 0.f);
	EXPECT_TRUE(hi < 1.f);
	EXPECT_NEAR(0.5, sum / n, 0.005);
	EXPECT_NEAR(1.0 / 12.0, sum_sq / n - (sum / n) * (sum / n), 0.002);
}

TEST(rng_is_deterministic_and_streams_differ)
{
	RtRng a = rt_rng_create(7u, 3u, 99u), b = rt_rng_create(7u, 3u, 99u);
	for (int i = 0; i < 100; ++i)
		EXPECT_EQ_INT(rt_rng_next_u32(&a), rt_rng_next_u32(&b));

	RtRng pixel0 = rt_rng_create(0u, 0u, 1u), pixel1 = rt_rng_create(1u, 0u, 1u);
	RtRng frame1 = rt_rng_create(0u, 1u, 1u);
	uint32_t v0 = rt_rng_next_u32(&pixel0);
	EXPECT_TRUE(v0 != rt_rng_next_u32(&pixel1));
	EXPECT_TRUE(v0 != rt_rng_next_u32(&frame1));
}

TEST(rng_index_covers_range)
{
	RtRng rng = rt_rng_create(1u, 2u, 3u);
	int histogram[5] = {0};
	for (int i = 0; i < 50000; ++i)
		histogram[rt_rng_next_index(&rng, 5u)]++;
	for (int i = 0; i < 5; ++i)
		EXPECT_NEAR(10000, histogram[i], 400);
}

/* -------------------------------------------------------------- sampling */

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

const TestSuite vec3_suite = TEST_SUITE("rt_vec3",
                                        TEST_CASE(vec3_arithmetic),
                                        TEST_CASE(vec3_cross_is_right_handed_and_orthogonal),
                                        TEST_CASE(vec3_normalize_and_predicates));

const TestSuite rng_suite = TEST_SUITE("rt_rng",
                                       TEST_CASE(rng_floats_are_in_unit_interval_with_correct_moments),
                                       TEST_CASE(rng_is_deterministic_and_streams_differ),
                                       TEST_CASE(rng_index_covers_range));

const TestSuite sampling_suite = TEST_SUITE("rt_sampling",
                                            TEST_CASE(uniform_sphere_samples_are_unit_and_centered),
                                            TEST_CASE(cosine_hemisphere_samples_follow_cosine_law));
