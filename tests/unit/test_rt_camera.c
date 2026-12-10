/* Unit tests for src/kernel/rt_camera.h. */
#include "kernel/rt_camera.h"

#include "test_framework.h"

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

const TestSuite rt_camera_suite = TEST_SUITE("rt_camera",
                                             TEST_CASE(camera_frame_is_orthonormal),
                                             TEST_CASE(camera_handles_looking_straight_down),
                                             TEST_CASE(camera_rays_map_film_corners));
