/*
 * rt_geometry.h - rays, spheres and ray/scene intersection.
 */
#ifndef RT_GEOMETRY_H
#define RT_GEOMETRY_H

#include "rt_vec3.h"

/* Ignore intersections this close to the ray origin to avoid self-intersections. */
#define RT_RAY_EPSILON 0.01f
#define RT_FAR_DISTANCE 1e20f

/* Values match the material column of .scn files. */
#define RT_MATERIAL_DIFFUSE 0u
#define RT_MATERIAL_SPECULAR 1u
#define RT_MATERIAL_REFRACTIVE 2u
#define RT_MATERIAL_LIGHT 3u

typedef struct RtRay
{
	RtVec3 origin;
	RtVec3 direction; /* unit length */
} RtRay;

typedef struct RtSphere
{
	float radius;
	RtVec3 position;
	RtVec3 emission;
	RtVec3 color;
	rt_uint material; /* one of RT_MATERIAL_* */
} RtSphere;

RT_STATIC_ASSERT(sizeof(RtSphere) == 44, "RtSphere layout must match between host and GPU");

typedef struct RtHit
{
	bool found;
	float distance;
	rt_uint sphere_index;
} RtHit;

RT_FUNC RtRay rt_ray(RtVec3 origin, RtVec3 direction)
{
	RtRay r;
	r.origin = origin;
	r.direction = direction;
	return r;
}

RT_FUNC RtVec3 rt_ray_at(RtRay ray, float distance)
{
	return rt_vec3_add_scaled(ray.origin, ray.direction, distance);
}

RT_FUNC bool rt_sphere_is_emitter(RtSphere sphere)
{
	return !rt_vec3_is_zero(sphere.emission);
}

/*
 * Distance along the ray to the nearest intersection beyond RT_RAY_EPSILON,
 * or 0 when the ray misses. Solves |o + t*d - p|^2 = r^2 for unit d.
 */
RT_FUNC float rt_sphere_intersect(RtSphere sphere, RtRay ray)
{
	RtVec3 op = rt_vec3_sub(sphere.position, ray.origin);
	float b = rt_vec3_dot(op, ray.direction);
	float det = b * b - rt_vec3_dot(op, op) + sphere.radius * sphere.radius;
	if (det < 0.f)
		return 0.f;
	det = RT_SQRT(det);

	float t = b - det;
	if (t > RT_RAY_EPSILON)
		return t;
	t = b + det;
	return (t > RT_RAY_EPSILON) ? t : 0.f;
}

RT_FUNC RtHit rt_scene_intersect(RT_CONSTANT_PTR(RtSphere) spheres, rt_uint sphere_count, RtRay ray)
{
	RtHit hit;
	hit.found = false;
	hit.distance = RT_FAR_DISTANCE;
	hit.sphere_index = 0u;
	for (rt_uint i = 0u; i < sphere_count; ++i)
	{
		float d = rt_sphere_intersect(spheres[i], ray);
		if (d != 0.f && d < hit.distance)
		{
			hit.found = true;
			hit.distance = d;
			hit.sphere_index = i;
		}
	}
	return hit;
}

/*
 * True when something blocks the ray before max_distance. With
 * ignore_emitters, light sources are treated as transparent (needed when the
 * target point lies on a light, e.g. a virtual light that never left it).
 */
RT_FUNC bool rt_scene_occluded(RT_CONSTANT_PTR(RtSphere) spheres, rt_uint sphere_count,
                               RtRay ray, float max_distance, bool ignore_emitters)
{
	for (rt_uint i = 0u; i < sphere_count; ++i)
	{
		if (ignore_emitters && rt_sphere_is_emitter(spheres[i]))
			continue;
		float d = rt_sphere_intersect(spheres[i], ray);
		if (d != 0.f && d < max_distance)
			return true;
	}
	return false;
}

#endif /* RT_GEOMETRY_H */
