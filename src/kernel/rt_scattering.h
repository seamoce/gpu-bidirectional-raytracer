/*
 * rt_scattering.h - BSDF sampling and evaluation for the scene materials.
 */
#ifndef RT_SCATTERING_H
#define RT_SCATTERING_H

#include "rt_geometry.h"
#include "rt_rng.h"
#include "rt_sampling.h"

#define RT_AIR_IOR 1.0f
#define RT_GLASS_IOR 1.5f

typedef struct RtScatter
{
	RtRay ray;
	RtVec3 weight;    /* throughput multiplier: BSDF * cos / pdf */
	bool is_specular; /* delta lobe: next-event estimation does not apply */
} RtScatter;

typedef struct RtDielectricSample
{
	RtVec3 direction;
	float weight; /* Fresnel term divided by the probability of the chosen lobe */
	bool is_reflection;
} RtDielectricSample;

/* Mirror reflection of an incoming direction about a normal. */
RT_FUNC RtVec3 rt_reflect(RtVec3 incoming, RtVec3 normal)
{
	return rt_vec3_add_scaled(incoming, normal, -2.f * rt_vec3_dot(normal, incoming));
}

/*
 * Smooth glass: chooses reflection or refraction with a probability biased
 * towards the Fresnel reflectance (Schlick), as in smallpt.
 *   normal          - geometric normal, pointing out of the sphere
 *   oriented_normal - normal flipped to face the incoming ray
 *   u               - uniform random number in [0, 1)
 * E[weight] == 1 for any angle, so glass neither creates nor loses energy.
 */
RT_FUNC RtDielectricSample rt_sample_dielectric(RtVec3 incoming, RtVec3 normal,
                                                RtVec3 oriented_normal, float u)
{
	RtDielectricSample s;
	s.direction = rt_reflect(incoming, normal);
	s.weight = 1.f;
	s.is_reflection = true;

	bool entering = rt_vec3_dot(normal, oriented_normal) > 0.f;
	float eta = entering ? RT_AIR_IOR / RT_GLASS_IOR : RT_GLASS_IOR / RT_AIR_IOR;
	float cos_incident = rt_vec3_dot(incoming, oriented_normal);
	float cos2_transmitted = 1.f - eta * eta * (1.f - cos_incident * cos_incident);

	if (cos2_transmitted < 0.f) /* total internal reflection */
		return s;

	float k = (entering ? 1.f : -1.f) * (cos_incident * eta + RT_SQRT(cos2_transmitted));
	RtVec3 transmitted = rt_vec3_normalize(
	    rt_vec3_sub(rt_vec3_scale(incoming, eta), rt_vec3_scale(normal, k)));

	float a = RT_GLASS_IOR - RT_AIR_IOR;
	float b = RT_GLASS_IOR + RT_AIR_IOR;
	float r0 = (a * a) / (b * b);
	float c = 1.f - (entering ? -cos_incident : rt_vec3_dot(transmitted, normal));
	float reflectance = r0 + (1.f - r0) * c * c * c * c * c;
	float transmittance = 1.f - reflectance;
	float reflect_probability = 0.25f + 0.5f * reflectance;

	if (u < reflect_probability)
	{
		s.weight = reflectance / reflect_probability;
	}
	else
	{
		s.direction = transmitted;
		s.weight = transmittance / (1.f - reflect_probability);
		s.is_reflection = false;
	}
	return s;
}

RT_FUNC float rt_ggx_alpha_squared(float roughness)
{
	/* Use the mirror material for true delta reflection. Keep the finite
	 * lobe well defined even at very small authored roughness. */
	float alpha = RT_FMAX(0.01f, roughness * roughness);
	return alpha * alpha;
}

/* Trowbridge–Reitz distribution, multiplied by pi. */
RT_FUNC float rt_ggx_distribution_pi(float alpha_squared, float no_h)
{
	float cos_squared = RT_FMIN(no_h * no_h, 1.f);
	float denom = (1.f - cos_squared) + alpha_squared * cos_squared;
	return alpha_squared / (denom * denom);
}

/* Smith masking for one direction, divided by its normal cosine. */
RT_FUNC float rt_ggx_g1_over_cos(float alpha_squared, float cosine)
{
	return 2.f / (cosine + RT_SQRT(alpha_squared + (1.f - alpha_squared) * cosine * cosine));
}

RT_FUNC RtVec3 rt_metal_fresnel(RtVec3 color, float vo_h)
{
	float x = 1.f - RT_FMIN(vo_h, 1.f);
	return rt_vec3_add_scaled(color, rt_vec3_sub(rt_vec3_splat(1.f), color), x * x * x * x * x);
}

