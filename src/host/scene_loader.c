#include "scene_loader.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCENE_MAX_PRIMITIVES 100000u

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

static bool vec3_is_finite(RtVec3 v)
{
	return RT_ISFINITE(v.x) && RT_ISFINITE(v.y) && RT_ISFINITE(v.z);
}

static bool has_keyword(const char* line, const char* keyword)
{
	size_t length = strlen(keyword);
	return strncmp(line, keyword, length) == 0 && isspace((unsigned char)line[length]);
}

static bool parse_primitive(const char* line, RtPrimitive* p)
{
	int consumed = 0;
	if (has_keyword(line, "sphere"))
	{
		p->shape = RT_SHAPE_SPHERE;
		if (sscanf(line, "sphere %f %f %f %f%n", &p->radius,
		           &p->position.x, &p->position.y, &p->position.z, &consumed) != 4 ||
		    !RT_ISFINITE(p->radius) || p->radius <= 0.f)
			return false;
	}
	else if (has_keyword(line, "quad"))
	{
		p->shape = RT_SHAPE_QUAD;
		if (sscanf(line, "quad %f %f %f %f %f %f %f %f %f%n",
		           &p->position.x, &p->position.y, &p->position.z,
		           &p->edge_u.x, &p->edge_u.y, &p->edge_u.z,
		           &p->edge_v.x, &p->edge_v.y, &p->edge_v.z, &consumed) != 9 ||
		    !vec3_is_finite(p->edge_u) || !vec3_is_finite(p->edge_v))
			return false;
		float area = rt_vec3_length(rt_vec3_cross(p->edge_u, p->edge_v));
		if (!RT_ISFINITE(area) || area <= 0.f)
			return false;
	}
	else
		return false;

	RtMaterial* material = &p->material;
	const char* rest = line + consumed;
	int kind = -1;
	if (!vec3_is_finite(p->position) || !isspace((unsigned char)*rest) ||
	    sscanf(rest, "%f %f %f %f %f %f %d%n",
	           &material->emission.x, &material->emission.y, &material->emission.z,
	           &material->color.x, &material->color.y, &material->color.z,
	           &kind, &consumed) != 7 ||
	    kind < (int)RT_MATERIAL_DIFFUSE || kind > (int)RT_MATERIAL_ROUGH_METAL ||
	    !vec3_is_finite(material->emission) || !vec3_is_finite(material->color))
		return false;
	rest += consumed;
	material->kind = (rt_uint)kind;
	if (material->kind == RT_MATERIAL_ROUGH_METAL)
	{
		if (!isspace((unsigned char)*rest) || sscanf(rest, "%f%n", &material->roughness, &consumed) != 1 ||
		    !RT_ISFINITE(material->roughness) || material->roughness <= 0.f || material->roughness > 1.f ||
		    material->color.x < 0.f || material->color.y < 0.f || material->color.z < 0.f ||
		    rt_vec3_max_component(material->color) > 1.f)
			return false;
		rest += consumed;
	}

	/* A record must not consume fields from the next line. */
	const char* end = strchr(line, '\n');
	if (end && rest > end)
		return false;
	for (; *rest && *rest != '\n'; ++rest)
		if (!isspace((unsigned char)*rest))
			return false;
	return true;
}

SceneStatus scene_loader_parse(const char* text, Scene* out, char* error, size_t error_size)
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
	if (!line || sscanf(line, "size %u", &count) != 1 || count == 0 || count > SCENE_MAX_PRIMITIVES)
	{
		set_error(error, error_size, "line %d: expected 'size' followed by a primitive count (1..%u)",
		          line_number, SCENE_MAX_PRIMITIVES);
		return SCENE_ERROR_SYNTAX;
	}

	RtPrimitive* primitives = (RtPrimitive*)calloc(count, sizeof(RtPrimitive));
	if (!primitives)
	{
		set_error(error, error_size, "out of memory allocating %u primitives", count);
		return SCENE_ERROR_OUT_OF_MEMORY;
	}

	for (unsigned int i = 0; i < count; ++i)
	{
		line = next_content_line(&cursor, &line_number);
		if (!line || !parse_primitive(line, &primitives[i]))
		{
			if (line)
				set_error(error, error_size, "line %d: malformed %s #%u (check geometry and material fields)",
				          line_number, has_keyword(line, "sphere") ? "sphere" : has_keyword(line, "quad") ? "quad" : "primitive", i);
			else
				set_error(error, error_size, "line %d: file ends after %u of the declared primitives", line_number, i);
			free(primitives);
			return SCENE_ERROR_SYNTAX;
		}
	}

	if (next_content_line(&cursor, &line_number))
	{
		set_error(error, error_size, "line %d: more primitives than the declared size %u", line_number, count);
		free(primitives);
		return SCENE_ERROR_SYNTAX;
	}

	out->primitives = primitives;
	out->primitive_count = count;
	return SCENE_OK;
}

SceneStatus scene_loader_load_file(const char* path, Scene* out, char* error, size_t error_size)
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
		status = scene_loader_parse(text, out, error, error_size);
	}

	free(text);
	fclose(file);
	return status;
}

SceneStatus scene_loader_cornell_box(Scene* out)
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
	return scene_loader_parse(cornell_box, out, NULL, 0);
}
