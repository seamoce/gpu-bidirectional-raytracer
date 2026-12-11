/*
 * rt_integrator.h - the light transport algorithm, shared by every backend.
 *
 * Two passes per frame, as in the original CUDA renderer:
 *
 *  1. Light pass  - trace paths from emitters up to the configured depth.
 *                   Each path stores one weighted sample of its diffuse hits
 *                   as a virtual point light (VPL).
 *  2. Camera pass - one path per pixel: trace from the camera; at every
 *                   non-delta vertex add direct light from the area lights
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
	rt_uint primitive_count;
	rt_uint emitter_count;
	rt_uint virtual_light_count;
	rt_uint max_camera_depth;
	rt_uint max_light_depth;
} RtRenderSettings;

RT_STATIC_ASSERT(sizeof(RtRenderSettings) == 36, "RtRenderSettings layout must match between host and GPU");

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

RT_FUNC RtVirtualLight rt_trace_light_path(RT_CONSTANT_PTR(RtPrimitive) primitives,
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
	RtPrimitive light = primitives[emitter_indices[emitter]];
	float u1 = rt_rng_next_float(rng);
	float u2 = rt_rng_next_float(rng);
	RtSurfaceSample start = rt_sample_surface(light, u1, u2);
	float u3 = rt_rng_next_float(rng);
	float u4 = rt_rng_next_float(rng);
	RtRay ray = rt_ray(start.point, rt_sample_cosine_hemisphere(start.normal, u3, u4));
	/* Preserve the legacy area-independent VPL power calibration. The area
	 * PDF is used for direct lighting, not for this approximate light pass. */
	RtVec3 power = rt_vec3_scale(light.material.emission, RT_LIGHT_PATH_POWER_SCALE * emitter_weight);
	RtVirtualLight vpl = rt_virtual_light_none();
	rt_uint diffuse_hits = 0u;

	for (rt_uint depth = 0u; depth < settings.max_light_depth; ++depth)
	{
		RtHit hit = rt_scene_intersect(primitives, settings.primitive_count, ray);
		if (!hit.found)
			break;
		RtMaterial material = primitives[hit.primitive_index].material;
		if (rt_material_is_emitter(material))
			break;

		RtSurface surface = rt_surface_at(ray, hit);
		if (material.kind == RT_MATERIAL_DIFFUSE)
		{
			RtVec3 hit_power = rt_vec3_mul(power, material.color);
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
		RtScatter next = rt_scatter(material, surface, ray.direction, rng);
		power = rt_vec3_mul(power, next.weight);
		if (rt_vec3_is_zero(power))
			break;
		ray = next.ray;
		/* Rounded hit points on Cornell's large spheres can cause an
		 * immediate false hit and different paths on CPU and GPU. */
		if (!next.is_specular)
			ray.origin = rt_vec3_add_scaled(ray.origin, surface.oriented_normal, RT_RAY_EPSILON);
	}
	/* Undo the selection probability: estimate the sum, not the average. */
	vpl.power = rt_vec3_scale(vpl.power, (float)diffuse_hits);
	return vpl;
}

/* --------------------------------------------------------------- camera pass */

/* Connection shading for the receiver, independent of how its continuation
 * direction was sampled. Both lighting strategies evaluate it at their own direction. */
typedef struct RtReceiver
{
	RtMaterial material;
	RtVec3 point;
	RtVec3 normal;
	RtVec3 view;
} RtReceiver;

/* Next-event estimation: one sample on every area light. */
RT_FUNC RtVec3 rt_sample_area_lights(RT_CONSTANT_PTR(RtPrimitive) primitives, rt_uint primitive_count,
                                     RtReceiver receiver, RT_THREAD_PTR(RtRng) rng)
{
	RtVec3 result = rt_vec3_zero();
	for (rt_uint i = 0u; i < primitive_count; ++i)
	{
		RtMaterial material = primitives[i].material;
		if (!rt_material_is_emitter(material))
			continue;

		float u1 = rt_rng_next_float(rng);
		float u2 = rt_rng_next_float(rng);
		RtSurfaceSample sample = rt_sample_surface(primitives[i], u1, u2);
		RtVec3 to_light = rt_vec3_sub(sample.point, receiver.point);
		float distance = rt_vec3_length(to_light);
		if (distance <= RT_RAY_EPSILON)
			continue;
		RtVec3 dir = rt_vec3_scale(to_light, 1.f / distance);

		float cos_light = -rt_vec3_dot(dir, sample.normal);
		float cos_surface = rt_vec3_dot(dir, receiver.normal);
		if (cos_light <= 0.f || cos_surface <= 0.f)
			continue; /* back side of the light, or light below the surface */
		if (rt_scene_occluded(primitives, primitive_count, rt_ray(receiver.point, dir),
		                      distance - RT_RAY_EPSILON, false))
			continue;

		RtVec3 response = rt_connection_response(receiver.material, receiver.normal, receiver.view, dir);
		float g = cos_surface * cos_light / (distance * distance);
		result = rt_vec3_add_scaled(result, rt_vec3_mul(response, material.emission), g / sample.pdf_area);
	}
	return result;
}

