/*
 * rt_integrator.h - the light transport algorithm, shared by every backend.
 *
 * Two passes per frame, as in the original CUDA renderer:
 *
 *  1. Light pass  - trace paths from emitters up to the configured depth.
 *                   Each path stores one weighted sample of its diffuse hits
 *                   as a virtual point light (VPL).
 *  2. Camera pass - one path per pixel: trace from the camera; at every
 *                   diffuse vertex add direct light from the area lights
 *                   (next-event estimation) and from one random VPL, which
 *                   brings in the light-side half of the bidirectional path.
 *
 * Brightness constants reproduce the CUDA version so images look alike.
 */
#ifndef RT_INTEGRATOR_H
#define RT_INTEGRATOR_H

#include "rt_camera.h"
#include "rt_film.h"
#include "rt_scattering.h"

#define RT_DEFAULT_MAX_CAMERA_DEPTH 7u
#define RT_DEFAULT_MAX_LIGHT_DEPTH 1u
#define RT_DEFAULT_VIRTUAL_LIGHT_COUNT 4096u

/* Power carried by a light path when it leaves the emitter (CUDA: e / 4). */
#define RT_LIGHT_PATH_POWER_SCALE 0.25f
/* Weight of (area light + virtual light) at a diffuse vertex (CUDA: / 2). */
#define RT_DIRECT_LIGHT_BLEND 0.5f

typedef struct RtVirtualLight
{
	RtVec3 position;
	RtVec3 normal; /* side of the surface the light is re-emitted into */
	RtVec3 power;  /* zero when the light path produced no usable vertex */
} RtVirtualLight;

RT_STATIC_ASSERT(sizeof(RtVirtualLight) == 36, "RtVirtualLight layout must match between host and GPU");

/* Per-frame constants. Plain 32-bit fields so the layout is identical in C and MSL. */
typedef struct RtRenderSettings
{
	rt_uint width;
	rt_uint height;
	rt_uint frame_index; /* samples already accumulated per pixel */
	rt_uint seed;
	rt_uint sphere_count;
	rt_uint emitter_count;
	rt_uint virtual_light_count;
	rt_uint max_camera_depth;
	rt_uint max_light_depth;
} RtRenderSettings;

RT_STATIC_ASSERT(sizeof(RtRenderSettings) == 36, "RtRenderSettings layout must match between host and GPU");

/* Geometric facts about a ray/sphere hit. */
typedef struct RtSurface
{
	RtVec3 point;
	RtVec3 normal;          /* outward */
	RtVec3 oriented_normal; /* facing the incoming ray */
	float cos_incident;     /* dot(normal, ray direction) */
} RtSurface;

RT_FUNC RtSurface rt_surface_at(RtSphere sphere, RtRay ray, float distance)
{
	RtSurface s;
	s.point = rt_ray_at(ray, distance);
	s.normal = rt_vec3_normalize(rt_vec3_sub(s.point, sphere.position));
	s.cos_incident = rt_vec3_dot(s.normal, ray.direction);
	s.oriented_normal = (s.cos_incident > 0.f) ? rt_vec3_negate(s.normal) : s.normal;
	return s;
}

RT_FUNC RtVirtualLight rt_virtual_light_none(void)
{
	RtVirtualLight vpl;
	vpl.position = rt_vec3_zero();
	vpl.normal = rt_vec3_zero();
	vpl.power = rt_vec3_zero();
	return vpl;
}

RT_FUNC RtRng rt_light_path_rng(RtRenderSettings settings, rt_uint path_index)
{
	return rt_rng_create(path_index, settings.frame_index, settings.seed ^ 0x9E3779B9u);
}

RT_FUNC RtRng rt_pixel_rng(RtRenderSettings settings, rt_uint x, rt_uint y)
{
	return rt_rng_create(y * settings.width + x, settings.frame_index, settings.seed);
}

/* ---------------------------------------------------------------- light pass */

