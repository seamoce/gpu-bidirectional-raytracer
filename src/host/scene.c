#include "scene.h"

#include <stdlib.h>
#include <string.h>

void scene_destroy(Scene* scene)
{
	if (!scene)
		return;
	free(scene->primitives);
	memset(scene, 0, sizeof(*scene));
}

uint32_t scene_collect_emitters(const Scene* scene, uint32_t* indices, uint32_t capacity)
{
	uint32_t count = 0;
	for (uint32_t i = 0; i < scene->primitive_count; ++i)
	{
		if (!rt_material_is_emitter(scene->primitives[i].material))
			continue;
		if (indices && count < capacity)
			indices[count] = i;
		++count;
	}
	return count;
}
