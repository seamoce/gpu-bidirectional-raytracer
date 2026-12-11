/* Unit tests for src/host/translation_gizmo.c. */
#include "host/translation_gizmo.h"

#include "test_framework.h"

static RtCamera camera(void)
{
	return rt_camera_look_at(rt_vec3_zero(), rt_vec3(0.f, 0.f, -1.f), 4.f / 3.f, RT_DEFAULT_TAN_HALF_FOV_Y);
}

static GizmoPoint along_handle(TranslationGizmo gizmo, GizmoAxis axis, float fraction)
{
	GizmoHandle handle = gizmo.handles[axis];
	float length = fraction * handle.length;
	return (GizmoPoint){gizmo.center.x + length * handle.direction.x, gizmo.center.y + length * handle.direction.y};
}

TEST(gizmo_stays_in_the_bottom_right_and_picks_the_projected_handles)
{
	TranslationGizmo near = translation_gizmo_layout(camera(), rt_vec3(0.f, 0.f, -10.f), 20.f, 800, 600);
	TranslationGizmo far = translation_gizmo_layout(camera(), rt_vec3(0.f, 0.f, -50.f), 20.f, 800, 600);
	EXPECT_TRUE(near.visible && far.visible);
	EXPECT_NEAR(730.f, near.center.x, 1e-5);
	EXPECT_NEAR(530.f, near.center.y, 1e-5);
	EXPECT_NEAR(near.center.x, far.center.x, 0);
	EXPECT_NEAR(near.center.y, far.center.y, 0);
	TranslationGizmo resized = translation_gizmo_layout(camera(), rt_vec3(0.f, 0.f, -10.f), 20.f, 640, 480);
	EXPECT_NEAR(640.f - resized.center.x, 800.f - near.center.x, 0);
	EXPECT_NEAR(480.f - resized.center.y, 600.f - near.center.y, 0);
	EXPECT_NEAR(near.handles[GIZMO_AXIS_X].length, far.handles[GIZMO_AXIS_X].length, 1e-5);
	EXPECT_NEAR(0.f, near.handles[GIZMO_AXIS_Z].length, 0); /* down the camera axis */
	EXPECT_EQ_INT(GIZMO_AXIS_X, translation_gizmo_pick(&near, along_handle(near, GIZMO_AXIS_X, 0.8f)));
	EXPECT_EQ_INT(GIZMO_AXIS_Y, translation_gizmo_pick(&near, along_handle(near, GIZMO_AXIS_Y, 0.8f)));
	EXPECT_EQ_INT(GIZMO_AXIS_NONE, translation_gizmo_pick(&near, near.center));
	EXPECT_EQ_INT(GIZMO_AXIS_NONE, translation_gizmo_pick(&near, (GizmoPoint){50.f, 50.f}));
}

TEST(gizmo_persists_when_a_selected_surface_has_an_offscreen_pivot)
{
	TranslationGizmo behind = translation_gizmo_layout(camera(), rt_vec3(0.f, 10000.f, 10.f), 20.f, 800, 600);
	TranslationGizmo outside = translation_gizmo_layout(camera(), rt_vec3(0.f, 10000.f, -10.f), 20.f, 800, 600);
	EXPECT_TRUE(behind.visible);
	EXPECT_TRUE(outside.visible);
	GizmoPoint handle = along_handle(outside, GIZMO_AXIS_X, 0.8f);
	EXPECT_EQ_INT(GIZMO_AXIS_X, translation_gizmo_pick(&outside, handle));
	GizmoPoint dragged = {handle.x + 30.f, handle.y};
	RtVec3 delta = translation_gizmo_drag(&outside, GIZMO_AXIS_X, handle, dragged);
	EXPECT_VEC3_NEAR(rt_vec3(30.f * 20.f * RT_DEFAULT_TAN_HALF_FOV_Y / 300.f, 0.f, 0.f), delta, 1e-5);
}