RT_FUNC RtVirtualLight rt_trace_light_path(RT_CONSTANT_PTR(RtSphere) spheres,
                                           RT_CONSTANT_PTR(rt_uint) emitter_indices,
                                           RtRenderSettings settings, rt_uint path_index,
                                           RT_THREAD_PTR(RtRng) rng)
{
	const rt_uint emitter_count = settings.emitter_count;
	const rt_uint path_count = settings.virtual_light_count;
	if (emitter_count == 0u || path_count == 0u)
		return rt_virtual_light_none();

	/* Account for how often each emitter supplies a path. If there are too
	 * few slots for round-robin coverage, give every emitter a chance instead. */
	rt_uint emitter;
	float emitter_weight;
	if (path_count >= emitter_count)
	{
		emitter = path_index % emitter_count;
		rt_uint paths_for_emitter = path_count / emitter_count + (emitter < path_count % emitter_count ? 1u : 0u);
		emitter_weight = (float)path_count / (float)paths_for_emitter;
	}
	else
	{
		emitter = rt_rng_next_index(rng, emitter_count);
		emitter_weight = (float)emitter_count;
	}
	RtSphere light = spheres[emitter_indices[emitter]];
	float u1 = rt_rng_next_float(rng);
	float u2 = rt_rng_next_float(rng);
	RtVec3 light_normal = rt_sample_uniform_sphere(u1, u2);
	RtVec3 start = rt_vec3_add_scaled(light.position, light_normal, light.radius);
	float u3 = rt_rng_next_float(rng);
	float u4 = rt_rng_next_float(rng);
	RtRay ray = rt_ray(start, rt_sample_cosine_hemisphere(light_normal, u3, u4));
	RtVec3 power = rt_vec3_scale(light.emission, RT_LIGHT_PATH_POWER_SCALE * emitter_weight);
	RtVirtualLight vpl = rt_virtual_light_none();
	rt_uint diffuse_hits = 0u;

	for (rt_uint depth = 0u; depth < settings.max_light_depth; ++depth)
	{
		RtHit hit = rt_scene_intersect(spheres, settings.sphere_count, ray);
		if (!hit.found)
			break;
		RtSphere obj = spheres[hit.sphere_index];
		if (rt_sphere_is_emitter(obj))
			break;

		RtSurface surface = rt_surface_at(obj, ray, hit.distance);
		if (obj.material == RT_MATERIAL_DIFFUSE)
		{
			RtVec3 hit_power = rt_vec3_mul(power, obj.color);
			if (rt_vec3_is_zero(hit_power))
				break;
			/* Reservoir sampling: each diffuse hit has a 1/diffuse_hits chance
			 * of being kept. That lets every bounce contribute without enlarging
			 * the VPL buffer or the camera pass. */
			++diffuse_hits;
			if (diffuse_hits == 1u || rt_rng_next_index(rng, diffuse_hits) == 0u)
			{
				vpl.position = surface.point;
				vpl.normal = surface.oriented_normal;
				vpl.power = hit_power;
			}
		}
		if (depth + 1u == settings.max_light_depth)
			break;
		RtScatter next = rt_scatter(obj, surface.point, surface.normal,
		                            surface.oriented_normal, ray.direction, rng);
		power = rt_vec3_mul(power, next.weight);
		ray = next.ray;
		/* Launch the extra diffuse bounce on the outgoing side of the hit.
		 * Rounded hit points on Cornell's large spheres can otherwise cause
		 * an immediate false hit and different paths on CPU and GPU. */
		if (obj.material == RT_MATERIAL_DIFFUSE)
			ray.origin = rt_vec3_add_scaled(ray.origin, surface.oriented_normal, RT_RAY_EPSILON);
	}
	/* Undo the selection probability: estimate the sum, not the average. */
	vpl.power = rt_vec3_scale(vpl.power, (float)diffuse_hits);
	return vpl;
}

/* --------------------------------------------------------------- camera pass */

/* Next-event estimation: one sample on every spherical area light. */
RT_FUNC RtVec3 rt_sample_area_lights(RT_CONSTANT_PTR(RtSphere) spheres, rt_uint sphere_count,
                                     RtVec3 point, RtVec3 normal, RT_THREAD_PTR(RtRng) rng)
{
	RtVec3 result = rt_vec3_zero();
	for (rt_uint i = 0u; i < sphere_count; ++i)
	{
		RtSphere light = spheres[i];
		if (!rt_sphere_is_emitter(light))
			continue;

		float u1 = rt_rng_next_float(rng);
		float u2 = rt_rng_next_float(rng);
		RtVec3 light_normal = rt_sample_uniform_sphere(u1, u2);
		RtVec3 light_point = rt_vec3_add_scaled(light.position, light_normal, light.radius);
		RtVec3 to_light = rt_vec3_sub(light_point, point);
		float distance = rt_vec3_length(to_light);
		RtVec3 dir = rt_vec3_scale(to_light, 1.f / distance);

		float cos_light = -rt_vec3_dot(dir, light_normal);
		float cos_surface = rt_vec3_dot(dir, normal);
		if (cos_light <= 0.f || cos_surface <= 0.f)
			continue; /* back side of the light, or light below the surface */
		if (rt_scene_occluded(spheres, sphere_count, rt_ray(point, dir),
		                      distance - RT_RAY_EPSILON, false))
			continue;

		float area = 4.f * RT_PI * light.radius * light.radius; /* 1 / pdf */
		float g = cos_surface * cos_light / (distance * distance);
		result = rt_vec3_add_scaled(result, light.emission, area * g);
	}
	return result;
}

