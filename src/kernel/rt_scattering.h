/*
 * rt_scattering.h - how a ray continues after hitting a surface, for the
 * three material models of the scene format (diffuse, mirror, glass).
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

/* Samples the continuation of a path that hit `sphere` at `point`. */
RT_FUNC RtScatter rt_scatter(RtSphere sphere, RtVec3 point, RtVec3 normal,
                             RtVec3 oriented_normal, RtVec3 incoming,
                             RT_THREAD_PTR(RtRng) rng)
{
	RtScatter out;
	out.ray.origin = point;
	out.weight = sphere.color;

	if (sphere.material == RT_MATERIAL_DIFFUSE)
	{
		float u1 = rt_rng_next_float(rng);
		float u2 = rt_rng_next_float(rng);
		out.ray.direction = rt_sample_cosine_hemisphere(oriented_normal, u1, u2);
		out.is_specular = false;
	}
	else if (sphere.material == RT_MATERIAL_SPECULAR)
	{
		out.ray.direction = rt_reflect(incoming, normal);
		out.is_specular = true;
	}
	else /* RT_MATERIAL_REFRACTIVE and non-emitting RT_MATERIAL_LIGHT */
	{
		RtDielectricSample d = rt_sample_dielectric(incoming, normal, oriented_normal,
		                                            rt_rng_next_float(rng));
		out.ray.direction = d.direction;
		out.weight = rt_vec3_scale(sphere.color, d.weight);
		out.is_specular = true;
	}
	return out;
}

#endif /* RT_SCATTERING_H */
