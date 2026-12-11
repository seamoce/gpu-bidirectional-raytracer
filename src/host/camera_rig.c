#include "camera_rig.h"

static RtCamera frame_of(const CameraRig* rig)
{
	return rt_camera_look_at(rig->origin, rig->target, 1.f, RT_DEFAULT_TAN_HALF_FOV_Y);
}

static void translate(CameraRig* rig, RtVec3 offset)
{
	rig->origin = rt_vec3_add(rig->origin, offset);
	rig->target = rt_vec3_add(rig->target, offset);
}

void camera_rig_move_forward(CameraRig* rig, float distance)
{
	translate(rig, rt_vec3_scale(frame_of(rig).forward, distance));
}

void camera_rig_move_right(CameraRig* rig, float distance)
{
	translate(rig, rt_vec3_scale(frame_of(rig).right, distance));
}

void camera_rig_move_up(CameraRig* rig, float distance)
{
	translate(rig, rt_vec3(0.f, distance, 0.f));
}

void camera_rig_pan(CameraRig* rig, float right, float up)
{
	RtCamera cam = frame_of(rig);
	RtVec3 offset = rt_vec3_add_scaled(rt_vec3_scale(cam.right, right), cam.up, up);
	translate(rig, offset);
}

/* Rodrigues' rotation of v around a unit axis. */
static RtVec3 rotate_around_axis(RtVec3 v, RtVec3 axis, float radians)
{
	float c = cosf(radians);
	float s = sinf(radians);
	RtVec3 result = rt_vec3_scale(v, c);
	result = rt_vec3_add_scaled(result, rt_vec3_cross(axis, v), s);
	return rt_vec3_add_scaled(result, axis, rt_vec3_dot(axis, v) * (1.f - c));
}

static void rotate_target(CameraRig* rig, RtVec3 axis, float radians)
{
	RtVec3 view = rt_vec3_sub(rig->target, rig->origin);
	rig->target = rt_vec3_add(rig->origin, rotate_around_axis(view, axis, radians));
}

void camera_rig_yaw(CameraRig* rig, float radians)
{
	rotate_target(rig, rt_vec3(0.f, 1.f, 0.f), radians);
}

void camera_rig_pitch(CameraRig* rig, float radians)
{
	RtCamera cam = frame_of(rig);
	RtVec3 view = rt_vec3_normalize(rt_vec3_sub(rig->target, rig->origin));
	/* Refuse to pitch past vertical, where yaw would become ill-defined. */
	float new_elevation = asinf(fmaxf(-1.f, fminf(1.f, view.y))) + radians;
	if (fabsf(new_elevation) > 0.49f * RT_PI)
		return;
	rotate_target(rig, cam.right, radians);
}

void camera_rig_tilt_target(CameraRig* rig, float distance)
{
	rig->target.y += distance;
}

RtCamera camera_rig_to_camera(const CameraRig* rig, uint32_t width, uint32_t height)
{
	float aspect = (height > 0) ? (float)width / (float)height : 1.f;
	return rt_camera_look_at(rig->origin, rig->target, aspect, RT_DEFAULT_TAN_HALF_FOV_Y);
}
