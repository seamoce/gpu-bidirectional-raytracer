/*
 * rt_camera.h - pinhole camera: orthonormal frame + field of view.
 */
#ifndef RT_CAMERA_H
#define RT_CAMERA_H

#include "rt_geometry.h"

/* tan(half vertical FOV) of the original CUDA renderer: (10.5 / 2) / 10. */
#define RT_DEFAULT_TAN_HALF_FOV_Y 0.525f

typedef struct RtCamera
{
	RtVec3 origin;
	RtVec3 forward; /* unit, viewing direction */
	RtVec3 right;   /* unit, image +x */
	RtVec3 up;      /* unit, image -y (rows grow downwards) */
	float tan_half_fov_x;
	float tan_half_fov_y;
} RtCamera;

RT_STATIC_ASSERT(sizeof(RtCamera) == 56, "RtCamera layout must match between host and GPU");

RT_FUNC RtCamera rt_camera_look_at(RtVec3 origin, RtVec3 target, float aspect_ratio,
                                   float tan_half_fov_y)
{
	RtCamera cam;
	cam.origin = origin;
	cam.forward = rt_vec3_normalize(rt_vec3_sub(target, origin));

	RtVec3 world_up = rt_vec3(0.f, 1.f, 0.f);
	if (RT_FABS(rt_vec3_dot(cam.forward, world_up)) > 0.999f)
		world_up = rt_vec3(0.f, 0.f, -1.f); /* looking straight up/down */

	cam.right = rt_vec3_normalize(rt_vec3_cross(cam.forward, world_up));
	cam.up = rt_vec3_cross(cam.right, cam.forward);
	cam.tan_half_fov_y = tan_half_fov_y;
	cam.tan_half_fov_x = tan_half_fov_y * aspect_ratio;
	return cam;
}

/*
 * Primary ray through a point on the film. film_x and film_y are in [0, 1],
 * (0, 0) being the top-left corner of the image.
 */
RT_FUNC RtRay rt_camera_generate_ray(RtCamera cam, float film_x, float film_y)
{
	float sx = (2.f * film_x - 1.f) * cam.tan_half_fov_x;
	float sy = (1.f - 2.f * film_y) * cam.tan_half_fov_y;
	RtVec3 dir = rt_vec3_add_scaled(cam.forward, cam.right, sx);
	dir = rt_vec3_add_scaled(dir, cam.up, sy);
	return rt_ray(cam.origin, rt_vec3_normalize(dir));
}

#endif /* RT_CAMERA_H */
