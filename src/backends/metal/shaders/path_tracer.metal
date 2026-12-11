/*
 * path_tracer.metal - Metal compute kernels.
 *
 * The kernels are deliberately thin: all rendering logic lives in the
 * portable headers under src/kernel/, shared with the CPU reference renderer
 * and covered by the unit tests. Each kernel only maps a GPU thread to a
 * work item and reads/writes buffers.
 *
 * Buffer indices must match MetalPathTracer.m.
 */
#include <metal_stdlib>

#include "kernel/rt_kernel.h"

/* One thread per virtual point light. */
kernel void trace_light_paths(constant RtPrimitive* primitives [[buffer(0)]],
                              constant rt_uint* emitter_indices [[buffer(1)]],
                              constant RtRenderSettings& settings [[buffer(2)]],
                              device RtVirtualLight* virtual_lights [[buffer(3)]],
                              uint index [[thread_position_in_grid]])
{
	if (index >= settings.virtual_light_count)
		return;
	RtRenderSettings s = settings;
	RtRng rng = rt_light_path_rng(s, index);
	virtual_lights[index] = rt_trace_light_path(primitives, emitter_indices, s, index, &rng);
}

/* One thread per pixel: one new sample, accumulated and tone-mapped. */
kernel void trace_camera_paths(constant RtPrimitive* primitives [[buffer(0)]],
                               constant RtVirtualLight* virtual_lights [[buffer(1)]],
                               constant RtRenderSettings& settings [[buffer(2)]],
                               constant RtCamera& camera [[buffer(3)]],
                               device RtVec3* accumulation [[buffer(4)]],
                               device uint* pixels [[buffer(5)]],
                               uint2 gid [[thread_position_in_grid]])
{
	if (gid.x >= settings.width || gid.y >= settings.height)
		return;

	RtRenderSettings s = settings;
	uint index = gid.y * s.width + gid.x;
	RtRng rng = rt_pixel_rng(s, gid.x, gid.y);
	RtVec3 pixel_sample = rt_render_pixel_sample(primitives, virtual_lights, camera, s, gid.x, gid.y, &rng);

	RtVec3 sum = rt_film_accumulate(accumulation[index], pixel_sample, s.frame_index);
	accumulation[index] = sum;
	pixels[index] = rt_film_pack_bgra8(rt_film_average(sum, s.frame_index + 1u));
}

/* Exploration needs only the nearest surface and a fixed studio light. It
 * writes directly to a small drawable, never to the path tracer's film. */
kernel void display_scene_preview(constant RtPrimitive* primitives [[buffer(0)]],
                                  constant RtCamera& camera [[buffer(1)]],
                                  constant uint2& settings [[buffer(2)]],
                                  metal::texture2d<float, metal::access::write> drawable [[texture(0)]],
                                  uint2 gid [[thread_position_in_grid]])
{
	uint2 size = uint2(drawable.get_width(), drawable.get_height());
	if (gid.x >= size.x || gid.y >= size.y)
		return;
	float2 film = (float2(gid) + 0.5f) / float2(size);
	RtRay ray = rt_camera_generate_ray(camera, film.x, film.y);
	RtHit hit = rt_scene_intersect(primitives, settings.x, ray);
	float3 rgb = float3(0.055f, 0.075f, 0.10f);
	if (hit.found)
	{
		RtMaterial material = primitives[hit.primitive_index].material;
		RtSurface surface = rt_surface_at(ray, hit);
		if (rt_material_is_emitter(material))
		{
			bool lit = rt_primitive_emission_scale(&primitives[hit.primitive_index], surface.cos_incident) > 0.f;
			rgb = lit ? float3(1.f, 0.88f, 0.67f) : float3(0.07f);
		}
		else
		{
			RtVec3 normal = surface.oriented_normal;
			RtVec3 light = rt_vec3_add_scaled(rt_vec3_scale(camera.forward, -0.55f), camera.up, 0.76f);
			light = rt_vec3_normalize(rt_vec3_add_scaled(light, camera.right, -0.35f));
			float shade = metal::max(0.f, rt_vec3_dot(normal, light));
			float3 base = metal::sqrt(metal::clamp(float3(material.color.x, material.color.y, material.color.z), 0.f, 1.f));
			if (material.kind == RT_MATERIAL_SPECULAR)
				base *= float3(0.69f, 0.77f, 0.89f);
			else if (material.kind == RT_MATERIAL_REFRACTIVE || material.kind == RT_MATERIAL_LIGHT)
				base *= float3(0.38f, 0.87f, 0.91f);
			rgb = float3(0.07f) + base * (0.25f + 0.65f * shade);
		}
		if (hit.primitive_index == settings.y)
			rgb = metal::mix(rgb, float3(0.31f, 0.96f, 0.77f), 0.5f);
	}
	drawable.write(float4(rgb, 1.f), gid);
}

/* Interactive-only selection. Use the first camera hit, so transparent and
 * mirrored objects themselves are selectable, not the objects seen through them. */
kernel void mark_selected_object(constant RtPrimitive* primitives [[buffer(0)]],
                                 constant RtCamera& camera [[buffer(1)]],
                                 constant uint4& settings [[buffer(2)]],
                                 device uchar* mask [[buffer(3)]],
                                 uint2 gid [[thread_position_in_grid]])
{
	if (gid.x >= settings.x || gid.y >= settings.y)
		return;
	float2 film = (float2(gid) + 0.5f) / float2(settings.xy);
	RtRay ray = rt_camera_generate_ray(camera, film.x, film.y);
	RtHit hit = rt_scene_intersect(primitives, settings.z, ray);
	mask[gid.y * settings.x + gid.x] = uchar(hit.found && hit.primitive_index == settings.w);
}

/* Tint the visible surface and trace its edge. Only the drawable is written;
 * neither the film nor the exported pixels contain the overlay. */
kernel void display_object_selection(device const uchar* mask [[buffer(0)]],
                                     device const uint* pixels [[buffer(1)]],
                                     constant uint4& settings [[buffer(2)]],
                                     metal::texture2d<float, metal::access::write> drawable [[texture(0)]],
                                     uint2 gid [[thread_position_in_grid]])
{
	const uint width = settings.x;
	const uint height = settings.y;
	if (gid.x >= width || gid.y >= height)
		return;
	const uint index = gid.y * width + gid.x;
	const uint packed = pixels[index];
	float3 rgb = float3((packed >> 16) & 255u, (packed >> 8) & 255u, packed & 255u) / 255.f;
	bool inside = mask[index] != 0;
	if (inside)
	{
		const uint radius = width >= 480u ? 2u : 1u;
		const uint left = gid.x - metal::min(gid.x, radius);
		const uint up = gid.y - metal::min(gid.y, radius);
		const uint right = metal::min(gid.x + radius, width - 1u);
		const uint down = metal::min(gid.y + radius, height - 1u);
		bool edge = !mask[gid.y * width + left] || !mask[gid.y * width + right] ||
		            !mask[up * width + gid.x] || !mask[down * width + gid.x];
		rgb = metal::mix(rgb, float3(0.31f, 0.96f, 0.77f), edge ? 0.96f : 0.27f);
	}
	drawable.write(float4(rgb, 1.f), gid);
}
