#include "scene.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCENE_MAX_SPHERES 100000u

static void set_error(char* error, size_t error_size, const char* format, ...)
{
	if (!error || error_size == 0)
		return;
	va_list args;
	va_start(args, format);
	vsnprintf(error, error_size, format, args);
	va_end(args);
}

/* Returns the next line that is neither blank nor a comment, advancing *cursor. */
static const char* next_content_line(const char** cursor, int* line_number)
{
	while (**cursor)
	{
		const char* line = *cursor;
		const char* end = strchr(line, '\n');
		*cursor = end ? end + 1 : line + strlen(line);
		++*line_number;

		while (*line == ' ' || *line == '\t' || *line == '\r')
			++line;
		if (*line != '\n' && *line != '\0' && *line != '#')
			return line;
	}
	return NULL;
}

static int parse_sphere(const char* line, RtSphere* s)
{
	int material = -1;
	int consumed = 0;
	int fields = sscanf(line, "sphere %f %f %f %f %f %f %f %f %f %f %d%n",
	                    &s->radius,
	                    &s->position.x, &s->position.y, &s->position.z,
	                    &s->emission.x, &s->emission.y, &s->emission.z,
	                    &s->color.x, &s->color.y, &s->color.z,
	                    &material, &consumed);
	if (fields != 11 || s->radius <= 0.f)
		return 0;
	if (material < (int)RT_MATERIAL_DIFFUSE || material > (int)RT_MATERIAL_LIGHT)
		return 0;
	for (const char* rest = line + consumed; *rest && *rest != '\n'; ++rest)
		if (!isspace((unsigned char)*rest))
			return 0; /* trailing garbage */
	s->material = (rt_uint)material;
	return 1;
}

SceneStatus scene_parse(const char* text, Scene* out, char* error, size_t error_size)
{
	memset(out, 0, sizeof(*out));
	const char* cursor = text;
	int line_number = 0;

	const char* line = next_content_line(&cursor, &line_number);
	if (!line || sscanf(line, "camera %f %f %f %f %f %f",
	                    &out->camera_origin.x, &out->camera_origin.y, &out->camera_origin.z,
	                    &out->camera_target.x, &out->camera_target.y, &out->camera_target.z) != 6)
	{
		set_error(error, error_size, "line %d: expected 'camera' followed by 6 numbers", line_number);
		return SCENE_ERROR_SYNTAX;
	}

	unsigned int count = 0;
	line = next_content_line(&cursor, &line_number);
	if (!line || sscanf(line, "size %u", &count) != 1 || count == 0 || count > SCENE_MAX_SPHERES)
	{
		set_error(error, error_size, "line %d: expected 'size' followed by a sphere count (1..%u)",
		          line_number, SCENE_MAX_SPHERES);
		return SCENE_ERROR_SYNTAX;
	}

	RtSphere* spheres = (RtSphere*)calloc(count, sizeof(RtSphere));
	if (!spheres)
	{
		set_error(error, error_size, "out of memory allocating %u spheres", count);
		return SCENE_ERROR_OUT_OF_MEMORY;
	}

	for (unsigned int i = 0; i < count; ++i)
	{
		line = next_content_line(&cursor, &line_number);
		if (!line || !parse_sphere(line, &spheres[i]))
		{
			set_error(error, error_size,
			          line ? "line %d: malformed sphere #%u (need radius>0, 10 numbers, material 0-3)"
			               : "line %d: file ends after %u of the declared spheres",
			          line_number, i);
			free(spheres);
			return SCENE_ERROR_SYNTAX;
		}
	}

	if (next_content_line(&cursor, &line_number))
	{
		set_error(error, error_size, "line %d: more spheres than the declared size %u", line_number, count);
		free(spheres);
		return SCENE_ERROR_SYNTAX;
	}

	out->spheres = spheres;
	out->sphere_count = count;
	return SCENE_OK;
}

SceneStatus scene_load_file(const char* path, Scene* out, char* error, size_t error_size)
{
	memset(out, 0, sizeof(*out));
	FILE* file = fopen(path, "rb");
	if (!file)
	{
		set_error(error, error_size, "cannot open '%s'", path);
		return SCENE_ERROR_IO;
	}

	char* text = NULL;
	long length = -1;
	if (fseek(file, 0, SEEK_END) == 0)
		length = ftell(file);
	if (length >= 0 && fseek(file, 0, SEEK_SET) == 0)
		text = (char*)malloc((size_t)length + 1);

	SceneStatus status = SCENE_ERROR_IO;
	if (!text)
	{
		set_error(error, error_size, "cannot read '%s'", path);
	}
	else if (fread(text, 1, (size_t)length, file) != (size_t)length)
	{
		set_error(error, error_size, "short read on '%s'", path);
	}
	else
	{
		text[length] = '\0';
		status = scene_parse(text, out, error, error_size);
	}

	free(text);
	fclose(file);
	return status;
}

SceneStatus scene_create_cornell_box(Scene* out)
{
	static const char cornell_box[] =
	    "camera 50 44 176  50 43.957388 175\n"
	    "size 9\n"
	    "sphere 10000  10001 40.8 81.6   0 0 0  0.75 0.25 0.25  0\n"  /* left   */
	    "sphere 10000  -9901 40.8 81.6   0 0 0  0.25 0.25 0.75  0\n"  /* right  */
	    "sphere 10000  50 40.8 10000     0 0 0  0.75 0.75 0.75  0\n"  /* back   */
	    "sphere 10000  50 40.8 -9730     0 0 0  0 0 0           0\n"  /* front  */
	    "sphere 10000  50 10000 81.6     0 0 0  0.75 0.75 0.75  0\n"  /* bottom */
	    "sphere 10000  50 -9918.4 81.6   0 0 0  0.75 0.75 0.75  0\n"  /* top    */
	    "sphere 16.5   27 16.5 47        0 0 0  0.9 0.9 0.9     1\n"  /* mirror */
	    "sphere 16.5   73 16.5 78        0 0 0  0.9 0.9 0.9     2\n"  /* glass  */
	    "sphere 7      50 66.6 81.6   12 12 12  0 0 0           2\n"; /* light */
	return scene_parse(cornell_box, out, NULL, 0);
}

void scene_destroy(Scene* scene)
{
	if (!scene)
		return;
	free(scene->spheres);
	memset(scene, 0, sizeof(*scene));
}

uint32_t scene_collect_emitters(const Scene* scene, uint32_t* indices, uint32_t capacity)
{
	uint32_t count = 0;
	for (uint32_t i = 0; i < scene->sphere_count; ++i)
	{
		if (!rt_sphere_is_emitter(scene->spheres[i]))
			continue;
		if (indices && count < capacity)
			indices[count] = i;
		++count;
	}
	return count;
}
