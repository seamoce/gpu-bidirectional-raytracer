/*
 * rt_geometry.h - rays, finite primitives and ray/scene intersection.
 */
#ifndef RT_GEOMETRY_H
#define RT_GEOMETRY_H

#include "rt_sampling.h"

/* Ignore intersections this close to the ray origin to avoid self-intersections. */
#define RT_RAY_EPSILON 0.01f
#define RT_FAR_DISTANCE 1e20f

/* Values match the material column of .scn files. */
#define RT_MATERIAL_DIFFUSE 0u
#define RT_MATERIAL_SPECULAR 1u
#define RT_MATERIAL_REFRACTIVE 2u
#define RT_MATERIAL_LIGHT 3u
#define RT_MATERIAL_ROUGH_METAL 4u

typedef struct RtMaterial
{
	RtVec3 emission;
	RtVec3 color; /* albedo, or base reflectance (F0) for rough metal */
	rt_uint kind;
	float roughness; /* rough metal only */
} RtMaterial;

#define RT_SHAPE_SPHERE 0u
#define RT_SHAPE_QUAD 1u

typedef struct RtPrimitive
{
	RtVec3 position; /* sphere center or quad corner */
	float radius;
	rt_uint shape;
	RtMaterial material;
	RtVec3 edge_u;
	RtVec3 edge_v; /* quad normal points along cross(edge_u, edge_v) */
} RtPrimitive;

RT_STATIC_ASSERT(sizeof(RtMaterial) == 32, "RtMaterial layout must match between host and GPU");
RT_STATIC_ASSERT(sizeof(RtPrimitive) == 76, "RtPrimitive layout must match between host and GPU");

typedef struct RtRay
{
	RtVec3 origin;
	RtVec3 direction; /* unit length */
} RtRay;

typedef struct RtHit
{
	bool found;
	float distance;
	rt_uint primitive_index;
	RtVec3 normal; /* geometric normal; valid only on a hit */
} RtHit;

typedef struct RtSurface
{
	RtVec3 point;
	RtVec3 normal;
	RtVec3 oriented_normal; /* facing the incoming ray */
	float cos_incident;     /* dot(normal, ray direction) */
} RtSurface;

typedef struct RtSurfaceSample
{
	RtVec3 point;
	RtVec3 normal;
	float pdf_area;
} RtSurfaceSample;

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

RT_FUNC bool rt_material_is_emitter(RtMaterial material)
{
	return !rt_vec3_is_zero(material.emission);
}

/* Visible emission into a ray pointing toward the surface. Quads emit
 * constant radiance on the front; spheres keep their legacy cosine falloff. */
RT_FUNC float rt_primitive_emission_scale(RT_CONSTANT_PTR(RtPrimitive) primitive, float cos_incident)
{
	if (primitive->shape == RT_SHAPE_QUAD)
		return cos_incident < 0.f ? 1.f : 0.f;
	return RT_FABS(cos_incident);
}

RT_FUNC RtVec3 rt_primitive_center(RtPrimitive primitive)
{
	if (primitive.shape == RT_SHAPE_QUAD)
		return rt_vec3_add_scaled(primitive.position, rt_vec3_add(primitive.edge_u, primitive.edge_v), 0.5f);
	return primitive.position;
}

RT_FUNC RtSurface rt_surface_at(RtRay ray, RtHit hit)
{
	RtSurface s;
	s.point = rt_ray_at(ray, hit.distance);
	s.normal = hit.normal;
	s.cos_incident = rt_vec3_dot(hit.normal, ray.direction);
	s.oriented_normal = (s.cos_incident > 0.f) ? rt_vec3_negate(hit.normal) : hit.normal;
	return s;
}

/* Nearest distance beyond RT_RAY_EPSILON, or 0 on a miss. */
RT_FUNC float rt_sphere_intersect(RtVec3 center, float radius, RtRay ray)
{
	RtVec3 op = rt_vec3_sub(center, ray.origin);
	float b = rt_vec3_dot(op, ray.direction);
	float det = b * b - rt_vec3_dot(op, op) + radius * radius;
	if (det < 0.f)
		return 0.f;
	det = RT_SQRT(det);

	float t = b - det;
	if (t > RT_RAY_EPSILON)
		return t;
	t = b + det;
	return (t > RT_RAY_EPSILON) ? t : 0.f;
}

/* Two-sided parallelogram intersection. The cross products recover local
 * coordinates even when the quad's edges are not perpendicular. */
