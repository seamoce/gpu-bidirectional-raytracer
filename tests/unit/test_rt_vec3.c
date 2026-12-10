/* Unit tests for src/kernel/rt_vec3.h. */
#include "kernel/rt_vec3.h"

#include "test_framework.h"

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

const TestSuite rt_vec3_suite = TEST_SUITE("rt_vec3",
                                           TEST_CASE(vec3_arithmetic),
                                           TEST_CASE(vec3_cross_is_right_handed_and_orthogonal),
                                           TEST_CASE(vec3_normalize_and_predicates));
