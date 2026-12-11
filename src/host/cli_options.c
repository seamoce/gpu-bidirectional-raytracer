#include "cli_options.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define CLI_MAX_DIMENSION 16384u

void cli_options_set_defaults(CliOptions* options)
{
	memset(options, 0, sizeof(*options));
	options->render = render_config_default();
	options->samples = 64;
	options->output_path = "image.ppm";
}

static int parse_u32(const char* text, uint32_t min, uint32_t max, uint32_t* out)
{
	if (!text || !*text || *text == '-')
		return -1;
	char* end = NULL;
	errno = 0;
	unsigned long value = strtoul(text, &end, 10);
	if (errno != 0 || *end != '\0' || value < min || value > max)
		return -1;
	*out = (uint32_t)value;
	return 0;
}

typedef struct NumericFlag
{
	const char* name;
	size_t offset;
	uint32_t min;
	uint32_t max;
} NumericFlag;

static const NumericFlag numeric_flags[] = {
    {"--width", offsetof(CliOptions, render.width), 1, CLI_MAX_DIMENSION},
    {"--height", offsetof(CliOptions, render.height), 1, CLI_MAX_DIMENSION},
    {"--spp", offsetof(CliOptions, samples), 1, 1000000},
    {"--seed", offsetof(CliOptions, render.seed), 0, UINT32_MAX},
    {"--vpls", offsetof(CliOptions, render.virtual_light_count), 0, 1u << 20},
    {"--depth", offsetof(CliOptions, render.max_camera_depth), 1, 64},
    {"--light-depth", offsetof(CliOptions, render.max_light_depth), 1, 64},
};

static const NumericFlag* find_numeric_flag(const char* name)
{
	for (size_t i = 0; i < sizeof(numeric_flags) / sizeof(numeric_flags[0]); ++i)
		if (strcmp(name, numeric_flags[i].name) == 0)
			return &numeric_flags[i];
	return NULL;
}

int cli_options_parse(int argc, char** argv, CliOptions* options, char* error, size_t error_size)
{
	const char* positional[3];
	int positional_count = 0;

	for (int i = 1; i < argc; ++i)
	{
		const char* arg = argv[i];
		const NumericFlag* flag = find_numeric_flag(arg);
		if (flag)
		{
			uint32_t* field = (uint32_t*)((char*)options + flag->offset);
			if (i + 1 >= argc || parse_u32(argv[i + 1], flag->min, flag->max, field) != 0)
			{
				snprintf(error, error_size, "%s expects an integer in [%u, %u]", arg, flag->min, flag->max);
				return -1;
			}
			++i;
		}
		else if (strcmp(arg, "--out") == 0 || strcmp(arg, "-o") == 0)
		{
			if (i + 1 >= argc)
			{
				snprintf(error, error_size, "%s expects a file name", arg);
				return -1;
			}
			options->output_path = argv[++i];
		}
		else if (strcmp(arg, "--headless") == 0)
		{
			options->headless = true;
		}
		else if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0)
		{
			options->show_help = true;
		}
		else if (arg[0] == '-' && arg[1] != '\0')
		{
			snprintf(error, error_size, "unknown option '%s'", arg);
			return -1;
		}
		else if (positional_count < 3)
		{
			positional[positional_count++] = arg;
		}
		else
		{
			snprintf(error, error_size, "too many arguments");
			return -1;
		}
	}

	if (positional_count == 1)
	{
		options->scene_path = positional[0];
	}
	else if (positional_count == 3)
	{
		if (parse_u32(positional[0], 1, CLI_MAX_DIMENSION, &options->render.width) != 0 ||
		    parse_u32(positional[1], 1, CLI_MAX_DIMENSION, &options->render.height) != 0)
		{
			snprintf(error, error_size, "expected <width> <height> <scene>");
			return -1;
		}
		options->scene_path = positional[2];
	}
	else if (positional_count != 0)
	{
		snprintf(error, error_size, "expected [scene] or <width> <height> <scene>");
		return -1;
	}
	return 0;
}

void cli_options_print_usage(FILE* stream, const char* program)
{
	fprintf(stream,
	        "Usage: %s [options] [scene.scn]\n"
	        "       %s [options] <width> <height> <scene.scn>\n"
	        "\n"
	        "Options:\n"
	        "  --width N, --height N   image size (default 640x480)\n"
	        "  --spp N                 samples per pixel to render (default 64)\n"
	        "  --seed N                random seed (default 1)\n"
	        "  --vpls N                light paths per frame, one VPL slot each (default %u)\n"
	        "  --depth N               max camera path length (default %u)\n"
	        "  --light-depth N         max surface hits per light path, including diffuse (default %u)\n"
	        "  --out FILE, -o FILE     output image, binary PPM (default image.ppm)\n"
	        "  --headless              render without a window, save, exit\n"
	        "  --help, -h              show this help\n",
	        program, program, RT_DEFAULT_VIRTUAL_LIGHT_COUNT, RT_DEFAULT_MAX_CAMERA_DEPTH,
	        RT_DEFAULT_MAX_LIGHT_DEPTH);
}
