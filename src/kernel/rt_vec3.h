/*
 * rt_vec3.h - 3-component float vector used for points, directions and
 * RGB colours.
 *
 * The struct is deliberately three packed floats (12 bytes, 4-byte aligned)
 * rather than MSL's float3 (16 bytes), so buffers have the same layout on
 * the host and on the GPU.
 */
#ifndef RT_VEC3_H
#define RT_VEC3_H

#include "rt_platform.h"

typedef struct RtVec3
{
	float x, y, z;
} RtVec3;

RT_STATIC_ASSERT(sizeof(RtVec3) == 12, "RtVec3 must be three packed floats");

RT_FUNC RtVec3 rt_vec3(float x, float y, float z)
{
	RtVec3 v;
	v.x = x;
	v.y = y;
	v.z = z;
	return v;
}

RT_FUNC RtVec3 rt_vec3_splat(float s)
{
	return rt_vec3(s, s, s);
}
RT_FUNC RtVec3 rt_vec3_zero(void)
{
	return rt_vec3_splat(0.f);
}

RT_FUNC RtVec3 rt_vec3_add(RtVec3 a, RtVec3 b)
{
	return rt_vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}
RT_FUNC RtVec3 rt_vec3_sub(RtVec3 a, RtVec3 b)
{
	return rt_vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}
RT_FUNC RtVec3 rt_vec3_mul(RtVec3 a, RtVec3 b)
{
	return rt_vec3(a.x * b.x, a.y * b.y, a.z * b.z);
}
RT_FUNC RtVec3 rt_vec3_scale(RtVec3 v, float s)
{
	return rt_vec3(v.x * s, v.y * s, v.z * s);
}
RT_FUNC RtVec3 rt_vec3_negate(RtVec3 v)
{
	return rt_vec3(-v.x, -v.y, -v.z);
}

/* a + b * s, the most common accumulation pattern (e.g. ray origin + t * dir). */
RT_FUNC RtVec3 rt_vec3_add_scaled(RtVec3 a, RtVec3 b, float s)
{
	return rt_vec3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s);
}

RT_FUNC float rt_vec3_dot(RtVec3 a, RtVec3 b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

RT_FUNC RtVec3 rt_vec3_cross(RtVec3 a, RtVec3 b)
{
	return rt_vec3(a.y * b.z - a.z * b.y,
	               a.z * b.x - a.x * b.z,
	               a.x * b.y - a.y * b.x);
}

RT_FUNC float rt_vec3_length(RtVec3 v)
{
	return RT_SQRT(rt_vec3_dot(v, v));
}

RT_FUNC RtVec3 rt_vec3_normalize(RtVec3 v)
{
	return rt_vec3_scale(v, 1.f / rt_vec3_length(v));
}

RT_FUNC bool rt_vec3_is_zero(RtVec3 v)
{
	return v.x == 0.f && v.y == 0.f && v.z == 0.f;
}

RT_FUNC float rt_vec3_max_component(RtVec3 v)
{
	return RT_FMAX(v.x, RT_FMAX(v.y, v.z));
}

#endif /* RT_VEC3_H */