/* Contribution of one randomly chosen virtual point light. */
RT_FUNC RtVec3 rt_sample_virtual_light(RT_CONSTANT_PTR(RtSphere) spheres, rt_uint sphere_count,
                                       RT_CONSTANT_PTR(RtVirtualLight) vpls, rt_uint vpl_count,
                                       RtVec3 point, RtVec3 normal, RT_THREAD_PTR(RtRng) rng)
{
	if (vpl_count == 0u)
		return rt_vec3_zero();
	RtVirtualLight vpl = vpls[rt_rng_next_index(rng, vpl_count)];
	if (rt_vec3_is_zero(vpl.power))
		return rt_vec3_zero();

	RtVec3 to_vpl = rt_vec3_sub(vpl.position, point);
	float distance = rt_vec3_length(to_vpl);
	if (distance <= RT_RAY_EPSILON)
		return rt_vec3_zero();
	RtVec3 dir = rt_vec3_scale(to_vpl, 1.f / distance);

	float cos_vpl = -rt_vec3_dot(dir, vpl.normal);
	float cos_surface = rt_vec3_dot(dir, normal);
	if (cos_vpl <= 0.f || cos_surface <= 0.f)
		return rt_vec3_zero();
	if (rt_scene_occluded(spheres, sphere_count, rt_ray(point, dir),
	                      distance - RT_RAY_EPSILON, true))
		return rt_vec3_zero();

	/* No 1/d^2 term: like the CUDA version, this avoids VPL singularities. */
	return rt_vec3_scale(vpl.power, cos_surface * cos_vpl);
}

RT_FUNC RtVec3 rt_trace_camera_path(RT_CONSTANT_PTR(RtSphere) spheres,
                                    RT_CONSTANT_PTR(RtVirtualLight) vpls,
                                    RtRenderSettings settings, RtRay ray,
                                    RT_THREAD_PTR(RtRng) rng)
{
	RtVec3 radiance = rt_vec3_zero();
	RtVec3 throughput = rt_vec3_splat(1.f);
	bool after_specular = true; /* emitters seen directly or via mirrors/glass count */

	for (rt_uint depth = 0u; depth < settings.max_camera_depth; ++depth)
	{
		RtHit hit = rt_scene_intersect(spheres, settings.sphere_count, ray);
		if (!hit.found)
			break;

		RtSphere obj = spheres[hit.sphere_index];
		RtSurface surface = rt_surface_at(obj, ray, hit.distance);

		if (rt_sphere_is_emitter(obj))
		{
			if (after_specular)
			{
				RtVec3 emitted = rt_vec3_scale(obj.emission, RT_FABS(surface.cos_incident));
				radiance = rt_vec3_add(radiance, rt_vec3_mul(throughput, emitted));
			}
			break;
		}

		RtScatter next = rt_scatter(obj, surface.point, surface.normal,
		                            surface.oriented_normal, ray.direction, rng);
		throughput = rt_vec3_mul(throughput, next.weight);

		if (!next.is_specular)
		{
			RtVec3 direct = rt_sample_area_lights(spheres, settings.sphere_count,
			                                      surface.point, surface.oriented_normal, rng);
			RtVec3 indirect = rt_sample_virtual_light(spheres, settings.sphere_count, vpls,
			                                          settings.virtual_light_count, surface.point,
			                                          surface.oriented_normal, rng);
			RtVec3 light = rt_vec3_scale(rt_vec3_add(direct, indirect), RT_DIRECT_LIGHT_BLEND);
			radiance = rt_vec3_add(radiance, rt_vec3_mul(throughput, light));
		}

		after_specular = next.is_specular;
		ray = next.ray;
	}
	return radiance;
}

/* One jittered sample for pixel (x, y). */
RT_FUNC RtVec3 rt_render_pixel_sample(RT_CONSTANT_PTR(RtSphere) spheres,
                                      RT_CONSTANT_PTR(RtVirtualLight) vpls,
                                      RtCamera camera, RtRenderSettings settings,
                                      rt_uint x, rt_uint y, RT_THREAD_PTR(RtRng) rng)
{
	float jitter_x = rt_rng_next_float(rng);
	float jitter_y = rt_rng_next_float(rng);
	float film_x = ((float)x + jitter_x) / (float)settings.width;
	float film_y = ((float)y + jitter_y) / (float)settings.height;
	RtRay ray = rt_camera_generate_ray(camera, film_x, film_y);
	return rt_trace_camera_path(spheres, vpls, settings, ray, rng);
}

#endif /* RT_INTEGRATOR_H */
