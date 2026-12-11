/*
 * rt_sampling.h - mapping uniform random numbers to directions.
 */
#ifndef RT_SAMPLING_H
#define RT_SAMPLING_H

#include "rt_vec3.h"

/* Uniformly distributed point on the unit sphere (pdf = 1 / 4pi). */
RT_FUNC RtVec3 rt_sample_uniform_sphere(float u1, float u2)
{
	float z = 1.f - 2.f * u1;
	float r = RT_SQRT(RT_FMAX(0.f, 1.f - z * z));
	float phi = 2.f * RT_PI * u2;
	return rt_vec3(r * RT_COS(phi), r * RT_SIN(phi), z);
}

/* Transform polar coordinates in the tangent frame into a unit direction. */
RT_FUNC RtVec3 rt_hemisphere_direction(RtVec3 normal, float phi, float sin_theta, float cos_theta)
{
	RtVec3 helper = (RT_FABS(normal.x) > 0.1f) ? rt_vec3(0.f, 1.f, 0.f) : rt_vec3(1.f, 0.f, 0.f);
	RtVec3 tangent = rt_vec3_normalize(rt_vec3_cross(helper, normal));
	RtVec3 bitangent = rt_vec3_cross(normal, tangent);

	RtVec3 dir = rt_vec3_scale(tangent, RT_COS(phi) * sin_theta);
	dir = rt_vec3_add_scaled(dir, bitangent, RT_SIN(phi) * sin_theta);
	dir = rt_vec3_add_scaled(dir, normal, cos_theta);
	return rt_vec3_normalize(dir);
}

/* Cosine-weighted direction in the hemisphere around a unit normal. */
RT_FUNC RtVec3 rt_sample_cosine_hemisphere(RtVec3 normal, float u1, float u2)
{
	return rt_hemisphere_direction(normal, 2.f * RT_PI * u1, RT_SQRT(u2), RT_SQRT(1.f - u2));
}

#endif /* RT_SAMPLING_H */
