/*
 * scene.h - scene description on the host: loading .scn files and the
 * built-in Cornell box. Knows nothing about rendering backends.
 */
#ifndef CORE_SCENE_H
#define CORE_SCENE_H

#include <stddef.h>
#include <stdint.h>

#include "rt/rt_geometry.h"

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct Scene
	{
		RtSphere* spheres; /* owned, release with scene_destroy() */
		uint32_t sphere_count;
		RtVec3 camera_origin;
		RtVec3 camera_target;
	} Scene;

	typedef enum SceneStatus
	{
		SCENE_OK = 0,
		SCENE_ERROR_IO,
		SCENE_ERROR_SYNTAX,
		SCENE_ERROR_OUT_OF_MEMORY
	} SceneStatus;

	/*
	 * Parses the text of a .scn file:
	 *   camera <ox> <oy> <oz>  <tx> <ty> <tz>
	 *   size <sphere count>
	 *   sphere <radius> <px> <py> <pz> <er> <eg> <eb> <cr> <cg> <cb> <material>
	 * Blank lines and lines starting with '#' are ignored. On failure `out` is
	 * left empty and a human-readable message is written to `error` (if given).
	 */
	SceneStatus scene_parse(const char* text, Scene* out, char* error, size_t error_size);

	SceneStatus scene_load_file(const char* path, Scene* out, char* error, size_t error_size);

	/* The default scene when no file is given: the CUDA build's CornellSpheres. */
	SceneStatus scene_create_cornell_box(Scene* out);

	void scene_destroy(Scene* scene);

	/* Writes the indices of light-emitting spheres; returns how many there are. */
	uint32_t scene_collect_emitters(const Scene* scene, uint32_t* indices, uint32_t capacity);

#ifdef __cplusplus
}
#endif

#endif /* CORE_SCENE_H */
