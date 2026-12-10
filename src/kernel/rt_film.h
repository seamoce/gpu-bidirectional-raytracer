/*
 * rt_film.h - progressive accumulation and conversion to displayable pixels.
 */
#ifndef RT_FILM_H
#define RT_FILM_H

#include "rt_vec3.h"

#define RT_DISPLAY_GAMMA 2.2f

/* Drops NaN/Inf samples so one bad path cannot poison a pixel forever. */
RT_FUNC RtVec3 rt_film_sanitize(RtVec3 value)
{
	bool finite = RT_ISFINITE(value.x) && RT_ISFINITE(value.y) && RT_ISFINITE(value.z);
	return finite ? value : rt_vec3_zero();
}

/* Running sum of samples; frame_index is the number of samples already in it. */
RT_FUNC RtVec3 rt_film_accumulate(RtVec3 sum, RtVec3 new_sample, rt_uint frame_index)
{
	RtVec3 clean = rt_film_sanitize(new_sample);
	return (frame_index == 0u) ? clean : rt_vec3_add(sum, clean);
}

RT_FUNC RtVec3 rt_film_average(RtVec3 sum, rt_uint sample_count)
{
	return rt_vec3_scale(sum, 1.f / (float)(sample_count > 0u ? sample_count : 1u));
}

/* Linear radiance -> gamma-encoded 8-bit value. */
RT_FUNC rt_uint rt_film_encode_channel(float linear)
{
	float clamped = RT_FMIN(RT_FMAX(linear, 0.f), 1.f);
	return (rt_uint)(RT_POW(clamped, 1.f / RT_DISPLAY_GAMMA) * 255.f + 0.5f);
}

/* Packs a colour as BGRA8 in a little-endian uint (MTLPixelFormatBGRA8Unorm). */
RT_FUNC rt_uint rt_film_pack_bgra8(RtVec3 color)
{
	return rt_film_encode_channel(color.z) | (rt_film_encode_channel(color.y) << 8u) | (rt_film_encode_channel(color.x) << 16u) | (255u << 24u);
}

#endif /* RT_FILM_H */