TEST(gizmo_perspective_drag_moves_the_pivot_along_one_world_axis)
{
	RtVec3 pivot = rt_vec3(4.f, 4.f, -10.f);
	TranslationGizmo layout = translation_gizmo_layout(camera(), pivot, 20.f, 800, 600);
	GizmoPoint start = along_handle(layout, GIZMO_AXIS_Z, 0.8f);
	EXPECT_EQ_INT(GIZMO_AXIS_Z, translation_gizmo_pick(&layout, start));
	GizmoPoint dir = layout.handles[GIZMO_AXIS_Z].direction;
	GizmoPoint cursor = {start.x + 25.f * dir.x, start.y + 25.f * dir.y};
	RtVec3 delta = translation_gizmo_drag(&layout, GIZMO_AXIS_Z, start, cursor);
	EXPECT_NEAR(0.f, delta.x, 0);
	EXPECT_NEAR(0.f, delta.y, 0);
	EXPECT_TRUE(delta.z > 0.f);
	RtVec3 moved_pivot = rt_vec3_add(pivot, delta);
	TranslationGizmo moved = translation_gizmo_layout(camera(), moved_pivot, 20.f, 800, 600);
	EXPECT_NEAR(layout.center.x, moved.center.x, 0);
	EXPECT_NEAR(layout.center.y, moved.center.y, 0);

	/* The corner control stays put while the actual pivot moves by 25 points. */
	RtCamera cam = camera();
	float start_x = 0.5f + 0.5f * pivot.x / (-pivot.z * cam.tan_half_fov_x);
	float start_y = 0.5f - 0.5f * pivot.y / (-pivot.z * cam.tan_half_fov_y);
	RtRay cursor_ray = rt_camera_generate_ray(cam, start_x + 25.f * dir.x / 800.f, start_y + 25.f * dir.y / 600.f);
	EXPECT_VEC3_NEAR(moved_pivot, rt_ray_at(cursor_ray, rt_vec3_length(moved_pivot)), 1e-4);
	EXPECT_VEC3_NEAR(rt_vec3_zero(), translation_gizmo_drag(&layout, GIZMO_AXIS_Z, start, start), 0);
}

TEST(gizmo_drag_ignores_cross_axis_motion_and_stays_finite_near_vanishing_point)
{
	TranslationGizmo layout = translation_gizmo_layout(camera(), rt_vec3(4.f, 4.f, -10.f), 20.f, 800, 600);
	GizmoPoint start = along_handle(layout, GIZMO_AXIS_X, 0.7f);
	GizmoPoint across = {start.x, start.y - 30.f};
	EXPECT_VEC3_NEAR(rt_vec3_zero(), translation_gizmo_drag(&layout, GIZMO_AXIS_X, start, across), 0);

	GizmoPoint z_start = along_handle(layout, GIZMO_AXIS_Z, 0.7f);
	GizmoPoint dir = layout.handles[GIZMO_AXIS_Z].direction;
	GizmoPoint past_vanishing_point = {z_start.x - 1000.f * dir.x, z_start.y - 1000.f * dir.y};
	RtVec3 capped = translation_gizmo_drag(&layout, GIZMO_AXIS_Z, z_start, past_vanishing_point);
	EXPECT_TRUE(isfinite(capped.z) && capped.z < 0.f && capped.z > -30.f);
}

const TestSuite translation_gizmo_suite = TEST_SUITE("translation_gizmo",
                                                    TEST_CASE(gizmo_stays_in_the_bottom_right_and_picks_the_projected_handles),
                                                    TEST_CASE(gizmo_persists_when_a_selected_surface_has_an_offscreen_pivot),
                                                    TEST_CASE(gizmo_perspective_drag_moves_the_pivot_along_one_world_axis),
                                                    TEST_CASE(gizmo_drag_ignores_cross_axis_motion_and_stays_finite_near_vanishing_point));