/* Contribution of one randomly chosen virtual point light. */
RT_FUNC RtVec3 rt_sample_virtual_light(RT_CONSTANT_PTR(RtPrimitive) primitives, rt_uint primitive_count,
                                       RT_CONSTANT_PTR(RtVirtualLight) vpls, rt_uint vpl_count,
                                       RtReceiver receiver, RT_THREAD_PTR(RtRng) rng)
{
	if (vpl_count == 0u)
		return rt_vec3_zero();
	RtVirtualLight vpl = vpls[rt_rng_next_index(rng, vpl_count)];
	if (rt_vec3_is_zero(vpl.power))
		return rt_vec3_zero();

	RtVec3 to_vpl = rt_vec3_sub(vpl.position, receiver.point);
	float distance = rt_vec3_length(to_vpl);
	if (distance <= RT_RAY_EPSILON)
		return rt_vec3_zero();
	RtVec3 dir = rt_vec3_scale(to_vpl, 1.f / distance);

	float cos_vpl = -rt_vec3_dot(dir, vpl.normal);
	float cos_surface = rt_vec3_dot(dir, receiver.normal);
	if (cos_vpl <= 0.f || cos_surface <= 0.f)
		return rt_vec3_zero();
	if (rt_scene_occluded(primitives, primitive_count, rt_ray(receiver.point, dir),
	                      distance - RT_RAY_EPSILON, true))
		return rt_vec3_zero();

	/* No 1/d^2 term: like the CUDA version, this avoids VPL singularities. */
	RtVec3 response = rt_connection_response(receiver.material, receiver.normal, receiver.view, dir);
	return rt_vec3_scale(rt_vec3_mul(vpl.power, response), cos_surface * cos_vpl);
}

RT_FUNC RtVec3 rt_trace_camera_path(RT_CONSTANT_PTR(RtPrimitive) primitives,
                                    RT_CONSTANT_PTR(RtVirtualLight) vpls,
                                    RtRenderSettings settings, RtRay ray,
                                    RT_THREAD_PTR(RtRng) rng)
{
	RtVec3 radiance = rt_vec3_zero();
	RtVec3 throughput = rt_vec3_splat(1.f);
	bool after_specular = true; /* emitters seen directly or via mirrors/glass count */

	for (rt_uint depth = 0u; depth < settings.max_camera_depth; ++depth)
	{
		RtHit hit = rt_scene_intersect(primitives, settings.primitive_count, ray);
		if (!hit.found)
			break;

		RtMaterial material = primitives[hit.primitive_index].material;
		RtSurface surface = rt_surface_at(ray, hit);

		if (rt_material_is_emitter(material))
		{
			if (after_specular)
			{
				float scale = rt_primitive_emission_scale(&primitives[hit.primitive_index], surface.cos_incident);
				RtVec3 emitted = rt_vec3_scale(material.emission, scale);
				radiance = rt_vec3_add(radiance, rt_vec3_mul(throughput, emitted));
			}
			break;
		}

		RtScatter next = rt_scatter(material, surface, ray.direction, rng);
		if (!next.is_specular)
		{
			RtReceiver receiver;
			receiver.material = material;
			receiver.point = surface.point;
			receiver.normal = surface.oriented_normal;
			receiver.view = rt_vec3_negate(ray.direction);
			RtVec3 direct = rt_sample_area_lights(primitives, settings.primitive_count, receiver, rng);
			RtVec3 indirect = rt_sample_virtual_light(primitives, settings.primitive_count, vpls,
			                                          settings.virtual_light_count, receiver, rng);
			RtVec3 light = rt_vec3_scale(rt_vec3_add(direct, indirect), RT_DIRECT_LIGHT_BLEND);
			radiance = rt_vec3_add(radiance, rt_vec3_mul(throughput, light));
		}

		throughput = rt_vec3_mul(throughput, next.weight);
		if (rt_vec3_is_zero(throughput))
			break;
		after_specular = next.is_specular;
		ray = next.ray;
	}
	return radiance;
}

/* One jittered sample for pixel (x, y). */
RT_FUNC RtVec3 rt_render_pixel_sample(RT_CONSTANT_PTR(RtPrimitive) primitives,
                                      RT_CONSTANT_PTR(RtVirtualLight) vpls,
                                      RtCamera camera, RtRenderSettings settings,
                                      rt_uint x, rt_uint y, RT_THREAD_PTR(RtRng) rng)
{
	float jitter_x = rt_rng_next_float(rng);
	float jitter_y = rt_rng_next_float(rng);
	float film_x = ((float)x + jitter_x) / (float)settings.width;
	float film_y = ((float)y + jitter_y) / (float)settings.height;
	RtRay ray = rt_camera_generate_ray(camera, film_x, film_y);
	return rt_trace_camera_path(primitives, vpls, settings, ray, rng);
}

#endif /* RT_INTEGRATOR_H */
