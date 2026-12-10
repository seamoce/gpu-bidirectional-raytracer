/* Unit tests for src/kernel/rt_film.h. */
#include "kernel/rt_film.h"

#include "test_framework.h"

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

const TestSuite rt_film_suite = TEST_SUITE("rt_film",
                                           TEST_CASE(film_encode_channel_applies_gamma_and_clamps),
                                           TEST_CASE(film_pack_bgra8_byte_order),
                                           TEST_CASE(film_accumulation_averages_and_rejects_nan));
