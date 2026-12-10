/* Unit tests for src/kernel/rt_rng.h. */
#include "kernel/rt_rng.h"

#include "test_framework.h"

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

const TestSuite rt_rng_suite = TEST_SUITE("rt_rng",
                                          TEST_CASE(rng_floats_are_in_unit_interval_with_correct_moments),
                                          TEST_CASE(rng_is_deterministic_and_streams_differ),
                                          TEST_CASE(rng_index_covers_range));
