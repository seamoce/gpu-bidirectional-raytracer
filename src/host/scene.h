/*
 * scene.h - the scene model on the host: spheres + initial camera.
 * Building scenes (files, built-ins) lives in scene_loader.h.
 * Knows nothing about rendering backends.
 */
#ifndef HOST_SCENE_H
#define HOST_SCENE_H

#include <stdint.h>

#include "kernel/rt_geometry.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Scene
{
	RtSphere* spheres; /* owned, release with scene_destroy() */
	uint32_t sphere_count;
	RtVec3 camera_origin;
	RtVec3 camera_target;
} Scene;

void scene_destroy(Scene* scene);

/* Writes the indices of light-emitting spheres; returns how many there are. */
uint32_t scene_collect_emitters(const Scene* scene, uint32_t* indices, uint32_t capacity);

#ifdef __cplusplus
}
#endif

#endif /* HOST_SCENE_H */
