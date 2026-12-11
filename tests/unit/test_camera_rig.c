/* Unit tests for src/host/camera_rig.c. */
#include "host/camera_rig.h"

#include "test_framework.h"

static float distance_between(RtVec3 a, RtVec3 b)
{
	return rt_vec3_length(rt_vec3_sub(a, b));
}

TEST(camera_rig_translations_keep_view_direction)
{
	CameraRig rig = {rt_vec3(0.f, 0.f, 0.f), rt_vec3(0.f, 0.f, -10.f)};
	camera_rig_move_forward(&rig, 5.f);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -5.f), rig.origin, 1e-5);
	EXPECT_VEC3_NEAR(rt_vec3(0.f, 0.f, -15.f), rig.target, 1e-5);
	camera_rig_move_right(&rig, 2.f);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 0.f, -5.f), rig.origin, 1e-5);
	camera_rig_move_up(&rig, 3.f);
	EXPECT_VEC3_NEAR(rt_vec3(2.f, 3.f, -15.f), rig.target, 1e-5);
}

TEST(camera_rig_pan_follows_the_image_plane)
{
	/* At a 45 degree upward pitch, camera up points toward world +Y and +Z. */
	CameraRig rig = {rt_vec3_zero(), rt_vec3(0.f, 1.f, -1.f)};
	camera_rig_pan(&rig, 3.f, sqrtf(2.f));
	EXPECT_VEC3_NEAR(rt_vec3(3.f, 1.f, 1.f), rig.origin, 1e-5);
	EXPECT_VEC3_NEAR(rt_vec3(3.f, 2.f, 0.f), rig.target, 1e-5);
}

TEST(camera_rig_yaw_rotates_about_vertical_axis)
{
	/* Regression: the old SpecialFunc reused the already-rotated component, shrinking the view vector. */
	CameraRig rig = {rt_vec3(1.f, 2.f, 3.f), rt_vec3(1.f, 5.f, -7.f)}; /* looking slightly up */
	float length = distance_between(rig.origin, rig.target);
	for (int i = 0; i < 45; ++i)
		camera_rig_yaw(&rig, RT_PI / 90.f); /* 45 * 2 deg = 90 deg */
	EXPECT_NEAR(length, distance_between(rig.origin, rig.target), 1e-3);
	EXPECT_NEAR(5.f, rig.target.y, 1e-3);
	EXPECT_VEC3_NEAR(rt_vec3(-9.f, 5.f, 3.f), rig.target, 1e-3);
}

TEST(camera_rig_pitch_preserves_distance_and_stops_before_vertical)
{
	CameraRig rig = {rt_vec3_zero(), rt_vec3(0.f, 0.f, -10.f)};
	camera_rig_pitch(&rig, 0.3f);
	EXPECT_NEAR(10.f, distance_between(rig.origin, rig.target), 1e-4);
	EXPECT_NEAR(10.f * sinf(0.3f), rig.target.y, 1e-3);
	for (int i = 0; i < 100; ++i)
		camera_rig_pitch(&rig, 0.1f);
	RtCamera cam = camera_rig_to_camera(&rig, 4, 3);
	EXPECT_TRUE(cam.forward.y < 0.9999f);
	EXPECT_TRUE(RT_ISFINITE(cam.right.x));
}

const TestSuite camera_rig_suite = TEST_SUITE("camera_rig",
                                              TEST_CASE(camera_rig_translations_keep_view_direction),
                                              TEST_CASE(camera_rig_pan_follows_the_image_plane),
                                              TEST_CASE(camera_rig_yaw_rotates_about_vertical_axis),
                                              TEST_CASE(camera_rig_pitch_preserves_distance_and_stops_before_vertical));
