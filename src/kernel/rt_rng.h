/*
 * rt_rng.h - stateless-seeded PCG random number generator.
 *
 * Replaces the precomputed Mersenne Twister table of the CUDA version: each
 * GPU thread derives its own stream from (pixel, frame, seed), so no random
 * buffer has to be generated, uploaded or indexed with ad-hoc offsets.
 * Uses only 32-bit unsigned arithmetic, which wraps identically in C and MSL,
 * so CPU and GPU produce the same sequences.
 *
 * Reference: Jarzynski & Olano, "Hash Functions for GPU Rendering", JCGT 2020.
 */
#ifndef RT_RNG_H
#define RT_RNG_H

#include "rt_platform.h"

typedef struct RtRng
{
	rt_uint state;
} RtRng;

RT_FUNC rt_uint rt_pcg_permute(rt_uint state)
{
	rt_uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
	return (word >> 22u) ^ word;
}

RT_FUNC rt_uint rt_hash_u32(rt_uint value)
{
	return rt_pcg_permute(value * 747796405u + 2891336453u);
}

/* Creates an independent stream for one (stream_index, frame, seed) triple. */
RT_FUNC RtRng rt_rng_create(rt_uint stream_index, rt_uint frame_index, rt_uint seed)
{
	RtRng rng;
	rng.state = rt_hash_u32(stream_index ^ rt_hash_u32(frame_index ^ rt_hash_u32(seed)));
	return rng;
}

RT_FUNC rt_uint rt_rng_next_u32(RT_THREAD_PTR(RtRng) rng)
{
	rng->state = rng->state * 747796405u + 2891336453u;
	return rt_pcg_permute(rng->state);
}

/* Uniform float in [0, 1): the top 24 bits fill the float mantissa exactly. */
RT_FUNC float rt_rng_next_float(RT_THREAD_PTR(RtRng) rng)
{
	return (float)(rt_rng_next_u32(rng) >> 8) * (1.f / 16777216.f);
}

/* Uniform integer in [0, count). count must be > 0. */
RT_FUNC rt_uint rt_rng_next_index(RT_THREAD_PTR(RtRng) rng, rt_uint count)
{
	return rt_rng_next_u32(rng) % count;
}

#endif /* RT_RNG_H */