/* pi * BSDF for lighting connections. The integrator's legacy lighting
 * convention omits 1/pi from Lambertian response; using this normalization
 * keeps the existing scenes unchanged. view and light both point away. */
RT_FUNC RtVec3 rt_connection_response(RtMaterial material, RtVec3 normal, RtVec3 view, RtVec3 light)
{
	float no_v = rt_vec3_dot(normal, view);
	float no_l = rt_vec3_dot(normal, light);
	if (no_v <= 0.f || no_l <= 0.f)
		return rt_vec3_zero();
	if (material.kind == RT_MATERIAL_DIFFUSE)
		return material.color;
	if (material.kind != RT_MATERIAL_ROUGH_METAL)
		return rt_vec3_zero();

	RtVec3 half_vector = rt_vec3_normalize(rt_vec3_add(view, light));
	float no_h = rt_vec3_dot(normal, half_vector);
	float vo_h = rt_vec3_dot(view, half_vector);
	float a2 = rt_ggx_alpha_squared(material.roughness);
	float factor = 0.25f * rt_ggx_distribution_pi(a2, no_h) *
	               rt_ggx_g1_over_cos(a2, no_v) * rt_ggx_g1_over_cos(a2, no_l);
	return rt_vec3_scale(rt_metal_fresnel(material.color, vo_h), factor);
}

/* Samples a GGX microfacet normal (not a perturbed mirror direction).
 * Reflections below the surface are zero-weight samples, not resampled. */
RT_FUNC RtScatter rt_sample_rough_metal(RtMaterial material, RtSurface surface, RtVec3 incoming,
                                         float u, float v)
{
	RtScatter out;
	float a2 = rt_ggx_alpha_squared(material.roughness);
	float denom = (1.f - v) + a2 * v;
	RtVec3 normal = surface.oriented_normal;
	RtVec3 half_vector = rt_hemisphere_direction(normal, 2.f * RT_PI * u,
	                                              RT_SQRT(a2 * v / denom), RT_SQRT((1.f - v) / denom));
	out.ray = rt_ray(surface.point, rt_reflect(incoming, half_vector));
	out.is_specular = false;
	out.weight = rt_vec3_zero();
	float no_v = -rt_vec3_dot(normal, incoming);
	float no_l = rt_vec3_dot(normal, out.ray.direction);
	float no_h = rt_vec3_dot(normal, half_vector);
	float vo_h = -rt_vec3_dot(incoming, half_vector);
	if (no_v > 0.f && no_l > 0.f && no_h > 0.f && vo_h > 0.f)
	{
		/* Directional pdf = D(h) * (n·h) / (4 * v·h). Cancel D and
		 * the cosines in BSDF * (n·l) / pdf to avoid numerical extremes. */
		float factor = rt_ggx_g1_over_cos(a2, no_v) * rt_ggx_g1_over_cos(a2, no_l) * no_l * vo_h / no_h;
		out.weight = rt_vec3_scale(rt_metal_fresnel(material.color, vo_h), factor);
	}
	return out;
}

RT_FUNC RtScatter rt_scatter(RtMaterial material, RtSurface surface, RtVec3 incoming,
                             RT_THREAD_PTR(RtRng) rng)
{
	RtScatter out;
	out.ray.origin = surface.point;
	out.weight = material.color;

	if (material.kind == RT_MATERIAL_DIFFUSE || material.kind == RT_MATERIAL_ROUGH_METAL)
	{
		float u1 = rt_rng_next_float(rng);
		float u2 = rt_rng_next_float(rng);
		if (material.kind == RT_MATERIAL_ROUGH_METAL)
			return rt_sample_rough_metal(material, surface, incoming, u1, u2);
		out.ray.direction = rt_sample_cosine_hemisphere(surface.oriented_normal, u1, u2);
		out.is_specular = false;
	}
	else if (material.kind == RT_MATERIAL_SPECULAR)
	{
		out.ray.direction = rt_reflect(incoming, surface.normal);
		out.is_specular = true;
	}
	else /* RT_MATERIAL_REFRACTIVE and non-emitting RT_MATERIAL_LIGHT */
	{
		RtDielectricSample d = rt_sample_dielectric(incoming, surface.normal, surface.oriented_normal,
		                                            rt_rng_next_float(rng));
		out.ray.direction = d.direction;
		out.weight = rt_vec3_scale(material.color, d.weight);
		out.is_specular = true;
	}
	return out;
}

#endif /* RT_SCATTERING_H */