RT_FUNC float rt_quad_intersect(RtVec3 corner, RtVec3 edge_u, RtVec3 edge_v, RtRay ray)
{
	RtVec3 area_normal = rt_vec3_cross(edge_u, edge_v);
	float area_squared = rt_vec3_dot(area_normal, area_normal);
	float denom = rt_vec3_dot(area_normal, ray.direction);
	if (RT_FABS(denom) <= 1e-6f * RT_SQRT(area_squared))
		return 0.f;
	RtVec3 to_corner = rt_vec3_sub(corner, ray.origin);
	float t = rt_vec3_dot(area_normal, to_corner) / denom;
	if (t <= RT_RAY_EPSILON)
		return 0.f;
	RtVec3 q = rt_vec3_add_scaled(rt_vec3_negate(to_corner), ray.direction, t);
	float u_scaled = rt_vec3_dot(rt_vec3_cross(q, edge_v), area_normal);
	float v_scaled = rt_vec3_dot(rt_vec3_cross(edge_u, q), area_normal);
	return (u_scaled >= 0.f && u_scaled <= area_squared && v_scaled >= 0.f && v_scaled <= area_squared) ? t : 0.f;
}

RT_FUNC float rt_primitive_intersect(RT_CONSTANT_PTR(RtPrimitive) primitive, RtRay ray)
{
	if (primitive->shape == RT_SHAPE_QUAD)
		return rt_quad_intersect(primitive->position, primitive->edge_u, primitive->edge_v, ray);
	return rt_sphere_intersect(primitive->position, primitive->radius, ray);
}

RT_FUNC RtVec3 rt_primitive_normal_at(RT_CONSTANT_PTR(RtPrimitive) primitive, RtVec3 point)
{
	if (primitive->shape == RT_SHAPE_QUAD)
		return rt_vec3_normalize(rt_vec3_cross(primitive->edge_u, primitive->edge_v));
	return rt_vec3_normalize(rt_vec3_sub(point, primitive->position));
}

/* Uniform sampling with respect to surface area. */
RT_FUNC RtSurfaceSample rt_sample_surface(RtPrimitive primitive, float u, float v)
{
	RtSurfaceSample sample;
	if (primitive.shape == RT_SHAPE_QUAD)
	{
		RtVec3 area_normal = rt_vec3_cross(primitive.edge_u, primitive.edge_v);
		float area = rt_vec3_length(area_normal);
		sample.pdf_area = 1.f / area;
		sample.normal = rt_vec3_scale(area_normal, sample.pdf_area);
		sample.point = rt_vec3_add_scaled(primitive.position, primitive.edge_u, u);
		sample.point = rt_vec3_add_scaled(sample.point, primitive.edge_v, v);
	}
	else
	{
		sample.normal = rt_sample_uniform_sphere(u, v);
		sample.point = rt_vec3_add_scaled(primitive.position, sample.normal, primitive.radius);
		sample.pdf_area = 1.f / (4.f * RT_PI * primitive.radius * primitive.radius);
	}
	return sample;
}

RT_FUNC RtHit rt_scene_intersect(RT_CONSTANT_PTR(RtPrimitive) primitives, rt_uint primitive_count, RtRay ray)
{
	RtHit hit;
	hit.found = false;
	hit.distance = RT_FAR_DISTANCE;
	hit.primitive_index = 0u;
	hit.normal = rt_vec3_zero();
	for (rt_uint i = 0u; i < primitive_count; ++i)
	{
		float d = rt_primitive_intersect(&primitives[i], ray);
		if (d != 0.f && d < hit.distance)
		{
			hit.found = true;
			hit.distance = d;
			hit.primitive_index = i;
		}
	}
	if (hit.found)
		hit.normal = rt_primitive_normal_at(&primitives[hit.primitive_index], rt_ray_at(ray, hit.distance));
	return hit;
}

/* True when something blocks the ray before max_distance. For a virtual
 * light connection, emissive geometry is treated as transparent as before. */
RT_FUNC bool rt_scene_occluded(RT_CONSTANT_PTR(RtPrimitive) primitives, rt_uint primitive_count,
                               RtRay ray, float max_distance, bool ignore_emitters)
{
	for (rt_uint i = 0u; i < primitive_count; ++i)
	{
		if (ignore_emitters && rt_material_is_emitter(primitives[i].material))
			continue;
		float d = rt_primitive_intersect(&primitives[i], ray);
		if (d != 0.f && d < max_distance)
			return true;
	}
	return false;
}

#endif /* RT_GEOMETRY_H */
