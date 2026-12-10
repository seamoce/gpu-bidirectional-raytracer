/*
 * scene_loader.h - building a Scene from .scn text, files or built-ins.
 */
#ifndef HOST_SCENE_LOADER_H
#define HOST_SCENE_LOADER_H

#include <stddef.h>

#include "scene.h"

#ifdef __cplusplus
extern "C" {
#endif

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
SceneStatus scene_loader_parse(const char* text, Scene* out, char* error, size_t error_size);

SceneStatus scene_loader_load_file(const char* path, Scene* out, char* error, size_t error_size);

/* The default scene when no file is given: the original CUDA build's Cornell box. */
SceneStatus scene_loader_cornell_box(Scene* out);

#ifdef __cplusplus
}
#endif

#endif /* HOST_SCENE_LOADER_H */
